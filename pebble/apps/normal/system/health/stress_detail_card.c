/* SPDX-FileCopyrightText: 2026 Core Devices LLC */
/* SPDX-License-Identifier: Apache-2.0 */

#include "stress_detail_card.h"

#include "day_chart.h"
#include "detail_card.h"

#include <stdio.h>
#include <string.h>

#include <pbl/i18n/i18n.h>
#include <pbl/util/math.h>
#include <pbl/util/units.h>

#include <pebble/applib/app_malloc.h>
#include <pebble/applib/platform.h>
#include <pebble/graphics/fonts/codepoint.h>
#include <pebble/services/activity/health_util.h>

typedef struct HealthStressDetailCard {
  int16_t num_headings;
  HealthDetailHeading headings[MAX_NUM_HEADINGS];
  char average[8];
  char highest[8];

  int16_t num_subtitles;
  HealthDetailSubtitle subtitles[MAX_NUM_SUBTITLES];
  char moving[32];

  int16_t num_zones;
  HealthDetailZone zones[MAX_NUM_ZONES];

  HealthDayChart chart;
} HealthStressDetailCardData;

#define BG_COLOR     PBL_IF_COLOR_ELSE(GColorJazzberryJam, GColorWhite)
#define STRESS_COLOR PBL_IF_COLOR_ELSE(GColorMelon, GColorDarkGray)
#define HIGH_COLOR   PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)
#define MOVING_COLOR PBL_IF_COLOR_ELSE(GColorYellow, GColorBlack)

#define CHART_HEIGHT ((PBL_DISPLAY_HEIGHT * 2) / 5)
//! Marks the time spent moving at the foot of the chart
#define MOVING_VALUE (3)
//! Keeps the bars short early in the day
#define MIN_MAX_PROGRESS (PBL_SEC_PER_HOUR)

static_assert(HEALTH_DAY_CHART_NUM_BARS == ACTIVITY_STRESS_NUM_SLOTS);

static void prv_draw_chart(GContext *ctx, const GRect *bounds, void *context) {
  HealthStressDetailCardData *card_data = context;
  health_day_chart_draw(ctx, bounds, &card_data->chart);
}

static void prv_init_chart(HealthDayChart *chart, const ActivityStress *stress) {
  chart->bg_color = BG_COLOR;
  chart->bar_gap = 1;
  for (int i = 0; i < HEALTH_DAY_CHART_NUM_BARS; i++) {
    const uint8_t value = stress->history[i];
    if (value == ACTIVITY_STRESS_NONE) {
      chart->values[i] = HEALTH_DAY_CHART_NONE;
    } else if (value == ACTIVITY_STRESS_MOVING) {
      chart->values[i] = MOVING_VALUE;
      chart->colors[i] = MOVING_COLOR;
    } else {
      chart->values[i] = value;
      chart->colors[i] = (activity_stress_get_level(value) == ActivityStressLevel_High)
                             ? HIGH_COLOR
                             : STRESS_COLOR;
    }
  }
}

static void prv_format_score(char *buffer, size_t size, uint8_t score, bool valid) {
  if (valid) {
    snprintf(buffer, size, "%u", score);
  } else {
    strncpy(buffer, EN_DASH, size);
  }
}

static void prv_add_zone(HealthStressDetailCardData *card_data, const char *label, int32_t minutes,
                         GColor color) {
  HealthDetailZone *zone = &card_data->zones[card_data->num_zones++];
  *zone = (HealthDetailZone){
    .label = app_zalloc_check(HEALTH_DETAIL_ZONE_TEXT_SIZE),
    .value = app_zalloc_check(HEALTH_DETAIL_ZONE_TEXT_SIZE),
    .progress = minutes * PBL_SEC_PER_MIN,
    .fill_color = color,
  };
  strncpy(zone->label, pbl_i18n_get(label, card_data), HEALTH_DETAIL_ZONE_TEXT_SIZE - 1);
  health_util_format_hours_and_minutes(zone->value, HEALTH_DETAIL_ZONE_TEXT_SIZE, zone->progress,
                                       card_data);
}

Window *health_stress_detail_card_create(HealthData *health_data) {
  HealthStressDetailCardData *card_data = app_zalloc_check(sizeof(HealthStressDetailCardData));

  const ActivityStress *stress = &health_data->stress;
  prv_init_chart(&card_data->chart, stress);

  const uint8_t average = health_data_stress_get_average(health_data);
  const bool measured = (average != ACTIVITY_STRESS_NONE);
  prv_format_score(card_data->average, sizeof(card_data->average), average, measured);
  prv_format_score(card_data->highest, sizeof(card_data->highest), stress->highest, measured);
  card_data->headings[card_data->num_headings++] = (HealthDetailHeading){
    /// Heading above the average stress of today
    .primary_label = (char *)pbl_i18n_get("AVERAGE", card_data),
    .primary_value = card_data->average,
    /// Heading above the highest stress of today
    .secondary_label = (char *)pbl_i18n_get("HIGHEST", card_data),
    .secondary_value = card_data->highest,
    // One block with the chart
    .fill_color = BG_COLOR,
    .outline_color = GColorClear,
  };

  char moving_time[16];
  health_util_format_hours_and_minutes(moving_time, sizeof(moving_time),
                                       stress->moving_minutes * PBL_SEC_PER_MIN, card_data);
  /// Time spent moving today, when stress is not measured, e.g. "MOVING 2H 15M"
  snprintf(card_data->moving, sizeof(card_data->moving), pbl_i18n_get("MOVING %s", card_data),
           moving_time);
  card_data->subtitles[card_data->num_subtitles++] = (HealthDetailSubtitle){
    .label = card_data->moving,
    .fill_color = PBL_IF_COLOR_ELSE(GColorYellow, GColorBlack),
    .outline_color = GColorClear,
  };

  /// Stress level, with the time spent at it
  prv_add_zone(card_data, pbl_i18n_noop("Rest"), stress->level_minutes[ActivityStressLevel_Rest],
               STRESS_COLOR);
  /// Stress level, with the time spent at it
  prv_add_zone(card_data, pbl_i18n_noop("Low"), stress->level_minutes[ActivityStressLevel_Low],
               STRESS_COLOR);
  /// Stress level, with the time spent at it
  prv_add_zone(card_data, pbl_i18n_noop("Medium"),
               stress->level_minutes[ActivityStressLevel_Medium], STRESS_COLOR);
  /// Stress level, with the time spent at it
  prv_add_zone(card_data, pbl_i18n_noop("High"), stress->level_minutes[ActivityStressLevel_High],
               HIGH_COLOR);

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

void health_stress_detail_card_destroy(Window *window) {
  HealthDetailCard *card = (HealthDetailCard *)window;
  HealthStressDetailCardData *card_data = card->data;
  health_detail_card_free_zones(card_data->zones, card_data->num_zones);
  pbl_i18n_free_all(card_data);
  app_free(card_data);
  health_detail_card_destroy(card);
}
