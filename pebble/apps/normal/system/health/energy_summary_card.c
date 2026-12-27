/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "energy_summary_card.h"

#include "energy_detail_card.h"
#include "ui.h"

#include <stdio.h>

#include <pbl/i18n/i18n.h>
#include <pbl/util/size.h>

#include <pebble/applib/graphics/fonts.h>
#include <pebble/applib/graphics/text.h>
#include <pebble/applib/platform.h>
#include <pebble/graphics/draw/gpath.h>

typedef struct HealthEnergySummaryCardData {
  HealthData *health_data;
} HealthEnergySummaryCardData;

#define CARD_BACKGROUND_COLOR PBL_IF_COLOR_ELSE(GColorWindsorTan, GColorWhite)
#define TEXT_COLOR            PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)
#define BATTERY_COLOR         TEXT_COLOR
#define BATTERY_EMPTY_COLOR   PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)
#define BATTERY_FILL_COLOR    PBL_IF_COLOR_ELSE(GColorChromeYellow, GColorLightGray)
#define BOLT_COLOR            GColorBlack

#if PBL_DISPLAY_HEIGHT > LEGACY_2X_DISP_ROWS
#define SCORE_FONT     FONT_KEY_LECO_32_BOLD_NUMBERS
#define BATTERY_W      (88)
#define BATTERY_H      (46)
#define BATTERY_BORDER (4)
#define BATTERY_CAP_W  (5)
#define BATTERY_CAP_H  (18)
#define BATTERY_RADIUS (5)
#else
#define SCORE_FONT     FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM
#define BATTERY_W      (66)
#define BATTERY_H      (36)
#define BATTERY_BORDER (3)
#define BATTERY_CAP_W  (4)
#define BATTERY_CAP_H  (14)
#define BATTERY_RADIUS (4)
#endif

//! Relative to the center of the battery, in 1/24 of its height
static const GPoint s_bolt_points[] = {{3, -9}, {-6, 2}, {-1, 2}, {-3, 9}, {6, -2}, {1, -2}};

static void prv_render_bolt(GContext *ctx, GPoint center) {
  GPoint points[PBL_ARRAY_SIZE(s_bolt_points)];
  for (size_t i = 0; i < PBL_ARRAY_SIZE(points); i++) {
    points[i] =
        GPoint((s_bolt_points[i].x * BATTERY_H) / 24, (s_bolt_points[i].y * BATTERY_H) / 24);
  }
  GPath path = {
    .num_points = PBL_ARRAY_SIZE(points),
    .points = points,
    .offset = center,
  };
#if PBL_BW
  // Keep it apart from the dithered fill
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_stroke_width(ctx, 3);
  gpath_draw_outline(ctx, &path);
#endif
  graphics_context_set_fill_color(ctx, BOLT_COLOR);
  gpath_draw_filled(ctx, &path);
}

static void prv_render_battery(GContext *ctx, Layer *base_layer, uint8_t score) {
  const int16_t y = PBL_IF_RECT_ELSE(40, 38) + HEALTH_Y_OFFSET;
  const GRect body =
      GRect((base_layer->bounds.size.w - BATTERY_W - BATTERY_CAP_W) / 2, y, BATTERY_W, BATTERY_H);
  const GRect cap = GRect(body.origin.x + body.size.w, y + (BATTERY_H - BATTERY_CAP_H) / 2,
                          BATTERY_CAP_W, BATTERY_CAP_H);
  graphics_context_set_fill_color(ctx, BATTERY_COLOR);
  graphics_fill_round_rect(ctx, &body, BATTERY_RADIUS, GCornersAll);
  graphics_fill_round_rect(ctx, &cap, 2, GCornersRight);

  GRect inside = grect_inset(body, GEdgeInsets(BATTERY_BORDER));
  graphics_context_set_fill_color(ctx, BATTERY_EMPTY_COLOR);
  graphics_fill_rect(ctx, &inside);
  inside.size.w = (inside.size.w * score) / ACTIVITY_ENERGY_MAX;
  graphics_context_set_fill_color(ctx, BATTERY_FILL_COLOR);
  graphics_fill_rect(ctx, &inside);

  prv_render_bolt(ctx, grect_center_point(&body));
}

static void prv_render_score(GContext *ctx, Layer *base_layer, uint8_t score) {
  char buffer[8];
  snprintf(buffer, sizeof(buffer), "%u", score);

  const int y =
      PBL_IF_RECT_ELSE(PBL_IF_BW_ELSE(82, 83), 84) + HEALTH_Y_OFFSET + HEALTH_Y_OFFSET / 6;
  graphics_context_set_text_color(ctx, TEXT_COLOR);
  graphics_draw_text(ctx, buffer, fonts_get_system_font(SCORE_FONT),
                     GRect(0, y, base_layer->bounds.size.w, 40), GTextOverflowModeFill,
                     GTextAlignmentCenter, nullptr);
}

static void prv_render_today(GContext *ctx, Layer *base_layer, HealthData *health_data) {
  char charged[8];
  char used[8];
  snprintf(charged, sizeof(charged), "+%d", (int)health_data_energy_get_charged(health_data));
  snprintf(used, sizeof(used), "-%d", (int)health_data_energy_get_used(health_data));

  /// Header above what was charged and used today, on the energy card
  const char *header = pbl_i18n_get("TODAY", base_layer);
#if PBL_DISPLAY_WIDTH >= 200
  health_ui_render_split_text_box(ctx, base_layer, header, charged,
                                  pbl_i18n_get("CHARGED", base_layer), used,
                                  pbl_i18n_get("USED", base_layer));
#else
  char value[20];
  snprintf(value, sizeof(value), "%s   %s", charged, used);
  health_ui_render_text_box(ctx, base_layer, header, value);
#endif
}

static void prv_base_layer_update_proc(Layer *base_layer, GContext *ctx) {
  HealthEnergySummaryCardData *data = layer_get_data(base_layer);
  const uint8_t score = health_data_energy_get_score(data->health_data);

  prv_render_battery(ctx, base_layer, score);
  prv_render_score(ctx, base_layer, score);
  prv_render_today(ctx, base_layer, data->health_data);
}

static void prv_energy_detail_card_unload_callback(Window *window) {
  health_energy_detail_card_destroy(window);
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// API Functions
//

Layer *health_energy_summary_card_create(HealthData *health_data) {
  Layer *base_layer = layer_create_with_data(GRectZero, sizeof(HealthEnergySummaryCardData));
  HealthEnergySummaryCardData *data = layer_get_data(base_layer);
  layer_set_update_proc(base_layer, prv_base_layer_update_proc);
  *data = (HealthEnergySummaryCardData){
    .health_data = health_data,
  };
  return base_layer;
}

void health_energy_summary_card_select_click_handler(Layer *layer) {
  HealthEnergySummaryCardData *data = layer_get_data(layer);
  Window *window = health_energy_detail_card_create(data->health_data);
  window_set_window_handlers(window, &(WindowHandlers){
                                       .unload = prv_energy_detail_card_unload_callback,
                                     });
  app_window_stack_push(window, true);
}

void health_energy_summary_card_destroy(Layer *base_layer) {
  pbl_i18n_free_all(base_layer);
  layer_destroy(base_layer);
}

GColor health_energy_summary_card_get_bg_color(Layer *layer) {
  return CARD_BACKGROUND_COLOR;
}

bool health_energy_summary_show_select_indicator(Layer *layer) {
  return true;
}
