# SPDX-FileCopyrightText: 2026 Core Devices LLC
# SPDX-License-Identifier: Apache-2.0

set(sources
  activity.c
  activity_calculators.c
  activity_insights.c
  activity_metrics.c
  activity_sessions.c
  energy.c
  health_events.c
  health_permission.c
  health_util.c
  hr_util.c
  insights_settings.c
  kraepelin/activity_algorithm_kraepelin.c
  stress.c
  vitals.c
  workout_service.c
)
pbl_library()
pbl_library_sources(${sources})
