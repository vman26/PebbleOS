/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

/**
 * @defgroup services_activity_stress Stress estimate
 * @ingroup services_activity
 * @brief Estimates stress from how far the heart rate is raised while the wearer sits still.
 * @{
 */

#include <stdbool.h>
#include <stdint.h>

/** @brief Highest stress score. */
#define ACTIVITY_STRESS_MAX 100
/** @brief The wearer was moving, which hides stress. */
#define ACTIVITY_STRESS_MOVING 254
/** @brief There was no usable heart rate reading. */
#define ACTIVITY_STRESS_NONE 255

/** @brief Minutes per entry of @ref ActivityStress history. */
#define ACTIVITY_STRESS_SLOT_MINUTES 30
/** @brief Number of entries of @ref ActivityStress history. */
#define ACTIVITY_STRESS_NUM_SLOTS 48

/** @brief Stress level. */
typedef enum {
  /** 0-25. */
  ActivityStressLevel_Rest,
  /** 26-50. */
  ActivityStressLevel_Low,
  /** 51-75. */
  ActivityStressLevel_Medium,
  /** 76-100. */
  ActivityStressLevel_High,
  /** Number of levels. */
  ActivityStressLevelCount,
} ActivityStressLevel;

/** @brief Stress of the day so far. Persisted: a change of its size discards what is stored. */
typedef struct {
  /** Sum of the scores of every measured minute. */
  uint32_t sum;
  /** Minutes spent at each level. */
  uint16_t level_minutes[ActivityStressLevelCount];
  /** Minutes spent moving. */
  uint16_t moving_minutes;
  /** Sum of the scores of the current slot. */
  uint16_t slot_sum;
  /** Measured minutes of the current slot. */
  uint8_t slot_minutes;
  /** Current slot. */
  uint8_t slot;
  /** Latest score, @ref ACTIVITY_STRESS_MOVING or @ref ACTIVITY_STRESS_NONE. */
  uint8_t current;
  /** Highest score. */
  uint8_t highest;
  /** Consecutive minutes at @ref ActivityStressLevel_Medium or above. */
  uint8_t raised_minutes;
  /** Average score of each slot, @ref ACTIVITY_STRESS_MOVING or @ref ACTIVITY_STRESS_NONE. */
  uint8_t history[ACTIVITY_STRESS_NUM_SLOTS];
} ActivityStress;

/**
 * @brief Get the stress score of a heart rate.
 *
 * @param bpm Heart rate while still, in beats per minute.
 * @param resting_hr Resting heart rate.
 * @param max_hr Maximum heart rate.
 * @return Score, 0-100.
 */
uint8_t activity_stress_from_hr(uint8_t bpm, uint8_t resting_hr, uint8_t max_hr);

/**
 * @brief Get the level of a stress score.
 *
 * @param score Score, 0-100.
 * @return Level.
 */
ActivityStressLevel activity_stress_get_level(uint8_t score);

/**
 * @brief Clear the stress for a new day.
 *
 * Keeps the latest score and how long it has been raised.
 *
 * @param stress Stress to clear.
 */
void activity_stress_start_day(ActivityStress *stress);

/**
 * @brief Account for a minute.
 *
 * @param stress Stress to update.
 * @param minute_of_day Local minute of the day.
 * @param score Score, @ref ACTIVITY_STRESS_MOVING or @ref ACTIVITY_STRESS_NONE.
 */
void activity_stress_add_minute(ActivityStress *stress, uint16_t minute_of_day, uint8_t score);

/**
 * @brief Get the average score of the day.
 *
 * @param stress Stress.
 * @return Average, @ref ACTIVITY_STRESS_NONE without measured minutes.
 */
uint8_t activity_stress_get_average(const ActivityStress *stress);

/** @} */
