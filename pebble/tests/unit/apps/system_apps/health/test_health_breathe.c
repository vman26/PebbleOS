/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "fake_pfs.h"
#include "test_health_app_includes.h"

#include <pbl/util/units.h>

#include <apps/normal/system/health/breathe_summary_card.h>
#include <apps/normal/system/health/breathe_window.h>
#include <apps/normal/system/health/data.h>
#include <pebble/applib/graphics/context.h>
#include <pebble/applib/graphics/framebuffer.h>

uint64_t pbl_uptime_ms(void) {
  return (pbl_uptime_ticks() * PBL_MSEC_PER_SEC) / PBL_TICK_HZ;
}

bool activity_prefs_heart_rate_is_enabled(void) {
  return true;
}

extern void prv_timer_cb(void *data);
extern void prv_up_click_handler(ClickRecognizerRef recognizer, void *context);
extern void prv_down_click_handler(ClickRecognizerRef recognizer, void *context);
extern void prv_select_click_handler(ClickRecognizerRef recognizer, void *context);

// Setup and Teardown
////////////////////////////////////

static GTextContext s_ctx;
static FrameBuffer s_fb;

GContext *graphics_context_get_current_context(void) {
  return &s_ctx.gcontext;
}

PBL_TEST_SETUP(health_breathe) {
  // Setup graphics context
  framebuffer_init(&s_fb, &(GSize){PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT});
  framebuffer_clear(&s_fb);
  graphics_text_context_init(&s_ctx, &s_fb, GContextInitializationMode_App);
  s_app_state_get_graphics_context = &s_ctx.gcontext;

  // Setup resources
  fake_spi_flash_init(0 /* offset */, 0x1000000 /* length */);
  fake_pfs_mount();
  pbl_fs_format("/");
  load_resource_fixture_in_flash(RESOURCES_FIXTURE_PATH, SYSTEM_RESOURCES_FIXTURE_NAME,
                                 false /* is_next */);
  resource_init();

  // Setup content indicator
  ContentIndicatorsBuffer *buffer = content_indicator_get_current_buffer();
  content_indicator_init_buffer(buffer);
}

PBL_TEST_TEARDOWN(health_breathe) {
}

// Helpers
//////////////////////

static void prv_create_card_and_render(HealthData *health_data) {
  Window window;
  window_init(&window, WINDOW_NAME("Health"));
  Layer *window_layer = window_get_root_layer(&window);
  Layer *card_layer = health_breathe_summary_card_create(health_data);
  layer_set_frame(card_layer, &window_layer->bounds);
  layer_add_child(window_layer, card_layer);
  window_set_background_color(&window, health_breathe_summary_card_get_bg_color(card_layer));
  window_set_on_screen(&window, true, true);
  window_render(&window, &s_ctx.gcontext);
}

// Tests
//////////////////////

static Window *prv_create_window(HealthData *health_data) {
  Window *window = health_breathe_window_create(health_data);
  window_set_on_screen(window, true, true);
  return window;
}

static void prv_advance_ms(Window *window, uint32_t ms) {
  fake_rtc_increment_ticks(((uint64_t)ms * PBL_TICK_HZ) / PBL_MSEC_PER_SEC);
  prv_timer_cb(window_get_user_data(window));
}

static bool prv_check_render(Window *window, const char *file) {
  window_render(window, &s_ctx.gcontext);
  return gbitmap_pbi_eq(&s_ctx.gcontext.dest_bitmap, file);
}

PBL_TEST(health_breathe, render_card) {
  prv_create_card_and_render(&(HealthData){});
  pbl_test_check(gbitmap_pbi_eq(&s_ctx.gcontext.dest_bitmap, TEST_PBI_FILE));
}

PBL_TEST(health_breathe, render_choosing) {
  pbl_test_check(prv_check_render(prv_create_window(&(HealthData){}), TEST_PBI_FILE));
}

PBL_TEST(health_breathe, render_choice_stops_at_end) {
  Window *window = prv_create_window(&(HealthData){});
  prv_down_click_handler(nullptr, window_get_user_data(window));
  prv_up_click_handler(nullptr, window_get_user_data(window));
  prv_up_click_handler(nullptr, window_get_user_data(window));
  prv_up_click_handler(nullptr, window_get_user_data(window));
  pbl_test_check(prv_check_render(window, TEST_PBI_FILE));
}

PBL_TEST(health_breathe, render_in) {
  Window *window = prv_create_window(&(HealthData){});
  prv_select_click_handler(nullptr, window_get_user_data(window));
  prv_advance_ms(window, 23500);
  pbl_test_check(prv_check_render(window, TEST_PBI_FILE));
}

PBL_TEST(health_breathe, render_out) {
  Window *window = prv_create_window(&(HealthData){});
  prv_select_click_handler(nullptr, window_get_user_data(window));
  prv_advance_ms(window, 8000);
  pbl_test_check(prv_check_render(window, TEST_PBI_FILE));
}

PBL_TEST(health_breathe, render_done) {
  Window *window = prv_create_window(&(HealthData){});
  prv_select_click_handler(nullptr, window_get_user_data(window));
  prv_advance_ms(window, 3 * PBL_SEC_PER_MIN * PBL_MSEC_PER_SEC);
  pbl_test_check(prv_check_render(window, TEST_PBI_FILE));
}

PBL_TEST(health_breathe, render_done_heart_rate) {
  pbl_realtime_set(1700000000);
  HealthData health_data = {
    .current_hr_bpm = 78,
    .hr_last_updated = pbl_realtime(),
  };
  Window *window = prv_create_window(&health_data);
  prv_select_click_handler(nullptr, window_get_user_data(window));
  health_data.current_hr_bpm = 71;
  prv_advance_ms(window, 3 * PBL_SEC_PER_MIN * PBL_MSEC_PER_SEC);
  health_data.hr_last_updated = pbl_realtime();
  pbl_test_check(prv_check_render(window, TEST_PBI_FILE));
}
