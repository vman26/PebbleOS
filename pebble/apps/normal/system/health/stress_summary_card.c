/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "stress_summary_card.h"

#include "stress_detail_card.h"
#include "ui.h"

#include <stdio.h>

#include <pbl/i18n/i18n.h>
#include <pbl/util/size.h>
#include <pbl/util/units.h>

#include <pebble/applib/graphics/fonts.h>
#include <pebble/applib/graphics/graphics.h>
#include <pebble/applib/graphics/text.h>
#include <pebble/applib/platform.h>
#include <pebble/apps/system/timeline/text_node.h>
#include <pebble/graphics/fonts/codepoint.h>
#include <pebble/services/activity/health_util.h>

typedef struct HealthStressSummaryCardData {
  HealthData *health_data;
} HealthStressSummaryCardData;

#define CARD_BACKGROUND_COLOR PBL_IF_COLOR_ELSE(GColorJazzberryJam, GColorWhite)
#define TEXT_COLOR            PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)
#define LEVEL_COLOR           PBL_IF_COLOR_ELSE(GColorMelon, GColorBlack)
#define GAUGE_EMPTY_COLOR     PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)
#define GAUGE_FILL_COLOR      PBL_IF_COLOR_ELSE(GColorMelon, GColorBlack)

#if PBL_DISPLAY_HEIGHT > LEGACY_2X_DISP_ROWS
#define SCORE_FONT      FONT_KEY_LECO_32_BOLD_NUMBERS
#define LEVEL_FONT      FONT_KEY_GOTHIC_24_BOLD
#define GAUGE_RADIUS    (34)
#define GAUGE_THICKNESS (9)
#define PULSE_THICKNESS (3)
#else
#define SCORE_FONT      FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM
#define LEVEL_FONT      FONT_KEY_GOTHIC_18_BOLD
#define GAUGE_RADIUS    (25)
#define GAUGE_THICKNESS (7)
#define PULSE_THICKNESS (2)
#endif

//! Corners of an octagon, open at the bottom, in 1/100 of its radius
static const GPoint s_gauge_points[] = {
  {-38, 92}, {-92, 38}, {-92, -38}, {-38, -92}, {38, -92}, {92, -38}, {92, 38}, {38, 92},
};
#define NUM_GAUGE_SIDES (PBL_ARRAY_SIZE(s_gauge_points) - 1)

//! A heart beat, in 1/100 of the radius of the gauge
static const GPoint s_pulse_points[] = {
  {-50, 0}, {-25, 0}, {-10, -32}, {10, 32}, {25, 0}, {50, 0},
};

static GPoint prv_scale(const GPoint *point, GPoint center) {
  return GPoint(center.x + (point->x * GAUGE_RADIUS) / 100,
                center.y + (point->y * GAUGE_RADIUS) / 100);
}

//! Draws the gauge from its start up to a score
static void prv_draw_gauge(GContext *ctx, GPoint center, uint8_t score, GColor color,
                           uint8_t thickness) {
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, thickness);
  int sides_x100 = score * NUM_GAUGE_SIDES;
  for (size_t i = 0; i < NUM_GAUGE_SIDES && sides_x100 > 0; i++, sides_x100 -= 100) {
    const GPoint start = prv_scale(&s_gauge_points[i], center);
    GPoint end = prv_scale(&s_gauge_points[i + 1], center);
    if (sides_x100 < 100) {
      end.x = start.x + ((end.x - start.x) * sides_x100) / 100;
      end.y = start.y + ((end.y - start.y) * sides_x100) / 100;
    }
    graphics_draw_line(ctx, start, end);
  }
}

static void prv_render_gauge(GContext *ctx, Layer *base_layer, uint8_t stress) {
  const GPoint center = GPoint(base_layer->bounds.size.w / 2,
                               PBL_IF_RECT_ELSE(PBL_IF_BW_ELSE(57, 53), 55) + HEALTH_Y_OFFSET);

#if PBL_BW
  prv_draw_gauge(ctx, center, ACTIVITY_STRESS_MAX, GColorBlack, GAUGE_THICKNESS);
  prv_draw_gauge(ctx, center, ACTIVITY_STRESS_MAX, GAUGE_EMPTY_COLOR, GAUGE_THICKNESS - 2);
#else
  prv_draw_gauge(ctx, center, ACTIVITY_STRESS_MAX, GAUGE_EMPTY_COLOR, GAUGE_THICKNESS);
#endif
  if (stress <= ACTIVITY_STRESS_MAX) {
    prv_draw_gauge(ctx, center, stress, GAUGE_FILL_COLOR, GAUGE_THICKNESS);
  }

  graphics_context_set_stroke_color(ctx, TEXT_COLOR);
  graphics_context_set_stroke_width(ctx, PULSE_THICKNESS);
  for (size_t i = 0; i + 1 < PBL_ARRAY_SIZE(s_pulse_points); i++) {
    graphics_draw_line(ctx, prv_scale(&s_pulse_points[i], center),
                       prv_scale(&s_pulse_points[i + 1], center));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

static const char *prv_level_name(ActivityStressLevel level) {
  switch (level) {
    case ActivityStressLevel_Rest:
      /// Stress level
      return pbl_i18n_noop("REST");
    case ActivityStressLevel_Low:
      /// Stress level
      return pbl_i18n_noop("LOW");
    case ActivityStressLevel_Medium:
      /// Stress level, short for medium
      return pbl_i18n_noop("MED");
    case ActivityStressLevel_High:
    default:
      /// Stress level
      return pbl_i18n_noop("HIGH");
  }
}

static void prv_render_score(GContext *ctx, Layer *base_layer, uint8_t stress) {
  const GFont score_font = fonts_get_system_font(SCORE_FONT);
  const GFont level_font = fonts_get_system_font(LEVEL_FONT);

  GTextNodeHorizontal *horiz_container = graphics_text_node_create_horizontal(MAX_TEXT_NODES);
  GTextNodeContainer *container = &horiz_container->container;
  horiz_container->horizontal_alignment = GTextAlignmentCenter;

  if (stress <= ACTIVITY_STRESS_MAX) {
    const size_t size = sizeof("100");
    GTextNodeText *score_node =
        health_util_create_text_node(size, score_font, TEXT_COLOR, container);
    snprintf((char *)score_node->text, size, "%u", stress);

    const char *level = prv_level_name(activity_stress_get_level(stress));
    GTextNodeText *level_node = health_util_create_text_node_with_text(
        pbl_i18n_get(level, base_layer), level_font, LEVEL_COLOR, container);
    level_node->node.offset.x += 5;
    level_node->node.offset.y =
        fonts_get_font_height(score_font) - fonts_get_font_height(level_font);
  } else {
    /// Shown instead of a stress score, which cannot be measured while moving
    const char *text =
        (stress == ACTIVITY_STRESS_MOVING) ? pbl_i18n_get("Moving", base_layer) : EM_DASH;
    health_util_create_text_node_with_text(text, fonts_get_system_font(FONT_KEY_GOTHIC_28_BOLD),
                                           TEXT_COLOR, container);
  }

  const int y =
      PBL_IF_RECT_ELSE(PBL_IF_BW_ELSE(85, 83), 86) + HEALTH_Y_OFFSET + HEALTH_Y_OFFSET / 6;
  graphics_text_node_draw(&container->node, ctx, &GRect(0, y, base_layer->bounds.size.w, 40),
                          nullptr, nullptr);
  graphics_text_node_destroy(&container->node);
}

static void prv_render_today(GContext *ctx, Layer *base_layer, HealthData *health_data) {
  /// Header above the stress of today, on the stress card
  const char *header = pbl_i18n_get("TODAY", base_layer);
#if PBL_DISPLAY_WIDTH >= 200
  char rest[HEALTH_WHOLE_AND_DECIMAL_LENGTH + 8];
  char high[sizeof(rest)];
  health_util_format_hours_and_minutes(
      rest, sizeof(rest),
      health_data_stress_get_minutes(health_data, ActivityStressLevel_Rest) * PBL_SEC_PER_MIN,
      base_layer);
  health_util_format_hours_and_minutes(
      high, sizeof(high),
      health_data_stress_get_minutes(health_data, ActivityStressLevel_High) * PBL_SEC_PER_MIN,
      base_layer);
  health_ui_render_split_text_box(ctx, base_layer, header, rest,
                                  pbl_i18n_get("AT REST", base_layer), high,
                                  pbl_i18n_get("HIGH", base_layer));
#else
  char value[24];
  const uint8_t average = health_data_stress_get_average(health_data);
  if (average <= ACTIVITY_STRESS_MAX) {
    /// Average stress of today
    snprintf(value, sizeof(value), pbl_i18n_get("AVERAGE %u", base_layer), average);
  } else {
    snprintf(value, sizeof(value), EM_DASH);
  }
  health_ui_render_text_box(ctx, base_layer, header, value);
#endif
}

static void prv_render_hrm_disabled(GContext *ctx, Layer *base_layer) {
  const int y = PBL_IF_RECT_ELSE(100, 109) + HEALTH_Y_OFFSET;
  graphics_context_set_text_color(ctx, TEXT_COLOR);
  graphics_draw_text(
      ctx, pbl_i18n_get("Enable heart rate monitoring in the mobile app", base_layer),
      fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD), GRect(0, y, base_layer->bounds.size.w, 52),
      GTextOverflowModeWordWrap, GTextAlignmentCenter, nullptr);
}

static void prv_base_layer_update_proc(Layer *base_layer, GContext *ctx) {
  HealthStressSummaryCardData *data = layer_get_data(base_layer);
  const bool enabled = activity_prefs_heart_rate_is_enabled();
  const uint8_t stress =
      enabled ? health_data_stress_get_current(data->health_data) : ACTIVITY_STRESS_NONE;

  prv_render_gauge(ctx, base_layer, stress);
  if (!enabled) {
    prv_render_hrm_disabled(ctx, base_layer);
    return;
  }
  prv_render_score(ctx, base_layer, stress);
  prv_render_today(ctx, base_layer, data->health_data);
}

static void prv_stress_detail_card_unload_callback(Window *window) {
  health_stress_detail_card_destroy(window);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// API Functions
//

Layer *health_stress_summary_card_create(HealthData *health_data) {
  Layer *base_layer = layer_create_with_data(GRectZero, sizeof(HealthStressSummaryCardData));
  HealthStressSummaryCardData *data = layer_get_data(base_layer);
  layer_set_update_proc(base_layer, prv_base_layer_update_proc);
  *data = (HealthStressSummaryCardData){
    .health_data = health_data,
  };
  return base_layer;
}

void health_stress_summary_card_select_click_handler(Layer *layer) {
  HealthStressSummaryCardData *data = layer_get_data(layer);
  Window *window = health_stress_detail_card_create(data->health_data);
  window_set_window_handlers(window, &(WindowHandlers){
                                       .unload = prv_stress_detail_card_unload_callback,
                                     });
  app_window_stack_push(window, true);
}

void health_stress_summary_card_destroy(Layer *base_layer) {
  pbl_i18n_free_all(base_layer);
  layer_destroy(base_layer);
}

GColor health_stress_summary_card_get_bg_color(Layer *layer) {
  return CARD_BACKGROUND_COLOR;
}

bool health_stress_summary_show_select_indicator(Layer *layer) {
  return true;
}
