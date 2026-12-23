/*
 * TamaFL5 — Multi-radio pocket pet for Flipper Zero + Apex 5 (ESP32-C5 Marauder)
 * Target: Momentum mntm-012 (API 87.1), target f7.
 */

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>
#include <furi_hal_power.h>
#include <furi_hal_random.h>
#include <furi_hal_rtc.h>
#include <expansion/expansion.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "tamafl5_logic.h"
#include "tamafl5_sprites.h"

#define TAG "TamaFL5"

#define TFL5_DIR           EXT_PATH("apps_data/tamafl5")
#define TFL5_SAVE_PATH     TFL5_DIR "/save.bin"
#define TFL5_UART_LOG_PATH TFL5_DIR "/uart_log.txt"
#define UART_BAUD          115200u
#define RX_STREAM_SIZE     2048u
#define UART_LOG_SIZE      4096u
#define LOG_LINES          6u
#define LOG_WIDTH          38u
#define MINUTE_TICKS       600u /* 60 s at 100 ms tick */

/* Wi-Fi channel plan: 2.4 GHz ch 1-13 (400 ms each), then AU 5 GHz ch (800 ms each) */
static const uint8_t wifi_24_channels[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
static const uint8_t wifi_5g_channels[] = {36, 40, 44, 48, 149, 153, 157, 161};

typedef enum {
    EventTypeTick,
    EventTypeKey,
} AppEventType;

typedef struct {
    AppEventType type;
    InputEvent input;
} AppEvent;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    FuriStreamBuffer* rx_stream;
    FuriTimer* timer;
    Gui* gui;
    ViewPort* view_port;
    NotificationApp* notifications;
    Storage* storage;
    Expansion* expansion;
    FuriHalSerialHandle* serial;

    bool running;
    bool serial_open;
    bool uart_busy;
    bool otg_enabled_by_us;
    bool dirty;

    /* Core state */
    Tfl5Pet pet;
    Tfl5Lineage lineage;
    Tfl5Settings settings;
    Tfl5ScanBuf scan_buf;
    Tfl5MiniGame game;

    /* Runtime UI / timing */
    Tfl5View view;
    uint8_t stats_page; /* 0..2 */
    uint8_t menu_idx;
    bool resting;
    bool manual_wake;
    bool dead;
    uint8_t rtc_hour_cache;
    uint16_t rtc_poll_ticks;
    uint16_t minute_ticks;
    uint16_t anim_ticks;
    uint16_t happy_ticks;
    uint16_t hunt_idle_ticks;
    bool hunt_next_ble;
    bool auto_scan;

    /* Scan / UART state */
    Tfl5ScanKind scan;
    uint16_t scan_ticks;
    uint16_t scan_duration;
    bool scan_simulated;
    uint32_t rx_bytes_total;
    uint32_t scan_rx_start;
    uint8_t idle_rx_ticks;
    bool stop_pending;
    uint8_t stop_delay;

    char line_buf[TFL5_LINE_MAX];
    size_t line_len;

    /* UART monitor log */
    char log[LOG_LINES][LOG_WIDTH];
    uint8_t log_count;
    bool uart_log_active;
    char uart_log_buf[UART_LOG_SIZE];
    size_t uart_log_len;

    /* Toast */
    char toast[48];
    uint8_t toast_ticks;

    /* Flipper battery HUD (polled every 1.5 s) */
    uint8_t batt_pct;
    bool batt_charging;
    uint8_t batt_poll_ticks;
    bool low_batt_alerted;

    /* v1.1.3 Smart 5V (Auto): on-demand power for the Apex 5 */
    bool pwr_warmup;       /* waiting for the ESP32-C5 to boot after 5V came on */
    uint8_t pwr_warmup_ticks;
    bool auto5v_on;        /* Auto mode switched 5V on for the current scan / UART Test */
} TamaFL5App;

/* ------------------------------------------------------------------ */
/* Helpers & Notifications                                             */
/* ------------------------------------------------------------------ */

/* v1.1.2 backlight: Auto (default) follows the Flipper/Momentum backlight timeout;
 * Always On keeps the screen lit while the app is open. */
static void backlight_apply(TamaFL5App* app) {
    notification_message(
        app->notifications,
        app->settings.backlight ? &sequence_display_backlight_enforce_on :
                                  &sequence_display_backlight_enforce_auto);
}

static void toast_set(TamaFL5App* app, const char* text, uint8_t ticks) {
    strncpy(app->toast, text, sizeof(app->toast) - 1);
    app->toast[sizeof(app->toast) - 1] = 0;
    app->toast_ticks = ticks;
}

static void notify(
    TamaFL5App* app,
    const NotificationSequence* led,
    const NotificationSequence* snd) {
    if(led) notification_message(app->notifications, led);
    if(snd && app->settings.sound) notification_message(app->notifications, snd);
}

static uint8_t rtc_hour_now(void) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    return dt.hour;
}

static bool auto_bed_asleep(const TamaFL5App* app) {
    return app->settings.auto_bed && !app->manual_wake && !app->dead &&
           app->pet.stage != StageEgg && tfl5_hour_is_bedtime(app->rtc_hour_cache);
}

static bool pet_asleep(const TamaFL5App* app) {
    return app->resting || auto_bed_asleep(app);
}

static void format_age(char* out, size_t n, uint32_t mins) {
    if(mins >= 1440u) {
        snprintf(
            out, n, "%lud %luh", (unsigned long)(mins / 1440u), (unsigned long)((mins % 1440u) / 60u));
    } else if(mins >= 60u) {
        snprintf(
            out, n, "%luh %02lum", (unsigned long)(mins / 60u), (unsigned long)(mins % 60u));
    } else {
        snprintf(out, n, "%lum", (unsigned long)mins);
    }
}

/* ------------------------------------------------------------------ */
/* UART & Power                                                        */
/* ------------------------------------------------------------------ */

static void uart_log_append(TamaFL5App* app, const char* s) {
    if(!app->uart_log_active) return;
    size_t n = strlen(s);
    if(app->uart_log_len + n >= UART_LOG_SIZE - 1) return;
    memcpy(app->uart_log_buf + app->uart_log_len, s, n);
    app->uart_log_len += n;
    app->uart_log_buf[app->uart_log_len] = 0;
}

static void uart_log_save(TamaFL5App* app) {
    if(!app->uart_log_active || app->uart_log_len == 0) return;
    storage_common_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_common_mkdir(app->storage, TFL5_DIR);
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, TFL5_UART_LOG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, app->uart_log_buf, app->uart_log_len);
    }
    storage_file_close(f);
    storage_file_free(f);
}

static void log_push(TamaFL5App* app, const char* line) {
    if(line[0] == 0) return;
    if(app->log_count < LOG_LINES) {
        app->log_count++;
    } else {
        memmove(app->log[0], app->log[1], (LOG_LINES - 1) * LOG_WIDTH);
    }
    char* dst = app->log[app->log_count - 1];
    size_t j = 0;
    while(*line == ' ') line++;
    for(size_t i = 0; line[i] && j < LOG_WIDTH - 1; i++) {
        char c = line[i];
        if(c == '\t') c = ' ';
        if((uint8_t)c < 0x20 || (uint8_t)c > 0x7E) c = '.';
        dst[j++] = c;
    }
    dst[j] = 0;
}

static void uart_rx_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    TamaFL5App* app = context;
    if(event & FuriHalSerialRxEventData) {
        while(furi_hal_serial_async_rx_available(handle)) {
            uint8_t b = furi_hal_serial_async_rx(handle);
            furi_stream_buffer_send(app->rx_stream, &b, 1, 0);
        }
    }
}

static void uart_close(TamaFL5App* app) {
    if(app->serial) {
        furi_hal_serial_async_rx_stop(app->serial);
        furi_hal_serial_deinit(app->serial);
        furi_hal_serial_control_release(app->serial);
        app->serial = NULL;
    }
    app->serial_open = false;
}

static void uart_open(TamaFL5App* app) {
    uart_close(app);
    furi_stream_buffer_reset(app->rx_stream);
    app->line_len = 0;
    FuriHalSerialId id = app->settings.uart_lpuart ? FuriHalSerialIdLpuart : FuriHalSerialIdUsart;
    app->serial = furi_hal_serial_control_acquire(id);
    if(!app->serial) {
        app->uart_busy = true;
        return;
    }
    app->uart_busy = false;
    furi_hal_serial_init(app->serial, UART_BAUD);
    furi_hal_serial_async_rx_start(app->serial, uart_rx_cb, app, false);
    app->serial_open = true;
}

static void uart_send(TamaFL5App* app, const char* cmd) {
    if(app->uart_log_active) {
        uart_log_append(app, "> ");
        uart_log_append(app, cmd);
    }
    if(app->serial_open && app->serial) {
        furi_hal_serial_tx(app->serial, (const uint8_t*)cmd, strlen(cmd));
        furi_hal_serial_tx_wait_complete(app->serial);
    }
}

/* v1.1.3: in Auto mode 5V is only on while a real (non-Demo) Wi-Fi/BLE scan or UART
 * Test is running. GPS walks never need 5V (the Apex 5 GPS runs on 3.3V). */
static bool auto5v_busy(const TamaFL5App* app) {
    return app->auto5v_on && (app->scan != ScanNone || app->view == ViewUart);
}

static void power5v_off(TamaFL5App* app) {
    /* Reliable shutoff: also cut 5V if another app / Momentum left OTG on */
    if(furi_hal_power_is_otg_enabled()) furi_hal_power_disable_otg();
    app->otg_enabled_by_us = false;
}

static void power_apply(TamaFL5App* app) {
    if(app->settings.power5v == TFL5_PWR_ON) {
        if(!furi_hal_power_is_otg_enabled()) {
            if(furi_hal_power_enable_otg()) app->otg_enabled_by_us = true;
        }
    } else if(app->settings.power5v == TFL5_PWR_AUTO && auto5v_busy(app)) {
        /* Auto, mid-scan: leave 5V on; it is cut when the scan ends */
    } else {
        /* OFF, or Auto while idle */
        power5v_off(app);
        if(app->settings.power5v != TFL5_PWR_AUTO) {
            app->auto5v_on = false;
            app->pwr_warmup = false;
        }
    }
}

/* Auto mode: switch 5V on before a scan / UART Test. */
static void auto5v_begin(TamaFL5App* app) {
    if(!furi_hal_power_is_otg_enabled()) {
        if(furi_hal_power_enable_otg()) app->otg_enabled_by_us = true;
    }
    app->auto5v_on = true;
    app->pwr_warmup = true;
    app->pwr_warmup_ticks = 0;
}

/* Auto mode: cut 5V again once the scan / UART Test is over. */
static void auto5v_release(TamaFL5App* app) {
    if(!app->auto5v_on) return;
    app->auto5v_on = false;
    app->pwr_warmup = false;
    if(app->settings.power5v == TFL5_PWR_AUTO) power5v_off(app);
}

/* Throw away bytes sitting in the UART RX buffer (e.g. ESP32-C5 boot chatter). */
static void uart_rx_discard(TamaFL5App* app) {
    uint8_t chunk[64];
    while(furi_stream_buffer_receive(app->rx_stream, chunk, sizeof(chunk), 0) > 0) {
    }
    app->line_len = 0;
    app->idle_rx_ticks = 0;
}

static void wifi_send_channel(TamaFL5App* app, uint8_t ch) {
    char cmd[20];
    snprintf(cmd, sizeof(cmd), "channel -s %u\n", (unsigned)ch);
    uart_send(app, cmd);
}

/* ------------------------------------------------------------------ */
/* Persistence                                                         */
/* ------------------------------------------------------------------ */

static void save_load(TamaFL5App* app) {
    tfl5_pet_defaults(&app->pet);
    tfl5_lineage_defaults(&app->lineage);
    tfl5_settings_defaults(&app->settings);

    uint32_t now = furi_hal_rtc_get_timestamp();
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, TFL5_SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        Tfl5SaveFile sf;
        size_t got = storage_file_read(f, &sf, sizeof(sf));
        if(got == sizeof(sf) && tfl5_save_unpack(&sf, &app->pet, &app->lineage, &app->settings)) {
            if(app->lineage.last_seen_ts > 0 && now > app->lineage.last_seen_ts) {
                uint32_t elapsed_min = (now - app->lineage.last_seen_ts) / 60u;
                if(elapsed_min > 0 && app->pet.stage != StageEgg && !tfl5_pet_is_dead(&app->pet)) {
                    DateTime dt0;
                    datetime_timestamp_to_datetime(app->lineage.last_seen_ts, &dt0);
                    tfl5_offline_catch_up(
                        &app->pet, &app->lineage, &app->settings, elapsed_min, dt0.hour, dt0.minute);
                    char age_s[16];
                    format_age(age_s, sizeof(age_s), elapsed_min);
                    char msg[48];
                    if(tfl5_pet_is_dead(&app->pet)) {
                        snprintf(msg, sizeof(msg), "Away %s - RIP...", age_s);
                    } else if(app->pet.sick) {
                        snprintf(msg, sizeof(msg), "Away %s - sick!", age_s);
                    } else if(app->lineage.sleeping) {
                        snprintf(msg, sizeof(msg), "Slept %s - rested!", age_s);
                    } else {
                        snprintf(msg, sizeof(msg), "Welcome back (%s)", age_s);
                    }
                    toast_set(app, msg, 40);
                }
            }
            app->resting = app->lineage.sleeping && !tfl5_pet_is_dead(&app->pet);
        }
    }
    storage_file_close(f);
    storage_file_free(f);

    app->dead = tfl5_pet_is_dead(&app->pet);
    app->rtc_hour_cache = rtc_hour_now();
    app->batt_pct = furi_hal_power_get_pct();
    app->batt_charging = furi_hal_power_is_charging();
}

static void save_store(TamaFL5App* app) {
    storage_common_mkdir(app->storage, EXT_PATH("apps_data"));
    storage_common_mkdir(app->storage, TFL5_DIR);
    tfl5_records_update(&app->pet, &app->lineage);

    Tfl5SaveFile sf;
    uint32_t now = furi_hal_rtc_get_timestamp();
    tfl5_save_pack(&sf, &app->pet, &app->lineage, &app->settings, now, app->resting && !app->dead);

    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, TFL5_SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(f, &sf, sizeof(sf));
    }
    storage_file_close(f);
    storage_file_free(f);
    app->lineage.last_seen_ts = now;
    app->dirty = false;
}

/* ------------------------------------------------------------------ */
/* Radio Scan Flow                                                     */
/* ------------------------------------------------------------------ */

static void process_line(TamaFL5App* app, const char* line) {
    if(app->view == ViewUart) {
        log_push(app, line);
        uart_log_append(app, line);
        uart_log_append(app, "\n");
    }
    if(app->scan == ScanWifi) {
        tfl5_parse_ap_line(&app->scan_buf, &app->lineage, line);
    } else if(app->scan == ScanBle) {
        tfl5_parse_ble_line(&app->scan_buf, line);
    } else if(app->scan == ScanGps) {
        tfl5_parse_gps_line(&app->scan_buf, line);
    }
}

static void line_flush(TamaFL5App* app) {
    if(app->line_len == 0) return;
    app->line_buf[app->line_len] = 0;
    process_line(app, app->line_buf);
    app->line_len = 0;
}

static void uart_drain(TamaFL5App* app) {
    uint8_t chunk[64];
    bool got_any = false;
    size_t n;
    while((n = furi_stream_buffer_receive(app->rx_stream, chunk, sizeof(chunk), 0)) > 0) {
        got_any = true;
        app->rx_bytes_total += (uint32_t)n;
        for(size_t i = 0; i < n; i++) {
            char c = (char)chunk[i];
            if(c == '\r' || c == '\n') {
                line_flush(app);
            } else {
                if(app->line_len < TFL5_LINE_MAX - 1) {
                    app->line_buf[app->line_len++] = c;
                } else {
                    line_flush(app);
                    app->line_buf[app->line_len++] = c;
                }
            }
        }
    }
    if(got_any) {
        app->idle_rx_ticks = 0;
    } else if(app->line_len > 0) {
        /* 200 ms idle flush for headless Marauder v1.21.1 */
        if(++app->idle_rx_ticks >= 2u) {
            app->idle_rx_ticks = 0;
            line_flush(app);
        }
    }
}

/* Send the commands that begin a scan (or the UART Test). */
static void scan_begin_commands(TamaFL5App* app) {
    if(app->scan == ScanPing) {
        uart_send(app, "info\n");
    } else if(!app->scan_simulated) {
        uart_send(app, "stopscan\n");
    }
}

static void scan_announce(TamaFL5App* app, bool is_auto) {
    if(app->scan == ScanWifi)
        toast_set(app, is_auto ? "Auto-Hunt: Wi-Fi..." : "Hunting 2.4G+5G...", 25);
    else if(app->scan == ScanBle)
        toast_set(app, is_auto ? "Auto-Hunt: BLE..." : "Scanning BLE...", 25);
    else if(app->scan == ScanGps)
        toast_set(app, "GPS: checking sky...", 25);
}

static void scan_start(TamaFL5App* app, Tfl5ScanKind kind, bool is_auto) {
    if(app->dead || app->scan != ScanNone) return;

    const bool simulated = (app->settings.demo != 0) && (kind != ScanPing);
    /* 5V OFF: Wi-Fi/BLE hunts cannot work (the ESP32-C5 needs 5V). GPS still works. */
    if((kind == ScanWifi || kind == ScanBle) && !simulated &&
       app->settings.power5v == TFL5_PWR_OFF) {
        toast_set(app, "5V is OFF! Set Auto/ON", 30);
        notify(app, &sequence_blink_red_100, NULL);
        return;
    }

    /* Running any scan while in Egg stage immediately hatches the egg! */
    if(app->pet.stage == StageEgg && kind != ScanPing) {
        tfl5_egg_hatch(&app->pet);
        app->happy_ticks = 25;
        notify(app, &sequence_blink_green_100, &sequence_success);
        app->dirty = true;
    }

    memset(&app->scan_buf, 0, sizeof(app->scan_buf));
    app->scan = kind;
    app->scan_ticks = 0;
    app->auto_scan = is_auto;
    app->scan_simulated = (app->settings.demo != 0) && (kind != ScanPing);
    app->scan_rx_start = app->rx_bytes_total;
    app->resting = false;

    if(kind == ScanPing) {
        app->scan_duration = 25;
        app->uart_log_len = 0;
        app->uart_log_active = true;
        uart_log_append(app, "=== TamaFL5 UART Test ===\n");
        app->view = ViewUart;
        if(app->settings.power5v == TFL5_PWR_AUTO) {
            /* Auto: power the Apex 5 for the test and let it boot first */
            auto5v_begin(app);
            uart_rx_discard(app);
            log_push(app, "Waking Apex 5 (5V Auto)...");
        } else {
            scan_begin_commands(app);
        }
        return;
    }

    app->scan_duration = (kind == ScanWifi) ? TFL5_WIFI_SCAN_TICKS :
                         (kind == ScanBle)  ? TFL5_BLE_SCAN_TICKS :
                                              TFL5_GPS_SCAN_TICKS;

    if(app->settings.power5v == TFL5_PWR_AUTO && !app->scan_simulated &&
       (kind == ScanWifi || kind == ScanBle)) {
        /* Auto: wake the Apex 5 and wait for it to boot before sending commands */
        auto5v_begin(app);
        uart_rx_discard(app);
        toast_set(app, "Waking Apex 5...", 30);
    } else {
        scan_begin_commands(app);
        scan_announce(app, is_auto);
    }

    notify(app, &sequence_blink_blue_10, NULL);
}

static void wifi_channel_tick(TamaFL5App* app) {
    uint16_t t = app->scan_ticks;
    if(app->scan_simulated || t < TFL5_WIFI_CH_START) return;
    uint16_t rel = (uint16_t)(t - TFL5_WIFI_CH_START);
    uint16_t span24 = (uint16_t)(sizeof(wifi_24_channels) * TFL5_WIFI_24_DWELL);
    uint8_t ch;
    uint16_t into;
    if(rel < span24) {
        ch = wifi_24_channels[rel / TFL5_WIFI_24_DWELL];
        into = rel % TFL5_WIFI_24_DWELL;
    } else {
        uint16_t r5 = (uint16_t)(rel - span24);
        size_t idx = r5 / TFL5_WIFI_5G_DWELL;
        if(idx >= sizeof(wifi_5g_channels)) idx = sizeof(wifi_5g_channels) - 1;
        ch = wifi_5g_channels[idx];
        into = r5 % TFL5_WIFI_5G_DWELL;
    }
    if(into == 0 || (t % TFL5_WIFI_CH_RESEND) == 0) {
        wifi_send_channel(app, ch);
    }
}

static void scan_commands_tick(TamaFL5App* app) {
    if(app->scan_simulated || app->pwr_warmup) return;
    switch(app->scan) {
    case ScanWifi:
        if(app->scan_ticks == 2) uart_send(app, "sniffbeacon\n");
        if(app->scan_ticks == 3) uart_send(app, "scanap\n");
        wifi_channel_tick(app);
        break;
    case ScanBle:
        if(app->scan_ticks == 3) uart_send(app, "clearlist -b\n");
        if(app->scan_ticks == 5) uart_send(app, "sniffbt\n");
        break;
    case ScanGps:
        if(app->scan_ticks == 2) uart_send(app, "gpsdata\n");
        break;
    default:
        break;
    }
}

static void scan_finish(TamaFL5App* app) {
    Tfl5ScanKind kind = app->scan;
    Tfl5Pet* p = &app->pet;
    bool got_bytes = (app->rx_bytes_total - app->scan_rx_start) > 0;

    if(!app->scan_simulated && kind != ScanPing) {
        uart_send(app, "stopscan\n");
        if(kind == ScanWifi) wifi_send_channel(app, 1); /* park on ch 1 */
    }
    line_flush(app);
    app->scan = ScanNone;
    /* Auto: UART Test keeps 5V on while its screen is open (released on Back) */
    if(kind != ScanPing) auto5v_release(app);

    if(kind == ScanPing || app->dead) return;

    /* Demo mode synthetic radio data */
    if(app->scan_simulated) {
        uint32_t r = furi_hal_random_get();
        if(kind == ScanWifi) {
            app->scan_buf.found_24 = (uint16_t)(2 + (r % 4));
            app->scan_buf.found_5g = (uint16_t)(1 + ((r >> 4) % 2));
            app->scan_buf.found_ap = app->scan_buf.found_24 + app->scan_buf.found_5g;
            app->scan_buf.found_new = 1;
            tfl5_copy_name(app->scan_buf.last_name, sizeof(app->scan_buf.last_name), "DemoNet_5G");
        } else if(kind == ScanBle) {
            app->scan_buf.found_ble = (uint16_t)(2 + (r % 5));
            tfl5_copy_name(app->scan_buf.last_name, sizeof(app->scan_buf.last_name), "DemoEarbuds");
        } else if(kind == ScanGps) {
            app->scan_buf.gps_data_seen = true;
            app->scan_buf.gps_fix = true;
            app->scan_buf.gps_sats = (uint16_t)(5 + (r % 4));
        }
    } else if(!got_bytes) {
        toast_set(app, "No Apex 5 UART reply", 30);
        notify(app, &sequence_blink_red_100, NULL);
        return;
    }

    char msg[48];
    bool evolved = false;
    uint8_t meal_result = TFL5_MEAL_OK;

    if(kind == ScanWifi) {
        if(app->scan_buf.found_ap == 0) {
            toast_set(app, "No APs found nearby", 25);
            return;
        }
        p->wifi_24 += app->scan_buf.found_24;
        p->wifi_5g += app->scan_buf.found_5g;
        int feed = (int)(app->scan_buf.found_24 * 4u + app->scan_buf.found_5g * 8u);
        if(feed > 45) feed = 45;
        uint32_t xp = app->scan_buf.found_24 * 2u + app->scan_buf.found_5g * 6u + app->scan_buf.found_new * 2u;
        if(xp > 35u) xp = 35u;
        uint8_t hunger_before = p->hunger;
        p->hunger = tfl5_clamp_add(p->hunger, feed);
        p->happiness = tfl5_clamp_add(p->happiness, 8);
        meal_result = tfl5_register_meal(p, hunger_before);
        tfl5_cap_sick_happiness(p);
        p->xp += xp;
        if(app->scan_buf.last_name[0]) {
            tfl5_copy_name(p->last_name, sizeof(p->last_name), app->scan_buf.last_name);
        }
        evolved = tfl5_check_evolution(p, &app->lineage);
        app->happy_ticks = 25;
        if(!evolved) {
            snprintf(
                msg,
                sizeof(msg),
                "2.4G:%u 5G:%u (+%luXP)",
                (unsigned)app->scan_buf.found_24,
                (unsigned)app->scan_buf.found_5g,
                (unsigned long)xp);
            toast_set(app, msg, 35);
            notify(app, &sequence_blink_green_100, &sequence_success);
        }
    } else if(kind == ScanBle) {
        if(app->scan_buf.found_ble == 0) {
            toast_set(app, "No BLE signals found", 25);
            return;
        }
        p->ble += app->scan_buf.found_ble;
        int feed = (int)(app->scan_buf.found_ble * 3u);
        if(feed > 35) feed = 35;
        uint32_t xp = app->scan_buf.found_ble * 2u;
        if(xp > 25u) xp = 25u;
        uint8_t hunger_before = p->hunger;
        p->hunger = tfl5_clamp_add(p->hunger, feed);
        p->happiness = tfl5_clamp_add(p->happiness, 12);
        meal_result = tfl5_register_meal(p, hunger_before);
        tfl5_cap_sick_happiness(p);
        p->xp += xp;
        if(app->scan_buf.last_name[0]) {
            tfl5_copy_name(p->last_name, sizeof(p->last_name), app->scan_buf.last_name);
        }
        evolved = tfl5_check_evolution(p, &app->lineage);
        app->happy_ticks = 25;
        if(!evolved) {
            snprintf(
                msg,
                sizeof(msg),
                "BLE:%u (+%luXP)",
                (unsigned)app->scan_buf.found_ble,
                (unsigned long)xp);
            toast_set(app, msg, 35);
            notify(app, &sequence_blink_cyan_100, &sequence_success);
        }
    } else if(kind == ScanGps) {
        if(!app->scan_buf.gps_fix && app->scan_buf.gps_sats == 0) {
            toast_set(app, "GPS: no sky fix yet", 30);
            return;
        }
        p->gps_walks++;
        uint32_t xp = app->scan_buf.gps_fix ? 18u : 10u;
        p->hunger = tfl5_clamp_add(p->hunger, 20);
        p->happiness = tfl5_clamp_add(p->happiness, 20);
        p->health = tfl5_clamp_add(p->health, 8);
        tfl5_cap_sick_happiness(p);
        p->xp += xp;
        snprintf(p->last_name, sizeof(p->last_name), "GPS %usat", (unsigned)app->scan_buf.gps_sats);
        evolved = tfl5_check_evolution(p, &app->lineage);
        app->happy_ticks = 30;
        if(!evolved) {
            snprintf(
                msg,
                sizeof(msg),
                "GPS Walk! %u sat +%luXP",
                (unsigned)app->scan_buf.gps_sats,
                (unsigned long)xp);
            toast_set(app, msg, 35);
            notify(app, &sequence_blink_green_100, &sequence_success);
        }
    }

    if(evolved) {
        if(p->stage >= StageAdult && p->species != SpeciesNone) {
            snprintf(
                msg,
                sizeof(msg),
                "%s %s!",
                p->stage == StageElder ? "Elder" : "Evolved:",
                tfl5_species_name(p->species));
        } else {
            snprintf(msg, sizeof(msg), "Evolved to %s!", tfl5_stage_name(p->stage));
        }
        toast_set(app, msg, 40);
        notify(app, &sequence_blink_green_100, &sequence_success);
    } else if(meal_result == TFL5_MEAL_TUMMYACHE) {
        toast_set(app, "Too full! Tummy ache!", 35);
        notify(app, &sequence_blink_red_100, NULL);
    }
    app->dirty = true;
}

/* ------------------------------------------------------------------ */
/* Tick Loop (100 ms)                                                  */
/* ------------------------------------------------------------------ */

static void tick(TamaFL5App* app) {
    app->anim_ticks++;
    if(app->toast_ticks > 0) app->toast_ticks--;
    if(app->happy_ticks > 0) app->happy_ticks--;

    /* Drain UART every tick (during the Auto warmup, drop the C5 boot chatter) */
    if(app->pwr_warmup) {
        uart_rx_discard(app);
    } else {
        uart_drain(app);
    }

    /* Auto 5V warmup: once the ESP32-C5 has booted, flush leftovers and start */
    if(app->pwr_warmup) {
        if(app->scan == ScanNone) {
            app->pwr_warmup = false;
        } else if(++app->pwr_warmup_ticks >= TFL5_PWR_WARMUP_TICKS) {
            app->pwr_warmup = false;
            uart_rx_discard(app);
            app->scan_rx_start = app->rx_bytes_total;
            app->scan_ticks = 0;
            scan_begin_commands(app);
            if(app->scan == ScanPing) {
                log_push(app, "Apex 5 ready");
            } else {
                scan_announce(app, app->auto_scan);
            }
        }
    }

    /* Initial stopscan after power-on */
    if(app->stop_pending) {
        if(app->stop_delay > 0) {
            app->stop_delay--;
        } else {
            app->stop_pending = false;
            uart_send(app, "stopscan\n");
        }
    }

    /* Active scan progression */
    if(app->scan != ScanNone && !app->pwr_warmup) {
        app->scan_ticks++;
        scan_commands_tick(app);
        if(app->scan_ticks >= app->scan_duration) {
            scan_finish(app);
        }
    }

    /* Mini-game tick */
    if(app->view == ViewGame && app->game.active) {
        if(tfl5_game_tick(&app->game)) {
            uint8_t gain = tfl5_game_apply_reward(&app->game, &app->pet, &app->lineage);
            char msg[48];
            snprintf(
                msg,
                sizeof(msg),
                "Caught %u! +%uHap +5XP",
                (unsigned)app->game.score,
                (unsigned)gain);
            toast_set(app, msg, 35);
            app->happy_ticks = 25;
            notify(app, &sequence_blink_green_100, &sequence_success);
            app->view = ViewMain;
            app->dirty = true;
        }
    }

    /* Egg auto-hatch timer (45 seconds) */
    if(app->pet.stage == StageEgg) {
        if(tfl5_egg_tick(&app->pet)) {
            app->happy_ticks = 30;
            toast_set(app, "Hatched into Baby!", 35);
            notify(app, &sequence_blink_green_100, &sequence_success);
            app->dirty = true;
        }
    }

    /* Refresh RTC hour every 30 s */
    if(++app->rtc_poll_ticks >= 300u) {
        app->rtc_poll_ticks = 0;
        uint8_t h = rtc_hour_now();
        if(!tfl5_hour_is_bedtime(h)) app->manual_wake = false;
        app->rtc_hour_cache = h;
    }

    /* Flipper battery poll every 1.5 s + one-shot low-battery alert */
    if(++app->batt_poll_ticks >= 15u) {
        app->batt_poll_ticks = 0;
        app->batt_pct = furi_hal_power_get_pct();
        app->batt_charging = furi_hal_power_is_charging();
        if(tfl5_low_batt_check(&app->low_batt_alerted, app->batt_pct, app->batt_charging)) {
            notification_message(app->notifications, &sequence_audiovisual_alert);
            toast_set(app, "Battery 5%! Charge!", 50);
            /* Wake the backlight so the alert is readable if the screen has dimmed */
            notification_message(app->notifications, &sequence_display_backlight_on);
            save_store(app); /* persist pet progress before the Flipper dies */
        }
    }

    /* Unified 1-minute survival step */
    if(++app->minute_ticks >= MINUTE_TICKS) {
        app->minute_ticks = 0;
        if(app->pet.stage != StageEgg && !app->dead) {
            tfl5_step_minute(&app->pet, &app->lineage, pet_asleep(app));
            if(tfl5_pet_is_dead(&app->pet)) {
                app->dead = true;
                app->resting = false;
                if(app->scan != ScanNone && !app->scan_simulated) uart_send(app, "stopscan\n");
                app->scan = ScanNone;
                auto5v_release(app);
                app->view = ViewMain;
                toast_set(app, "Pet passed away...", 40);
                notify(app, &sequence_blink_red_100, &sequence_error);
            }
            app->dirty = true;
        }
    }

    /* Auto-Hunt every 90 s when open, awake, and hungry (< 70%) */
    bool hunt_ok = app->settings.auto_hunt && app->view == ViewMain && app->scan == ScanNone &&
                   !app->dead && !pet_asleep(app) && app->pet.stage != StageEgg &&
                   app->pet.hunger < 70u &&
                   /* 5V OFF: Auto-Hunt paused unless Demo Mode simulates the scans */
                   (app->settings.power5v != TFL5_PWR_OFF || app->settings.demo);
    /* Safety net: Auto mode never leaves 5V on while idle */
    if(app->settings.power5v == TFL5_PWR_AUTO && app->auto5v_on && !auto5v_busy(app)) {
        auto5v_release(app);
    }
    if(hunt_ok) {
        if(++app->hunt_idle_ticks >= TFL5_AUTO_HUNT_TICKS) {
            app->hunt_idle_ticks = 0;
            scan_start(app, app->hunt_next_ble ? ScanBle : ScanWifi, true);
            app->hunt_next_ble = !app->hunt_next_ble;
        }
    } else {
        app->hunt_idle_ticks = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Drawing                                                             */
/* ------------------------------------------------------------------ */

static void draw_sprite(Canvas* canvas, int x, int y, const Tfl5Sprite* s) {
    canvas_draw_xbm(canvas, x, y, s->w, s->h, s->bits);
}

static void draw_biome_backdrop(Canvas* canvas, TamaFL5App* app) {
    /* Horizon line */
    canvas_draw_line(canvas, 0, 52, 127, 52);
    /* Grass tufts */
    for(int x = 6; x < 124; x += 22) {
        canvas_draw_dot(canvas, x, 53);
        canvas_draw_dot(canvas, x + 2, 54);
    }

    uint8_t field = tfl5_dominant_field(&app->pet);
    uint8_t phase = (uint8_t)((app->anim_ticks / 6u) & 1u);

    if(field == FieldPulse) {
        /* Twin 2.4G signal towers on far left/right */
        canvas_draw_line(canvas, 10, 52, 10, 38);
        canvas_draw_line(canvas, 8, 52, 10, 44);
        canvas_draw_line(canvas, 12, 52, 10, 44);
        if(phase) {
            canvas_draw_circle(canvas, 10, 37, 3);
        } else {
            canvas_draw_circle(canvas, 10, 37, 5);
        }
        canvas_draw_line(canvas, 117, 52, 117, 41);
        canvas_draw_dot(canvas, 117, 39);
    } else if(field == FieldAether) {
        /* High-altitude clouds & twinkling 5G stars */
        canvas_draw_rframe(canvas, 8, 16, 18, 6, 3);
        canvas_draw_rframe(canvas, 100, 18, 20, 6, 3);
        if(phase) {
            canvas_draw_dot(canvas, 34, 15);
            canvas_draw_dot(canvas, 92, 14);
        } else {
            canvas_draw_dot(canvas, 36, 17);
            canvas_draw_dot(canvas, 94, 16);
        }
    } else if(field == FieldEcho) {
        /* Sonar ripple arcs */
        canvas_draw_circle(canvas, 12, 46, 4 + phase * 2);
        canvas_draw_circle(canvas, 115, 46, 6 - phase * 2);
    } else {
        /* Orbit: crescent planet + tiny orbiting satellite */
        canvas_draw_circle(canvas, 16, 20, 5);
        canvas_draw_line(canvas, 9, 23, 23, 17);
        int sx = phase ? 112 : 108;
        canvas_draw_box(canvas, sx, 16, 2, 2);
    }
}

static void draw_pet(Canvas* canvas, TamaFL5App* app) {
    const Tfl5Pet* p = &app->pet;

    if(app->dead) {
        draw_sprite(canvas, 64 - spr_tombstone.w / 2, 52 - spr_tombstone.h, &spr_tombstone);
        return;
    }

    if(p->stage == StageEgg) {
        /* Active wiggling, tilting, cracking egg! */
        const Tfl5Sprite* e;
        if(p->egg_ticks >= 300u) {
            e = ((app->anim_ticks / 3u) & 1u) ? &spr_egg_crack2 : &spr_egg_crack1;
        } else if(p->egg_ticks >= 150u) {
            e = ((app->anim_ticks / 4u) & 1u) ? &spr_egg_crack1 : &spr_egg_mid;
        } else {
            uint8_t step = (uint8_t)((app->anim_ticks / 4u) & 3u);
            e = (step == 1) ? &spr_egg_left : (step == 3) ? &spr_egg_right : &spr_egg_mid;
        }
        int bounce = ((app->anim_ticks / 4u) & 1u) ? -1 : 0;
        draw_sprite(canvas, 64 - e->w / 2, 52 - e->h + bounce, e);

        /* Show warm countdown bar under egg */
        uint8_t secs_left = (uint8_t)((TFL5_EGG_HATCH_TICKS - p->egg_ticks + 9u) / 10u);
        char buf[16];
        snprintf(buf, sizeof(buf), "%us", (unsigned)secs_left);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 80, 48, buf);
        return;
    }

    /* Choose pose: 0=idle, 1=happy, 2=sleep */
    uint8_t pose = 0;
    if(pet_asleep(app))
        pose = 2;
    else if(app->happy_ticks > 0 || app->scan != ScanNone)
        pose = 1;

    const Tfl5Sprite* sp = &spr_baby_idle;
    if(p->stage == StageBaby) {
        sp = (pose == 2) ? &spr_baby_sleep : (pose == 1) ? &spr_baby_happy : &spr_baby_idle;
    } else if(p->stage == StageKid) {
        sp = (pose == 2) ? &spr_kid_sleep : (pose == 1) ? &spr_kid_happy : &spr_kid_idle;
    } else if(p->stage == StageYoung) {
        sp = (pose == 2) ? &spr_young_sleep : (pose == 1) ? &spr_young_happy : &spr_young_idle;
    } else {
        uint8_t idx = (p->species >= SpeciesVoltkit && p->species <= SpeciesGlitchling)
                          ? (uint8_t)(p->species - 1u)
                          : 0u;
        sp = tfl5_species_sprites[idx][pose];
    }

    int bob = (pose == 2) ? 0 : (((app->anim_ticks / 5u) & 1u) ? -1 : 0);
    int x = 64 - sp->w / 2;
    int y = 52 - sp->h + bob;
    if(y < 12) y = 12;
    draw_sprite(canvas, x, y, sp);

    /* Elder crown overlay */
    if(p->stage == StageElder) {
        int cy = y - spr_crown.h + 2;
        if(cy < 10) cy = 10;
        draw_sprite(canvas, 64 - spr_crown.w / 2, cy, &spr_crown);
    }

    /* Sleeping Zzz animation */
    if(pose == 2) {
        canvas_set_font(canvas, FontSecondary);
        int z_off = (int)((app->anim_ticks / 5u) % 3u);
        canvas_draw_str(canvas, 84 + z_off * 2, 26 - z_off * 3, "zZ");
    }

    /* Poops on right side of meadow */
    static const int poop_x[3] = {92, 103, 114};
    uint8_t poops = p->poop_count > 3u ? 3u : p->poop_count;
    for(uint8_t i = 0; i < poops; i++) {
        draw_sprite(canvas, poop_x[i], 45, &spr_poop);
    }
    if(poops > 0) {
        const Tfl5Sprite* st = ((app->anim_ticks / 4u) & 1u) ? &spr_stink_b : &spr_stink_a;
        draw_sprite(canvas, poop_x[poops - 1] + 1, 40, st);
    }

    /* Blinking sick skull alert on left */
    if(p->sick && ((app->anim_ticks / 4u) & 1u)) {
        draw_sprite(canvas, 34, 24, &spr_skull);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 22, 31, "[!]");
    }
}

static void draw_main(Canvas* canvas, TamaFL5App* app) {
    const Tfl5Pet* p = &app->pet;

    /* Top bar */
    canvas_set_font(canvas, FontSecondary);
    const char* title = app->dead ? "R.I.P." :
                        (p->stage >= StageAdult && p->species != SpeciesNone)
                            ? tfl5_species_name(p->species)
                            : tfl5_stage_name(p->stage);
    char mid[24];
    if(p->sick) {
        snprintf(mid, sizeof(mid), p->sick >= 2u ? "[!] SICK!" : "[!] SICK");
    } else if(p->stage == StageEgg) {
        snprintf(mid, sizeof(mid), "Gen %lu", (unsigned long)app->lineage.generation);
    } else {
        snprintf(mid, sizeof(mid), "F:%u H:%u", (unsigned)p->hunger, (unsigned)p->happiness);
    }

    /* Right side: Flipper battery % (with + while charging) is ALWAYS shown.
     * v1.1.4 layout: every neighbouring element keeps at least 3 px of clear
     * background. Positions below are "advance" edges: a string drawn
     * AlignRight at X occupies [X - w, X), one drawn AlignLeft at X occupies
     * [X, X + w), where w = canvas_string_width. (v1.1.1-v1.1.3 let strings
     * share 1 px of advance, assuming a blank glyph column, but glyphs such as
     * '0', 'A' and '%' fill it, so "H:100", "5VA" and "94%" touched.)
     *
     *   batt  : AlignRight at 127            -> left_batt = 127 - batt_w
     *   badge : "!5V" (OFF) / "5VA" (Auto), AlignRight at left_batt - 3
     *   ZZZ   : asleep only, AlignRight 3 px left of the badges, and only if
     *           title + mid still fit with 3 px gaps (the sprite shows sleep)
     *   title : AlignLeft at 2               -> left_edge = 2 + title_w
     *   mid   : centred in [left_edge + 3, right_edge - 3]
     * If mid does not fit: drop the colons ("F100 H100"), then shorten a long
     * Adult name (Ping / Seraph / Glitch / Volt / Strat / Orbi), then use
     * "100/100". Sick / Gen text only shortens the name. */
    char batt[8];
    snprintf(
        batt, sizeof(batt), "%u%%%s", (unsigned)app->batt_pct, app->batt_charging ? "+" : "");
    const int batt_w = (int)canvas_string_width(canvas, batt);
    const char* badge5 = (app->settings.power5v == TFL5_PWR_OFF)  ? "!5V" :
                         (app->settings.power5v == TFL5_PWR_AUTO) ? "5VA" :
                                                                    NULL;
    const bool asleep = pet_asleep(app);
    const bool is_stats = !p->sick && p->stage != StageEgg;

    const int left_batt = 127 - batt_w;
    int right_badges = left_batt; /* left advance edge of the leftmost badge */
    int x_v5 = 0;
    if(badge5) {
        x_v5 = left_batt - 3;
        right_badges = x_v5 - (int)canvas_string_width(canvas, badge5);
    }
    const int zzz_w = (int)canvas_string_width(canvas, "ZZZ");
    const int right_with_zzz = right_badges - 3 - zzz_w;

    const char* short_title = NULL;
    if(!app->dead && p->stage >= StageAdult) {
        switch(p->species) {
        case SpeciesVoltkit: short_title = "Volt"; break;
        case SpeciesStrato: short_title = "Strat"; break;
        case SpeciesPingsprite: short_title = "Ping"; break;
        case SpeciesOrbi: short_title = "Orbi"; break;
        case SpeciesC5Seraph: short_title = "Seraph"; break;
        case SpeciesGlitchling: short_title = "Glitch"; break;
        default: break;
        }
    }

    char mid_c[24]; /* stats without colons */
    char mid_s[24]; /* stats as hunger/happiness */
    snprintf(mid_c, sizeof(mid_c), "F%u H%u", (unsigned)p->hunger, (unsigned)p->happiness);
    snprintf(mid_s, sizeof(mid_s), "%u/%u", (unsigned)p->hunger, (unsigned)p->happiness);

    const char* shown = title;
    const char* mid_shown = mid;
    bool show_zzz = false;
    int right_edge = right_badges;

    #define TFL5_HUD_AVAIL(t, right) \
        ((right) - (2 + (int)canvas_string_width(canvas, (t))) - 6)
    #define TFL5_HUD_FIT(t, m, right) \
        ((int)canvas_string_width(canvas, (m)) <= TFL5_HUD_AVAIL((t), (right)))

    /* 1) keep ZZZ if the full text fits beside it */
    if(asleep && (TFL5_HUD_FIT(title, mid, right_with_zzz) ||
                  (short_title && TFL5_HUD_FIT(short_title, mid, right_with_zzz)))) {
        show_zzz = true;
        right_edge = right_with_zzz;
        if(!TFL5_HUD_FIT(title, mid, right_edge)) shown = short_title;
    }
    /* 2) otherwise fit title + mid, compacting step by step */
    if(!show_zzz && !TFL5_HUD_FIT(title, mid, right_edge)) {
        bool done = false;
        if(is_stats && TFL5_HUD_FIT(title, mid_c, right_edge)) {
            mid_shown = mid_c;
            done = true;
        }
        if(!done && short_title) {
            shown = short_title;
            if(TFL5_HUD_FIT(shown, mid, right_edge)) {
                done = true;
            } else if(is_stats && TFL5_HUD_FIT(shown, mid_c, right_edge)) {
                mid_shown = mid_c;
                done = true;
            }
        }
        if(!done && is_stats) mid_shown = mid_s;
    }
    #undef TFL5_HUD_AVAIL
    #undef TFL5_HUD_FIT

    canvas_draw_str(canvas, 2, 8, shown);
    const int left_edge = 2 + (int)canvas_string_width(canvas, shown);

    canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, batt);
    if(badge5) canvas_draw_str_aligned(canvas, x_v5, 8, AlignRight, AlignBottom, badge5);
    if(show_zzz) {
        canvas_draw_str_aligned(canvas, right_badges - 3, 8, AlignRight, AlignBottom, "ZZZ");
    }

    const int mid_w = (int)canvas_string_width(canvas, mid_shown);
    const int avail = right_edge - left_edge - 6;
    int mid_x = left_edge + 3 + (avail - mid_w) / 2;
    if(mid_x < left_edge + 3) mid_x = left_edge + 3; /* never touch the title */
    canvas_draw_str(canvas, mid_x, 8, mid_shown);

    canvas_draw_line(canvas, 0, 10, 127, 10);

    draw_biome_backdrop(canvas, app);
    draw_pet(canvas, app);

    /* Bottom bar */
    if(app->pwr_warmup && app->scan != ScanNone && app->scan != ScanPing) {
        /* Auto 5V: Apex 5 is booting */
        canvas_draw_rbox(canvas, 2, 53, 124, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, "Waking Apex 5...");
        canvas_set_color(canvas, ColorBlack);
    } else if(app->scan != ScanNone && app->scan != ScanPing) {
        uint8_t pct = (uint8_t)((app->scan_ticks * 100u) / (app->scan_duration ? app->scan_duration : 1u));
        if(pct > 100u) pct = 100u;
        canvas_draw_frame(canvas, 2, 55, 60, 7);
        canvas_draw_box(canvas, 4, 57, (uint8_t)((56u * pct) / 100u), 3);
        char st[24];
        if(app->scan == ScanWifi) {
            snprintf(
                st,
                sizeof(st),
                "2G:%u 5G:%u",
                (unsigned)app->scan_buf.found_24,
                (unsigned)app->scan_buf.found_5g);
        } else if(app->scan == ScanBle) {
            snprintf(st, sizeof(st), "BLE:%u", (unsigned)app->scan_buf.found_ble);
        } else {
            snprintf(st, sizeof(st), "SAT:%u", (unsigned)app->scan_buf.gps_sats);
        }
        canvas_draw_str(canvas, 66, 62, st);
    } else if(app->toast_ticks > 0 && app->toast[0]) {
        canvas_draw_rbox(canvas, 2, 53, 124, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, 61, AlignCenter, AlignBottom, app->toast);
        canvas_set_color(canvas, ColorBlack);
    } else {
        const char* hint = app->dead ? "OK: New Egg" :
                           (p->stage == StageEgg) ? "OK:Warm Egg  <WiFi BLE>" :
                           "<WiFi  OK:Menu  BLE>";
        canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, hint);
    }
}

static void draw_bar(Canvas* canvas, int x, int y, int w, uint8_t val) {
    canvas_draw_frame(canvas, x, y, w, 6);
    int fill = ((w - 2) * (val > 100 ? 100 : val)) / 100;
    if(fill > 0) canvas_draw_box(canvas, x + 1, y + 1, fill, 4);
}

static void draw_stats(Canvas* canvas, TamaFL5App* app) {
    const Tfl5Pet* p = &app->pet;
    const Tfl5Lineage* l = &app->lineage;
    char buf[40];

    canvas_set_font(canvas, FontPrimary);
    if(app->stats_page == 0) {
        canvas_draw_str(canvas, 2, 9, "1/3 VITALS");
        snprintf(
            buf,
            sizeof(buf),
            "Bat %u%%%s",
            (unsigned)app->batt_pct,
            app->batt_charging ? "+" : "");
        canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, buf);
        canvas_draw_line(canvas, 0, 11, 127, 11);
        canvas_set_font(canvas, FontSecondary);

        snprintf(
            buf,
            sizeof(buf),
            "%s | %s | %s",
            tfl5_stage_name(p->stage),
            p->species ? tfl5_species_name(p->species) : "---",
            tfl5_field_name(tfl5_dominant_field(p)));
        canvas_draw_str(canvas, 2, 20, buf);

        canvas_draw_str(canvas, 2, 30, "Food");
        draw_bar(canvas, 34, 24, 58, p->hunger);
        snprintf(buf, sizeof(buf), "%u", (unsigned)p->hunger);
        canvas_draw_str(canvas, 96, 30, buf);

        canvas_draw_str(canvas, 2, 39, "Happy");
        draw_bar(canvas, 34, 33, 58, p->happiness);
        snprintf(buf, sizeof(buf), "%u", (unsigned)p->happiness);
        canvas_draw_str(canvas, 96, 39, buf);

        canvas_draw_str(canvas, 2, 48, "Health");
        draw_bar(canvas, 34, 42, 58, p->health);
        snprintf(buf, sizeof(buf), "%u", (unsigned)p->health);
        canvas_draw_str(canvas, 96, 48, buf);

        char age_s[16];
        format_age(age_s, sizeof(age_s), p->age_minutes);
        snprintf(
            buf,
            sizeof(buf),
            "CM:%u  Age:%s  G%lu",
            (unsigned)p->care_mistakes,
            age_s,
            (unsigned long)l->generation);
        canvas_draw_str(canvas, 2, 60, buf);
    } else if(app->stats_page == 1) {
        canvas_draw_str(canvas, 2, 9, "2/3 RADIO DIET");
        canvas_draw_line(canvas, 0, 11, 127, 11);
        canvas_set_font(canvas, FontSecondary);

        snprintf(
            buf,
            sizeof(buf),
            "2.4G: %-5lu  5G: %lu",
            (unsigned long)p->wifi_24,
            (unsigned long)p->wifi_5g);
        canvas_draw_str(canvas, 2, 22, buf);

        snprintf(
            buf,
            sizeof(buf),
            "BLE:  %-5lu GPS: %lu",
            (unsigned long)p->ble,
            (unsigned long)p->gps_walks);
        canvas_draw_str(canvas, 2, 33, buf);

        uint32_t next_xp = (p->stage < StageElder) ? tfl5_stage_xp[p->stage + 1] : p->xp;
        if(p->stage == StageElder) {
            snprintf(buf, sizeof(buf), "XP: %lu (MAX Elder)", (unsigned long)p->xp);
        } else {
            snprintf(
                buf,
                sizeof(buf),
                "XP: %lu / %lu (%s)",
                (unsigned long)p->xp,
                (unsigned long)next_xp,
                tfl5_stage_name(p->stage + 1));
        }
        canvas_draw_str(canvas, 2, 45, buf);

        snprintf(buf, sizeof(buf), "Last: %s", p->last_name[0] ? p->last_name : "---");
        canvas_draw_str(canvas, 2, 57, buf);
    } else {
        canvas_draw_str(canvas, 2, 9, "3/3 FIELD GUIDE");
        canvas_draw_line(canvas, 0, 11, 127, 11);
        canvas_set_font(canvas, FontSecondary);

        snprintf(buf, sizeof(buf), "Discovered %u/6", (unsigned)tfl5_dex_count(l->dex_mask));
        canvas_draw_str(canvas, 2, 20, buf);

        for(uint8_t i = 0; i < 6; i++) {
            bool got = (l->dex_mask & (1u << i)) != 0;
            const char* nm = got ? tfl5_species_name((uint8_t)(i + 1u)) : "???";
            int x = (i < 3) ? 2 : 66;
            int y = 31 + (i % 3) * 10;
            snprintf(buf, sizeof(buf), "%u.%s", (unsigned)(i + 1), nm);
            canvas_draw_str(canvas, x, y, buf);
        }

        char best_s[16];
        format_age(best_s, sizeof(best_s), l->best_age_min);
        snprintf(buf, sizeof(buf), "Best:%s  Gen:%lu", best_s, (unsigned long)l->generation);
        canvas_draw_str(canvas, 2, 62, buf);
    }
}

#define MENU_ITEMS 14u

static void menu_label(const TamaFL5App* app, uint8_t idx, char* out, size_t n) {
    switch(idx) {
    case 0: snprintf(out, n, "Play: Signal Catch"); break;
    case 1: snprintf(out, n, "GPS Walk"); break;
    case 2: snprintf(out, n, "Clean Room (%u)", (unsigned)app->pet.poop_count); break;
    case 3: snprintf(out, n, "Medicine%s", app->pet.sick ? " [!]" : ""); break;
    case 4:
        snprintf(
            out,
            n,
            "Next Gen%s",
            app->pet.stage == StageElder ? " (Ready!)" : " (Elder)");
        break;
    case 5: snprintf(out, n, "Auto-Hunt: %s", app->settings.auto_hunt ? "ON" : "OFF"); break;
    case 6: snprintf(out, n, "Auto-Bed: %s", app->settings.auto_bed ? "ON" : "OFF"); break;
    case 7:
        snprintf(
            out,
            n,
            "5V Power: %s",
            app->settings.power5v == TFL5_PWR_OFF  ? "OFF" :
            app->settings.power5v == TFL5_PWR_AUTO ? "Auto" :
                                                     "ON");
        break;
    case 8: snprintf(out, n, "Sound: %s", app->settings.sound ? "ON" : "OFF"); break;
    case 9:
        snprintf(out, n, "Backlight: %s", app->settings.backlight ? "Always On" : "Auto");
        break;
    case 10: snprintf(out, n, "Demo Mode: %s", app->settings.demo ? "ON" : "OFF"); break;
    case 11: snprintf(out, n, "UART: %s", app->settings.uart_lpuart ? "LPUART" : "USART"); break;
    case 12: snprintf(out, n, "UART Test"); break;
    case 13: snprintf(out, n, "Reset Egg"); break;
    default: out[0] = 0; break;
    }
}

static void draw_menu(Canvas* canvas, TamaFL5App* app) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, "TamaFL5 MENU");
    canvas_draw_line(canvas, 0, 11, 127, 11);
    canvas_set_font(canvas, FontSecondary);

    uint8_t visible = 5;
    uint8_t top = 0;
    if(app->menu_idx >= visible) top = (uint8_t)(app->menu_idx - visible + 1);

    for(uint8_t row = 0; row < visible && (top + row) < MENU_ITEMS; row++) {
        uint8_t idx = (uint8_t)(top + row);
        char lbl[32];
        menu_label(app, idx, lbl, sizeof(lbl));
        int y = 21 + row * 10;
        if(idx == app->menu_idx) {
            canvas_draw_box(canvas, 0, y - 8, 128, 10);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 4, y, lbl);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_str(canvas, 4, y, lbl);
        }
    }
}

static void draw_game(Canvas* canvas, TamaFL5App* app) {
    const Tfl5MiniGame* g = &app->game;
    canvas_set_font(canvas, FontSecondary);
    char hdr[36];
    uint8_t secs = (uint8_t)((g->ticks_left + 9u) / 10u);
    snprintf(hdr, sizeof(hdr), "CATCH  Pts:%u  %us", (unsigned)g->score, (unsigned)secs);
    canvas_draw_str(canvas, 2, 8, hdr);
    canvas_draw_line(canvas, 0, 10, 127, 10);

    /* Falling radio packets */
    for(uint8_t i = 0; i < TFL5_GAME_MAX_PKTS; i++) {
        if(g->pkts[i].active) {
            draw_sprite(canvas, g->pkts[i].x - 3, g->pkts[i].y - 3, &spr_packet);
        }
    }

    /* Player catcher paddle / pet silhouette at bottom */
    canvas_draw_rbox(canvas, g->player_x - 9, 55, 18, 6, 2);
    canvas_draw_line(canvas, g->player_x, 51, g->player_x, 55);
    canvas_draw_dot(canvas, g->player_x - 2, 52);
    canvas_draw_dot(canvas, g->player_x + 2, 52);
}

static void draw_uart(Canvas* canvas, TamaFL5App* app) {
    canvas_set_font(canvas, FontSecondary);
    char hdr[36];
    snprintf(
        hdr,
        sizeof(hdr),
        "UART %s RX:%lu",
        app->settings.uart_lpuart ? "LP" : "US",
        (unsigned long)app->rx_bytes_total);
    canvas_draw_str(canvas, 2, 8, hdr);
    canvas_draw_line(canvas, 0, 10, 127, 10);

    for(uint8_t i = 0; i < app->log_count && i < LOG_LINES; i++) {
        canvas_draw_str(canvas, 2, 19 + i * 8, app->log[i]);
    }
}

static void draw_callback(Canvas* canvas, void* ctx) {
    TamaFL5App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    switch(app->view) {
    case ViewMain:  draw_main(canvas, app); break;
    case ViewStats: draw_stats(canvas, app); break;
    case ViewMenu:  draw_menu(canvas, app); break;
    case ViewGame:  draw_game(canvas, app); break;
    case ViewUart:  draw_uart(canvas, app); break;
    }
    furi_mutex_release(app->mutex);
}

/* ------------------------------------------------------------------ */
/* Input Handling                                                      */
/* ------------------------------------------------------------------ */

static void menu_select(TamaFL5App* app) {
    switch(app->menu_idx) {
    case 0: /* Play: Signal Catch */
        if(app->pet.stage == StageEgg || app->dead) {
            toast_set(app, "Hatch egg first!", 20);
            app->view = ViewMain;
        } else if(app->pet.sick) {
            toast_set(app, "Too sick to play!", 25);
            app->view = ViewMain;
        } else {
            app->resting = false;
            tfl5_game_start(&app->game, furi_hal_random_get());
            app->view = ViewGame;
        }
        break;
    case 1: /* GPS Walk */
        app->view = ViewMain;
        scan_start(app, ScanGps, false);
        break;
    case 2: /* Clean Room */
        if(tfl5_clean_poop(&app->pet)) {
            app->happy_ticks = 20;
            toast_set(app, "Sparkling clean! +10", 25);
            notify(app, &sequence_blink_green_100, &sequence_success);
            app->dirty = true;
        } else {
            toast_set(app, "Already clean!", 20);
        }
        app->view = ViewMain;
        break;
    case 3: /* Medicine */
        uint8_t med = tfl5_give_medicine(&app->pet);
        if(med == Tfl5MedCured) {
            app->happy_ticks = 20;
            toast_set(app, "All better! +15 HP", 25);
            notify(app, &sequence_blink_green_100, &sequence_success);
            app->dirty = true;
        } else if(med == Tfl5MedNeedsMore) {
            app->happy_ticks = 10;
            toast_set(app, "1 more dose needed!", 30);
            notify(app, &sequence_blink_cyan_100, NULL);
            app->dirty = true;
        } else {
            toast_set(app, "Not sick!", 20);
        }
        app->view = ViewMain;
        break;
    case 4: /* Next Gen (Elder) */
        if(app->pet.stage == StageElder && !app->dead) {
            tfl5_reset_pet(&app->pet, &app->lineage, true);
            app->resting = false;
            app->dead = false;
            app->manual_wake = false;
            toast_set(app, "Next Gen Egg begins!", 35);
            notify(app, &sequence_blink_green_100, &sequence_success);
            app->dirty = true;
        } else {
            toast_set(app, "Reach Elder (500 XP)!", 25);
        }
        app->view = ViewMain;
        break;
    case 5: /* Auto-Hunt */
        app->settings.auto_hunt = !app->settings.auto_hunt;
        app->dirty = true;
        break;
    case 6: /* Auto-Bed */
        app->settings.auto_bed = !app->settings.auto_bed;
        app->dirty = true;
        break;
    case 7: /* 5V Power: OFF -> ON -> Auto -> OFF */
        app->settings.power5v = (app->settings.power5v == TFL5_PWR_OFF)  ? TFL5_PWR_ON :
                                (app->settings.power5v == TFL5_PWR_ON)   ? TFL5_PWR_AUTO :
                                                                           TFL5_PWR_OFF;
        if(app->settings.power5v != TFL5_PWR_AUTO) app->auto5v_on = false;
        power_apply(app);
        app->dirty = true;
        save_store(app); /* remember the choice right away */
        break;
    case 8: /* Sound */
        app->settings.sound = !app->settings.sound;
        app->dirty = true;
        break;
    case 9: /* Backlight */
        app->settings.backlight = app->settings.backlight ? 0u : 1u;
        backlight_apply(app);
        app->dirty = true;
        save_store(app); /* remember the choice right away */
        break;
    case 10: /* Demo Mode */
        app->settings.demo = !app->settings.demo;
        app->dirty = true;
        break;
    case 11: /* UART */
        app->settings.uart_lpuart = !app->settings.uart_lpuart;
        uart_open(app);
        app->dirty = true;
        break;
    case 12: /* UART Test */
        scan_start(app, ScanPing, false);
        break;
    case 13: /* Reset Egg */
        tfl5_reset_pet(&app->pet, &app->lineage, false);
        app->resting = false;
        app->dead = false;
        app->manual_wake = false;
        toast_set(app, "Fresh Egg ready!", 30);
        app->dirty = true;
        app->view = ViewMain;
        break;
    default:
        break;
    }
}

static void handle_input(TamaFL5App* app, const InputEvent* ev) {
    if(app->view == ViewGame) {
        if(ev->type != InputTypeShort && ev->type != InputTypeRepeat && ev->type != InputTypePress)
            return;
        if(ev->key == InputKeyLeft) {
            tfl5_game_move(&app->game, -9);
        } else if(ev->key == InputKeyRight) {
            tfl5_game_move(&app->game, 9);
        } else if(ev->key == InputKeyBack && ev->type == InputTypeShort) {
            app->game.active = false;
            if(app->game.score > 0) {
                uint8_t gain = tfl5_game_apply_reward(&app->game, &app->pet, &app->lineage);
                char msg[40];
                snprintf(msg, sizeof(msg), "Caught %u! +%uHap", (unsigned)app->game.score, (unsigned)gain);
                toast_set(app, msg, 25);
                app->dirty = true;
            }
            app->view = ViewMain;
        }
        return;
    }

    if(ev->type != InputTypeShort) return;

    if(app->view == ViewStats) {
        if(ev->key == InputKeyLeft) {
            app->stats_page = (app->stats_page == 0) ? 2 : (uint8_t)(app->stats_page - 1);
        } else if(ev->key == InputKeyRight) {
            app->stats_page = (uint8_t)((app->stats_page + 1) % 3);
        } else if(ev->key == InputKeyBack || ev->key == InputKeyOk) {
            app->view = ViewMain;
        }
        return;
    }

    if(app->view == ViewMenu) {
        if(ev->key == InputKeyUp) {
            app->menu_idx = (app->menu_idx == 0) ? (MENU_ITEMS - 1) : (uint8_t)(app->menu_idx - 1);
        } else if(ev->key == InputKeyDown) {
            app->menu_idx = (uint8_t)((app->menu_idx + 1) % MENU_ITEMS);
        } else if(ev->key == InputKeyOk) {
            menu_select(app);
        } else if(ev->key == InputKeyBack) {
            app->view = ViewMain;
        }
        return;
    }

    if(app->view == ViewUart) {
        if(ev->key == InputKeyOk) uart_send(app, "info\n");
        else if(ev->key == InputKeyLeft) uart_send(app, "sniffbeacon\n");
        else if(ev->key == InputKeyRight) uart_send(app, "sniffbt\n");
        else if(ev->key == InputKeyUp) uart_send(app, "gpsdata\n");
        else if(ev->key == InputKeyDown) uart_send(app, "stopscan\n");
        else if(ev->key == InputKeyBack) {
            uart_send(app, "stopscan\n");
            uart_log_save(app);
            app->uart_log_active = false;
            app->scan = ScanNone;
            app->pwr_warmup = false;
            app->view = ViewMain;
            auto5v_release(app); /* Auto: 5V back off after the UART Test */
        }
        return;
    }

    /* ViewMain */
    switch(ev->key) {
    case InputKeyLeft:
        if(!app->dead) scan_start(app, ScanWifi, false);
        break;
    case InputKeyRight:
        if(!app->dead) scan_start(app, ScanBle, false);
        break;
    case InputKeyUp:
        app->stats_page = 0;
        app->view = ViewStats;
        break;
    case InputKeyDown:
        if(app->scan != ScanNone || app->dead || app->pet.stage == StageEgg) break;
        if(auto_bed_asleep(app)) {
            app->resting = false;
            app->manual_wake = true;
            toast_set(app, "Awake! (bedtime)", 20);
        } else {
            app->resting = !app->resting;
            app->manual_wake = false;
            toast_set(app, app->resting ? "Tucked in... zzz" : "Good morning!", 20);
        }
        app->dirty = true;
        break;
    case InputKeyOk:
        if(app->dead) {
            tfl5_reset_pet(&app->pet, &app->lineage, true);
            app->dead = false;
            app->resting = false;
            app->manual_wake = false;
            toast_set(app, "A new Egg appears!", 30);
            app->dirty = true;
        } else if(app->pet.stage == StageEgg) {
            tfl5_egg_hatch(&app->pet);
            app->happy_ticks = 30;
            toast_set(app, "Hatched into Baby!", 35);
            notify(app, &sequence_blink_green_100, &sequence_success);
            app->dirty = true;
        } else if(app->scan == ScanNone) {
            app->view = ViewMenu;
        }
        break;
    case InputKeyBack:
        if(app->scan != ScanNone) {
            if(!app->scan_simulated) {
                uart_send(app, "stopscan\n");
                if(app->scan == ScanWifi) wifi_send_channel(app, 1);
            }
            app->scan = ScanNone;
            auto5v_release(app); /* Auto: 5V back off right away */
            toast_set(app, "Scan cancelled", 15);
        } else {
            app->running = false;
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Callbacks & Entry Point                                             */
/* ------------------------------------------------------------------ */

static void input_callback(InputEvent* ev, void* ctx) {
    TamaFL5App* app = ctx;
    AppEvent aev = {.type = EventTypeKey, .input = *ev};
    furi_message_queue_put(app->queue, &aev, 0);
}

static void timer_callback(void* ctx) {
    TamaFL5App* app = ctx;
    AppEvent aev = {.type = EventTypeTick};
    furi_message_queue_put(app->queue, &aev, 0);
}

int32_t tamafl5_app(void* p) {
    UNUSED(p);
    TamaFL5App* app = malloc(sizeof(TamaFL5App));
    memset(app, 0, sizeof(TamaFL5App));

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(12, sizeof(AppEvent));
    app->rx_stream = furi_stream_buffer_alloc(RX_STREAM_SIZE, 1);
    app->running = true;

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);

    save_load(app);

    /* Take over serial port cleanly from Expansion service */
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);

    power_apply(app);
    uart_open(app);
    app->stop_pending = true;
    app->stop_delay = 8;

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    app->timer = furi_timer_alloc(timer_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->timer, furi_ms_to_ticks(TFL5_TICK_MS));

    backlight_apply(app); /* Auto by default (respects the Flipper's backlight timeout) */

    AppEvent ev;
    while(app->running) {
        if(furi_message_queue_get(app->queue, &ev, FuriWaitForever) != FuriStatusOk) continue;
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(ev.type == EventTypeTick) {
            tick(app);
        } else {
            handle_input(app, &ev.input);
        }
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }

    if(app->scan == ScanWifi && !app->scan_simulated) wifi_send_channel(app, 1);
    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uart_send(app, "stopscan\n");
    uart_log_save(app);
    save_store(app);
    uart_close(app);
    if(app->settings.power5v == TFL5_PWR_AUTO || app->settings.power5v == TFL5_PWR_OFF) {
        power5v_off(app); /* Auto/OFF: make sure 5V is off after exit */
    } else if(app->otg_enabled_by_us) {
        furi_hal_power_disable_otg();
        app->otg_enabled_by_us = false;
    }
    furi_mutex_release(app->mutex);

    notification_message(app->notifications, &sequence_display_backlight_enforce_auto);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);

    expansion_enable(app->expansion);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);

    furi_stream_buffer_free(app->rx_stream);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
