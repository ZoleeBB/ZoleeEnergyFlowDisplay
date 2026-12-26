#pragma once
#include "app_state.h"
#include "app_moon.h"

void app_sky_tick(void);
void app_sky_apply(app_energy_sample_t *sample, bool standalone_valid);
void app_sky_get(app_moon_t *out);
void app_sky_publish(const app_moon_t *moon);
