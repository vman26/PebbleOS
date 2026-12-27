/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

/**
 * @defgroup services_activity_energy Energy score
 * @ingroup services_activity
 * @brief A 0-100 score that sleep charges, and being awake, activity and stress use up.
 *
 * The score carries on across days: a short night does not make up for a long day.
 * @{
 */

#include <stdbool.h>
#include <stdint.h>

/** @brief Units of @ref ActivityEnergy per point of the score. */
#define ACTIVITY_ENERGY_UNITS_PER_POINT 1000
/** @brief Highest score. */
#define ACTIVITY_ENERGY_MAX 100

/** @brief Minutes per entry of @ref ActivityEnergy history. */
#define ACTIVITY_ENERGY_SLOT_MINUTES 30
/** @brief Number of entries of @ref ActivityEnergy history. */
#define ACTIVITY_ENERGY_NUM_SLOTS 48
/** @brief History entry of a slot without data. */
#define ACTIVITY_ENERGY_SLOT_NONE UINT8_MAX

/** @brief What uses up energy. */
typedef enum {
  /** Being awake. */
  ActivityEnergyUse_Awake,
  /** Activity, on top of being awake. */
  ActivityEnergyUse_Activity,
  /** Stress, on top of being awake. */
  ActivityEnergyUse_Stress,
  /** Number of uses. */
  ActivityEnergyUseCount,
} ActivityEnergyUse;

/**
 * @brief Energy score and what changed it today.
 *
 * Persisted: a change of its size discards what is stored.
 */
typedef struct {
  /** Slots spent asleep, one bit each. */
  uint64_t asleep_slots;
  /** Score, in @ref ACTIVITY_ENERGY_UNITS_PER_POINT. */
  int32_t level;
  /** Charged today, in @ref ACTIVITY_ENERGY_UNITS_PER_POINT. */
  int32_t charged;
  /** Used today, in @ref ACTIVITY_ENERGY_UNITS_PER_POINT. */
  int32_t used[ActivityEnergyUseCount];
  /** Score at the end of each slot, @ref ACTIVITY_ENERGY_SLOT_NONE without data. */
  uint8_t history[ACTIVITY_ENERGY_NUM_SLOTS];
  /** Score at the end of last night's sleep, 0 if there was none. */
  uint8_t woke_at;
} ActivityEnergy;

/** @brief What is known about a minute. */
typedef struct {
  /** Local minute of the day. */
  uint16_t minute_of_day;
  /** Steps taken. */
  uint16_t steps;
  /** Heart rate in beats per minute, 0 if unknown. */
  uint8_t bpm;
  /** Resting heart rate. */
  uint8_t resting_hr;
  /** Maximum heart rate. */
  uint8_t max_hr;
  /** Stress score, above 100 if unknown. */
  uint8_t stress;
} ActivityEnergyMinute;

/**
 * @brief Start over, for a wearer nothing is known about.
 *
 * @param energy Energy to initialize.
 */
void activity_energy_init(ActivityEnergy *energy);

/**
 * @brief Clear what changed the score, for a new day.
 *
 * @param energy Energy to update.
 */
void activity_energy_start_day(ActivityEnergy *energy);

/**
 * @brief Check whether a heart rate can only come from effort, even without steps.
 *
 * @param bpm Heart rate, in beats per minute.
 * @param resting_hr Resting heart rate.
 * @param max_hr Maximum heart rate.
 * @return true if it comes from effort.
 */
bool activity_energy_is_effort(uint8_t bpm, uint8_t resting_hr, uint8_t max_hr);

/**
 * @brief Account for a minute, taking the wearer to be awake.
 *
 * Sleep is only recognized once it has lasted: activity_energy_add_sleep() then gives back what
 * this used.
 *
 * @param energy Energy to update.
 * @param minute What is known about the minute.
 */
void activity_energy_add_minute(ActivityEnergy *energy, const ActivityEnergyMinute *minute);

/**
 * @brief Account for a minute already passed to activity_energy_add_minute(), but spent asleep.
 *
 * @param energy Energy to update.
 * @param minute What is known about the minute; steps and stress are ignored.
 */
void activity_energy_add_sleep(ActivityEnergy *energy, const ActivityEnergyMinute *minute);

/**
 * @brief Account for a minute already passed to activity_energy_add_sleep(), but spent in restful
 * sleep.
 *
 * @param energy Energy to update.
 * @param minute What is known about the minute; steps and stress are ignored.
 */
void activity_energy_add_restful_sleep(ActivityEnergy *energy, const ActivityEnergyMinute *minute);

/**
 * @brief Get the score.
 *
 * @param energy Energy.
 * @return Score, 0-100.
 */
uint8_t activity_energy_get_score(const ActivityEnergy *energy);

/** @} */
