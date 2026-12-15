#include "fab_records.h"
#include "fab_catalog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
namespace fab {
std::string csv_field(const char *value) {
    std::string result = "\"";
    // Prevent spreadsheet formula execution when exporting editable names.
    if (value && (*value == '=' || *value == '+' || *value == '-' || *value == '@')) result += '\'';
    for (const char *p = value; p && *p; ++p) { if (*p == '"') result += '"'; result += *p; }
    return result + '"';
}
std::string record_header() { return "elapsed_seconds,action,player,field,token_id,token_name,before,after\r\n"; }
static std::string event_row(uint32_t second,const char *action,const char *player,const char *field,uint32_t id,int old_value,int new_value) {
    char number[100];snprintf(number,sizeof(number),"%lu,",(unsigned long)second);
    std::string result=number;
    result+=csv_field(action)+','+csv_field(player)+','+csv_field(field)+',';
    snprintf(number,sizeof(number),"%08lX,",(unsigned long)id);result+=number;
    const auto *token=find_token(id);result+=csv_field(token?token->name:"")+',';
    snprintf(number,sizeof(number),"%d,%d\r\n",old_value,new_value);result+=number;
    return result;
}
std::string record_legacy_history(const Snapshot &state,const char *me,const char *you) {
    std::string result;
    const char *names[]={me,you};
    for(unsigned i=0;i<state.history_count;++i) {
        const auto &event=state.history[(state.history_head+HISTORY_SIZE-state.history_count+i)%HISTORY_SIZE];
        if(event.domain==Domain::Life)
            result+=event_row(event.second,"imported_undo_history",names[event.target],"life",0,event.before,event.after);
        else if(event.domain==Domain::Counter)
            result+=event_row(event.second,"imported_undo_history",names[event.target/COUNTER_COUNT],counter_names[event.target%COUNTER_COUNT],0,event.before,event.after);
        else {
            char field[50];snprintf(field,sizeof(field),"group_%u_%s",unsigned(event.target+1),event.domain==Domain::TokenQuantity?"quantity":event.domain==Domain::TokenLife?"life":"tapped");
            result+=event_row(event.second,"imported_undo_history","",field,state.tokens[event.target].id,event.before,event.after);
        }
    }
    return result;
}
std::string record_transition(const Snapshot &before, const Snapshot &after,
                              const char *action, const char *me, const char *you) {
    std::string result;
    auto row = [&](const char *player, const char *field, uint32_t id, int old_value, int new_value) {
        result+=event_row(after.elapsed,action,player,field,id,old_value,new_value);
    };
    bool checkpoint = !strcmp(action, "new_match") || !strcmp(action, "resume");
    const char *names[] = {me, you};
    if (checkpoint) { row("", "duration_seconds", 0, before.duration, after.duration); row("", "format", 0, int(before.format), int(after.format)); }
    for (unsigned p = 0; p < 2; ++p) {
        if (checkpoint || before.life[p] != after.life[p]) row(names[p], "life", 0, before.life[p], after.life[p]);
        for (unsigned i = 0; i < COUNTER_COUNT; ++i)
            if (checkpoint || before.counters[p][i] != after.counters[p][i])
                row(names[p], counter_names[i], 0, before.counters[p][i], after.counters[p][i]);
    }
    for (unsigned i = 0; i < TOKEN_SLOTS; ++i) {
        const auto &a = before.tokens[i]; const auto &b = after.tokens[i];
        char field[50];
        if (a.id != b.id && a.id) { snprintf(field, sizeof(field), "group_%u_removed", i + 1); row("", field, a.id, a.quantity, 0); }
        if (b.id && (checkpoint || a.id != b.id)) { snprintf(field, sizeof(field), "group_%u_created", i + 1); row("", field, b.id, 0, b.quantity); }
        if (!b.id) continue;
        if (checkpoint || a.id != b.id || a.quantity != b.quantity) { snprintf(field, sizeof(field), "group_%u_quantity", i + 1); row("", field, b.id, a.id == b.id ? a.quantity : 0, b.quantity); }
        if (checkpoint || a.id != b.id || a.life != b.life) { snprintf(field, sizeof(field), "group_%u_life", i + 1); row("", field, b.id, a.id == b.id ? a.life : 0, b.life); }
        if (checkpoint || a.id != b.id || a.tapped != b.tapped) { snprintf(field, sizeof(field), "group_%u_tapped", i + 1); row("", field, b.id, a.id == b.id ? a.tapped : 0, b.tapped); }
    }
    if (checkpoint || before.timer_running != after.timer_running)
        row("", "timer_running", 0, before.timer_running, after.timer_running);
    return result;
}
bool valid_asset_id(const char *value, uint32_t &id) {
    if (!value || strlen(value) != 8) return false;
    for (unsigned i = 0; i < 8; ++i)
        if (!((value[i] >= '0' && value[i] <= '9') || (value[i] >= 'A' && value[i] <= 'F') || (value[i] >= 'a' && value[i] <= 'f'))) return false;
    id = static_cast<uint32_t>(strtoul(value, nullptr, 16));
    return find_token(id) != nullptr;
}
bool valid_record_name(const char *value) {
    if (!value || strlen(value) != 18 || strncmp(value, "match-", 6) || strcmp(value + 14, ".csv")) return false;
    for (unsigned i = 6; i < 14; ++i) if (value[i] < '0' || value[i] > '9') return false;
    return true;
}
bool parse_integer(const char *value, int low, int high, int &result) {
    if (!value || !*value) return false;
    const char *p = value; if (*p == '-') ++p;
    if (!*p) return false;
    for (; *p; ++p) if (*p < '0' || *p > '9') return false;
    errno = 0; char *end;
    long number = strtol(value, &end, 10);
    if (errno || *end || number < low || number > high) return false;
    result = static_cast<int>(number); return true;
}
}
