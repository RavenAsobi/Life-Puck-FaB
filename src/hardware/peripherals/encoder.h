#pragma once

#include "board_config.h"
#include <cstdint>

// ============================================================================
// Knob input. The main loop polls Encoder_TakeDelta() and routes the detents
// to whatever screen is showing. There is deliberately no LVGL indev: an LVGL
// ENCODER indev only moves focus within an lv_group_t, and this UI creates none.
//
// Compiles to no-ops on every board where HAS_ROTARY_ENCODER is 0, so this
// header is safe to include unconditionally.
// ============================================================================

void    Encoder_Init(void);

// Take the detents accumulated since the last call and clear the counter.
// Positive = clockwise.
int32_t Encoder_TakeDelta(void);
