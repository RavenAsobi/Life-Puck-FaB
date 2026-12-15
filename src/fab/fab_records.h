#pragma once
#include "fab_model.h"
#include <string>
namespace fab {
// CSV records are independent of the 96-entry undo ring and include undo effects.
std::string csv_field(const char *value);
std::string record_header();
std::string record_transition(const Snapshot &before, const Snapshot &after,
                              const char *action, const char *me, const char *you);
std::string record_legacy_history(const Snapshot &state, const char *me, const char *you);
bool valid_asset_id(const char *value, uint32_t &id);
bool valid_record_name(const char *value);
bool parse_integer(const char *value, int low, int high, int &result);
}
