#pragma once
#include <stdint.h>

namespace fab {
// Reject the four excess values so every D6 face has exactly the same range.
inline uint8_t roll_d6(uint32_t (*random_word)()) {
    const uint32_t limit = UINT32_MAX - UINT32_MAX % 6u;
    uint32_t word;
    do { word = random_word(); } while (word >= limit);
    return static_cast<uint8_t>(word % 6u + 1u);
}
}
