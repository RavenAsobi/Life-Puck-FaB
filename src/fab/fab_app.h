#pragma once
#include <stdint.h>
#include <string>
#include "fab_model.h"
namespace fab {
void app_init(uint32_t now);
void app_tick(uint32_t now);
void app_loop(uint32_t now);
std::string judge_csv();
void app_home();
void app_settings();
void app_suspend(bool suspended);
bool app_flush();
void app_boot_short();
bool app_boot_long();
bool app_start_timer();
bool app_judge_timing();
const Model &app_model();
bool app_favorite(uint32_t id);
bool app_preview_token(uint32_t id);
int app_push_token(uint32_t id, bool existing_only = false);
bool app_change_token(unsigned slot, Domain field, int delta);
bool app_remove_token(unsigned slot);
bool app_show_tokens(const uint32_t *ids, unsigned count);
bool app_new_game(Format format, int me, int you, unsigned minutes);
void app_refresh();
void app_settings_changed();
}
