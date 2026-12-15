#pragma once
#include <stdint.h>
namespace fab {
class ButtonGesture {
public:
    enum Event { None, Pressed, Short, Long };
    void reset(bool down, uint32_t now) {
        raw = stable = down; changed = held = now;
        fired = false; ignore = down;
    }
    Event update(bool down, uint32_t now) {
        if (down != raw) { raw = down; changed = now; }
        if (stable != raw && uint32_t(now - changed) >= 40) {
            stable = raw;
            if (stable) { held = now; fired = false; return ignore ? None : Pressed; }
            bool short_press = !ignore && !fired;
            ignore = false;
            return short_press ? Short : None;
        }
        if (raw && stable && !ignore && !fired && uint32_t(now - held) >= 1000) {
            fired = true; return Long;
        }
        return None;
    }
private:
    bool raw = false, stable = false, fired = false, ignore = false;
    uint32_t changed = 0, held = 0;
};
}
