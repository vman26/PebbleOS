/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "fake_pfs.h"
#include "test_health_app_includes.h"

#include <apps/normal/system/health/data.h>
#include <apps/normal/system/health/detail_card.h>
#include <apps/normal/system/health/energy_detail_card.h>
#include <pebble/applib/graphics/context.h>
#include <pebble/applib/graphics/framebuffer.h>

// Setup and Teardown
////////////////////////////////////

static GTextContext s_ctx;
static FrameBuffer s_fb;

GContext *graphics_context_get_current_context(void) {
  return &s_ctx.gcontext;
}

PBL_TEST_SETUP(health_energy_detail_card) {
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

PBL_TEST_TEARDOWN(health_energy_detail_card) {
}

// Helpers
//////////////////////

static HealthDetailCard *prv_create_card_and_render(HealthData *health_data) {
  Window *window = health_energy_detail_card_create(health_data);
  window_set_on_screen(window, true, true);
  window_render(window, &s_ctx.gcontext);
  return (HealthDetailCard *)window;
}

static void prv_show_second_page(HealthDetailCard *card) {
  // Page down once, as the down button would
  scroll_layer_set_content_offset(&card->scroll_layer, GPoint(0, -PBL_DISPLAY_HEIGHT), false);
  window_render(&card->window, &s_ctx.gcontext);
}

static HealthData s_health_data;

// Asleep until 7:00, a run at 12:00; it is now 16:00
static void prv_fill_health_data(void) {
  s_health_data = (HealthData){
    .energy = {
      .level = 49 * ACTIVITY_ENERGY_UNITS_PER_POINT,
      .charged = 56 * ACTIVITY_ENERGY_UNITS_PER_POINT,
      .used =
          {
            [ActivityEnergyUse_Awake] = 20 * ACTIVITY_ENERGY_UNITS_PER_POINT,
            [ActivityEnergyUse_Activity] = 12 * ACTIVITY_ENERGY_UNITS_PER_POINT,
            [ActivityEnergyUse_Stress] = 9 * ACTIVITY_ENERGY_UNITS_PER_POINT,
          },
      .asleep_slots = (1 << 14) - 1,
      .woke_at = 90,
    },
  };
  uint8_t *history = s_health_data.energy.history;
  memset(history, ACTIVITY_ENERGY_SLOT_NONE, ACTIVITY_ENERGY_NUM_SLOTS);
  for (int i = 0; i < 32; i++) {
    if (i < 14) {
      history[i] = 38 + (i * 4);
    } else {
      history[i] = 90 - ((i - 14) * 3) / 2 - ((i >= 24) ? 12 : 0);
    }
  }
}

// Tests
//////////////////////

PBL_TEST(health_energy_detail_card, render_no_data) {
  s_health_data = (HealthData){};
  memset(s_health_data.energy.history, ACTIVITY_ENERGY_SLOT_NONE, ACTIVITY_ENERGY_NUM_SLOTS);
  prv_create_card_and_render(&s_health_data);
  pbl_test_check(gbitmap_pbi_eq(&s_ctx.gcontext.dest_bitmap, TEST_PBI_FILE));
}

PBL_TEST(health_energy_detail_card, render_day) {
  prv_fill_health_data();
  prv_create_card_and_render(&s_health_data);
  pbl_test_check(gbitmap_pbi_eq(&s_ctx.gcontext.dest_bitmap, TEST_PBI_FILE));
}

PBL_TEST(health_energy_detail_card, render_what_changed) {
  prv_fill_health_data();
  prv_show_second_page(prv_create_card_and_render(&s_health_data));
  pbl_test_check(gbitmap_pbi_eq(&s_ctx.gcontext.dest_bitmap, TEST_PBI_FILE));
}
