/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "breathe_window.h"

#include "ui.h"

#include <stdio.h>

#include <pbl/i18n/i18n.h>
#include <pbl/kernel/time.h>
#include <pbl/util/math.h>
#include <pbl/util/size.h>
#include <pbl/util/testing.h>
#include <pbl/util/units.h>

#include <pebble/applib/app_malloc.h>
#include <pebble/applib/app_timer.h>
#include <pebble/applib/graphics/fonts.h>
#include <pebble/applib/graphics/graphics.h>
#include <pebble/applib/graphics/text.h>
#include <pebble/applib/platform.h>
#include <pebble/applib/ui/vibes.h>
#include <pebble/graphics/draw/gpath.h>

// Breathing out longer than in is what calms down
#define IN_SEC    (4)
#define OUT_SEC   (6)
#define CYCLE_SEC (IN_SEC + OUT_SEC)

#define FRAME_MS (100)
//! A heart rate reading older than this says nothing about now
#define MAX_HR_AGE_SEC (30)

#define TEXT_COLOR    PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)
#define OUTLINE_COLOR PBL_IF_COLOR_ELSE(GColorTiffanyBlue, GColorBlack)
#define IN_COLOR      PBL_IF_COLOR_ELSE(GColorElectricBlue, GColorBlack)
#define OUT_COLOR     PBL_IF_COLOR_ELSE(GColorCeleste, GColorBlack)
#define COUNT_COLOR   PBL_IF_COLOR_ELSE(GColorBlack, GColorWhite)
#define CHOICE_COLOR  PBL_IF_COLOR_ELSE(GColorTiffanyBlue, GColorWhite)
#define CHOSEN_COLOR  PBL_IF_COLOR_ELSE(GColorYellow, GColorBlack)

#if PBL_DISPLAY_HEIGHT > LEGACY_2X_DISP_ROWS
#define TEXT_FONT       FONT_KEY_GOTHIC_24_BOLD
#define TITLE_FONT      FONT_KEY_GOTHIC_28_BOLD
#define COUNT_FONT      FONT_KEY_LECO_32_BOLD_NUMBERS
#define RADIUS          PBL_IF_RECT_ELSE(76, 78)
#define CENTER_Y        PBL_IF_RECT_ELSE(110, 124)
#define TEXT_H          (30)
#define TIME_Y          PBL_IF_RECT_ELSE(2, 12)
#define PHASE_Y         PBL_IF_RECT_ELSE(188, 204)
#define CHOICE_SIZE     (44)
#define CHOICE_GAP      (6)
#define CHOICE_TEXT_DY  (2)
#define CHECK_THICKNESS (7)
#else
#define TEXT_FONT       FONT_KEY_GOTHIC_18_BOLD
#define TITLE_FONT      FONT_KEY_GOTHIC_24_BOLD
#define COUNT_FONT      FONT_KEY_LECO_26_BOLD_NUMBERS_AM_PM
#define RADIUS          (56)
#define CENTER_Y        (81)
#define TEXT_H          (22)
#define TIME_Y          (0)
#define PHASE_Y         (140)
#define CHOICE_SIZE     (34)
#define CHOICE_GAP      (5)
#define CHOICE_TEXT_DY  (1)
#define CHECK_THICKNESS (5)
#endif
#define MIN_RADIUS ((RADIUS * 2) / 5)

static const uint8_t s_minute_choices[] = {1, 3, 5};
#define DEFAULT_CHOICE 1

typedef enum BreatheState {
  BreatheState_Choosing,
  BreatheState_Breathing,
  BreatheState_Done,
} BreatheState;

typedef struct HealthBreatheWindow {
  Window window;
  HealthData *health_data;
  AppTimer *timer;
  uint64_t start_ms;
  BreatheState state;
  uint8_t choice;
  bool breathing_in;
  uint8_t bpm_before;
  uint8_t bpm_after;
} HealthBreatheWindow;

void health_breathe_draw_octagon(GContext *ctx, GPoint center, int16_t radius, GColor fill_color,
                                 GColor outline_color) {
  const int16_t far = (radius * 92) / 100;
  const int16_t near = (radius * 38) / 100;
  GPoint points[] = {{-near, -far}, {near, -far}, {far, -near}, {far, near},
                     {near, far},   {-near, far}, {-far, near}, {-far, -near}};
  GPath path = {
    .num_points = PBL_ARRAY_SIZE(points),
    .points = points,
    .offset = center,
  };
  if (!gcolor_equal(fill_color, GColorClear)) {
    graphics_context_set_fill_color(ctx, fill_color);
    gpath_draw_filled(ctx, &path);
  }
  if (!gcolor_equal(outline_color, GColorClear)) {
    graphics_context_set_stroke_color(ctx, outline_color);
    graphics_context_set_stroke_width(ctx, 3);
    gpath_draw_outline(ctx, &path);
    graphics_context_set_stroke_width(ctx, 1);
  }
}

static void prv_draw_text(GContext *ctx, const Layer *layer, const char *text, const char *font_key,
                          int16_t y, GColor color) {
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, text, fonts_get_system_font(font_key),
                     GRect(0, y, layer->bounds.size.w, TEXT_H + 10), GTextOverflowModeFill,
                     GTextAlignmentCenter, nullptr);
}

static uint32_t prv_elapsed_ms(const HealthBreatheWindow *breathe) {
  return pbl_uptime_ms() - breathe->start_ms;
}

static uint32_t prv_duration_ms(const HealthBreatheWindow *breathe) {
  return s_minute_choices[breathe->choice] * PBL_SEC_PER_MIN * PBL_MSEC_PER_SEC;
}

static uint8_t prv_current_bpm(HealthBreatheWindow *breathe) {
  const time_t updated = health_data_hr_get_last_updated_timestamp(breathe->health_data);
  if (!activity_prefs_heart_rate_is_enabled() || updated == 0 ||
      (pbl_realtime() - updated) > MAX_HR_AGE_SEC) {
    return 0;
  }
  return health_data_hr_get_current_bpm(breathe->health_data);
}

// Drawing
///////////

static void prv_draw_choosing(GContext *ctx, const Layer *layer, HealthBreatheWindow *breathe) {
  const int16_t center_y = layer->bounds.size.h / 2;
  prv_draw_text(ctx, layer, pbl_i18n_get("Breathe", breathe), TITLE_FONT,
                center_y - (CHOICE_SIZE / 2) - TEXT_H - 14, TEXT_COLOR);

  const int num_choices = PBL_ARRAY_SIZE(s_minute_choices);
  const int16_t width = (num_choices * CHOICE_SIZE) + ((num_choices - 1) * CHOICE_GAP);
  GRect box = GRect((layer->bounds.size.w - width) / 2, center_y - (CHOICE_SIZE / 2), CHOICE_SIZE,
                    CHOICE_SIZE);
  for (int i = 0; i < num_choices; i++) {
    const bool chosen = (i == breathe->choice);
    const GColor box_color = chosen ? CHOSEN_COLOR : CHOICE_COLOR;
    graphics_context_set_fill_color(ctx, box_color);
    graphics_fill_round_rect(ctx, &box, 4, GCornersAll);
#if PBL_BW
    graphics_context_set_stroke_color(ctx, GColorBlack);
    graphics_draw_round_rect(ctx, &box, 4);
#endif

    char text[4];
    snprintf(text, sizeof(text), "%u", s_minute_choices[i]);
    GRect text_rect = box;
    text_rect.origin.y += CHOICE_TEXT_DY;
    graphics_context_set_text_color(ctx,
                                    PBL_IF_COLOR_ELSE(GColorBlack, gcolor_legible_over(box_color)));
    graphics_draw_text(ctx, text, fonts_get_system_font(TITLE_FONT), text_rect,
                       GTextOverflowModeFill, GTextAlignmentCenter, nullptr);
    box.origin.x += CHOICE_SIZE + CHOICE_GAP;
  }

  /// Below the choice of 1, 3 or 5 minutes for the breathing exercise
  prv_draw_text(ctx, layer, pbl_i18n_get("MINUTES", breathe), FONT_KEY_GOTHIC_18_BOLD,
                center_y + (CHOICE_SIZE / 2) + 4, TEXT_COLOR);
}

static void prv_draw_breathing(GContext *ctx, const Layer *layer, HealthBreatheWindow *breathe) {
  const uint32_t duration_ms = prv_duration_ms(breathe);
  const uint32_t elapsed_ms = PBL_MIN(prv_elapsed_ms(breathe), duration_ms - 1);
  const uint32_t cycle_ms = elapsed_ms % (CYCLE_SEC * PBL_MSEC_PER_SEC);
  const uint32_t in_ms = IN_SEC * PBL_MSEC_PER_SEC;
  const bool in = (cycle_ms < in_ms);
  const uint32_t phase_ms = in ? cycle_ms : (cycle_ms - in_ms);

  const uint32_t left_sec = PBL_DIV_ROUND_UP(duration_ms - elapsed_ms, PBL_MSEC_PER_SEC);
  char time_left[16];
  snprintf(time_left, sizeof(time_left), "%u:%02u", (unsigned)(left_sec / PBL_SEC_PER_MIN),
           (unsigned)(left_sec % PBL_SEC_PER_MIN));
  prv_draw_text(ctx, layer, time_left, FONT_KEY_GOTHIC_18_BOLD, TIME_Y, TEXT_COLOR);

  const GPoint center = GPoint(layer->bounds.size.w / 2, CENTER_Y);
  const int16_t range = RADIUS - MIN_RADIUS - 4;
  const int16_t grown = in ? ((range * (int32_t)phase_ms) / (int32_t)in_ms)
                           : (range - ((range * (int32_t)phase_ms) / (OUT_SEC * PBL_MSEC_PER_SEC)));
  health_breathe_draw_octagon(ctx, center, RADIUS, GColorClear, OUTLINE_COLOR);
  health_breathe_draw_octagon(ctx, center, MIN_RADIUS + grown, in ? IN_COLOR : OUT_COLOR,
                              GColorClear);

  char count[4];
  snprintf(count, sizeof(count), "%u", (unsigned)(phase_ms / PBL_MSEC_PER_SEC) + 1);
  const int16_t count_h = fonts_get_font_height(fonts_get_system_font(COUNT_FONT));
  prv_draw_text(ctx, layer, count, COUNT_FONT, center.y - (count_h / 2) - 3, COUNT_COLOR);

  prv_draw_text(ctx, layer,
                in ? pbl_i18n_get("Breathe in", breathe) : pbl_i18n_get("Breathe out", breathe),
                TEXT_FONT, PHASE_Y, TEXT_COLOR);
}

static void prv_draw_done(GContext *ctx, Layer *layer, HealthBreatheWindow *breathe) {
  const GPoint center =
      GPoint(layer->bounds.size.w / 2, PBL_IF_RECT_ELSE(48, 46) + HEALTH_Y_OFFSET);
  const int16_t radius = (RADIUS * 9) / 20;
  health_breathe_draw_octagon(ctx, center, radius, IN_COLOR, GColorClear);
  graphics_context_set_stroke_color(ctx, COUNT_COLOR);
  graphics_context_set_stroke_width(ctx, CHECK_THICKNESS);
  const GPoint corner = GPoint(center.x - (radius / 8), center.y + (radius / 3));
  graphics_draw_line(ctx, GPoint(center.x - (radius * 9) / 20, center.y), corner);
  graphics_draw_line(ctx, corner, GPoint(center.x + (radius * 9) / 20, center.y - (radius / 3)));
  graphics_context_set_stroke_width(ctx, 1);

  prv_draw_text(ctx, layer, pbl_i18n_get("Well done", breathe), TITLE_FONT,
                PBL_IF_RECT_ELSE(PBL_IF_BW_ELSE(80, 83), 84) + HEALTH_Y_OFFSET, TEXT_COLOR);

  if (breathe->bpm_before && breathe->bpm_after) {
    /// Header above the heart rate before and after the breathing exercise
    const char *header = pbl_i18n_get("HEART RATE", breathe);
    char before[8];
    char after[8];
    snprintf(before, sizeof(before), "%u", breathe->bpm_before);
    snprintf(after, sizeof(after), "%u", breathe->bpm_after);
#if PBL_DISPLAY_WIDTH >= 200
    health_ui_render_split_text_box(ctx, layer, header, before, pbl_i18n_get("BEFORE", breathe),
                                    after, pbl_i18n_get("AFTER", breathe));
#else
    char value[20];
    snprintf(value, sizeof(value), "%s - %s", before, after);
    health_ui_render_text_box(ctx, layer, header, value);
#endif
    return;
  }

  char value[16];
  /// Minutes spent on the breathing exercise
  snprintf(value, sizeof(value), pbl_i18n_get("%u MIN", breathe),
           s_minute_choices[breathe->choice]);
  /// Header above the minutes spent on the breathing exercise
  health_ui_render_text_box(ctx, layer, pbl_i18n_get("BREATHED", breathe), value);
}

static void prv_update_proc(Layer *layer, GContext *ctx) {
  HealthBreatheWindow *breathe = window_get_user_data(layer_get_window(layer));
  graphics_context_set_fill_color(ctx, HEALTH_BREATHE_BG_COLOR);
  graphics_fill_rect(ctx, &layer->bounds);
  switch (breathe->state) {
    case BreatheState_Choosing:
      prv_draw_choosing(ctx, layer, breathe);
      break;
    case BreatheState_Breathing:
      prv_draw_breathing(ctx, layer, breathe);
      break;
    case BreatheState_Done:
      prv_draw_done(ctx, layer, breathe);
      break;
  }
}

// Exercise
///////////

//! One tap to breathe in, two to breathe out, to follow it with the eyes closed
static void prv_vibrate(bool in) {
  static const uint32_t s_in[] = {60};
  static const uint32_t s_out[] = {40, 90, 40};
  vibes_enqueue_custom_pattern(
      in ? (VibePattern){.durations = s_in, .num_segments = PBL_ARRAY_SIZE(s_in)}
         : (VibePattern){.durations = s_out, .num_segments = PBL_ARRAY_SIZE(s_out)});
}

PBL_T_STATIC void prv_timer_cb(void *data) {
  HealthBreatheWindow *breathe = data;
  breathe->timer = nullptr;
  layer_mark_dirty(window_get_root_layer(&breathe->window));

  const uint32_t elapsed_ms = prv_elapsed_ms(breathe);
  if (elapsed_ms >= prv_duration_ms(breathe)) {
    breathe->state = BreatheState_Done;
    breathe->bpm_after = prv_current_bpm(breathe);
    vibes_long_pulse();
    return;
  }

  // The sensor may need a moment for a first reading
  if (breathe->bpm_before == 0 && elapsed_ms < (MAX_HR_AGE_SEC * PBL_MSEC_PER_SEC)) {
    breathe->bpm_before = prv_current_bpm(breathe);
  }

  const bool in = (elapsed_ms % (CYCLE_SEC * PBL_MSEC_PER_SEC)) < (IN_SEC * PBL_MSEC_PER_SEC);
  if (in != breathe->breathing_in) {
    breathe->breathing_in = in;
    prv_vibrate(in);
  }
  breathe->timer = app_timer_register(FRAME_MS, prv_timer_cb, breathe);
}

static void prv_choose(HealthBreatheWindow *breathe, int step) {
  if (breathe->state != BreatheState_Choosing) {
    return;
  }
  breathe->choice = PBL_CLAMP(breathe->choice + step, 0, (int)PBL_ARRAY_SIZE(s_minute_choices) - 1);
  layer_mark_dirty(window_get_root_layer(&breathe->window));
}

PBL_T_STATIC void prv_up_click_handler(ClickRecognizerRef recognizer, void *context) {
  prv_choose(context, 1);
}

PBL_T_STATIC void prv_down_click_handler(ClickRecognizerRef recognizer, void *context) {
  prv_choose(context, -1);
}

PBL_T_STATIC void prv_select_click_handler(ClickRecognizerRef recognizer, void *context) {
  HealthBreatheWindow *breathe = context;
  if (breathe->state == BreatheState_Choosing) {
    breathe->state = BreatheState_Breathing;
    breathe->start_ms = pbl_uptime_ms();
    prv_timer_cb(breathe);
  } else if (breathe->state == BreatheState_Done) {
    app_window_stack_remove(&breathe->window, true /* animated */);
  }
}

static void prv_click_config_provider(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, prv_up_click_handler);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_click_handler);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_down_click_handler);
}

static void prv_window_unload(Window *window) {
  HealthBreatheWindow *breathe = window_get_user_data(window);
  if (breathe->timer) {
    app_timer_cancel(breathe->timer);
  }
  pbl_i18n_free_all(breathe);
  window_deinit(window);
  app_free(breathe);
}

Window *health_breathe_window_create(HealthData *health_data) {
  HealthBreatheWindow *breathe = app_zalloc_check(sizeof(HealthBreatheWindow));
  breathe->health_data = health_data;
  breathe->choice = DEFAULT_CHOICE;

  Window *window = &breathe->window;
  window_init(window, "Health Breathe");
  window_set_user_data(window, breathe);
  window_set_background_color(window, HEALTH_BREATHE_BG_COLOR);
  window_set_window_handlers(window, &(WindowHandlers){.unload = prv_window_unload});
  window_set_click_config_provider_with_context(window, prv_click_config_provider, breathe);
  layer_set_update_proc(window_get_root_layer(window), prv_update_proc);
  return window;
}
