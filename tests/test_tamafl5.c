#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <stddef.h>
#include "../tamafl5_logic.h"

static int tests_passed = 0;
#define RUN_TEST(fn) do { fn(); tests_passed++; printf("  [PASS] %s\n", #fn); } while(0)

static void test_egg_hatch(void) {
    Tfl5Pet p;
    tfl5_pet_defaults(&p);
    assert(p.stage == StageEgg);
    /* Auto-hatch at 45 seconds (450 ticks) */
    for(int i = 0; i < 449; i++) {
        assert(!tfl5_egg_tick(&p));
        assert(p.stage == StageEgg);
    }
    assert(tfl5_egg_tick(&p));
    assert(p.stage == StageBaby);
    assert(p.health == 100);

    /* Instant warm / scan hatch */
    tfl5_pet_defaults(&p);
    assert(tfl5_egg_hatch(&p));
    assert(p.stage == StageBaby);
    assert(!tfl5_egg_hatch(&p)); /* second call no-op */
}

static void test_lifecycle_and_all_6_species(void) {
    Tfl5Lineage l;
    tfl5_lineage_defaults(&l);

    /* 1. Voltkit (Pulse / 2.4G dominant, good care) */
    Tfl5Pet p;
    tfl5_pet_defaults(&p);
    tfl5_egg_hatch(&p);
    p.wifi_24 = 40;
    p.xp = 20; assert(tfl5_check_evolution(&p, &l)); assert(p.stage == StageKid);
    p.xp = 80; assert(tfl5_check_evolution(&p, &l)); assert(p.stage == StageYoung);
    p.xp = 200; assert(tfl5_check_evolution(&p, &l));
    assert(p.stage == StageAdult && p.species == SpeciesVoltkit);
    assert(tfl5_dominant_field(&p) == FieldPulse);
    p.xp = 500; assert(tfl5_check_evolution(&p, &l)); assert(p.stage == StageElder);

    /* 2. Strato (Aether / 5G dominant, good care) */
    tfl5_reset_pet(&p, &l, true);
    tfl5_egg_hatch(&p);
    p.wifi_5g = 10; /* weight 60 */
    p.wifi_24 = 10; /* weight 10 */
    p.xp = 200; tfl5_check_evolution(&p, &l);
    assert(p.stage == StageAdult && p.species == SpeciesStrato);
    assert(tfl5_dominant_field(&p) == FieldAether);

    /* 3. Pingsprite (Echo / BLE dominant, good care) */
    tfl5_reset_pet(&p, &l, true);
    tfl5_egg_hatch(&p);
    p.ble = 50;
    p.xp = 200; tfl5_check_evolution(&p, &l);
    assert(p.stage == StageAdult && p.species == SpeciesPingsprite);
    assert(tfl5_dominant_field(&p) == FieldEcho);

    /* 4. Orbi (Orbit / GPS dominant, good care) */
    tfl5_reset_pet(&p, &l, true);
    tfl5_egg_hatch(&p);
    p.gps_walks = 4; /* weight 60 */
    p.wifi_24 = 10;  /* weight 10 */
    p.xp = 200; tfl5_check_evolution(&p, &l);
    assert(p.stage == StageAdult && p.species == SpeciesOrbi);
    assert(tfl5_dominant_field(&p) == FieldOrbit);

    /* 5. C5-Seraph (Balanced multi-radio: >=2 fields active, max <= 55%) */
    tfl5_reset_pet(&p, &l, true);
    tfl5_egg_hatch(&p);
    p.wifi_24 = 30; /* 30 */
    p.ble = 30;     /* 30 */
    p.wifi_5g = 5;  /* 30 */
    p.xp = 200; tfl5_check_evolution(&p, &l);
    assert(p.stage == StageAdult && p.species == SpeciesC5Seraph);

    /* 6. Glitchling (Care Mistakes >= 3) */
    tfl5_reset_pet(&p, &l, true);
    tfl5_egg_hatch(&p);
    p.wifi_24 = 50;
    p.care_mistakes = 3;
    p.xp = 200; tfl5_check_evolution(&p, &l);
    assert(p.stage == StageAdult && p.species == SpeciesGlitchling);

    /* All 6 species logged in Field Guide! */
    assert(tfl5_dex_count(l.dex_mask) == 6);
    assert(l.generation == 6);
}

static void test_clean_reset_including_gps(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    tfl5_pet_defaults(&p);
    tfl5_lineage_defaults(&l);
    tfl5_egg_hatch(&p);
    p.wifi_24 = 55;
    p.wifi_5g = 3;
    p.ble = 113;
    p.gps_walks = 2;
    p.xp = 520;
    p.age_minutes = 1440;
    p.care_mistakes = 2;
    p.poop_count = 2;
    p.sick = 1;
    tfl5_copy_name(p.last_name, sizeof(p.last_name), "TestNet");
    tfl5_check_evolution(&p, &l);
    assert(p.stage == StageElder);
    uint8_t saved_dex = l.dex_mask;

    /* Next Gen reset */
    tfl5_reset_pet(&p, &l, true);
    assert(p.stage == StageEgg);
    assert(p.wifi_24 == 0);
    assert(p.wifi_5g == 0);
    assert(p.ble == 0);
    assert(p.gps_walks == 0);
    assert(p.xp == 0);
    assert(p.age_minutes == 0);
    assert(p.care_mistakes == 0);
    assert(p.poop_count == 0);
    assert(p.sick == 0);
    assert(p.last_name[0] == 0);
    /* Lineage preserved */
    assert(l.generation == 2);
    assert(l.dex_mask == saved_dex);
    assert(l.best_age_min == 1440);
}

static void test_overnight_survival_and_24h_sleep(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    Tfl5Settings s;
    tfl5_pet_defaults(&p);
    tfl5_lineage_defaults(&l);
    tfl5_settings_defaults(&s);
    tfl5_egg_hatch(&p);
    p.stage = StageAdult;
    p.hunger = 50;
    p.happiness = 60;
    p.health = 100;

    /* Closed at 20:25, reopened at 08:46 next morning = 12h 21m = 741 min */
    tfl5_offline_catch_up(&p, &l, &s, 741u, 20, 25);
    assert(!tfl5_pet_is_dead(&p));
    assert(p.health == 100);
    assert(p.sick == 0);
    assert(p.care_mistakes == 0);
    assert(p.hunger >= 20);

    /* 24h closed with tucked-in manual sleep even starting at low hunger (15) */
    tfl5_pet_defaults(&p);
    tfl5_egg_hatch(&p);
    p.stage = StageAdult;
    p.hunger = 15;
    p.happiness = 50;
    p.health = 80;
    l.sleeping = 1;
    tfl5_offline_catch_up(&p, &l, &s, 1440u, 10, 0);
    assert(!tfl5_pet_is_dead(&p));
    assert(p.hunger == 10); /* clamped at 10 while sleeping! */
    assert(p.health == 80); /* v1.1: sleep healing needs hunger >= 20 (clamped at 10) */
    assert(p.poop_count == 0);
    assert(p.sick == 0);
    assert(p.care_mistakes == 0);

    /* Baby stage cannot die even under extreme awake neglect */
    tfl5_pet_defaults(&p);
    tfl5_egg_hatch(&p);
    p.hunger = 0;
    p.health = 5;
    l.sleeping = 0;
    s.auto_bed = 0;
    tfl5_offline_catch_up(&p, &l, &s, 600u, 8, 0);
    assert(!tfl5_pet_is_dead(&p));
    assert(p.health >= 1);
}

static void test_radio_parsers(void) {
    Tfl5ScanBuf sb;
    Tfl5Lineage l;
    tfl5_lineage_defaults(&l);
    memset(&sb, 0, sizeof(sb));

    /* 2.4 GHz + 5 GHz + glued multi-AP chunk */
    tfl5_parse_ap_line(&sb, &l, "-62 Ch: 6 aa:bb:cc:dd:ee:01 ESSID: HomeWiFi");
    tfl5_parse_ap_line(&sb, &l,
        "-58 Ch: 36 aa:bb:cc:dd:ee:02 ESSID: Fast5G-71 Ch: 149 aa:bb:cc:dd:ee:03 ESSID: HighBand5G");
    assert(sb.found_ap == 3);
    assert(sb.found_24 == 1);
    assert(sb.found_5g == 2);
    assert(sb.found_new == 3);
    assert(strcmp(sb.last_name, "HighBand5G") == 0);

    /* Headless BLE glued multi-Device chunk */
    memset(&sb, 0, sizeof(sb));
    tfl5_parse_ble_line(&sb,
        "StartingBluetooth scan. Stop with stopscan-54 Device: PhoneA-62 Device: 4a:1b:2c:3d:4e:5f-78 Device: BudsPro");
    assert(sb.found_ble == 3);
    assert(strcmp(sb.last_name, "BudsPro") == 0);

    /* GPS gpsdata snapshot */
    memset(&sb, 0, sizeof(sb));
    tfl5_parse_gps_line(&sb, "==== GPS Data ====");
    tfl5_parse_gps_line(&sb, "  Fix: Yes");
    tfl5_parse_gps_line(&sb, " Sats: 7");
    tfl5_parse_gps_line(&sb, "  Lat: -27.456789");
    tfl5_parse_gps_line(&sb, "  Lon: 153.012345");
    assert(sb.gps_data_seen);
    assert(sb.gps_fix);
    assert(sb.gps_sats == 7);
}

static void test_minigame_and_save_roundtrip(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    Tfl5Settings s;
    tfl5_pet_defaults(&p);
    tfl5_lineage_defaults(&l);
    tfl5_settings_defaults(&s);
    tfl5_egg_hatch(&p);
    p.happiness = 40;

    Tfl5MiniGame g;
    tfl5_game_start(&g, 42u);
    /* Force a packet right above player to verify catch */
    g.pkts[0].active = true;
    g.pkts[0].x = g.player_x;
    g.pkts[0].y = 50;
    g.pkts[0].vy = 2;
    tfl5_game_tick(&g);
    assert(g.score == 1);
    while(g.active) tfl5_game_tick(&g);
    uint8_t gain = tfl5_game_apply_reward(&g, &p, &l);
    assert(gain >= 16 && gain <= 25);
    assert(p.happiness == 40 + gain);
    assert(p.xp == 5);

    /* Save / load round-trip */
    Tfl5SaveFile sf;
    tfl5_save_pack(&sf, &p, &l, &s, 1734900000u, true);
    Tfl5Pet p2;
    Tfl5Lineage l2;
    Tfl5Settings s2;
    assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
    assert(p2.xp == p.xp && p2.happiness == p.happiness && l2.sleeping == 1);

    /* Corrupted checksum rejected */
    sf.pet.xp ^= 1u;
    assert(!tfl5_save_unpack(&sf, &p2, &l2, &s2));
}


/* ---------------- v1.1 authentic Tamagotchi care tests ---------------- */

static void mk_pet(Tfl5Pet* p, Tfl5Lineage* l, uint8_t stage) {
    tfl5_pet_defaults(p);
    tfl5_lineage_defaults(l);
    tfl5_egg_hatch(p);
    p->stage = stage;
    p->hunger = 100;
    p->happiness = 100;
    p->health = 100;
}

static void awake(Tfl5Pet* p, Tfl5Lineage* l, int minutes) {
    for(int i = 0; i < minutes; i++) tfl5_step_minute(p, l, false);
}

static void test_stage_scaled_poop_timing(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    const uint8_t stages[3] = {StageBaby, StageKid, StageAdult};
    const int ivals[3] = {25, 90, 150};
    for(int k = 0; k < 3; k++) {
        mk_pet(&p, &l, stages[k]);
        awake(&p, &l, ivals[k] - 1);
        assert(p.poop_count == 0);
        awake(&p, &l, 1);
        assert(p.poop_count == 1);
        awake(&p, &l, ivals[k]);
        assert(p.poop_count == 2);
    }
    mk_pet(&p, &l, StageYoung);
    awake(&p, &l, 90);
    assert(p.poop_count == 1);
    mk_pet(&p, &l, StageElder);
    awake(&p, &l, 149);
    assert(p.poop_count == 0);
    awake(&p, &l, 1);
    assert(p.poop_count == 1);

    /* Max 3 poops */
    mk_pet(&p, &l, StageBaby);
    p.hunger = 100;
    for(int i = 0; i < 25 * 6; i++) {
        p.hunger = 100; /* keep alive / fed */
        tfl5_step_minute(&p, &l, false);
    }
    assert(p.poop_count == 3);

    /* Paused while sleeping: baby asleep 200 min -> no poop, timer frozen */
    mk_pet(&p, &l, StageBaby);
    for(int i = 0; i < 200; i++) tfl5_step_minute(&p, &l, true);
    assert(p.poop_count == 0);
    assert(p.awake_min_acc == 0);
    awake(&p, &l, 25);
    assert(p.poop_count == 1);
}

static void test_meal_driven_poop(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    /* Baby: every 2 feeds */
    mk_pet(&p, &l, StageBaby);
    p.hunger = 50;
    tfl5_register_meal(&p, 50);
    assert(p.poop_count == 0 && tfl5_meals_since_poop(&p) == 1);
    tfl5_register_meal(&p, 60);
    assert(p.poop_count == 1 && tfl5_meals_since_poop(&p) == 0);

    /* Kid / Young: every 3 feeds */
    mk_pet(&p, &l, StageKid);
    tfl5_register_meal(&p, 50);
    tfl5_register_meal(&p, 50);
    assert(p.poop_count == 0);
    tfl5_register_meal(&p, 50);
    assert(p.poop_count == 1);
    mk_pet(&p, &l, StageYoung);
    for(int i = 0; i < 3; i++) tfl5_register_meal(&p, 50);
    assert(p.poop_count == 1);

    /* Adult / Elder: every 4 feeds */
    mk_pet(&p, &l, StageAdult);
    for(int i = 0; i < 3; i++) tfl5_register_meal(&p, 50);
    assert(p.poop_count == 0);
    tfl5_register_meal(&p, 50);
    assert(p.poop_count == 1);
    for(int i = 0; i < 4; i++) tfl5_register_meal(&p, 50);
    assert(p.poop_count == 2);
    mk_pet(&p, &l, StageElder);
    for(int i = 0; i < 8; i++) tfl5_register_meal(&p, 50);
    assert(p.poop_count == 2);

    /* Packed care word keeps other sub-fields intact */
    tfl5_set_overfeed_streak(&p, 2);
    tfl5_set_hunger0_minutes(&p, 17);
    tfl5_set_happy0_minutes(&p, 29);
    tfl5_set_meals_since_poop(&p, 3);
    assert(tfl5_overfeed_streak(&p) == 2 && tfl5_hunger0_minutes(&p) == 17);
    assert(tfl5_happy0_minutes(&p) == 29 && tfl5_meals_since_poop(&p) == 3);
}

static void test_sickness_triggers(void) {
    Tfl5Pet p;
    Tfl5Lineage l;

    /* 2 poops left 60 awake min -> mild sick */
    mk_pet(&p, &l, StageAdult);
    p.poop_count = 2;
    p.awake_min_acc = 1; /* avoid coinciding with 150-min poop tick */
    awake(&p, &l, 59);
    assert(p.sick == 0);
    awake(&p, &l, 1);
    assert(p.sick == 1);

    /* 3 poops -> mild after 20 min, severe after >45 further mild-sick min */
    mk_pet(&p, &l, StageAdult);
    p.poop_count = 3;
    p.awake_min_acc = 1;
    awake(&p, &l, 19);
    assert(p.sick == 0);
    awake(&p, &l, 1);
    assert(p.sick == 1);
    awake(&p, &l, 45);
    assert(p.sick == 1);
    awake(&p, &l, 1);
    assert(p.sick == 2);

    /* Starvation: hunger 0 for 45 -> mild, 90 -> severe */
    mk_pet(&p, &l, StageAdult);
    p.hunger = 0;
    p.awake_min_acc = 1;
    awake(&p, &l, 44);
    assert(p.sick == 0);
    awake(&p, &l, 1);
    assert(p.sick == 1);
    awake(&p, &l, 45);
    assert(p.sick == 2);

    /* Depression: happiness 0 for 45 -> mild */
    mk_pet(&p, &l, StageAdult);
    p.happiness = 0;
    p.awake_min_acc = 1;
    awake(&p, &l, 45);
    assert(p.sick == 1);

    /* Overfeeding: 3 feeds in a row while already at 100 -> tummy ache */
    mk_pet(&p, &l, StageAdult);
    assert(tfl5_register_meal(&p, 100) == TFL5_MEAL_OK);
    assert(tfl5_register_meal(&p, 100) == TFL5_MEAL_OK);
    assert(p.sick == 0);
    assert(tfl5_register_meal(&p, 100) == TFL5_MEAL_TUMMYACHE);
    assert(p.sick == 1);
    /* A feed below 100 breaks the streak */
    mk_pet(&p, &l, StageAdult);
    tfl5_register_meal(&p, 100);
    tfl5_register_meal(&p, 100);
    tfl5_register_meal(&p, 80);
    tfl5_register_meal(&p, 100);
    tfl5_register_meal(&p, 100);
    assert(p.sick == 0);
    /* Sleeping resets the overfeed streak */
    tfl5_step_minute(&p, &l, true);
    assert(tfl5_overfeed_streak(&p) == 0);

    /* Sick: happiness capped at 50 */
    mk_pet(&p, &l, StageAdult);
    p.sick = 1;
    p.happiness = 90;
    tfl5_step_minute(&p, &l, false);
    assert(p.happiness <= 50);
    p.happiness = 90;
    tfl5_clean_poop(&p); /* no poop: no-op */
    p.poop_count = 1;
    p.happiness = 90;
    assert(tfl5_clean_poop(&p));
    assert(p.happiness == 50);

    /* Sleeping freezes sickness onset and sickness drain */
    mk_pet(&p, &l, StageAdult);
    p.poop_count = 3;
    p.health = 60;
    for(int i = 0; i < 600; i++) tfl5_step_minute(&p, &l, true);
    assert(p.sick == 0);
    mk_pet(&p, &l, StageAdult);
    p.sick = 2;
    p.health = 60;
    p.hunger = 50;
    for(int i = 0; i < 600; i++) tfl5_step_minute(&p, &l, true);
    assert(p.health == 60);
    assert(!tfl5_pet_is_dead(&p));
}

static void test_medicine(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    mk_pet(&p, &l, StageAdult);
    p.health = 50;
    assert(tfl5_give_medicine(&p) == Tfl5MedNotSick);
    assert(p.health == 50);

    /* Mild: one dose cures, +15 HP, +10 happiness */
    p.sick = 1;
    p.happiness = 30;
    p.sick_minutes = 20;
    p.cm_flags |= TFL5_CM_SICK;
    assert(tfl5_give_medicine(&p) == Tfl5MedCured);
    assert(p.sick == 0 && p.health == 65 && p.happiness == 40);
    assert(p.sick_minutes == 0 && !(p.cm_flags & TFL5_CM_SICK));

    /* Severe: two doses */
    p.sick = 2;
    p.health = 40;
    assert(tfl5_give_medicine(&p) == Tfl5MedNeedsMore);
    assert(p.sick == 1 && p.health == 55);
    assert(tfl5_give_medicine(&p) == Tfl5MedCured);
    assert(p.sick == 0 && p.health == 70);
    assert(tfl5_give_medicine(&p) == Tfl5MedNotSick);
}

static void test_health_recovery_and_drain(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    /* Awake well-cared-for: +1 / 30 min */
    mk_pet(&p, &l, StageAdult);
    p.health = 50;
    p.hunger = 90;
    p.happiness = 90;
    awake(&p, &l, 30);
    assert(p.health == 51);
    /* Not if room messy */
    p.health = 50;
    p.poop_count = 1;
    p.awake_min_acc = 0;
    awake(&p, &l, 30);
    assert(p.health == 50);

    /* Sleep healing +1 / 20 min if not sick and hunger >= 20 */
    mk_pet(&p, &l, StageAdult);
    p.health = 50;
    p.hunger = 80;
    for(int i = 0; i < 40; i++) tfl5_step_minute(&p, &l, true);
    assert(p.health == 52);
    p.sick = 1;
    for(int i = 0; i < 40; i++) tfl5_step_minute(&p, &l, true);
    assert(p.health == 52);

    /* Drain: hunger 0 -> -1 / 20 min */
    mk_pet(&p, &l, StageAdult);
    p.hunger = 0;
    p.awake_min_acc = 0;
    awake(&p, &l, 20);
    assert(p.health == 99);
    /* Drain: mild sick -1 / 15, severe -1 / 10 */
    mk_pet(&p, &l, StageAdult);
    p.sick = 1;
    awake(&p, &l, 30);
    assert(p.health == 98);
    mk_pet(&p, &l, StageAdult);
    p.sick = 2;
    awake(&p, &l, 30);
    assert(p.health == 97);
    /* Drain: happiness 0 -> -1 / 40 */
    mk_pet(&p, &l, StageAdult);
    p.happiness = 0;
    awake(&p, &l, 40);
    assert(p.health == 99);

    /* Baby death-proof */
    mk_pet(&p, &l, StageBaby);
    p.hunger = 0;
    p.sick = 2;
    p.health = 2;
    awake(&p, &l, 300);
    assert(p.health >= 1 && !tfl5_pet_is_dead(&p));
}

static void test_stage_scaled_decay(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    mk_pet(&p, &l, StageBaby);
    awake(&p, &l, 10);
    assert(p.hunger == 99);
    mk_pet(&p, &l, StageKid);
    awake(&p, &l, 18);
    assert(p.hunger == 99);
    mk_pet(&p, &l, StageAdult);
    awake(&p, &l, 24);
    assert(p.hunger == 99);
    /* Happiness: baby 12, kid 25, adult 30; messy room extra -1/20 */
    mk_pet(&p, &l, StageBaby);
    awake(&p, &l, 12);
    assert(p.happiness == 99);
    mk_pet(&p, &l, StageYoung);
    awake(&p, &l, 25);
    assert(p.happiness == 99);
    mk_pet(&p, &l, StageElder);
    awake(&p, &l, 30);
    assert(p.happiness == 99);
    mk_pet(&p, &l, StageAdult);
    p.poop_count = 1;
    p.awake_min_acc = 0;
    awake(&p, &l, 20);
    assert(p.happiness == 99); /* messy penalty only (30-min decay not yet) */
}

static void test_care_mistakes_window_and_latch(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    /* hunger 0: 30 min grace, CM at 31, latched once */
    mk_pet(&p, &l, StageYoung);
    p.hunger = 0;
    p.awake_min_acc = 1;
    awake(&p, &l, 30);
    assert(p.care_mistakes == 0);
    awake(&p, &l, 1);
    assert(p.care_mistakes == 1);
    awake(&p, &l, 10);
    assert(p.care_mistakes == 1);
    /* resolved then recurs -> new CM */
    p.hunger = 50;
    awake(&p, &l, 1);
    p.hunger = 0;
    awake(&p, &l, 31);
    assert(p.care_mistakes == 2);

    /* happiness 0 */
    mk_pet(&p, &l, StageYoung);
    p.happiness = 0;
    p.awake_min_acc = 1;
    awake(&p, &l, 30);
    assert(p.care_mistakes == 0);
    awake(&p, &l, 1);
    assert(p.care_mistakes == 1);
    awake(&p, &l, 20);
    assert(p.care_mistakes == 1);

    /* poop >= 2 for > 30 min */
    mk_pet(&p, &l, StageAdult);
    p.poop_count = 2;
    p.awake_min_acc = 1;
    awake(&p, &l, 30);
    assert(p.care_mistakes == 0);
    awake(&p, &l, 1);
    assert(p.care_mistakes == 1);
    awake(&p, &l, 20);
    assert(p.care_mistakes == 1);
    assert(tfl5_clean_poop(&p));
    assert(!(p.cm_flags & TFL5_CM_POOP));

    /* sick > 30 min */
    mk_pet(&p, &l, StageAdult);
    p.sick = 1;
    p.awake_min_acc = 1;
    awake(&p, &l, 30);
    assert(p.care_mistakes == 0);
    awake(&p, &l, 1);
    assert(p.care_mistakes == 1);
    awake(&p, &l, 10);
    assert(p.care_mistakes == 1);

    /* Sleeping freezes care-mistake windows */
    mk_pet(&p, &l, StageAdult);
    p.poop_count = 2;
    for(int i = 0; i < 300; i++) tfl5_step_minute(&p, &l, true);
    assert(p.care_mistakes == 0);

    /* Kid stage: no care mistakes counted */
    mk_pet(&p, &l, StageKid);
    p.hunger = 0;
    p.awake_min_acc = 1;
    awake(&p, &l, 40);
    assert(p.care_mistakes == 0);
}

static void test_overnight_12h_awake_evening_to_morning(void) {
    Tfl5Pet p;
    Tfl5Lineage l;
    Tfl5Settings s;
    tfl5_settings_defaults(&s);
    /* Worst realistic case: Baby (fastest decay), left at 21:00 with modest stats */
    mk_pet(&p, &l, StageBaby);
    p.hunger = 40;
    p.happiness = 40;
    tfl5_offline_catch_up(&p, &l, &s, 13u * 60u, 21, 0);
    assert(!tfl5_pet_is_dead(&p));
    assert(p.health > 50);

    /* Adult sick + messy, closed overnight 22:00 -> 07:00: sleep never kills */
    mk_pet(&p, &l, StageAdult);
    p.sick = 2;
    p.poop_count = 3;
    p.health = 30;
    p.hunger = 12;
    tfl5_offline_catch_up(&p, &l, &s, 9u * 60u, 22, 0);
    assert(!tfl5_pet_is_dead(&p));
    assert(p.health >= 20); /* 06:00-07:00 awake hour may drain a little */
    assert(p.hunger >= 7); /* sleep clamped at 10; 06:00-07:00 awake decay afterwards */
}

static void test_v1_save_backward_compat(void) {
    /* Build a byte-exact v1.0 save using the v1.0 layout (identical sizes) */
    Tfl5Pet p;
    Tfl5Lineage l;
    Tfl5Settings s;
    tfl5_pet_defaults(&p);
    tfl5_lineage_defaults(&l);
    tfl5_settings_defaults(&s);
    p.stage = StageAdult;
    p.species = SpeciesPingsprite;
    p.hunger = 66;
    p.happiness = 54;
    p.health = 91;
    p.xp = 237;
    p.age_minutes = 800;
    p.wifi_24 = 55;
    p.wifi_5g = 3;
    p.ble = 113;
    p.gps_walks = 2;
    p.poop_count = 1;
    p.sick = 0;
    p.care_mistakes = 1;
    p.mess_minutes = 0;
    p.neglect_minutes = 7;
    p.cm_flags = TFL5_CM_POOP; /* v1.0: bit7 clear, stale poop latch with 1 poop */
    p.feeds_since_poop = 0;
    l.generation = 1;
    l.dex_mask = 0x04;

    Tfl5SaveFile sf;
    tfl5_save_pack(&sf, &p, &l, &s, 1734900000u, false);
    /* Rewind to a genuine v1.0 image: clear the v1.1 marker and re-checksum */
    sf.pet.cm_flags = TFL5_CM_POOP;
    sf.version = 1;
    sf.checksum = tfl5_checksum(&sf, sizeof(Tfl5SaveFile) - sizeof(uint32_t));
    assert(sf.size == sizeof(Tfl5SaveFile));

    Tfl5Pet p2;
    Tfl5Lineage l2;
    Tfl5Settings s2;
    assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
    assert(p2.stage == StageAdult && p2.species == SpeciesPingsprite);
    assert(p2.xp == 237 && p2.hunger == 66 && p2.happiness == 54 && p2.health == 91);
    assert(p2.wifi_24 == 55 && p2.wifi_5g == 3 && p2.ble == 113 && p2.gps_walks == 2);
    assert(p2.care_mistakes == 1 && p2.poop_count == 1);
    assert(p2.neglect_minutes == 0); /* migrated */
    assert(!(p2.cm_flags & TFL5_CM_POOP)); /* stale latch cleared (only 1 poop) */
    assert(p2.cm_flags & TFL5_CM_LEGACY_V1);
    assert(l2.dex_mask == 0x04 && l2.generation == 1);

    /* Severe sickness survives a v1.1 round-trip (not squashed to 1) */
    p2.sick = 2;
    tfl5_set_overfeed_streak(&p2, 2);
    tfl5_save_pack(&sf, &p2, &l2, &s2, 1734900100u, false);
    Tfl5Pet p3;
    assert(tfl5_save_unpack(&sf, &p3, &l2, &s2));
    assert(p3.sick == 2);
    assert(tfl5_overfeed_streak(&p3) == 2); /* packed timers preserved */
}


static void test_low_battery_latch(void) {
    bool alerted = false;
    assert(!tfl5_low_batt_check(&alerted, 80, false));
    assert(!tfl5_low_batt_check(&alerted, 6, false));
    assert(tfl5_low_batt_check(&alerted, 5, false));   /* fires once */
    assert(!tfl5_low_batt_check(&alerted, 5, false));  /* latched */
    assert(!tfl5_low_batt_check(&alerted, 3, false));
    assert(!tfl5_low_batt_check(&alerted, 8, false));  /* 6..10: stays latched */
    assert(alerted);
    assert(!tfl5_low_batt_check(&alerted, 11, false)); /* >10 resets */
    assert(!alerted);
    assert(tfl5_low_batt_check(&alerted, 4, false));   /* new discharge cycle */
    assert(!tfl5_low_batt_check(&alerted, 4, true));   /* charging resets */
    assert(!alerted);
    assert(!tfl5_low_batt_check(&alerted, 2, true));   /* never fires while charging */
    assert(!alerted);
    assert(tfl5_low_batt_check(&alerted, 2, false));
}

static void test_backlight_setting_save_compat(void) {
    /* v1.1.2: save layout unchanged */
    assert(sizeof(Tfl5SaveFile) == 236);
    assert(sizeof(Tfl5Settings) == 8);
    assert(offsetof(Tfl5Settings, backlight) == 6);

    Tfl5Settings s;
    tfl5_settings_defaults(&s);
    assert(s.backlight == 0); /* default = Auto */

    /* Build a v1.1.1-style save: reserved padding bytes are 0 */
    Tfl5Pet p;
    Tfl5Lineage l;
    tfl5_pet_defaults(&p);
    tfl5_lineage_defaults(&l);
    p.stage = StageKid;
    p.xp = 42;
    Tfl5SaveFile sf;
    tfl5_save_pack(&sf, &p, &l, &s, 1000u, false);
    assert(sf.size == 236);
    ((uint8_t*)&sf.settings)[6] = 0;
    ((uint8_t*)&sf.settings)[7] = 0;
    sf.checksum = tfl5_checksum(&sf, sizeof(Tfl5SaveFile) - sizeof(uint32_t));

    Tfl5Pet p2;
    Tfl5Lineage l2;
    Tfl5Settings s2;
    assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
    assert(s2.backlight == 0); /* old save -> Auto */
    assert(p2.stage == StageKid && p2.xp == 42); /* pet survives */

    /* Always On round-trips */
    s.backlight = 1;
    tfl5_save_pack(&sf, &p, &l, &s, 1000u, false);
    assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
    assert(s2.backlight == 1);

    /* Odd values fall back to Auto */
    sf.settings.backlight = 7;
    sf.checksum = tfl5_checksum(&sf, sizeof(Tfl5SaveFile) - sizeof(uint32_t));
    assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
    assert(s2.backlight == 0);
}

static void test_power5v_auto_setting_save_compat(void) {
    /* v1.1.3: 3-state 5V Power, save layout unchanged */
    assert(sizeof(Tfl5SaveFile) == 236);
    assert(sizeof(Tfl5Settings) == 8);
    assert(offsetof(Tfl5Settings, power5v) == 3);
    assert(TFL5_PWR_OFF == 0u && TFL5_PWR_ON == 1u && TFL5_PWR_AUTO == 2u);
    assert(TFL5_PWR_WARMUP_TICKS == 25u); /* 2.5 s at 100 ms ticks */

    /* Fresh defaults use Auto */
    Tfl5Settings s;
    tfl5_settings_defaults(&s);
    assert(s.power5v == TFL5_PWR_AUTO);

    Tfl5Pet p;
    Tfl5Lineage l;
    tfl5_pet_defaults(&p);
    tfl5_lineage_defaults(&l);
    p.stage = StageYoung;
    p.xp = 123;
    p.hunger = 61;

    /* OFF / ON / Auto each round-trip through save + load */
    const uint8_t modes[3] = {TFL5_PWR_OFF, TFL5_PWR_ON, TFL5_PWR_AUTO};
    for(int i = 0; i < 3; i++) {
        Tfl5SaveFile sf;
        s.power5v = modes[i];
        tfl5_save_pack(&sf, &p, &l, &s, 2000u, false);
        Tfl5Pet p2;
        Tfl5Lineage l2;
        Tfl5Settings s2;
        assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
        assert(s2.power5v == modes[i]);
        assert(p2.stage == StageYoung && p2.xp == 123 && p2.hunger == 61);
    }

    /* v1.1.2-style saves (power5v 0 or 1) load unchanged */
    for(int i = 0; i < 2; i++) {
        Tfl5SaveFile sf;
        s.power5v = (uint8_t)i;
        s.backlight = 1; /* v1.1.2 Always On choice preserved too */
        tfl5_save_pack(&sf, &p, &l, &s, 2000u, false);
        assert(sf.size == 236);
        Tfl5Pet p2;
        Tfl5Lineage l2;
        Tfl5Settings s2;
        assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
        assert(s2.power5v == (uint8_t)i);
        assert(s2.backlight == 1);
    }
    s.backlight = 0;

    /* Invalid values (>= 3) sanitize to Auto */
    const uint8_t bad[4] = {3u, 4u, 42u, 255u};
    for(int i = 0; i < 4; i++) {
        Tfl5SaveFile sf;
        tfl5_save_pack(&sf, &p, &l, &s, 2000u, false);
        sf.settings.power5v = bad[i];
        sf.checksum = tfl5_checksum(&sf, sizeof(Tfl5SaveFile) - sizeof(uint32_t));
        Tfl5Pet p2;
        Tfl5Lineage l2;
        Tfl5Settings s2;
        assert(tfl5_save_unpack(&sf, &p2, &l2, &s2));
        assert(s2.power5v == TFL5_PWR_AUTO);
        assert(p2.xp == 123); /* pet survives */
    }

    /* Menu cycle OFF -> ON -> Auto -> OFF */
    uint8_t m = TFL5_PWR_OFF;
    m = (m == TFL5_PWR_OFF) ? TFL5_PWR_ON : (m == TFL5_PWR_ON) ? TFL5_PWR_AUTO : TFL5_PWR_OFF;
    assert(m == TFL5_PWR_ON);
    m = (m == TFL5_PWR_OFF) ? TFL5_PWR_ON : (m == TFL5_PWR_ON) ? TFL5_PWR_AUTO : TFL5_PWR_OFF;
    assert(m == TFL5_PWR_AUTO);
    m = (m == TFL5_PWR_OFF) ? TFL5_PWR_ON : (m == TFL5_PWR_ON) ? TFL5_PWR_AUTO : TFL5_PWR_OFF;
    assert(m == TFL5_PWR_OFF);
}

int main(void) {
    printf("Running TamaFL5 host unit tests...\n");
    RUN_TEST(test_egg_hatch);
    RUN_TEST(test_lifecycle_and_all_6_species);
    RUN_TEST(test_clean_reset_including_gps);
    RUN_TEST(test_overnight_survival_and_24h_sleep);
    RUN_TEST(test_radio_parsers);
    RUN_TEST(test_minigame_and_save_roundtrip);
    RUN_TEST(test_stage_scaled_poop_timing);
    RUN_TEST(test_meal_driven_poop);
    RUN_TEST(test_sickness_triggers);
    RUN_TEST(test_medicine);
    RUN_TEST(test_health_recovery_and_drain);
    RUN_TEST(test_stage_scaled_decay);
    RUN_TEST(test_care_mistakes_window_and_latch);
    RUN_TEST(test_overnight_12h_awake_evening_to_morning);
    RUN_TEST(test_v1_save_backward_compat);
    RUN_TEST(test_low_battery_latch);
    RUN_TEST(test_backlight_setting_save_compat);
    RUN_TEST(test_power5v_auto_setting_save_compat);
    printf("ALL %d TEST SUITES PASSED!\n", tests_passed);
    return 0;
}
