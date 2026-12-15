#pragma once
#include "fab_model.h"
namespace fab {
// Keep the original Snapshot layout intact for v2.0 devices.
bool platform_load(Model &model, uint32_t &fraction);
bool platform_save(const Model &model, uint32_t fraction, bool full);
constexpr unsigned JUDGE_RECORD_LIMIT = 64;
struct JudgeRecord {
    uint32_t seconds;
    uint16_t round, table, extension, reserved;
    JudgeRecord(unsigned r=0, unsigned t=0, unsigned s=0, unsigned extra=0)
        : seconds(s), round(r), table(t), extension(extra), reserved(0) {}
};
struct JudgeState {
    uint32_t version = 1, round = 1, table = 0, count = 0;
    enum : uint32_t { Call = 1, Countdown = 2, Review = 4 };
    uint32_t flags = 0;
    JudgeRecord pending, records[JUDGE_RECORD_LIMIT];
};
bool platform_load_judge(JudgeState &state);
bool platform_save_judge(const JudgeState &state);
struct Diagnostics {
    uint32_t ram, largest, psram, stack, storage, uptime;
    const char *reset;
};
Diagnostics platform_diagnostics();
struct DisplayChoice { uint32_t ids[4]; };
void platform_load_display(DisplayChoice &choice);
bool platform_save_display(const DisplayChoice &choice);
unsigned platform_load_token_art(uint32_t id);
bool platform_save_token_art(uint32_t id, unsigned variant);
void platform_activity();
void platform_keep_display_awake(bool keep_awake);
uint32_t platform_random();
float platform_battery();
int platform_brightness();
void platform_brightness(int percent);
bool platform_sound();
void platform_sound(bool enabled);
unsigned platform_dim_seconds();
void platform_dim_seconds(unsigned seconds);
unsigned platform_sleep_seconds();
void platform_sleep_seconds(unsigned seconds);
void platform_alert();
void platform_calibrate();
void platform_reset_calibration();
void platform_restart();
const char *platform_player_name(unsigned player);
bool platform_player_names(const char *me, const char *you);
}
