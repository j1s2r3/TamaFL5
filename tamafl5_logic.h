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
    uint8_t sick;            /* 0 or 1 */
    uint8_t care_mistakes;   /* 0..255 */
    uint8_t mess_minutes;    /* awake minutes with 3 poops */
    uint8_t neglect_minutes; /* awake minutes with hunger < 10 */
    uint8_t sick_minutes;    /* awake minutes while sick */
    uint8_t cm_flags;        /* bit0: hunger0, bit1: poop3, bit2: sick */
    uint16_t egg_ticks;      /* 0..450 (100 ms ticks open as egg) */
    uint16_t feeds_since_poop;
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
    uint8_t power5v;     /* 0/1 */
    uint8_t auto_bed;    /* 0/1 (22:00-06:00) */
    uint8_t auto_hunt;   /* 0/1 */
    uint8_t _pad[2];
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
    s->power5v = 1;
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
/* Unified Survival Math (used by BOTH live ticks and offline catchup) */
/* ------------------------------------------------------------------ */

#define TFL5_CM_HUNGER (1u << 0)
#define TFL5_CM_POOP   (1u << 1)
#define TFL5_CM_SICK   (1u << 2)

static inline void tfl5_step_minute(Tfl5Pet* p, Tfl5Lineage* l, bool sleeping) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p)) return;

    if(p->age_minutes < 0xFFFFFFFFu) p->age_minutes++;
    tfl5_records_update(p, l);

    if(sleeping) {
        /* Sleep freezes poop, sickness onset, and care mistakes! */
        p->sleep_min_acc++;
        if((p->sleep_min_acc % 45u) == 0u && p->hunger > 10u) {
            p->hunger--; /* Clamped to >= 10 while sleeping: never starves overnight! */
        }
        if((p->sleep_min_acc % 20u) == 0u && !p->sick && p->health < 100u) {
            p->health++;
        }
        return;
    }

    /* Awake minute */
    p->awake_min_acc++;

    /* Hunger: -1 every 20 awake min (3/hr) */
    if((p->awake_min_acc % 20u) == 0u && p->hunger > 0u) {
        p->hunger--;
    }
    /* Happiness: -1 every 30 awake min (2/hr) */
    if((p->awake_min_acc % 30u) == 0u && p->happiness > 0u) {
        p->happiness--;
    }
    /* Poop: +1 every 240 awake min (4 awake hr), max 3 */
    if((p->awake_min_acc % 240u) == 0u && p->poop_count < 3u) {
        p->poop_count++;
    }

    /* Hunger == 0 neglect */
    if(p->hunger == 0u) {
        if(p->stage >= StageYoung && !(p->cm_flags & TFL5_CM_HUNGER)) {
            if(p->care_mistakes < 255u) p->care_mistakes++;
            p->cm_flags |= TFL5_CM_HUNGER;
        }
        if((p->awake_min_acc % 30u) == 0u) {
            if(p->health > 0u) p->health--;
            if(p->stage == StageBaby && p->health == 0u) p->health = 1u;
        }
    } else {
        p->cm_flags &= (uint8_t)(~TFL5_CM_HUNGER);
    }

    /* Low hunger (< 10) for > 90 awake min -> sickness */
    if(p->hunger < 10u) {
        if(p->neglect_minutes < 250u) p->neglect_minutes++;
        if(!p->sick && p->neglect_minutes > 90u) {
            p->sick = 1u;
        }
    } else {
        p->neglect_minutes = 0u;
    }

    /* 3 poops -> sickness + care mistake if uncleaned > 60 awake min */
    if(p->poop_count >= 3u) {
        if(p->mess_minutes < 250u) p->mess_minutes++;
        if(!p->sick) p->sick = 1u;
        if(p->mess_minutes > 60u && p->stage >= StageYoung && !(p->cm_flags & TFL5_CM_POOP)) {
            if(p->care_mistakes < 255u) p->care_mistakes++;
            p->cm_flags |= TFL5_CM_POOP;
        }
    } else {
        p->mess_minutes = 0u;
        p->cm_flags &= (uint8_t)(~TFL5_CM_POOP);
    }

    /* Sickness handling */
    if(p->sick) {
        if(p->sick_minutes < 250u) p->sick_minutes++;
        if(p->happiness > 50u) p->happiness = 50u;
        if(p->sick_minutes > 60u && p->stage >= StageYoung && !(p->cm_flags & TFL5_CM_SICK)) {
            if(p->care_mistakes < 255u) p->care_mistakes++;
            p->cm_flags |= TFL5_CM_SICK;
        }
        if((p->awake_min_acc % 30u) == 0u) {
            if(p->health > 0u) p->health--;
            if(p->stage == StageBaby && p->health == 0u) p->health = 1u;
        }
    } else {
        p->sick_minutes = 0u;
        p->cm_flags &= (uint8_t)(~TFL5_CM_SICK);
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

/* Cure sickness cleanly (+20 health) */
static inline bool tfl5_give_medicine(Tfl5Pet* p) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p) || !p->sick) return false;
    p->sick = 0;
    p->sick_minutes = 0;
    p->neglect_minutes = 0;
    p->cm_flags &= (uint8_t)(~TFL5_CM_SICK);
    p->health = tfl5_clamp_add(p->health, 20);
    return true;
}

/* Clean all poops (+10 happiness) */
static inline bool tfl5_clean_poop(Tfl5Pet* p) {
    if(p->stage == StageEgg || tfl5_pet_is_dead(p) || p->poop_count == 0) return false;
    p->poop_count = 0;
    p->mess_minutes = 0;
    p->cm_flags &= (uint8_t)(~TFL5_CM_POOP);
    p->happiness = tfl5_clamp_add(p->happiness, 10);
    if(p->sick && p->happiness > 50u) p->happiness = 50u;
    return true;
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
    p->sick = p->sick ? 1u : 0u;
    if(l->generation == 0u) l->generation = 1u;
    if(l->bssid_ring_idx >= TFL5_BSSID_RING) l->bssid_ring_idx = 0u;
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
