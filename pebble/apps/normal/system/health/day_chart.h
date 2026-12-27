/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#pragma once

#include <stdint.h>

#include <pebble/applib/graphics/gtypes.h>

//! A bar for every half hour
#define HEALTH_DAY_CHART_NUM_BARS 48
//! Highest value of a bar
#define HEALTH_DAY_CHART_MAX 100
//! Value of a bar without data
#define HEALTH_DAY_CHART_NONE UINT8_MAX

//! Today from midnight to midnight, for scores of 0-100
typedef struct HealthDayChart {
  uint8_t values[HEALTH_DAY_CHART_NUM_BARS];
  GColor colors[HEALTH_DAY_CHART_NUM_BARS];
  GColor bg_color; //!< What the chart is drawn over
  uint8_t bar_gap; //!< Empty columns between bars, 0 for an area
} HealthDayChart;

//! Draws the chart
//! @param ctx Graphics context to draw with
//! @param bounds Where the chart goes, with its labels
//! @param chart The chart
void health_day_chart_draw(GContext *ctx, const GRect *bounds, const HealthDayChart *chart);
