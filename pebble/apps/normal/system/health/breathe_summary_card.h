/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include "data.h"

#include <pebble/ui/ui.h>

////////////////////////////////////////////////////////////////////////////////////////////////////
// API Functions
//

//! Creates breathe summary card with data
//! @param health_data A pointer to the health data being given this card
//! @return A pointer to a newly allocated layer, which contains its own data
Layer *health_breathe_summary_card_create(HealthData *health_data);

//! Health breathe summary select click handler
//! @param layer A pointer to an existing layer containing its own data
void health_breathe_summary_card_select_click_handler(Layer *layer);

//! Destroy breathe summary card
//! @param base_layer A pointer to an existing layer containing its own data
void health_breathe_summary_card_destroy(Layer *base_layer);

//! Health breathe summary layer background color getter
GColor health_breathe_summary_card_get_bg_color(Layer *layer);

//! Health breathe summary layer should show select click indicator
bool health_breathe_summary_show_select_indicator(Layer *layer);
