/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "data.h"

#include <pebble/ui/ui.h>

//! Creates a health energy detail window
//! @param health_data pointer to the health data to be given to this card
//! @return A pointer to a newly allocated health energy detail window
Window *health_energy_detail_card_create(HealthData *health_data);

//! Destroys a health energy detail window
//! @param window Window pointer to health energy detail window
void health_energy_detail_card_destroy(Window *window);
