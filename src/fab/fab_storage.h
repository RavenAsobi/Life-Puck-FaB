#pragma once
#include "fab_model.h"
#include <stddef.h>
namespace fab {
void storage_init(const Model &model);
bool storage_ready();
bool storage_begin_match();
void storage_record(const Snapshot &before, const Snapshot &after, const char *action);
void storage_loop(uint32_t now);
bool storage_flush();
const char *storage_current_record();
bool storage_record_limited();
bool storage_record_error();
}
