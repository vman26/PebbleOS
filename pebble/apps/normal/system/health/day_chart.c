/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "day_chart.h"

#include "hr_chart.h"

#include <pbl/util/math.h>
#include <pbl/util/units.h>

#include <pebble/applib/graphics/fonts.h>
#include <pebble/applib/graphics/graphics.h>
#include <pebble/applib/graphics/text.h>
#include <pebble/graphics/draw/line.h>

#define NUM_LABELS    4
#define LABEL_HOURS   (PBL_HOUR_PER_DAY / NUM_LABELS)
#define LABEL_PADDING 3
//! Lines across the chart, evenly spaced up to HEALTH_DAY_CHART_MAX
#define NUM_LINES 2

static int16_t prv_bar_x(const GRect *plot, int bar) {
  return plot->origin.x + ((bar * plot->size.w) / HEALTH_DAY_CHART_NUM_BARS);
}

static bool prv_format_labels(GContext *ctx, GFont font, int16_t max_width, bool show_am_pm,
                              char labels[NUM_LABELS][8]) {
  bool fits = true;
  for (int i = 0; i < NUM_LABELS; i++) {
    health_hr_chart_format_hour(labels[i], sizeof(labels[i]), i * LABEL_HOURS, show_am_pm);
    const GSize size = graphics_text_layout_get_max_used_size(
        ctx, labels[i], font, GRect(0, 0, INT16_MAX, INT16_MAX), GTextOverflowModeFill,
        GTextAlignmentLeft, nullptr);
    fits = fits && (size.w <= max_width);
  }
  return fits;
}

void health_day_chart_draw(GContext *ctx, const GRect *bounds, const HealthDayChart *chart) {
  const GColor line_color = gcolor_legible_over(chart->bg_color);
  const GFont font = fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD);
  const int16_t label_h = fonts_get_font_height(font) + LABEL_PADDING;

  GRect plot = *bounds;
  plot.size.h -= label_h;
  const int16_t base_y = plot.origin.y + plot.size.h - 1;

  graphics_context_set_stroke_color(ctx, line_color);
  for (int i = 1; i <= NUM_LINES; i++) {
    const int16_t y = base_y - ((i * (plot.size.h - 1)) / NUM_LINES);
    graphics_draw_horizontal_line_dotted(ctx, GPoint(plot.origin.x, y), plot.size.w);
  }

  for (int i = 0; i < HEALTH_DAY_CHART_NUM_BARS; i++) {
    if (chart->values[i] == HEALTH_DAY_CHART_NONE) {
      continue;
    }
    const int16_t x = prv_bar_x(&plot, i);
    const int16_t w = PBL_MAX(prv_bar_x(&plot, i + 1) - x - chart->bar_gap, 1);
    const int16_t h = PBL_MAX((chart->values[i] * (plot.size.h - 1)) / HEALTH_DAY_CHART_MAX, 1);
    graphics_context_set_fill_color(ctx, chart->colors[i]);
    graphics_fill_rect(ctx, &GRect(x, base_y - h, w, h));
  }

  graphics_draw_line(ctx, GPoint(plot.origin.x, base_y),
                     GPoint(plot.origin.x + plot.size.w - 1, base_y));

  char labels[NUM_LABELS][8];
  const int16_t label_w = plot.size.w / NUM_LABELS;
  if (!prv_format_labels(ctx, font, label_w - LABEL_PADDING, true /* show_am_pm */, labels)) {
    prv_format_labels(ctx, font, label_w, false /* show_am_pm */, labels);
  }
  graphics_context_set_text_color(ctx, line_color);
  for (int i = 0; i < NUM_LABELS; i++) {
    graphics_draw_text(ctx, labels[i], font,
                       GRect(plot.origin.x + (i * label_w), base_y, label_w, label_h),
                       GTextOverflowModeFill, GTextAlignmentLeft, nullptr);
  }
}
