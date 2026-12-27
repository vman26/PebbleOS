/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/util/units.h>

#include <pbl_test.h>
#include <pebble/services/activity/energy.h>
#include <pebble/services/activity/stress.h>

#define RESTING_HR 60
#define MAX_HR     190

static ActivityEnergy s_energy;

PBL_TEST_SETUP(activity_energy) {
  activity_energy_init(&s_energy);
}

static ActivityEnergyMinute prv_minute(uint16_t minute_of_day, uint8_t bpm, uint16_t steps) {
  return (ActivityEnergyMinute){
    .minute_of_day = minute_of_day,
    .steps = steps,
    .bpm = bpm,
    .resting_hr = RESTING_HR,
    .max_hr = MAX_HR,
    .stress =
        (bpm && !steps) ? activity_stress_from_hr(bpm, RESTING_HR, MAX_HR) : ACTIVITY_STRESS_NONE,
  };
}

static void prv_awake(uint16_t from_minute, uint16_t minutes, uint8_t bpm, uint16_t steps) {
  for (int i = 0; i < minutes; i++) {
    const ActivityEnergyMinute minute = prv_minute(from_minute + i, bpm, steps);
    activity_energy_add_minute(&s_energy, &minute);
  }
}

// Every fourth stretch of 45 minutes is restful
static void prv_asleep(uint16_t from_minute, uint16_t minutes, uint8_t bpm) {
  for (int i = 0; i < minutes; i++) {
    const ActivityEnergyMinute minute = prv_minute(from_minute + i, bpm, 0);
    activity_energy_add_minute(&s_energy, &minute);
    activity_energy_add_sleep(&s_energy, &minute);
    if ((i / 45) % 4 == 1) {
      activity_energy_add_restful_sleep(&s_energy, &minute);
    }
  }
}

static int prv_score(void) {
  return activity_energy_get_score(&s_energy);
}

static int prv_points(int32_t units) {
  return units / ACTIVITY_ENERGY_UNITS_PER_POINT;
}

static void prv_check_between(int value, int min, int max) {
  pbl_test_assert(value >= min);
  pbl_test_assert(value <= max);
}

PBL_TEST(activity_energy, being_awake_uses_energy) {
  prv_awake(8 * 60, 10 * 60, 65, 0);
  prv_check_between(prv_score(), 21, 23);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Awake]), 27, 28);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Activity], 0);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Stress], 0);
}

PBL_TEST(activity_energy, stays_in_range) {
  prv_awake(0, 24 * 60, 180, 160);
  pbl_test_assert_eq(prv_score(), 0);
  // Only what was there can be used
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Awake] +
                         s_energy.used[ActivityEnergyUse_Activity] +
                         s_energy.used[ActivityEnergyUse_Stress],
                     50 * ACTIVITY_ENERGY_UNITS_PER_POINT);

  activity_energy_start_day(&s_energy);
  prv_asleep(0, 24 * 60, 50);
  pbl_test_assert_eq(prv_score(), ACTIVITY_ENERGY_MAX);
}

PBL_TEST(activity_energy, days_settle) {
  // Whatever the start, typical days end up at the same scores
  const int start[] = {0, 50, 100};
  for (int i = 0; i < 3; i++) {
    s_energy.level = start[i] * ACTIVITY_ENERGY_UNITS_PER_POINT;
    for (int day = 0; day < 5; day++) {
      activity_energy_start_day(&s_energy);
      prv_asleep(0, 7 * 60 + 30, 58);
      if (day == 4) {
        prv_check_between(prv_score(), 85, 97);
      }
      prv_awake(7 * 60 + 30, 16 * 60, 72, 0);
      prv_awake(23 * 60 + 30, 30, 95, 100);
    }
    prv_check_between(prv_score(), 40, 50);
  }
}

PBL_TEST(activity_energy, short_night_charges_less) {
  s_energy.level = 30 * ACTIVITY_ENERGY_UNITS_PER_POINT;
  prv_asleep(0, 4 * 60, 58);
  const int short_night = prv_score();

  activity_energy_init(&s_energy);
  s_energy.level = 30 * ACTIVITY_ENERGY_UNITS_PER_POINT;
  prv_asleep(0, 8 * 60, 58);
  pbl_test_assert(prv_score() > short_night + 15);
}

PBL_TEST(activity_energy, high_sleeping_heart_rate_charges_less) {
  prv_asleep(0, 7 * 60, 60);
  const int32_t good_night = s_energy.charged;

  activity_energy_init(&s_energy);
  prv_asleep(0, 7 * 60, 78);
  pbl_test_assert(s_energy.charged < (good_night * 3) / 4);
}

PBL_TEST(activity_energy, effort) {
  // 45 minutes of running
  prv_awake(8 * 60, 45, 155, 160);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Activity]), 12, 18);

  // Cycling has no steps
  activity_energy_init(&s_energy);
  prv_awake(8 * 60, 45, 140, 0);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Activity]), 7, 13);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Stress], 0);
}

PBL_TEST(activity_energy, effort_without_heart_rate) {
  prv_awake(8 * 60, 45, 0, 160);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Activity]), 12, 22);

  // A walk costs less than a run
  activity_energy_init(&s_energy);
  prv_awake(8 * 60, 45, 0, 90);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Activity]), 1, 6);

  // Moving about is part of being awake
  activity_energy_init(&s_energy);
  prv_awake(8 * 60, 45, 0, 20);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Activity], 0);
}

PBL_TEST(activity_energy, stress) {
  prv_awake(8 * 60, 4 * 60, 95, 0);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Stress]), 7, 11);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Activity], 0);
}

PBL_TEST(activity_energy, late_sleep_corrects_the_day) {
  s_energy.level = 40 * ACTIVITY_ENERGY_UNITS_PER_POINT;
  prv_awake(0, 3 * 60, 0, 0);
  pbl_test_assert_eq(s_energy.history[1], 37);

  // The first two hours turn out to have been sleep
  for (int i = 0; i < 2 * 60; i++) {
    const ActivityEnergyMinute minute = prv_minute(i, 0, 0);
    activity_energy_add_sleep(&s_energy, &minute);
  }

  // As if it had been known all along
  prv_check_between(prv_score(), 54, 56);
  prv_check_between(s_energy.history[1], 48, 50);
  prv_check_between(s_energy.history[3], 57, 59);
  prv_check_between(s_energy.history[5], 54, 56);
  pbl_test_assert_eq(s_energy.history[6], ACTIVITY_ENERGY_SLOT_NONE);
  pbl_test_assert_eq(s_energy.asleep_slots, 0xf);
  prv_check_between(prv_points(s_energy.charged), 17, 18);
  prv_check_between(prv_points(s_energy.used[ActivityEnergyUse_Awake]), 2, 3);
}

PBL_TEST(activity_energy, new_day_keeps_score) {
  prv_awake(8 * 60, 60, 0, 100);
  const int score = prv_score();
  activity_energy_start_day(&s_energy);
  pbl_test_assert_eq(prv_score(), score);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Awake], 0);
  pbl_test_assert_eq(s_energy.used[ActivityEnergyUse_Activity], 0);
  pbl_test_assert_eq(s_energy.history[16], ACTIVITY_ENERGY_SLOT_NONE);
}
