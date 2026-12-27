/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "energy_detail_card.h"

#include "day_chart.h"
#include "detail_card.h"

#include <stdio.h>
#include <string.h>

#include <pbl/i18n/i18n.h>
#include <pbl/util/math.h>

#include <pebble/applib/app_malloc.h>
#include <pebble/applib/platform.h>
#include <pebble/services/activity/activity_private.h>

typedef struct HealthEnergyDetailCard {
  int16_t num_headings;
  HealthDetailHeading headings[MAX_NUM_HEADINGS];
  char charged[8];
  char used[8];

  int16_t num_subtitles;
  HealthDetailSubtitle subtitles[MAX_NUM_SUBTITLES];
  char woke_at[32];

  int16_t num_zones;
  HealthDetailZone zones[MAX_NUM_ZONES];

  HealthDayChart chart;
} HealthEnergyDetailCardData;

#define BG_COLOR     PBL_IF_COLOR_ELSE(GColorWindsorTan, GColorWhite)
#define ASLEEP_COLOR PBL_IF_COLOR_ELSE(GColorYellow, GColorBlack)
#define AWAKE_COLOR  PBL_IF_COLOR_ELSE(GColorChromeYellow, GColorDarkGray)

#define CHART_HEIGHT ((PBL_DISPLAY_HEIGHT * 2) / 5)
//! Keeps the bars of a quiet day short
#define MIN_MAX_PROGRESS (40)

static_assert(HEALTH_DAY_CHART_NUM_BARS == ACTIVITY_ENERGY_NUM_SLOTS);
static_assert(HEALTH_DAY_CHART_NONE == ACTIVITY_ENERGY_SLOT_NONE);

static void prv_draw_chart(GContext *ctx, const GRect *bounds, void *context) {
  HealthEnergyDetailCardData *card_data = context;
  health_day_chart_draw(ctx, bounds, &card_data->chart);
}

static void prv_init_chart(HealthDayChart *chart, const ActivityEnergy *energy) {
  chart->bg_color = BG_COLOR;
  memcpy(chart->values, energy->history, sizeof(chart->values));
  for (int i = 0; i < HEALTH_DAY_CHART_NUM_BARS; i++) {
    chart->colors[i] = ((energy->asleep_slots >> i) & 1) ? ASLEEP_COLOR : AWAKE_COLOR;
  }
}

static void prv_add_zone(HealthEnergyDetailCardData *card_data, const char *label, char sign,
                         int32_t points, GColor color) {
  HealthDetailZone *zone = &card_data->zones[card_data->num_zones++];
  *zone = (HealthDetailZone){
    .label = app_zalloc_check(HEALTH_DETAIL_ZONE_TEXT_SIZE),
    .value = app_zalloc_check(HEALTH_DETAIL_ZONE_TEXT_SIZE),
    .progress = points,
    .fill_color = color,
  };
  strncpy(zone->label, pbl_i18n_get(label, card_data), HEALTH_DETAIL_ZONE_TEXT_SIZE - 1);
  snprintf(zone->value, HEALTH_DETAIL_ZONE_TEXT_SIZE, "%c%d", sign, (int)points);
}

Window *health_energy_detail_card_create(HealthData *health_data) {
  HealthEnergyDetailCardData *card_data = app_zalloc_check(sizeof(HealthEnergyDetailCardData));

  const ActivityEnergy *energy = &health_data->energy;
  prv_init_chart(&card_data->chart, energy);

  const int32_t charged = health_data_energy_get_charged(health_data);
  snprintf(card_data->charged, sizeof(card_data->charged), "+%d", (int)charged);
  snprintf(card_data->used, sizeof(card_data->used), "-%d",
           (int)health_data_energy_get_used(health_data));
  card_data->headings[card_data->num_headings++] = (HealthDetailHeading){
    .primary_label = (char *)pbl_i18n_get("CHARGED", card_data),
    .primary_value = card_data->charged,
    .secondary_label = (char *)pbl_i18n_get("USED", card_data),
    .secondary_value = card_data->used,
    // One block with the chart
    .fill_color = BG_COLOR,
    .outline_color = GColorClear,
  };

  if (energy->woke_at) {
    HealthDetailSubtitle *subtitle = &card_data->subtitles[card_data->num_subtitles++];
    *subtitle = (HealthDetailSubtitle){
      .label = card_data->woke_at,
      .fill_color = PBL_IF_COLOR_ELSE(GColorYellow, GColorBlack),
      .outline_color = GColorClear,
    };
    /// The energy score at the end of last night's sleep, e.g. "WOKE UP AT 90"
    snprintf(card_data->woke_at, sizeof(card_data->woke_at),
             pbl_i18n_get("WOKE UP AT %u", card_data), energy->woke_at);
  }

  /// What sleep did to the energy score today
  prv_add_zone(card_data, pbl_i18n_noop("Sleep"), '+', charged, ASLEEP_COLOR);
  /// What being awake did to the energy score today
  prv_add_zone(card_data, pbl_i18n_noop("Being awake"), '-',
               health_data_energy_get_used_by(health_data, ActivityEnergyUse_Awake), AWAKE_COLOR);
  /// What activity did to the energy score today
  prv_add_zone(card_data, pbl_i18n_noop("Activity"), '-',
               health_data_energy_get_used_by(health_data, ActivityEnergyUse_Activity),
               AWAKE_COLOR);
  // Stress takes a heart rate
  if (activity_is_hrm_present()) {
    /// What stress did to the energy score today
    prv_add_zone(card_data, pbl_i18n_noop("Stress"), '-',
                 health_data_energy_get_used_by(health_data, ActivityEnergyUse_Stress),
                 AWAKE_COLOR);
  }

  int32_t max_progress = MIN_MAX_PROGRESS;
  for (int i = 0; i < card_data->num_zones; i++) {
    max_progress = PBL_MAX(max_progress, card_data->zones[i].progress);
  }

  const HealthDetailChart chart = {
    .height = CHART_HEIGHT,
    .bg_color = BG_COLOR,
    .draw = prv_draw_chart,
    .context = card_data,
  };
  const HealthDetailCardConfig config = {
    .bg_color = BG_COLOR,
    .num_headings = card_data->num_headings,
    .headings = card_data->headings,
    .num_subtitles = card_data->num_subtitles,
    .subtitles = card_data->subtitles,
    .weekly_max = max_progress,
    .num_zones = card_data->num_zones,
    .zones = card_data->zones,
    .chart = &chart,
    .data = card_data,
  };
  return (Window *)health_detail_card_create(&config);
}

void health_energy_detail_card_destroy(Window *window) {
  HealthDetailCard *card = (HealthDetailCard *)window;
  HealthEnergyDetailCardData *card_data = card->data;
  health_detail_card_free_zones(card_data->zones, card_data->num_zones);
  pbl_i18n_free_all(card_data);
  app_free(card_data);
  health_detail_card_destroy(card);
}
