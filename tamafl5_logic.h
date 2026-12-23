#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

/* ------------------------------------------------------------------ */
/* Constants                                                           */
/* ------------------------------------------------------------------ */

#define TFL5_SAVE_MAGIC   0x54464C35u /* "TFL5" */
#define TFL5_SAVE_VERSION 1u

#define TFL5_TICK_MS         100u
#define TFL5_EGG_HATCH_TICKS 450u /* 45.0 s auto-hatch */
#define TFL5_OFFLINE_CAP_MIN 2880u /* 48 hours */
#define TFL5_CM_LEGACY_V1 (1u << 7) /* set on every v1.1 save (0 in v1.0 saves) */
#define TFL5_MAX_SEEN        64u
#define TFL5_BSSID_RING      32u
#define TFL5_LINE_MAX        128u

/* Dual-band Wi-Fi hunt (Apex 5 ESP32-C5 Marauder v1.21.1) */
#define TFL5_WIFI_SCAN_TICKS 120u /* 12.0 s */
#define TFL5_WIFI_CH_START   4u
#define TFL5_WIFI_24_DWELL   4u /* 400 ms per 2.4 GHz ch */
#define TFL5_WIFI_5G_DWELL   8u /* 800 ms per 5 GHz ch */
#define TFL5_WIFI_CH_RESEND  2u /* re-send channel -s every 200 ms */
#define TFL5_BLE_SCAN_TICKS  85u /* 8.5 s */
#define TFL5_GPS_SCAN_TICKS  45u /* 4.5 s */
#define TFL5_AUTO_HUNT_TICKS 900u /* 90 s idle */

/* v1.1.3: 5V Power setting (Tfl5Settings.power5v) */
#define TFL5_PWR_OFF  0u /* 5V OTG always off; Wi-Fi/BLE hunts paused (unless Demo) */
#define TFL5_PWR_ON   1u /* 5V OTG on while the app is open */
#define TFL5_PWR_AUTO 2u /* Smart on-demand: 5V on only while a Wi-Fi/BLE scan or UART Test runs */
#define TFL5_PWR_WARMUP_TICKS 25u /* 2.5 s for the ESP32-C5 to boot after 5V comes on */

/* Signal Catch mini-game */
#define TFL5_GAME_TICKS      150u /* 15.0 s */
#define TFL5_GAME_MAX_PKTS   5u
#define TFL5_SCREEN_W        128
#define TFL5_SCREEN_H        64

/* ------------------------------------------------------------------ */
/* Enums                                                               */
/* ------------------------------------------------------------------ */

typedef enum {
    StageEgg = 0,
    StageBaby = 1,
    StageKid = 2,
    StageYoung = 3,
    StageAdult = 4,
    StageElder = 5,
} Tfl5Stage;

typedef enum {
    FieldPulse = 0,  /* 2.4 GHz Wi-Fi */
    FieldAether = 1, /* 5 GHz Wi-Fi */
    FieldEcho = 2,   /* BLE */
    FieldOrbit = 3,  /* GPS */
} Tfl5Field;

typedef enum {
    SpeciesNone = 0,
    SpeciesVoltkit = 1,    /* Pulse (2.4G) + good care */
    SpeciesStrato = 2,     /* Aether (5G) + good care */
    SpeciesPingsprite = 3, /* Echo (BLE) + good care */
    SpeciesOrbi = 4,       /* Orbit (GPS) + good care */
    SpeciesC5Seraph = 5,   /* Balanced multi-radio + good care */
    SpeciesGlitchling = 6, /* High care mistakes (>= 3) */
} Tfl5Species;

typedef enum {
    ScanNone = 0,
    ScanWifi = 1,
    ScanBle = 2,
    ScanGps = 3,
    ScanPing = 4,
} Tfl5ScanKind;

typedef enum {
    ViewMain = 0,
    ViewStats = 1,
    ViewMenu = 2,
    ViewGame = 3,
    ViewUart = 4,
} Tfl5View;

/* ------------------------------------------------------------------ */
/* Persistent & Runtime Structs                                        */
/* ------------------------------------------------------------------ */

typedef struct {
    uint8_t hunger;    /* 0..100 */
    uint8_t happiness; /* 0..100 */
    uint8_t health;    /* 0..100 (0 = dead, except Baby cannot die) */
    uint8_t stage;     /* Tfl5Stage */
    uint8_t species;   /* Tfl5Species (locked at StageAdult) */
    uint8_t poop_count;      /* 0..3 */
    uint8_t sick;            /* 0 = healthy, 1 = mild, 2 = severe */
    uint8_t care_mistakes;   /* 0..255 */
    uint8_t mess_minutes;    /* awake minutes with >= 2 poops */
    uint8_t neglect_minutes; /* awake minutes with hunger==0 or happiness==0 */
    uint8_t sick_minutes;    /* awake minutes while sick */
    uint8_t cm_flags;        /* bit0 hunger0, bit1 poop>=2, bit2 sick, bit3 happy0, bit7 migrated */
    uint16_t egg_ticks;      /* 0..450 (100 ms ticks open as egg) */
    uint16_t feeds_since_poop; /* packed care timers (see TFL5_CARE_* below) */
    uint32_t xp;
    uint32_t age_minutes;
    uint32_t awake_min_acc;
    uint32_t sleep_min_acc;
    /* Current-life radio diet (ALL reset cleanly to 0 on rebirth / next gen) */
    uint32_t wifi_24;
    uint32_t wifi_5g;
    uint32_t ble;
    uint32_t gps_walks;
    char last_name[24];
} Tfl5Pet;

typedef struct {
    uint32_t generation;   /* starts at 1, increments on Next Gen / Rebirth */
    uint32_t best_age_min; /* longest lived pet in minutes */
    uint8_t dex_mask;      /* bit (species - 1) set when Adult species unlocked (6 bits) */
    uint8_t sleeping;      /* 1 if manually tucked in when saved */
    uint8_t bssid_ring_idx;
    uint8_t _pad;
    uint32_t last_seen_ts; /* RTC unix timestamp on save */
    uint32_t seen_bssid_hashes[TFL5_BSSID_RING];
} Tfl5Lineage;

typedef struct {
    uint8_t uart_lpuart; /* 0 = USART (13/14), 1 = LPUART (15/16) */
    uint8_t sound;       /* 0/1 */
    uint8_t demo;        /* 0/1 */
    uint8_t power5v;     /* v1.1.3: 0 = OFF, 1 = ON, 2 = Auto (on-demand). Same byte, so
                            v1.1.x saves (0 or 1) load unchanged. */
    uint8_t auto_bed;    /* 0/1 (22:00-06:00) */
    uint8_t auto_hunt;   /* 0/1 */
    uint8_t backlight;   /* v1.1.2: 0 = Auto (Flipper timeout, default), 1 = Always On.
                            Reuses the first reserved padding byte, so the save layout is unchanged
                            and older saves (padding = 0) load as Auto. */
    uint8_t _pad[1];
} Tfl5Settings;

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    Tfl5Pet pet;
    Tfl5Lineage lineage;
    Tfl5Settings settings;
    uint32_t checksum;
} Tfl5SaveFile;

/* Backward compatibility: the save file must stay exactly 236 bytes so existing
 * save.bin files keep loading. */
_Static_assert(sizeof(Tfl5SaveFile) == 236, "Tfl5SaveFile layout changed");
_Static_assert(sizeof(Tfl5Settings) == 8, "Tfl5Settings layout changed");

typedef struct {
    uint16_t seen_hash[TFL5_MAX_SEEN];
    uint8_t seen_count;
    uint16_t found_ap;
    uint16_t found_24;
    uint16_t found_5g;
    uint16_t found_new;
    uint16_t found_ble;
    uint16_t gps_sats;
    bool gps_fix;
    bool gps_data_seen;
    char last_name[24];
} Tfl5ScanBuf;

typedef struct {
    int16_t x;
    int16_t y;
    int8_t vy;
    bool active;
} Tfl5Packet;

typedef struct {
    bool active;
    int16_t player_x; /* 8..120 */
    uint16_t ticks_left;
    uint16_t score;
    uint16_t missed;
    uint8_t spawn_cd;
    uint32_t rng;
    Tfl5Packet pkts[TFL5_GAME_MAX_PKTS];
} Tfl5MiniGame;

/* ------------------------------------------------------------------ */
/* Stage / Field / Species metadata                                    */
/* ------------------------------------------------------------------ */

static const uint32_t tfl5_stage_xp[6] = {0u, 0u, 20u, 80u, 200u, 500u};

static inline const char* tfl5_stage_name(uint8_t stage) {
    switch(stage) {
    case StageEgg: return "Egg";
    case StageBaby: return "Baby";
    case StageKid: return "Kid";
    case StageYoung: return "Young";
    case StageAdult: return "Adult";
    case StageElder: return "Elder";
    default: return "?";
    }
}

static inline const char* tfl5_field_name(uint8_t field) {
    switch(field) {
    case FieldPulse: return "Pulse";
    case FieldAether: return "Aether";
    case FieldEcho: return "Echo";
    case FieldOrbit: return "Orbit";
    default: return "Pulse";
    }
}

static inline const char* tfl5_species_name(uint8_t sp) {
    switch(sp) {
    case SpeciesVoltkit: return "Voltkit";
    case SpeciesStrato: return "Strato";
    case SpeciesPingsprite: return "Pingsprite";
    case SpeciesOrbi: return "Orbi";
    case SpeciesC5Seraph: return "C5-Seraph";
    case SpeciesGlitchling: return "Glitchling";
    default: return "---";
    }
}

static inline uint8_t tfl5_dex_count(uint8_t mask) {
    uint8_t n = 0;
    for(uint8_t i = 0; i < 6; i++) {
        if(mask & (1u << i)) n++;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static inline uint8_t tfl5_clamp_add(uint8_t val, int delta) {
    int r = (int)val + delta;
    if(r < 0) return 0;
    if(r > 100) return 100;
    return (uint8_t)r;
}

static inline uint32_t tfl5_checksum(const void* data, size_t len) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t c = 2166136261u;
    for(size_t i = 0; i < len; i++) {
        c ^= p[i];
        c *= 16777619u;
    }
    return c;
}

static inline bool tfl5_hour_is_bedtime(uint8_t hour) {
    return hour >= 22 || hour < 6;
}

static inline bool tfl5_pet_is_dead(const Tfl5Pet* p) {
    return p->stage != StageEgg && p->stage != StageBaby && p->health == 0;
}

/* ------------------------------------------------------------------ */
/* Defaults & Clean Reset                                              */
/* ------------------------------------------------------------------ */

static inline void tfl5_pet_defaults(Tfl5Pet* p) {
    memset(p, 0, sizeof(Tfl5Pet));
    p->hunger = 75;
    p->happiness = 75;
    p->health = 100;
    p->stage = StageEgg;
    p->species = SpeciesNone;
    p->cm_flags = TFL5_CM_LEGACY_V1; /* fresh pets are already v1.1 format */
}

static inline void tfl5_lineage_defaults(Tfl5Lineage* l) {
    memset(l, 0, sizeof(Tfl5Lineage));
    l->generation = 1;
}

static inline void tfl5_settings_defaults(Tfl5Settings* s) {
    memset(s, 0, sizeof(Tfl5Settings));
    s->uart_lpuart = 0;
    s->sound = 1;
    s->demo = 0;
    s->power5v = TFL5_PWR_AUTO; /* fresh pets: smart on-demand 5V (existing saves keep theirs) */
    s->auto_bed = 1;
    s->auto_hunt = 1;
}

static inline void tfl5_records_update(const Tfl5Pet* p, Tfl5Lineage* l) {
    if(p->age_minutes > l->best_age_min) {
        l->best_age_min = p->age_minutes;
    }
}

/* Clean rebirth / New Egg / Next Gen:
 * Resets ALL current-life counters (wifi_24, wifi_5g, ble, gps_walks, xp,
 * age_minutes, care_mistakes, poop_count, sick, timers, last_name) to 0,
 * while preserving generation, dex_mask, and best_age_min. */
static inline void tfl5_reset_pet(Tfl5Pet* p, Tfl5Lineage* l, bool increment_gen) {
    tfl5_records_update(p, l);
    if(increment_gen) {
        l->generation++;
    } else if(l->generation == 0) {
        l->generation = 1;
    }
    l->sleeping = 0;
    tfl5_pet_defaults(p);
}

/* ------------------------------------------------------------------ */
/* Radio Fields & Evolution                                            */
/* ------------------------------------------------------------------ */

static inline uint8_t tfl5_dominant_field(const Tfl5Pet* p) {
    uint64_t w_pulse = (uint64_t)p->wifi_24 * 1u;
    uint64_t w_aether = (uint64_t)p->wifi_5g * 6u;
    uint64_t w_echo = (uint64_t)p->ble * 1u;
    uint64_t w_orbit = (uint64_t)p->gps_walks * 15u;

    uint64_t best = w_pulse;
    uint8_t field = FieldPulse;
    if(w_aether > best) { best = w_aether; field = FieldAether; }
    if(w_echo > best)   { best = w_echo;   field = FieldEcho; }
    if(w_orbit > best)  { best = w_orbit;  field = FieldOrbit; }
    return field;
}

static inline uint8_t tfl5_choose_species(const Tfl5Pet* p) {
    if(p->care_mistakes >= 3u) {
        return SpeciesGlitchling;
    }
    uint64_t w[4];
    w[FieldPulse]  = (uint64_t)p->wifi_24 * 1u;
    w[FieldAether] = (uint64_t)p->wifi_5g * 6u;
    w[FieldEcho]   = (uint64_t)p->ble * 1u;
    w[FieldOrbit]  = (uint64_t)p->gps_walks * 15u;

    uint64_t total = w[0] + w[1] + w[2] + w[3];
    if(total == 0) {
        return SpeciesVoltkit;
    }
    uint8_t active_fields = 0;
    uint64_t max_w = 0;
    uint8_t max_f = FieldPulse;
    for(uint8_t i = 0; i < 4; i++) {
        if(w[i] > 0) active_fields++;
        if(w[i] > max_w) {
            max_w = w[i];
            max_f = i;
        }
    }
    /* Balanced across >=2 radio fields and no single field > 55% of weighted diet */
    if(active_fields >= 2 && (max_w * 100u) <= (total * 55u)) {
        return SpeciesC5Seraph;
    }
    switch(max_f) {
    case FieldPulse:  return SpeciesVoltkit;
    case FieldAether: return SpeciesStrato;
    case FieldEcho:   return SpeciesPingsprite;
    case FieldOrbit:  return SpeciesOrbi;
    default:          return SpeciesVoltkit;
    }
}

/* Hatch egg immediately (from timer, warm/OK, or any scan). Returns true if hatched. */
static inline bool tfl5_egg_hatch(Tfl5Pet* p) {
    if(p->stage != StageEgg) return false;
    p->stage = StageBaby;
    p->egg_ticks = 0;
    p->hunger = 75;
    p->happiness = 80;
    p->health = 100;
    return true;
}

/* Advance egg timer by 1 tick (100 ms). Auto-hatches at 45 seconds. */
static inline bool tfl5_egg_tick(Tfl5Pet* p) {
    if(p->stage != StageEgg) return false;
    if(++p->egg_ticks >= TFL5_EGG_HATCH_TICKS) {
        return tfl5_egg_hatch(p);
    }
    return false;
}

/* Check XP thresholds and evolve through Baby -> Kid -> Young -> Adult -> Elder.
 * Returns true if at least one evolution happened. */
static inline bool tfl5_check_evolution(Tfl5Pet* p, Tfl5Lineage* l) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p)) return false;
    bool evolved = false;
    while(p->stage < StageElder && p->xp >= tfl5_stage_xp[p->stage + 1]) {
        p->stage++;
        p->health = tfl5_clamp_add(p->health, 20);
        if(p->stage == StageAdult || (p->stage == StageElder && p->species == SpeciesNone)) {
            p->species = tfl5_choose_species(p);
            if(p->species >= SpeciesVoltkit && p->species <= SpeciesGlitchling) {
                l->dex_mask |= (uint8_t)(1u << (p->species - 1u));
            }
        }
        evolved = true;
    }
    return evolved;
}

/* ------------------------------------------------------------------ */
/* Authentic Tamagotchi Care Engine v1.1                               */
/* (used by BOTH live ticks and offline catch-up)                      */
/* ------------------------------------------------------------------ */

/* Care Mistake latches (cm_flags): one count per incident, cleared only
 * when the underlying problem is fully resolved. */
#define TFL5_CM_HUNGER (1u << 0)
#define TFL5_CM_POOP   (1u << 1)
#define TFL5_CM_SICK   (1u << 2)
#define TFL5_CM_HAPPY  (1u << 3)

/* feeds_since_poop (uint16_t) is a packed care-timer word so the save file
 * stays byte-identical in layout (no new fields, the existing save survives):
 *   bits  0..3  meals since last poop        (0..15)
 *   bits  4..5  overfeed streak             (0..3)
 *   bits  6..10 awake minutes at hunger==0  (0..31, care-mistake window)
 *   bits 11..15 awake minutes at happy==0   (0..31, care-mistake window) */
#define TFL5_CARE_MEALS_MASK 0x000Fu
#define TFL5_CARE_OVER_SHIFT 4u
#define TFL5_CARE_OVER_MASK  0x0030u
#define TFL5_CARE_HMIN_SHIFT 6u
#define TFL5_CARE_HMIN_MASK  0x07C0u
#define TFL5_CARE_PMIN_SHIFT 11u
#define TFL5_CARE_PMIN_MASK  0xF800u

static inline uint8_t tfl5_meals_since_poop(const Tfl5Pet* p) {
    return (uint8_t)(p->feeds_since_poop & TFL5_CARE_MEALS_MASK);
}
static inline uint8_t tfl5_overfeed_streak(const Tfl5Pet* p) {
    return (uint8_t)((p->feeds_since_poop & TFL5_CARE_OVER_MASK) >> TFL5_CARE_OVER_SHIFT);
}
static inline uint8_t tfl5_hunger0_minutes(const Tfl5Pet* p) {
    return (uint8_t)((p->feeds_since_poop & TFL5_CARE_HMIN_MASK) >> TFL5_CARE_HMIN_SHIFT);
}
static inline uint8_t tfl5_happy0_minutes(const Tfl5Pet* p) {
    return (uint8_t)((p->feeds_since_poop & TFL5_CARE_PMIN_MASK) >> TFL5_CARE_PMIN_SHIFT);
}
static inline void tfl5_set_meals_since_poop(Tfl5Pet* p, uint8_t v) {
    if(v > 15u) v = 15u;
    p->feeds_since_poop = (uint16_t)((p->feeds_since_poop & ~TFL5_CARE_MEALS_MASK) | v);
}
static inline void tfl5_set_overfeed_streak(Tfl5Pet* p, uint8_t v) {
    if(v > 3u) v = 3u;
    p->feeds_since_poop = (uint16_t)((p->feeds_since_poop & ~TFL5_CARE_OVER_MASK) |
                                    ((uint16_t)v << TFL5_CARE_OVER_SHIFT));
}
static inline void tfl5_set_hunger0_minutes(Tfl5Pet* p, uint8_t v) {
    if(v > 31u) v = 31u;
    p->feeds_since_poop = (uint16_t)((p->feeds_since_poop & ~TFL5_CARE_HMIN_MASK) |
                                    ((uint16_t)v << TFL5_CARE_HMIN_SHIFT));
}
static inline void tfl5_set_happy0_minutes(Tfl5Pet* p, uint8_t v) {
    if(v > 31u) v = 31u;
    p->feeds_since_poop = (uint16_t)((p->feeds_since_poop & ~TFL5_CARE_PMIN_MASK) |
                                    ((uint16_t)v << TFL5_CARE_PMIN_SHIFT));
}

/* Stage-scaled care tables (Tamagotchi: babies are needy, adults calmer) */
static inline uint32_t tfl5_poop_interval_min(uint8_t stage) {
    if(stage == StageBaby) return 25u;
    if(stage == StageKid || stage == StageYoung) return 90u;
    return 150u;
}
static inline uint8_t tfl5_poop_meal_threshold(uint8_t stage) {
    if(stage == StageBaby) return 2u;
    if(stage == StageKid || stage == StageYoung) return 3u;
    return 4u;
}
static inline uint32_t tfl5_hunger_decay_min(uint8_t stage) {
    if(stage == StageBaby) return 10u;
    if(stage == StageKid || stage == StageYoung) return 18u;
    return 24u;
}
static inline uint32_t tfl5_happy_decay_min(uint8_t stage) {
    if(stage == StageBaby) return 12u;
    if(stage == StageKid || stage == StageYoung) return 25u;
    return 30u;
}

static inline void tfl5_cap_sick_happiness(Tfl5Pet* p) {
    if(p->sick && p->happiness > 50u) p->happiness = 50u;
}

static inline void tfl5_add_care_mistake(Tfl5Pet* p) {
    if(p->stage >= StageYoung && p->care_mistakes < 255u) p->care_mistakes++;
}

static inline void tfl5_lose_health(Tfl5Pet* p, uint8_t amount) {
    p->health = (p->health > amount) ? (uint8_t)(p->health - amount) : 0u;
    if(p->stage == StageBaby && p->health == 0u) p->health = 1u; /* Baby is death-proof */
}

/* v1.0 -> v1.1 save migration.
 * Layout is unchanged; only the meaning of a few counters changed.
 * Detected by cm_flags bit7 (always 0 in v1.0 saves, which only used bits 0..2). */
static inline void tfl5_migrate_care_v1(Tfl5Pet* p) {
    if(p->cm_flags & TFL5_CM_LEGACY_V1) return;
    p->mess_minutes = 0;    /* v1.0 counted minutes at 3 poops; v1.1 counts at >=2 */
    p->neglect_minutes = 0; /* v1.0 counted hunger<10; v1.1 counts hunger==0 || happy==0 */
    p->sick_minutes = 0;
    p->feeds_since_poop = 0;
    /* v1.0 latched poop care mistakes at 3 poops; v1.1 latches at >=2 and clears at 0 */
    if(p->poop_count < 2u) p->cm_flags &= (uint8_t)~TFL5_CM_POOP;
    p->cm_flags = (uint8_t)((p->cm_flags & 0x0Fu) | TFL5_CM_LEGACY_V1);
}

static inline void tfl5_step_minute(Tfl5Pet* p, Tfl5Lineage* l, bool sleeping) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p)) return;
    tfl5_migrate_care_v1(p);

    if(p->age_minutes < 0xFFFFFFFFu) p->age_minutes++;
    tfl5_records_update(p, l);

    if(sleeping) {
        /* Sleep / Auto-Bedtime: poop, sickness onset, sickness drain and care
         * mistakes are all frozen. */
        p->sleep_min_acc++;
        tfl5_set_overfeed_streak(p, 0);
        if((p->sleep_min_acc % 45u) == 0u && p->hunger > 10u) {
            p->hunger--; /* clamped >= 10: never starves in its sleep */
        }
        if((p->sleep_min_acc % 20u) == 0u && !p->sick && p->hunger >= 20u && p->health < 100u) {
            p->health++; /* natural sleep healing (only if not sick and not hungry) */
        }
        tfl5_cap_sick_happiness(p);
        return;
    }

    /* ---------------- Awake minute ---------------- */
    p->awake_min_acc++;
    const uint32_t aw = p->awake_min_acc;

    /* Stage-scaled hunger decay */
    if((aw % tfl5_hunger_decay_min(p->stage)) == 0u && p->hunger > 0u) {
        p->hunger--;
        if(p->hunger < 100u) tfl5_set_overfeed_streak(p, 0);
    }
    /* Stage-scaled happiness decay + messy-room mood penalty */
    if((aw % tfl5_happy_decay_min(p->stage)) == 0u && p->happiness > 0u) {
        p->happiness--;
    }
    if(p->poop_count > 0u && (aw % 20u) == 0u && p->happiness > 0u) {
        p->happiness--;
    }

    /* Time-driven poop, scaled by stage */
    if((aw % tfl5_poop_interval_min(p->stage)) == 0u && p->poop_count < 3u) {
        p->poop_count++;
    }

    /* ---- Dirty room ---- */
    if(p->poop_count >= 2u) {
        if(p->mess_minutes < 250u) p->mess_minutes++;
        if(p->sick == 0u &&
           (p->mess_minutes >= 60u || (p->poop_count >= 3u && p->mess_minutes >= 20u))) {
            p->sick = 1u;
        }
        if(p->poop_count >= 3u && p->sick == 1u && p->sick_minutes > 45u) {
            p->sick = 2u;
        }
    } else {
        p->mess_minutes = 0u;
    }
    if(p->poop_count == 0u) p->cm_flags &= (uint8_t)~TFL5_CM_POOP;

    /* ---- Starvation / depression neglect ---- */
    if(p->hunger == 0u || p->happiness == 0u) {
        if(p->neglect_minutes < 250u) p->neglect_minutes++;
        if(p->sick == 0u && p->neglect_minutes >= 45u) p->sick = 1u;
        if(p->sick == 1u && p->neglect_minutes >= 90u) p->sick = 2u;
    } else {
        p->neglect_minutes = 0u;
    }

    /* ---- Care mistakes: 30-minute call window, latched once per incident ---- */
    if(p->hunger == 0u) {
        uint8_t m = tfl5_hunger0_minutes(p);
        if(m < 31u) m++;
        tfl5_set_hunger0_minutes(p, m);
        if(m > 30u && !(p->cm_flags & TFL5_CM_HUNGER)) {
            tfl5_add_care_mistake(p);
            p->cm_flags |= TFL5_CM_HUNGER;
        }
    } else {
        tfl5_set_hunger0_minutes(p, 0);
        p->cm_flags &= (uint8_t)~TFL5_CM_HUNGER;
    }
    if(p->happiness == 0u) {
        uint8_t m = tfl5_happy0_minutes(p);
        if(m < 31u) m++;
        tfl5_set_happy0_minutes(p, m);
        if(m > 30u && !(p->cm_flags & TFL5_CM_HAPPY)) {
            tfl5_add_care_mistake(p);
            p->cm_flags |= TFL5_CM_HAPPY;
        }
    } else {
        tfl5_set_happy0_minutes(p, 0);
        p->cm_flags &= (uint8_t)~TFL5_CM_HAPPY;
    }
    if(p->poop_count >= 2u && p->mess_minutes > 30u && !(p->cm_flags & TFL5_CM_POOP)) {
        tfl5_add_care_mistake(p);
        p->cm_flags |= TFL5_CM_POOP;
    }

    /* ---- Sickness ---- */
    if(p->sick) {
        if(p->sick_minutes < 250u) p->sick_minutes++;
        if(p->sick_minutes > 30u && !(p->cm_flags & TFL5_CM_SICK)) {
            tfl5_add_care_mistake(p);
            p->cm_flags |= TFL5_CM_SICK;
        }
    } else {
        p->sick_minutes = 0u;
        p->cm_flags &= (uint8_t)~TFL5_CM_SICK;
    }
    tfl5_cap_sick_happiness(p);

    /* ---- Health drain (awake only) ---- */
    uint8_t drain = 0u;
    if(p->hunger == 0u && (aw % 20u) == 0u) drain++;
    if(p->happiness == 0u && (aw % 40u) == 0u) drain++;
    if(p->sick == 1u && (aw % 15u) == 0u) drain++;
    if(p->sick >= 2u && (aw % 10u) == 0u) drain++;
    if(drain) tfl5_lose_health(p, drain);

    /* ---- Well-cared-for natural recovery ---- */
    if((aw % 30u) == 0u && !p->sick && p->poop_count == 0u && p->hunger >= 60u &&
       p->happiness >= 60u && p->health < 100u) {
        p->health++;
    }
}

/* Apply elapsed offline minutes using exact local-time hour stepping.
 * start_hour/start_min are the local RTC hour/minute at last_seen_ts. */
static inline void tfl5_offline_catch_up(
    Tfl5Pet* p,
    Tfl5Lineage* l,
    const Tfl5Settings* s,
    uint32_t elapsed_min,
    uint8_t start_hour,
    uint8_t start_min) {
    if(elapsed_min == 0 || p->stage == StageEgg || tfl5_pet_is_dead(p)) return;
    tfl5_migrate_care_v1(p);
    uint32_t sim = elapsed_min > TFL5_OFFLINE_CAP_MIN ? TFL5_OFFLINE_CAP_MIN : elapsed_min;
    uint32_t start_m = (uint32_t)start_hour * 60u + (uint32_t)start_min;
    bool manual_sleep = l->sleeping != 0;

    for(uint32_t m = 1; m <= sim; m++) {
        uint8_t cur_hour = (uint8_t)(((start_m + m) / 60u) % 24u);
        bool night = s->auto_bed && tfl5_hour_is_bedtime(cur_hour);
        tfl5_step_minute(p, l, manual_sleep || night);
        if(tfl5_pet_is_dead(p)) break;
    }
}

/* Register one successful meal (Wi-Fi / BLE feed scan).
 * hunger_before = hunger BEFORE the meal was added.
 * Returns: 0 = normal meal, 1 = meal made it poop, 2 = tummy ache (overfed 3x). */
#define TFL5_MEAL_OK        0u
#define TFL5_MEAL_POOPED    1u
#define TFL5_MEAL_TUMMYACHE 2u

static inline uint8_t tfl5_register_meal(Tfl5Pet* p, uint8_t hunger_before) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p)) return TFL5_MEAL_OK;
    tfl5_migrate_care_v1(p);
    uint8_t result = TFL5_MEAL_OK;

    /* Overfeeding: fed while already completely full */
    if(hunger_before >= 100u) {
        uint8_t streak = (uint8_t)(tfl5_overfeed_streak(p) + 1u);
        if(streak >= 3u) {
            if(p->sick == 0u) {
                p->sick = 1u;
                result = TFL5_MEAL_TUMMYACHE;
            }
            streak = 0u;
        }
        tfl5_set_overfeed_streak(p, streak);
    } else {
        tfl5_set_overfeed_streak(p, 0);
    }

    /* Meal-driven poop */
    uint8_t meals = (uint8_t)(tfl5_meals_since_poop(p) + 1u);
    if(meals >= tfl5_poop_meal_threshold(p->stage)) {
        meals = 0u;
        if(p->poop_count < 3u) {
            p->poop_count++;
            if(result == TFL5_MEAL_OK) result = TFL5_MEAL_POOPED;
        }
    }
    tfl5_set_meals_since_poop(p, meals);

    if(p->hunger > 0u) {
        tfl5_set_hunger0_minutes(p, 0);
        p->cm_flags &= (uint8_t)~TFL5_CM_HUNGER;
    }
    tfl5_cap_sick_happiness(p);
    return result;
}

typedef enum {
    Tfl5MedNotSick = 0,
    Tfl5MedNeedsMore = 1,
    Tfl5MedCured = 2,
} Tfl5MedResult;

/* Authentic medicine: refuses when healthy; each dose lowers sickness by one
 * level and restores +15 Health. Severe (2) needs two doses. */
static inline uint8_t tfl5_give_medicine(Tfl5Pet* p) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p) || p->sick == 0u) return Tfl5MedNotSick;
    tfl5_migrate_care_v1(p);
    p->sick--;
    p->health = tfl5_clamp_add(p->health, 15);
    if(p->sick > 0u) {
        return Tfl5MedNeedsMore;
    }
    p->sick_minutes = 0;
    p->cm_flags &= (uint8_t)~TFL5_CM_SICK;
    p->happiness = tfl5_clamp_add(p->happiness, 10);
    return Tfl5MedCured;
}

/* Clean all poops (+10 happiness) */
static inline bool tfl5_clean_poop(Tfl5Pet* p) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p) || p->poop_count == 0) return false;
    tfl5_migrate_care_v1(p);
    p->poop_count = 0;
    p->mess_minutes = 0;
    p->cm_flags &= (uint8_t)~TFL5_CM_POOP;
    p->happiness = tfl5_clamp_add(p->happiness, 10);
    tfl5_cap_sick_happiness(p);
    return true;
}

/* ------------------------------------------------------------------ */
/* Flipper battery: one-shot low-battery alert latch                    */
/* ------------------------------------------------------------------ */

#define TFL5_LOW_BATT_PCT   5u
#define TFL5_LOW_BATT_RESET 10u

/* Returns true exactly once per discharge cycle: when pct <= 5 and not
 * charging and not yet alerted. The latch clears once pct > 10 or charging. */
static inline bool tfl5_low_batt_check(bool* alerted, uint8_t pct, bool charging) {
    if(pct > TFL5_LOW_BATT_RESET || charging) {
        *alerted = false;
        return false;
    }
    if(pct <= TFL5_LOW_BATT_PCT && !*alerted) {
        *alerted = true;
        return true;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Save / Load Serialization                                           */
/* ------------------------------------------------------------------ */

static inline void tfl5_save_pack(
    Tfl5SaveFile* sf,
    const Tfl5Pet* p,
    const Tfl5Lineage* l,
    const Tfl5Settings* s,
    uint32_t now_ts,
    bool sleeping) {
    memset(sf, 0, sizeof(Tfl5SaveFile));
    sf->magic = TFL5_SAVE_MAGIC;
    sf->version = TFL5_SAVE_VERSION;
    sf->size = (uint16_t)sizeof(Tfl5SaveFile);
    sf->pet = *p;
    sf->lineage = *l;
    sf->lineage.last_seen_ts = now_ts;
    sf->lineage.sleeping = sleeping ? 1u : 0u;
    sf->settings = *s;
    sf->pet.cm_flags |= TFL5_CM_LEGACY_V1; /* mark as v1.1 care format */
    sf->checksum = tfl5_checksum(sf, sizeof(Tfl5SaveFile) - sizeof(uint32_t));
}

static inline bool tfl5_save_unpack(
    const Tfl5SaveFile* sf,
    Tfl5Pet* p,
    Tfl5Lineage* l,
    Tfl5Settings* s) {
    if(sf->magic != TFL5_SAVE_MAGIC) return false;
    if(sf->version != TFL5_SAVE_VERSION) return false;
    if(sf->size != sizeof(Tfl5SaveFile)) return false;
    uint32_t expect = tfl5_checksum(sf, sizeof(Tfl5SaveFile) - sizeof(uint32_t));
    if(sf->checksum != expect) return false;

    *p = sf->pet;
    *l = sf->lineage;
    *s = sf->settings;
    if(p->stage > StageElder) p->stage = StageBaby;
    if(p->species > SpeciesGlitchling) p->species = SpeciesNone;
    if(p->poop_count > 3u) p->poop_count = 3u;
    if(p->sick > 2u) p->sick = 2u;
    tfl5_migrate_care_v1(p);
    if(l->generation == 0u) l->generation = 1u;
    if(l->bssid_ring_idx >= TFL5_BSSID_RING) l->bssid_ring_idx = 0u;
    if(s->backlight > 1u) s->backlight = 0u; /* anything odd falls back to Auto */
    if(s->power5v > TFL5_PWR_AUTO) s->power5v = TFL5_PWR_AUTO; /* anything odd -> Auto */
    return true;
}

/* ------------------------------------------------------------------ */
/* Apex 5 V2 (ESP32-C5 Marauder v1.21.1) Radio Parsers                 */
/* ------------------------------------------------------------------ */

static inline bool tfl5_seen_add(Tfl5ScanBuf* sb, const char* key) {
    uint16_t h = (uint16_t)(tfl5_checksum(key, strlen(key)) & 0xFFFFu);
    for(uint8_t i = 0; i < sb->seen_count; i++) {
        if(sb->seen_hash[i] == h) return false;
    }
    if(sb->seen_count < TFL5_MAX_SEEN) {
        sb->seen_hash[sb->seen_count++] = h;
    }
    return true;
}

static inline bool tfl5_is_mac(const char* s) {
    for(int i = 0; i < 17; i++) {
        char c = s[i];
        if(c == 0) return false;
        if(i % 3 == 2) {
            if(c != ':') return false;
        } else if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
            return false;
        }
    }
    return true;
}

static inline void tfl5_copy_name(char* dst, size_t dst_sz, const char* src) {
    size_t j = 0;
    while(*src == ' ') src++;
    for(; src[j] && j < dst_sz - 1; j++) {
        char c = src[j];
        if((uint8_t)c < 0x20 || (uint8_t)c > 0x7E) c = '.';
        dst[j] = c;
    }
    while(j > 0 && dst[j - 1] == ' ') j--;
    dst[j] = 0;
}

static inline void tfl5_parse_ap_entry(Tfl5ScanBuf* sb, Tfl5Lineage* l, const char* line) {
    const char* ch = strstr(line, "Ch: ");
    if(!ch) return;
    int channel = atoi(ch + 4);
    const char* p = ch + 4;
    while(*p && *p != ' ') p++;
    while(*p == ' ') p++;

    char key[40];
    const char* essid = strstr(line, "ESSID: ");
    if(tfl5_is_mac(p)) {
        memcpy(key, p, 17);
        key[17] = 0;
    } else if(essid) {
        strncpy(key, essid + 7, sizeof(key) - 1);
        key[sizeof(key) - 1] = 0;
    } else {
        return;
    }
    if(!tfl5_seen_add(sb, key)) return;

    if(l) {
        char upper[40];
        size_t k = 0;
        for(; key[k] && k < sizeof(upper) - 1; k++) {
            char c = key[k];
            upper[k] = (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
        }
        upper[k] = 0;
        uint32_t h = tfl5_checksum(upper, strlen(upper));
        if(h == 0) h = 1;
        bool is_new = true;
        for(uint8_t i = 0; i < TFL5_BSSID_RING; i++) {
            if(l->seen_bssid_hashes[i] == h) {
                is_new = false;
                break;
            }
        }
        if(is_new) {
            l->seen_bssid_hashes[l->bssid_ring_idx] = h;
            l->bssid_ring_idx = (uint8_t)((l->bssid_ring_idx + 1u) % TFL5_BSSID_RING);
            sb->found_new++;
        }
    }

    sb->found_ap++;
    if(channel > 14)
        sb->found_5g++;
    else
        sb->found_24++;

    if(essid && essid[7]) {
        tfl5_copy_name(sb->last_name, sizeof(sb->last_name), essid + 7);
    } else {
        tfl5_copy_name(sb->last_name, sizeof(sb->last_name), key);
    }
}

/* Split glued multi-AP lines on every "Ch: " */
static inline void tfl5_parse_ap_line(Tfl5ScanBuf* sb, Tfl5Lineage* l, const char* line) {
    const char* first = strstr(line, "Ch: ");
    if(!first || !strstr(first + 4, "Ch: ")) {
        tfl5_parse_ap_entry(sb, l, line);
        return;
    }
    char buf[TFL5_LINE_MAX];
    const char* cur = first;
    while(cur) {
        const char* next = strstr(cur + 4, "Ch: ");
        const char* end = line + strlen(line);
        if(next) {
            end = next;
            while(end > cur + 4 && end[-1] == ' ') end--;
            while(end > cur + 4 && end[-1] >= '0' && end[-1] <= '9') end--;
            if(end > cur + 4 && end[-1] == '-') end--;
        }
        size_t n = (size_t)(end - cur);
        if(n >= sizeof(buf)) n = sizeof(buf) - 1;
        memcpy(buf, cur, n);
        buf[n] = 0;
        tfl5_parse_ap_entry(sb, l, buf);
        cur = next;
    }
}

static inline const char* tfl5_find_mac(const char* line) {
    for(const char* p = line; *p; p++) {
        if(tfl5_is_mac(p) && (p == line || p[-1] == ' ' || p[-1] == '[' || p[-1] == ':')) return p;
    }
    return NULL;
}

static inline bool tfl5_ble_status_line(const char* line) {
    if(strstr(line, "Device: ")) return false;
    static const char* const skip[] = {
        "Starting", "Stopping", "Cleared", "Bluetooth scan", "Sniffing", "Getting", ">", "#"};
    for(size_t i = 0; i < sizeof(skip) / sizeof(skip[0]); i++) {
        if(strncmp(line, skip[i], strlen(skip[i])) == 0) return true;
    }
    return strstr(line, "stopscan") != NULL;
}

static inline const char* tfl5_ble_entry_start(const char* line, const char* dev) {
    const char* b = dev;
    while(b > line && b[-1] == ' ') b--;
    const char* after_digits = b;
    while(b > line && b[-1] >= '0' && b[-1] <= '9') b--;
    if(b == after_digits) return dev;
    if(b > line && b[-1] == '-') b--;
    return b;
}

static inline void tfl5_ble_register(Tfl5ScanBuf* sb, const char* name, size_t len) {
    while(len > 0 && (*name == ' ' || *name == '\t')) { name++; len--; }
    while(len > 0 && (name[len - 1] == ' ' || name[len - 1] == '\t')) len--;
    if(len == 0) return;
    char key[40];
    if(len > sizeof(key) - 1) len = sizeof(key) - 1;
    memcpy(key, name, len);
    key[len] = 0;
    if(tfl5_ble_status_line(key)) return;
    if(!tfl5_seen_add(sb, key)) return;
    sb->found_ble++;
    tfl5_copy_name(sb->last_name, sizeof(sb->last_name), key);
}

/* Parse headless or newline-separated Marauder sniffbt lines */
static inline void tfl5_parse_ble_line(Tfl5ScanBuf* sb, const char* line) {
    while(*line == ' ') line++;
    if(tfl5_ble_status_line(line)) return;

    const char* dev = strstr(line, "Device: ");
    if(dev) {
        while(dev) {
            const char* name = dev + 8;
            const char* next = strstr(name, "Device: ");
            const char* end = next ? tfl5_ble_entry_start(name, next) : name + strlen(name);
            if(end < name) end = next;
            tfl5_ble_register(sb, name, (size_t)(end - name));
            dev = next;
        }
        return;
    }

    const char* name = NULL;
    const char* rssi = strstr(line, "RSSI:");
    const char* mac = tfl5_find_mac(line);
    if(rssi) {
        const char* p = rssi + 5;
        while(*p == ' ') p++;
        if(*p == '-') p++;
        while(*p >= '0' && *p <= '9') p++;
        if(*p == ']') p++;
        while(*p == ' ') p++;
        name = (*p) ? p : mac;
    } else if(mac) {
        name = mac;
    } else {
        const char* p = line;
        if(*p == '-') p++;
        if(*p < '0' || *p > '9') return;
        while(*p >= '0' && *p <= '9') p++;
        if(*p != ' ') return;
        while(*p == ' ') p++;
        if(*p == 0) return;
        name = p;
    }
    if(!name) return;
    tfl5_ble_register(sb, name, strlen(name));
}

static inline bool tfl5_nonzero_number(const char* p) {
    while(*p == ' ') p++;
    bool digit = false, nonzero = false;
    if(*p == '-' || *p == '+') p++;
    for(; *p; p++) {
        if(*p >= '0' && *p <= '9') {
            digit = true;
            if(*p != '0') nonzero = true;
        } else if(*p == '.') {
            continue;
        } else {
            break;
        }
    }
    return digit && nonzero;
}

static inline const char* tfl5_nmea_field(const char* s, int idx) {
    for(int i = 0; i < idx; i++) {
        s = strchr(s, ',');
        if(!s) return NULL;
        s++;
    }
    return s;
}

static inline void tfl5_parse_gps_line(Tfl5ScanBuf* sb, const char* line) {
    const char* p;
    if((p = strstr(line, "Sats:")) != NULL) {
        sb->gps_data_seen = true;
        int n = atoi(p + 5);
        if(n > 0 && (uint16_t)n > sb->gps_sats) sb->gps_sats = (uint16_t)n;
    }
    if((p = strstr(line, "Fix:")) != NULL) {
        sb->gps_data_seen = true;
        const char* q = p + 4;
        while(*q == ' ') q++;
        if(strncmp(q, "Yes", 3) == 0 || strncmp(q, "YES", 3) == 0 ||
           strncmp(q, "true", 4) == 0 || *q == '1') {
            sb->gps_fix = true;
        }
    }
    if((p = strstr(line, "Lat:")) != NULL) {
        sb->gps_data_seen = true;
        if(tfl5_nonzero_number(p + 4)) sb->gps_fix = true;
    }
    if((p = strstr(line, "Lon:")) != NULL) {
        sb->gps_data_seen = true;
        if(tfl5_nonzero_number(p + 4)) sb->gps_fix = true;
    }
    if(strncmp(line, "$GPGGA,", 7) == 0 || strncmp(line, "$GNGGA,", 7) == 0) {
        sb->gps_data_seen = true;
        const char* fixq = tfl5_nmea_field(line, 6);
        const char* sats = tfl5_nmea_field(line, 7);
        if(fixq && *fixq >= '1' && *fixq <= '9') sb->gps_fix = true;
        if(sats) {
            int n = atoi(sats);
            if(n > 0 && (uint16_t)n > sb->gps_sats) sb->gps_sats = (uint16_t)n;
        }
    } else if(strncmp(line, "$GPRMC,", 7) == 0 || strncmp(line, "$GNRMC,", 7) == 0) {
        sb->gps_data_seen = true;
        const char* status = tfl5_nmea_field(line, 2);
        if(status && *status == 'A') sb->gps_fix = true;
    }
}

/* ------------------------------------------------------------------ */
/* Signal Catch Mini-Game                                              */
/* ------------------------------------------------------------------ */

static inline uint32_t tfl5_lcg(uint32_t* state) {
    *state = (*state * 1664525u) + 1013904223u;
    return *state;
}

static inline void tfl5_game_start(Tfl5MiniGame* g, uint32_t seed) {
    memset(g, 0, sizeof(Tfl5MiniGame));
    g->active = true;
    g->player_x = 64;
    g->ticks_left = TFL5_GAME_TICKS;
    g->spawn_cd = 6;
    g->rng = seed ? seed : 0xA5A51234u;
}

static inline void tfl5_game_move(Tfl5MiniGame* g, int delta) {
    if(!g->active) return;
    int nx = (int)g->player_x + delta;
    if(nx < 10) nx = 10;
    if(nx > TFL5_SCREEN_W - 10) nx = TFL5_SCREEN_W - 10;
    g->player_x = (int16_t)nx;
}

/* Advance mini-game by 1 tick (100 ms). Returns true when game finishes. */
static inline bool tfl5_game_tick(Tfl5MiniGame* g) {
    if(!g->active) return false;
    if(g->ticks_left > 0) g->ticks_left--;

    if(g->spawn_cd > 0) {
        g->spawn_cd--;
    } else {
        for(uint8_t i = 0; i < TFL5_GAME_MAX_PKTS; i++) {
            if(!g->pkts[i].active) {
                g->pkts[i].active = true;
                g->pkts[i].x = (int16_t)(10 + (tfl5_lcg(&g->rng) % (TFL5_SCREEN_W - 20)));
                g->pkts[i].y = 12;
                g->pkts[i].vy = (int8_t)(2 + (tfl5_lcg(&g->rng) % 2));
                g->spawn_cd = (uint8_t)(8 + (tfl5_lcg(&g->rng) % 7));
                break;
            }
        }
    }

    for(uint8_t i = 0; i < TFL5_GAME_MAX_PKTS; i++) {
        if(!g->pkts[i].active) continue;
        g->pkts[i].y += g->pkts[i].vy;
        if(g->pkts[i].y >= 50 && g->pkts[i].y <= 60) {
            int dx = (int)g->pkts[i].x - (int)g->player_x;
            if(dx < 0) dx = -dx;
            if(dx <= 11) {
                g->score++;
                g->pkts[i].active = false;
                continue;
            }
        }
        if(g->pkts[i].y > 62) {
            g->missed++;
            g->pkts[i].active = false;
        }
    }

    if(g->ticks_left == 0) {
        g->active = false;
        return true;
    }
    return false;
}

/* Apply mini-game reward: +15..+25 happiness and +5 XP. Returns happiness gained. */
static inline uint8_t tfl5_game_apply_reward(Tfl5MiniGame* g, Tfl5Pet* p, Tfl5Lineage* l) {
    uint8_t gain = (uint8_t)(15u + (g->score > 10u ? 10u : g->score));
    p->happiness = tfl5_clamp_add(p->happiness, (int)gain);
    if(p->sick && p->happiness > 50u) p->happiness = 50u;
    p->xp += 5u;
    tfl5_check_evolution(p, l);
    return gain;
}
