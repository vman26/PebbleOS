/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "data.h"

#include <pebble/ui/ui.h>

#define HEALTH_BREATHE_BG_COLOR PBL_IF_COLOR_ELSE(GColorMidnightGreen, GColorWhite)

//! Creates the window of the breathing exercise. It destroys itself when popped.
//! @param health_data A pointer to the health data, for the heart rate
//! @return A pointer to the window
Window *health_breathe_window_create(HealthData *health_data);

//! Draws an octagon
//! @param ctx Graphics context to draw with
//! @param center The center
//! @param radius Distance from the center to the corners
//! @param fill_color Color to fill it with, GColorClear for none
//! @param outline_color Color of its outline, GColorClear for none
void health_breathe_draw_octagon(GContext *ctx, GPoint center, int16_t radius, GColor fill_color,
                                 GColor outline_color);
