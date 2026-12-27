/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl_test.h>
#include <pebble/services/activity/stress.h>

#define RESTING_HR 60
#define MAX_HR     190

static ActivityStress s_stress;

PBL_TEST_SETUP(activity_stress) {
  s_stress = (ActivityStress){.current = ACTIVITY_STRESS_NONE};
  activity_stress_start_day(&s_stress);
}

static void prv_add(uint16_t from_minute, uint16_t minutes, uint8_t score) {
  for (int i = 0; i < minutes; i++) {
    activity_stress_add_minute(&s_stress, from_minute + i, score);
  }
}

PBL_TEST(activity_stress, from_hr) {
  pbl_test_assert_eq(activity_stress_from_hr(50, RESTING_HR, MAX_HR), 0);
  pbl_test_assert_eq(activity_stress_from_hr(60, RESTING_HR, MAX_HR), 0);
  pbl_test_assert_eq(activity_stress_from_hr(70, RESTING_HR, MAX_HR), 21);
  pbl_test_assert_eq(activity_stress_from_hr(80, RESTING_HR, MAX_HR), 42);
  pbl_test_assert_eq(activity_stress_from_hr(92, RESTING_HR, MAX_HR), 68);
  pbl_test_assert_eq(activity_stress_from_hr(120, RESTING_HR, MAX_HR), 100);
  pbl_test_assert_eq(activity_stress_from_hr(255, RESTING_HR, MAX_HR), 100);
  // Preferences that make no sense
  pbl_test_assert_eq(activity_stress_from_hr(100, 90, 80), 0);
}

PBL_TEST(activity_stress, levels) {
  pbl_test_assert_eq(activity_stress_get_level(0), ActivityStressLevel_Rest);
  pbl_test_assert_eq(activity_stress_get_level(25), ActivityStressLevel_Rest);
  pbl_test_assert_eq(activity_stress_get_level(26), ActivityStressLevel_Low);
  pbl_test_assert_eq(activity_stress_get_level(50), ActivityStressLevel_Low);
  pbl_test_assert_eq(activity_stress_get_level(51), ActivityStressLevel_Medium);
  pbl_test_assert_eq(activity_stress_get_level(76), ActivityStressLevel_High);
  pbl_test_assert_eq(activity_stress_get_level(100), ActivityStressLevel_High);
}

PBL_TEST(activity_stress, summary) {
  pbl_test_assert_eq(activity_stress_get_average(&s_stress), ACTIVITY_STRESS_NONE);

  prv_add(0, 30, 10);
  prv_add(30, 10, 30);
  prv_add(40, 5, ACTIVITY_STRESS_MOVING);
  prv_add(45, 5, ACTIVITY_STRESS_NONE);
  prv_add(50, 10, 80);

  pbl_test_assert_eq(s_stress.current, 80);
  pbl_test_assert_eq(s_stress.highest, 80);
  pbl_test_assert_eq(s_stress.moving_minutes, 5);
  pbl_test_assert_eq(s_stress.level_minutes[ActivityStressLevel_Rest], 30);
  pbl_test_assert_eq(s_stress.level_minutes[ActivityStressLevel_Low], 10);
  pbl_test_assert_eq(s_stress.level_minutes[ActivityStressLevel_Medium], 0);
  pbl_test_assert_eq(s_stress.level_minutes[ActivityStressLevel_High], 10);
  pbl_test_assert_eq(activity_stress_get_average(&s_stress), (300 + 300 + 800) / 50);
}

PBL_TEST(activity_stress, history) {
  prv_add(0, 30, 10);
  prv_add(30, 15, ACTIVITY_STRESS_MOVING);
  prv_add(45, 5, 20);
  prv_add(50, 5, 40);
  prv_add(60, 30, ACTIVITY_STRESS_MOVING);
  prv_add(23 * 60 + 30, 30, 70);

  pbl_test_assert_eq(s_stress.history[0], 10);
  pbl_test_assert_eq(s_stress.history[1], 30);
  pbl_test_assert_eq(s_stress.history[2], ACTIVITY_STRESS_MOVING);
  pbl_test_assert_eq(s_stress.history[3], ACTIVITY_STRESS_NONE);
  pbl_test_assert_eq(s_stress.history[47], 70);
}

PBL_TEST(activity_stress, raised) {
  prv_add(0, 10, 60);
  pbl_test_assert_eq(s_stress.raised_minutes, 10);
  // A missed reading does not say it is over
  prv_add(10, 1, ACTIVITY_STRESS_NONE);
  prv_add(11, 10, 90);
  pbl_test_assert_eq(s_stress.raised_minutes, 20);
  prv_add(21, 1, ACTIVITY_STRESS_MOVING);
  pbl_test_assert_eq(s_stress.raised_minutes, 0);
  prv_add(22, 300, 90);
  pbl_test_assert_eq(s_stress.raised_minutes, UINT8_MAX);
  prv_add(322, 1, 50);
  pbl_test_assert_eq(s_stress.raised_minutes, 0);
}

PBL_TEST(activity_stress, new_day) {
  prv_add(23 * 60 + 50, 10, 60);
  activity_stress_start_day(&s_stress);
  pbl_test_assert_eq(s_stress.current, 60);
  pbl_test_assert_eq(s_stress.raised_minutes, 10);
  pbl_test_assert_eq(s_stress.highest, 0);
  pbl_test_assert_eq(s_stress.history[47], ACTIVITY_STRESS_NONE);
  pbl_test_assert_eq(activity_stress_get_average(&s_stress), ACTIVITY_STRESS_NONE);
}
