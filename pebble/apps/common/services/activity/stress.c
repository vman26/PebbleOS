/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <string.h>

#include <pbl/util/math.h>
#include <pbl/util/size.h>

#include <pebble/services/activity/stress.h>

//! Share of the heart rate reserve, in percent, that scores ACTIVITY_STRESS_MAX
#define FULL_SCALE_RESERVE_PERCENT 36

uint8_t activity_stress_from_hr(uint8_t bpm, uint8_t resting_hr, uint8_t max_hr) {
  if (bpm <= resting_hr || max_hr <= resting_hr) {
    return 0;
  }
  const uint32_t score = ((bpm - resting_hr) * 100 * ACTIVITY_STRESS_MAX) /
                         ((max_hr - resting_hr) * FULL_SCALE_RESERVE_PERCENT);
  return PBL_MIN(score, ACTIVITY_STRESS_MAX);
}

ActivityStressLevel activity_stress_get_level(uint8_t score) {
  if (score <= 25) {
    return ActivityStressLevel_Rest;
  } else if (score <= 50) {
    return ActivityStressLevel_Low;
  } else if (score <= 75) {
    return ActivityStressLevel_Medium;
  }
  return ActivityStressLevel_High;
}

void activity_stress_start_day(ActivityStress *stress) {
  *stress = (ActivityStress){
    .current = stress->current,
    .raised_minutes = stress->raised_minutes,
  };
  memset(stress->history, ACTIVITY_STRESS_NONE, sizeof(stress->history));
}

void activity_stress_add_minute(ActivityStress *stress, uint16_t minute_of_day, uint8_t score) {
  const uint8_t slot =
      PBL_MIN(minute_of_day / ACTIVITY_STRESS_SLOT_MINUTES, ACTIVITY_STRESS_NUM_SLOTS - 1);
  if (slot != stress->slot) {
    stress->slot = slot;
    stress->slot_sum = 0;
    stress->slot_minutes = 0;
  }

  stress->current = score;
  if (score == ACTIVITY_STRESS_NONE) {
    return;
  }

  if (score == ACTIVITY_STRESS_MOVING) {
    stress->moving_minutes++;
    stress->raised_minutes = 0;
    if (stress->slot_minutes == 0) {
      stress->history[slot] = ACTIVITY_STRESS_MOVING;
    }
    return;
  }

  const ActivityStressLevel level = activity_stress_get_level(score);
  stress->level_minutes[level]++;
  stress->sum += score;
  stress->highest = PBL_MAX(stress->highest, score);
  if (level < ActivityStressLevel_Medium) {
    stress->raised_minutes = 0;
  } else if (stress->raised_minutes < UINT8_MAX) {
    stress->raised_minutes++;
  }

  stress->slot_sum += score;
  stress->slot_minutes++;
  stress->history[slot] = stress->slot_sum / stress->slot_minutes;
}

uint8_t activity_stress_get_average(const ActivityStress *stress) {
  uint32_t minutes = 0;
  for (size_t i = 0; i < PBL_ARRAY_SIZE(stress->level_minutes); i++) {
    minutes += stress->level_minutes[i];
  }
  return minutes ? (stress->sum / minutes) : ACTIVITY_STRESS_NONE;
}
