/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <pbl/kernel/mutex.h>
#include <pbl/kernel/time.h>
#include <pbl/logging/logging.h>
#include <pbl/settings/settings.h>
#include <pbl/util/math.h>
#include <pbl/util/time.h>
#include <pbl/util/units.h>

#include <pebble/services/activity/activity.h>
#include <pebble/services/activity/activity_private.h>
#include <pebble/services/activity/vitals.h>
#include <pebble/services/time.h>

PBL_LOG_MODULE_DECLARE(service_activity, CONFIG_SERVICE_ACTIVITY_LOG_LEVEL);

#define VITALS_VERSION 1

//! Minutes a heart rate reading stands for; covers the hourly measurement interval
#define HR_VALID_MINUTES 65
//! Minutes of rest it takes for the heart rate to settle after moving
#define SETTLE_MINUTES 10
//! Fewest steps in a minute that count as moving
#define MIN_MOVING_STEPS 10
//! Minutes without any movement after which the watch is taken to be off the wrist. Deep sleep
//! does not last this long.
#define NOT_WORN_MINUTES 180
//! Fewest heart rate readings of a night to learn the resting heart rate from
#define MIN_NIGHT_READINGS 6
//! Longest time without data the score can carry on from
#define MAX_GAP_SEC PBL_SEC_PER_DAY

//! What is persisted
typedef struct {
  uint16_t version;
  //! Learned from sleep, 0 until known
  uint8_t resting_hr;
  uint32_t day;
  // UTC times, in the low 32 bits
  uint32_t updated_utc;
  uint32_t sleep_until_utc;
  uint32_t restful_until_utc;
  ActivityEnergy energy;
  ActivityStress stress;
} Vitals;

static Vitals s_vitals;

//! What is only needed from one minute to the next
static struct {
  uint32_t last_hr_utc;
  uint16_t night_hr_sum;
  uint8_t night_hr_count;
  uint8_t bpm;
  uint8_t bpm_age;
  bool bpm_while_moving;
  uint8_t minutes_since_moving;
  uint8_t minutes_without_movement;
} s_recent;

static void prv_reset(time_t utc_now) {
  s_vitals = (Vitals){
    .version = VITALS_VERSION,
    .resting_hr = s_vitals.resting_hr,
    .day = time_util_get_day(utc_now),
    .updated_utc = (uint32_t)utc_now,
    .sleep_until_utc = (uint32_t)utc_now,
    .restful_until_utc = (uint32_t)utc_now,
    .stress = {.current = ACTIVITY_STRESS_NONE},
  };
  activity_energy_init(&s_vitals.energy);
  activity_stress_start_day(&s_vitals.stress);
}

static void prv_increment(uint8_t *count) {
  if (*count < UINT8_MAX) {
    (*count)++;
  }
}

static uint8_t prv_resting_hr(void) {
  return s_vitals.resting_hr ? s_vitals.resting_hr : activity_prefs_heart_get_resting_hr();
}

//! The heart rate stays close to its resting rate during sleep, so learn it from there
static void prv_learn_resting_hr(uint8_t new_bpm, bool asleep) {
  if (asleep) {
    if (new_bpm && s_recent.night_hr_count < UINT8_MAX) {
      s_recent.night_hr_sum += new_bpm;
      s_recent.night_hr_count++;
    }
    return;
  }
  if (s_recent.night_hr_count >= MIN_NIGHT_READINGS) {
    const uint8_t night_bpm = s_recent.night_hr_sum / s_recent.night_hr_count;
    // One bad night should not change what is normal
    s_vitals.resting_hr =
        s_vitals.resting_hr ? ((3 * s_vitals.resting_hr + night_bpm + 2) / 4) : night_bpm;
    PBL_LOG_DBG("Resting HR: %u", s_vitals.resting_hr);
  }
  s_recent.night_hr_sum = 0;
  s_recent.night_hr_count = 0;
}

//! Updates the heart rate reading at hand
//! @return the reading if it is from the last minute, 0 otherwise
static uint8_t prv_update_hr(const ActivityState *state, bool moving) {
  const uint32_t hr_utc = state->hr.metrics.last_stable_bpm_update_time_utc;
  if (hr_utc != 0 && hr_utc != s_recent.last_hr_utc) {
    s_recent.last_hr_utc = hr_utc;
    s_recent.bpm = state->hr.metrics.last_stable_bpm;
    s_recent.bpm_age = 0;
    s_recent.bpm_while_moving = moving;
    return s_recent.bpm;
  }
  prv_increment(&s_recent.bpm_age);
  if (s_recent.bpm_age > HR_VALID_MINUTES) {
    s_recent.bpm = 0;
  }
  return 0;
}

static uint16_t prv_minute_of_day(time_t utc, time_t utc_now) {
  // Sleep before midnight charged all of today
  return (time_util_get_day(utc) == time_util_get_day(utc_now)) ? time_util_get_minute_of_day(utc)
                                                                : 0;
}

//! Accounts for sleep not accounted for yet, as sessions show up late and grow
static void PBL_NOINLINE prv_add_sleep(const ActivityState *state, time_t utc_now, bool restful,
                                       uint32_t *until_utc) {
  const time_t from_utc = pbl_time_from_low32(*until_utc, utc_now);
  time_t latest_utc = from_utc;

  for (uint32_t i = 0; i < state->activity_sessions_count; i++) {
    const ActivitySession *session = &state->activity_sessions[i];
    const bool is_night = (session->type == ActivitySessionType_Sleep);
    const bool matches = restful ? (session->type == ActivitySessionType_RestfulSleep ||
                                    session->type == ActivitySessionType_RestfulNap)
                                 : (is_night || session->type == ActivitySessionType_Nap);
    const time_t end_utc =
        PBL_MIN(session->start_utc + (session->length_min * PBL_SEC_PER_MIN), utc_now);
    if (!matches || end_utc <= from_utc) {
      continue;
    }

    for (time_t t = PBL_MAX(session->start_utc, from_utc); t < end_utc; t += PBL_SEC_PER_MIN) {
      const ActivityEnergyMinute minute = {
        .minute_of_day = prv_minute_of_day(t, utc_now),
        .bpm = s_recent.bpm,
        .resting_hr = prv_resting_hr(),
      };
      if (restful) {
        activity_energy_add_restful_sleep(&s_vitals.energy, &minute);
      } else {
        activity_energy_add_sleep(&s_vitals.energy, &minute);
      }
    }
    if (is_night) {
      s_vitals.energy.woke_at = activity_energy_get_score(&s_vitals.energy);
    }
    latest_utc = PBL_MAX(latest_utc, end_utc);
  }
  *until_utc = (uint32_t)latest_utc;
}

static void PBL_NOINLINE prv_add_minute(const ActivityState *state, time_t utc_now) {
  const uint16_t steps = state->last_minute_steps;
  const bool moving = (steps >= MIN_MOVING_STEPS);

  const uint8_t new_bpm = prv_update_hr(state, moving);
  prv_learn_resting_hr(new_bpm, state->sleep_data.cur_state != ActivitySleepStateAwake);

  if (moving) {
    s_recent.minutes_since_moving = 0;
  } else {
    prv_increment(&s_recent.minutes_since_moving);
  }
  if (state->last_vmc == 0 && steps == 0) {
    prv_increment(&s_recent.minutes_without_movement);
  } else {
    s_recent.minutes_without_movement = 0;
  }

  const uint16_t minute_of_day = time_util_get_minute_of_day(utc_now);
  if (activity_metrics_prv_is_hrm_offwrist(utc_now) ||
      s_recent.minutes_without_movement >= NOT_WORN_MINUTES) {
    activity_stress_add_minute(&s_vitals.stress, minute_of_day, ACTIVITY_STRESS_NONE);
    return;
  }

  const uint8_t resting_hr = prv_resting_hr();
  const uint8_t max_hr = activity_prefs_heart_get_max_hr();
  // A reading says nothing about effort once the wearer stops or starts moving
  const uint8_t bpm = (s_recent.bpm_while_moving == moving) ? s_recent.bpm : 0;

  uint8_t stress = ACTIVITY_STRESS_NONE;
  if (moving || (bpm && activity_energy_is_effort(bpm, resting_hr, max_hr))) {
    stress = ACTIVITY_STRESS_MOVING;
  } else if (bpm && s_recent.minutes_since_moving >= SETTLE_MINUTES) {
    stress = activity_stress_from_hr(bpm, resting_hr, max_hr);
  }
  activity_stress_add_minute(&s_vitals.stress, minute_of_day, stress);

  activity_energy_add_minute(&s_vitals.energy, &(ActivityEnergyMinute){
                                                 .minute_of_day = minute_of_day,
                                                 .steps = steps,
                                                 .bpm = bpm,
                                                 .resting_hr = resting_hr,
                                                 .max_hr = max_hr,
                                                 .stress = stress,
                                               });
}

void activity_vitals_prv_init(struct pbl_settings_file *file, time_t utc_now) {
  s_recent = (typeof(s_recent)){};

  const ActivitySettingsKey key = ActivitySettingsKeyVitals;
  if (pbl_settings_get_len(file, &key, sizeof(key)) != sizeof(s_vitals) ||
      pbl_settings_get(file, &key, sizeof(key), &s_vitals, sizeof(s_vitals)) != 0 ||
      s_vitals.version != VITALS_VERSION) {
    s_vitals = (Vitals){};
    prv_reset(utc_now);
  }
}

void activity_vitals_prv_save(struct pbl_settings_file *file) {
  const ActivitySettingsKey key = ActivitySettingsKeyVitals;
  pbl_settings_set(file, &key, sizeof(key), &s_vitals, sizeof(s_vitals));
}

void activity_vitals_prv_minute_handler(time_t utc_now) {
  const time_t updated_utc = pbl_time_from_low32(s_vitals.updated_utc, utc_now);
  if (updated_utc > utc_now) {
    // The clock went back: do not account for the same time twice
    s_vitals.sleep_until_utc = (uint32_t)utc_now;
    s_vitals.restful_until_utc = (uint32_t)utc_now;
  } else if (utc_now - updated_utc > MAX_GAP_SEC) {
    prv_reset(utc_now);
  }
  s_vitals.updated_utc = (uint32_t)utc_now;

  const uint32_t day = time_util_get_day(utc_now);
  if (day != s_vitals.day) {
    s_vitals.day = day;
    activity_energy_start_day(&s_vitals.energy);
    activity_stress_start_day(&s_vitals.stress);
  }

  const ActivityState *state = activity_private_state();
  prv_add_minute(state, utc_now);
  prv_add_sleep(state, utc_now, false /*restful*/, &s_vitals.sleep_until_utc);
  prv_add_sleep(state, utc_now, true /*restful*/, &s_vitals.restful_until_utc);
}

bool activity_vitals_prv_get_at(time_t utc, uint8_t *energy, uint8_t *stress) {
  if ((uint32_t)time_util_get_day(utc) != s_vitals.day) {
    return false;
  }
  const int minute_of_day = time_util_get_minute_of_day(utc);
  *energy = s_vitals.energy.history[minute_of_day / ACTIVITY_ENERGY_SLOT_MINUTES];
  *stress = s_vitals.stress.history[minute_of_day / ACTIVITY_STRESS_SLOT_MINUTES];
  return true;
}

bool activity_get_energy(ActivityEnergy *energy) {
  if (!activity_is_initialized()) {
    return false;
  }
  ActivityState *state = activity_private_state();
  pbl_mutex_lock(&state->mutex, PBL_FOREVER);
  *energy = s_vitals.energy;
  pbl_mutex_unlock(&state->mutex);
  return true;
}

bool activity_get_stress(ActivityStress *stress) {
  if (!activity_is_initialized() || !activity_is_hrm_present() ||
      !activity_prefs_heart_rate_is_enabled()) {
    return false;
  }
  ActivityState *state = activity_private_state();
  pbl_mutex_lock(&state->mutex, PBL_FOREVER);
  *stress = s_vitals.stress;
  pbl_mutex_unlock(&state->mutex);
  return true;
}
