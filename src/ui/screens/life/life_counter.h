#pragma once
// ============================================
// System & Framework Headers
// ============================================
#include <lvgl.h>

// ============================================
// UI Helpers
// ============================================
#include "ui/helpers/event_grouper.h"

// ============================================
// Data Layer
// ============================================
#include "data/constants.h"


void init_life_counter();
void reset_life();
void life_counter_loop();
void teardown_life_counter();
void refresh_life_counter_theme();
void resetLastLoadedTheme();  // Reset theme tracker for preset changes  // NEW: Refresh theme without full re-render
void refresh_gesture_callbacks_1p();  // Refresh gesture callbacks when gesture mode changes

// *** PERSISTENT LIFE STORAGE ***
void saveLifeToNVS(int life_value, int player = 1);
int loadLifeFromNVS(int player = 1);
void clearSavedLife();

// Extern so we can access from main.cpp
extern EventGrouper event_grouper;

// Queue a life change through the grouper (taps, knob and commander damage).
void queue_life_change(int player, int value);

// Knob detents on the life screen: one detent = one small life step.
void life_counter_knob(int detents);
