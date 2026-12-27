/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

/**
 * @defgroup services_activity_vitals Energy and stress tracking
 * @ingroup services_activity
 * @brief Keeps the energy score and the stress estimate up to date while activity is tracked.
 * @{
 */

#include <stdbool.h>
#include <time.h>

#include <pebble/services/activity/energy.h>
#include <pebble/services/activity/stress.h>

struct pbl_settings_file;

/**
 * @brief Get the energy score and what changed it today.
 *
 * @param[out] energy Energy.
 * @return false if the activity service is not initialized.
 */
bool activity_get_energy(ActivityEnergy *energy);

/**
 * @brief Get the stress of today.
 *
 * @param[out] stress Stress.
 * @return false if the activity service is not initialized or the heart rate is not monitored.
 */
bool activity_get_stress(ActivityStress *stress);

/**
 * @brief Load what was tracked from the settings file.
 *
 * @param file Open activity settings file.
 * @param utc_now Current UTC time.
 */
void activity_vitals_prv_init(struct pbl_settings_file *file, time_t utc_now);

/**
 * @brief Save what was tracked to the settings file.
 *
 * @param file Open activity settings file.
 */
void activity_vitals_prv_save(struct pbl_settings_file *file);

/**
 * @brief Account for the last minute. Call after the activity sessions are up to date.
 *
 * Must be called with the activity mutex held.
 *
 * @param utc_now Current UTC time.
 */
void activity_vitals_prv_minute_handler(time_t utc_now);

/**
 * @brief Get the scores around a minute of today, with a resolution of half an hour.
 *
 * What is known about a minute can still change, as sleep is recognized late.
 *
 * @param utc UTC time of the minute.
 * @param[out] energy Energy score, @ref ACTIVITY_ENERGY_SLOT_NONE if unknown.
 * @param[out] stress Stress score, or @ref ACTIVITY_STRESS_MOVING or @ref ACTIVITY_STRESS_NONE.
 * @return false if it was not today, leaving the scores unchanged.
 */
bool activity_vitals_prv_get_at(time_t utc, uint8_t *energy, uint8_t *stress);

/** @} */
