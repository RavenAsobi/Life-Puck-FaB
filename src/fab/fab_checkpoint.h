#pragma once
#include "fab_model.h"

namespace fab {
// A v2.0 NVS blob contains just the prefix. Zero-initialize the extension on load.
struct LegacyState { Snapshot state; uint32_t checksum; };
struct StoredState { LegacyState base; uint32_t epoch, fraction; };
static_assert(sizeof(LegacyState)==2184, "Preserve the existing ESP32 match format");

inline uint64_t clock_checkpoint(uint32_t epoch, const Snapshot &state, uint32_t fraction) {
    return (uint64_t(epoch) << 32) | (state.elapsed * 1000u + fraction);
}

// The clock fits in a single NVS integer. A stale or invalid clock cannot move
// the saved game backwards, exceed its duration or change another game.
inline bool restore_checkpoint(Model &model, StoredState &saved, uint64_t clock, uint32_t &fraction) {
    auto &state=saved.base.state;
    if (saved.base.checksum!=snapshot_checksum(state) || saved.fraction>=1000 ||
        state.duration>10800 || state.elapsed>state.duration) return false;
    const uint32_t ms=uint32_t(clock);
    fraction=saved.fraction;
    if (saved.epoch && uint32_t(clock>>32)==saved.epoch &&
        ms>=state.elapsed*1000u+fraction && ms<=state.duration*1000u) {
        state.elapsed=ms/1000;
        fraction=ms%1000;
    }
    return model.restore(state);
}
}
