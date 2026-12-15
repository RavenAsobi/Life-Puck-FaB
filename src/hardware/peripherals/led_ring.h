#pragma once

#include "board_config.h"
#include <stdint.h>

// ============================================================================
// WS2812 LED ring under the knob (13 LEDs, GRB, GPIO0).
//
// Mirrors the life_arc in the life counter UI. Each LED is lit by how much of
// its own slice of the circle the on-screen arc covers, so the ring follows the
// arc's real angles - gap at the bottom included - instead of spreading the
// life fraction evenly around all 13 LEDs.
//
// GPIO0 is also the BOOT strapping pin. Driving it as LED data is fine AFTER
// boot (the vendor firmware does the same), but nothing may hold it low during
// a reset - which is why NAV_BUTTON_GPIO must stay -1 on this board.
//
// Compiles to no-ops when HAS_LED_RING is 0.
// ============================================================================

void LedRing_Init(void);

// Light the ring under an arc drawn on screen: from start_deg, sweeping
// clockwise by sweep_deg. Angles use LVGL's convention (0 = 3 o'clock,
// 90 = 6 o'clock, increasing clockwise), so lv_arc angles pass straight in.
void LedRing_SetArc(float start_deg, float sweep_deg, uint8_t r, uint8_t g, uint8_t b);

// Full manual control, for effects outside the life indicator.
void LedRing_SetAll(uint8_t r, uint8_t g, uint8_t b);
void LedRing_Off(void);

// Global brightness 0..255 (applied on top of the colours above).
void LedRing_SetBrightness(uint8_t brightness);
