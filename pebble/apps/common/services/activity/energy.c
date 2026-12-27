/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include <string.h>

#include <pbl/util/math.h>
#include <pbl/util/units.h>

#include <pebble/services/activity/energy.h>
#include <pebble/services/activity/stress.h>

#define UNITS     ACTIVITY_ENERGY_UNITS_PER_POINT
#define MAX_LEVEL (ACTIVITY_ENERGY_MAX * UNITS)

//! Score to start from; a few days of wear correct it
#define INITIAL_SCORE 50

// Change per minute, in units, from the change per hour in tenths of a point
#define PER_HOUR_X10(points) (((points) * UNITS) / (10 * PBL_MIN_PER_HOUR))

#define AWAKE_USE     PER_HOUR_X10(28)
#define SLEEP_CHARGE  PER_HOUR_X10(90)
#define RESTFUL_BONUS PER_HOUR_X10(40)
#define STRESS_USE    PER_HOUR_X10(40)

//! Stress below this is part of being awake
#define MIN_STRESS 33

//! Charging slows down from this score on, as if it was never to go past FULL_AT_SCORE
#define TAPER_FROM_SCORE 50
#define FULL_AT_SCORE    110

//! Share of the heart rate reserve, in percent, taken as effort even without steps
#define EFFORT_RESERVE_PERCENT 40

//! Fewest steps in a minute that count as activity
#define MIN_ACTIVE_STEPS 40
//! Fewest steps in a minute for a raised heart rate to be put down to moving
#define MIN_MOVING_STEPS 10

//! Use per minute, in units, at each tenth of the heart rate reserve. Follows Banister's training
//! impulse, x * e^(1.8 * x).
static const uint16_t s_activity_use[] = {0, 14, 34, 62, 99, 148, 212, 296, 405, 546, 726};

static uint32_t prv_reserve_percent(uint8_t bpm, uint8_t resting_hr, uint8_t max_hr) {
  if (bpm <= resting_hr || max_hr <= resting_hr) {
    return 0;
  }
  return PBL_MIN(((bpm - resting_hr) * 100) / (max_hr - resting_hr), 100);
}

static int32_t prv_activity_use(uint32_t reserve_percent) {
  const uint32_t i = reserve_percent / 10;
  if (i >= 10) {
    return s_activity_use[10];
  }
  return s_activity_use[i] +
         ((s_activity_use[i + 1] - s_activity_use[i]) * (int32_t)(reserve_percent % 10)) / 10;
}

//! Effort a cadence stands for, for watches without a heart rate
static uint32_t prv_reserve_percent_from_steps(uint16_t steps) {
  return PBL_CLAMP(25 + (((int32_t)steps - 60) * 100) / 130, 20, 85);
}

static uint8_t prv_slot(uint16_t minute_of_day) {
  return PBL_MIN(minute_of_day / ACTIVITY_ENERGY_SLOT_MINUTES, ACTIVITY_ENERGY_NUM_SLOTS - 1);
}

//! Charge per minute after a high sleeping heart rate and a nearly full score slowed it down
static int32_t prv_charge(const ActivityEnergy *energy, const ActivityEnergyMinute *minute,
                          int32_t charge) {
  if (minute->bpm && minute->resting_hr) {
    const int32_t raised_percent =
        (((int32_t)minute->bpm - minute->resting_hr) * 100) / minute->resting_hr;
    charge = (charge * PBL_CLAMP(100 - ((raised_percent * 5) / 2), 40, 105)) / 100;
  }
  const int32_t room = (FULL_AT_SCORE * UNITS) - energy->level;
  const int32_t taper = (FULL_AT_SCORE - TAPER_FROM_SCORE) * UNITS;
  return (room < taper) ? (int32_t)(((int64_t)charge * room) / taper) : charge;
}

//! Raises the score from a past minute on
static void prv_raise(ActivityEnergy *energy, uint16_t minute_of_day, int32_t units) {
  const uint8_t old_score = activity_energy_get_score(energy);
  energy->level = PBL_MIN(energy->level + units, MAX_LEVEL);
  const uint8_t raised = activity_energy_get_score(energy) - old_score;
  if (raised == 0) {
    return;
  }
  for (int i = prv_slot(minute_of_day); i < ACTIVITY_ENERGY_NUM_SLOTS; i++) {
    if (energy->history[i] != ACTIVITY_ENERGY_SLOT_NONE) {
      energy->history[i] = PBL_MIN(energy->history[i] + raised, ACTIVITY_ENERGY_MAX);
    }
  }
}

static void prv_use(ActivityEnergy *energy, ActivityEnergyUse use, int32_t units) {
  units = PBL_MIN(units, energy->level);
  energy->level -= units;
  energy->used[use] += units;
}

void activity_energy_init(ActivityEnergy *energy) {
  *energy = (ActivityEnergy){
    .level = INITIAL_SCORE * UNITS,
  };
  activity_energy_start_day(energy);
}

void activity_energy_start_day(ActivityEnergy *energy) {
  *energy = (ActivityEnergy){
    .level = energy->level,
  };
  memset(energy->history, ACTIVITY_ENERGY_SLOT_NONE, sizeof(energy->history));
}

bool activity_energy_is_effort(uint8_t bpm, uint8_t resting_hr, uint8_t max_hr) {
  return prv_reserve_percent(bpm, resting_hr, max_hr) >= EFFORT_RESERVE_PERCENT;
}

void activity_energy_add_minute(ActivityEnergy *energy, const ActivityEnergyMinute *minute) {
  prv_use(energy, ActivityEnergyUse_Awake, AWAKE_USE);

  if (minute->bpm && (minute->steps >= MIN_MOVING_STEPS ||
                      activity_energy_is_effort(minute->bpm, minute->resting_hr, minute->max_hr))) {
    prv_use(energy, ActivityEnergyUse_Activity,
            prv_activity_use(prv_reserve_percent(minute->bpm, minute->resting_hr, minute->max_hr)));
  } else if (minute->steps >= MIN_ACTIVE_STEPS) {
    prv_use(energy, ActivityEnergyUse_Activity,
            prv_activity_use(prv_reserve_percent_from_steps(minute->steps)));
  } else if (minute->stress > MIN_STRESS && minute->stress <= ACTIVITY_STRESS_MAX) {
    prv_use(energy, ActivityEnergyUse_Stress,
            (STRESS_USE * (minute->stress - MIN_STRESS)) / (ACTIVITY_STRESS_MAX - MIN_STRESS));
  }

  energy->history[prv_slot(minute->minute_of_day)] = activity_energy_get_score(energy);
}

void activity_energy_add_sleep(ActivityEnergy *energy, const ActivityEnergyMinute *minute) {
  const int32_t charge = prv_charge(energy, minute, SLEEP_CHARGE);
  energy->charged += PBL_MIN(charge, MAX_LEVEL - energy->level);
  prv_raise(energy, minute->minute_of_day, charge + AWAKE_USE);
  energy->used[ActivityEnergyUse_Awake] =
      PBL_MAX(energy->used[ActivityEnergyUse_Awake] - AWAKE_USE, 0);

  // Asleep halfway through a slot stands for asleep during that slot
  if ((minute->minute_of_day % ACTIVITY_ENERGY_SLOT_MINUTES) ==
      (ACTIVITY_ENERGY_SLOT_MINUTES / 2)) {
    energy->asleep_slots |= UINT64_C(1) << prv_slot(minute->minute_of_day);
  }
}

void activity_energy_add_restful_sleep(ActivityEnergy *energy, const ActivityEnergyMinute *minute) {
  const int32_t charge = prv_charge(energy, minute, RESTFUL_BONUS);
  energy->charged += PBL_MIN(charge, MAX_LEVEL - energy->level);
  prv_raise(energy, minute->minute_of_day, charge);
}

uint8_t activity_energy_get_score(const ActivityEnergy *energy) {
  return energy->level / UNITS;
}
