/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "breathe_summary_card.h"

#include "breathe_window.h"
#include "ui.h"

#include <pbl/i18n/i18n.h>

#include <pebble/applib/graphics/fonts.h>
#include <pebble/applib/graphics/graphics.h>
#include <pebble/applib/graphics/text.h>
#include <pebble/applib/platform.h>

typedef struct HealthBreatheSummaryCardData {
  HealthData *health_data;
} HealthBreatheSummaryCardData;

#define TEXT_COLOR PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)
#define ICON_COLOR PBL_IF_COLOR_ELSE(GColorTiffanyBlue, GColorBlack)

#if PBL_DISPLAY_HEIGHT > LEGACY_2X_DISP_ROWS
#define TITLE_FONT      FONT_KEY_GOTHIC_28_BOLD
#define ICON_RADIUS     (34)
#define ICON_BORDER     (8)
#define WIND_THICKNESS  (3)
#define WIND_LINE_SPACE (9)
#else
#define TITLE_FONT      FONT_KEY_GOTHIC_24_BOLD
#define ICON_RADIUS     (26)
#define ICON_BORDER     (6)
#define WIND_THICKNESS  (2)
#define WIND_LINE_SPACE (7)
#endif

//! An octagon around three lines of wind
static void prv_render_icon(GContext *ctx, Layer *base_layer) {
  const GPoint center = GPoint(base_layer->bounds.size.w / 2,
                               PBL_IF_RECT_ELSE(PBL_IF_BW_ELSE(57, 54), 56) + HEALTH_Y_OFFSET);
  health_breathe_draw_octagon(ctx, center, ICON_RADIUS, ICON_COLOR, GColorClear);
  health_breathe_draw_octagon(ctx, center, ICON_RADIUS - ICON_BORDER, HEALTH_BREATHE_BG_COLOR,
                              GColorClear);

  static const struct {
    int8_t start;
    int8_t end;
  } s_wind_lines[] = {{-12, 6}, {-12, 13}, {-12, 2}};
  graphics_context_set_stroke_color(ctx, TEXT_COLOR);
  graphics_context_set_stroke_width(ctx, WIND_THICKNESS);
  for (int i = 0; i < 3; i++) {
    const int16_t y = center.y + ((i - 1) * WIND_LINE_SPACE);
    graphics_draw_line(ctx, GPoint(center.x + (s_wind_lines[i].start * ICON_RADIUS) / 34, y),
                       GPoint(center.x + (s_wind_lines[i].end * ICON_RADIUS) / 34, y));
  }
  graphics_context_set_stroke_width(ctx, 1);
}

static void prv_base_layer_update_proc(Layer *base_layer, GContext *ctx) {
  prv_render_icon(ctx, base_layer);

  const int y = PBL_IF_RECT_ELSE(PBL_IF_BW_ELSE(85, 83), 86) + HEALTH_Y_OFFSET;
  graphics_context_set_text_color(ctx, TEXT_COLOR);
  /// Title of the breathing exercise
  graphics_draw_text(ctx, pbl_i18n_get("Breathe", base_layer), fonts_get_system_font(TITLE_FONT),
                     GRect(0, y, base_layer->bounds.size.w, 40), GTextOverflowModeFill,
                     GTextAlignmentCenter, nullptr);

  /// Header above how long the breathing exercise takes
  health_ui_render_text_box(ctx, base_layer, pbl_i18n_get("CALM DOWN IN", base_layer),
                            pbl_i18n_get("1, 3 OR 5 MIN", base_layer));
}

////////////////////////////////////////////////////////////////////////////////////////////////////
// API Functions
//

Layer *health_breathe_summary_card_create(HealthData *health_data) {
  Layer *base_layer = layer_create_with_data(GRectZero, sizeof(HealthBreatheSummaryCardData));
  HealthBreatheSummaryCardData *data = layer_get_data(base_layer);
  layer_set_update_proc(base_layer, prv_base_layer_update_proc);
  *data = (HealthBreatheSummaryCardData){
    .health_data = health_data,
  };
  return base_layer;
}

void health_breathe_summary_card_select_click_handler(Layer *layer) {
  HealthBreatheSummaryCardData *data = layer_get_data(layer);
  app_window_stack_push(health_breathe_window_create(data->health_data), true /* animated */);
}

void health_breathe_summary_card_destroy(Layer *base_layer) {
  pbl_i18n_free_all(base_layer);
  layer_destroy(base_layer);
}

GColor health_breathe_summary_card_get_bg_color(Layer *layer) {
  return HEALTH_BREATHE_BG_COLOR;
}

bool health_breathe_summary_show_select_indicator(Layer *layer) {
  return true;
}
