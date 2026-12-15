#include "fab_model.h"
#include "fab_catalog.h"
#include <string.h>
#include <stdlib.h>
#include <limits.h>

namespace fab {
const char *const counter_names[] = {"Blood Debt", "Resources", "Action points", "Steam", "Energy", "Custom"};
static int bounded(int64_t value, int low = 0, int high = 999) {
    return value < low ? low : value > high ? high : static_cast<int>(value);
}
const TokenDefinition *find_token(uint32_t id) {
    for (size_t i = 0; i < token_catalog_size; ++i)
        if (token_catalog[i].id == id) return &token_catalog[i];
    return nullptr;
}
uint32_t snapshot_checksum(const Snapshot &state) {
    const auto *bytes = reinterpret_cast<const unsigned char *>(&state);
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < sizeof(state); ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}
Model::Model() { start(Format::CC, 40, 40, 55); }
void Model::start(Format format, int p1, int p2, unsigned minutes) {
    uint32_t favorites[FAVORITE_SLOTS];
    memcpy(favorites, data.favorites, sizeof(favorites));
    data = {};
    data.magic = STATE_MAGIC;
    data.version = 1;
    data.format = format;
    data.life[0] = data.initial[0] = bounded(p1, 1);
    data.life[1] = data.initial[1] = bounded(p2, 1);
    data.duration = bounded(minutes, 1, 180) * 60;
    memcpy(data.favorites, favorites, sizeof(favorites));
    ++generation;
}
bool Model::restore(const Snapshot &saved) {
    if (saved.magic != STATE_MAGIC || saved.version != 1 ||
        static_cast<unsigned>(saved.format) > 2 || saved.duration < 60 ||
        saved.duration > 10800 || saved.elapsed > saved.duration ||
        saved.timer_running > 1 || saved.history_head >= HISTORY_SIZE || saved.history_count > HISTORY_SIZE) return false;
    for (unsigned p = 0; p < 2; ++p) {
        if (saved.life[p] < 0 || saved.life[p] > 999 || saved.initial[p] < 1 || saved.initial[p] > 999) return false;
        for (int value : saved.counters[p]) if (value < 0 || value > 999) return false;
    }
    for (const auto &t : saved.tokens) {
        if (t.quantity < 0 || t.quantity > 999 || t.life < 0 || t.life > 999 || t.tapped < 0 || t.tapped > 1) return false;
    }
    for (unsigned i = 0; i < saved.history_count; ++i) {
        const Event &e = saved.history[(saved.history_head + HISTORY_SIZE - 1 - i) % HISTORY_SIZE];
        unsigned domain = static_cast<unsigned>(e.domain);
        unsigned limit = domain == 0 ? 2 : domain == 1 ? 2 * COUNTER_COUNT : TOKEN_SLOTS;
        if (domain > 4 || e.target >= limit || e.before < 0 || e.after < 0 || e.before > 999 || e.after > 999) return false;
        if (e.domain == Domain::TokenTapped && (e.before > 1 || e.after > 1)) return false;
    }
    data = saved;
    data.timer_running = 0; // No wall-clock source: explicitly resume after reboot.
    // Catalog IDs are stable; remove entries that no longer exist after an update.
    bool removed = false;
    for (auto &t : data.tokens) if (t.id && !find_token(t.id)) { t = {}; removed = true; }
    for (auto &id : data.favorites) if (id && !find_token(id)) id = 0;
    if (removed) data.history_count = data.history_head = 0;
    ++generation;
    return true;
}
bool Model::record(Domain domain, unsigned target, int before, int after) {
    if (before == after) return false;
    data.history[data.history_head] = {domain, target, before, after, data.elapsed};
    data.history_head = (data.history_head + 1) % HISTORY_SIZE;
    if (data.history_count < HISTORY_SIZE) ++data.history_count;
    ++generation;
    return true;
}
bool Model::change_life(unsigned player, int delta, bool extend_previous) {
    if (player >= 2) return false;
    int before = data.life[player];
    data.life[player] = bounded(int64_t(before) + delta);
    if (before == data.life[player]) return false;
    if (extend_previous && data.history_count) {
        Event &previous = data.history[(data.history_head + HISTORY_SIZE - 1) % HISTORY_SIZE];
        if (previous.domain == Domain::Life && previous.target == player && previous.after == before &&
            (previous.after > previous.before) == (delta > 0)) {
            previous.after = data.life[player];
            ++generation;
            return true;
        }
    }
    return record(Domain::Life, player, before, data.life[player]);
}
void Model::clear_history() {
    if (!data.history_count) return;
    memset(data.history, 0, sizeof(data.history));
    data.history_head = data.history_count = 0;
    ++generation;
}
bool Model::change_counter(unsigned player, unsigned counter, int delta) {
    if (player >= 2 || counter >= COUNTER_COUNT) return false;
    int32_t &value = data.counters[player][counter];
    int before = value;
    value = bounded(int64_t(before) + delta);
    return record(Domain::Counter, player * COUNTER_COUNT + counter, before, value);
}
int Model::find_token_group(uint32_t id) const {
    if (id) for (unsigned i = 0; i < TOKEN_SLOTS; ++i)
        if (data.tokens[i].id == id) return i;
    return -1;
}
int Model::use_token(uint32_t id, bool separate_group) {
    const auto *definition = find_token(id);
    if (!definition) return -1;
    if (!separate_group) {
        int slot = find_token_group(id);
        if (slot >= 0) { data.recent_token = id; ++generation; return slot; }
    }
    for (unsigned i = 0; i < TOKEN_SLOTS; ++i) {
        if (!data.tokens[i].id) {
            data.tokens[i] = {id, 1, bounded(atoi(definition->health)), 0};
            data.recent_token = id;
            // Slot reuse must never make an old undo modify a new token.
            forget_token_history(i);
            ++generation;
            return i;
        }
    }
    return -1;
}
bool Model::change_token(unsigned slot, Domain field, int delta) {
    if (slot >= TOKEN_SLOTS || !data.tokens[slot].id) return false;
    auto &t = data.tokens[slot];
    int32_t *value = field == Domain::TokenQuantity ? &t.quantity : field == Domain::TokenLife ? &t.life : field == Domain::TokenTapped ? &t.tapped : nullptr;
    if (!value) return false;
    int before = *value;
    *value = field == Domain::TokenTapped ? !before : bounded(int64_t(before) + delta);
    return record(field, slot, before, *value);
}
bool Model::remove_token(unsigned slot) {
    if (slot >= TOKEN_SLOTS || !data.tokens[slot].id) return false;
    data.tokens[slot] = {};
    forget_token_history(slot);
    ++generation;
    return true;
}
bool Model::is_favorite(uint32_t id) const {
    for (uint32_t favorite : data.favorites) if (id && id == favorite) return true;
    return false;
}
void Model::forget_token_history(unsigned slot) {
    unsigned start = (data.history_head + HISTORY_SIZE - data.history_count) % HISTORY_SIZE;
    unsigned kept = 0;
    for (unsigned i = 0; i < data.history_count; ++i) {
        Event e = data.history[(start + i) % HISTORY_SIZE];
        if (static_cast<unsigned>(e.domain) >= 2 && e.target == slot) continue;
        data.history[(start + kept++) % HISTORY_SIZE] = e;
    }
    data.history_count = kept;
    data.history_head = (start + kept) % HISTORY_SIZE;
}
bool Model::toggle_favorite(uint32_t id) {
    if (!find_token(id)) return false;
    for (auto &favorite : data.favorites) {
        if (favorite == id) { favorite = 0; ++generation; return true; }
    }
    for (auto &favorite : data.favorites) {
        if (!favorite) { favorite = id; ++generation; return true; }
    }
    return false;
}
const Event *Model::history(unsigned index) const {
    return index < data.history_count ? &data.history[(data.history_head + HISTORY_SIZE - 1 - index) % HISTORY_SIZE] : nullptr;
}
bool Model::undo() { return undo_at(0); }
bool Model::undo_last(Domain domain, unsigned target) {
    for (unsigned i = 0; i < data.history_count; ++i) {
        const Event *e = history(i);
        if (e->domain == domain && e->target == target) return undo_at(i);
    }
    return false;
}
bool Model::undo_token(unsigned slot) {
    for (unsigned i = 0; i < data.history_count; ++i) {
        const Event *e = history(i);
        if (static_cast<unsigned>(e->domain) >= 2 && e->target == slot) return undo_at(i);
    }
    return false;
}
bool Model::undo_at(unsigned index) {
    const Event *last = history(index);
    if (!last) return false;
    Event e = *last;
    if (e.domain == Domain::Life) data.life[e.target] = e.before;
    else if (e.domain == Domain::Counter) data.counters[e.target / COUNTER_COUNT][e.target % COUNTER_COUNT] = e.before;
    else {
        auto &t = data.tokens[e.target];
        if (e.domain == Domain::TokenQuantity) t.quantity = e.before;
        else if (e.domain == Domain::TokenLife) t.life = e.before;
        else t.tapped = e.before;
    }
    for (unsigned i = index; i > 0; --i)
        data.history[(data.history_head + HISTORY_SIZE - 1 - i) % HISTORY_SIZE] =
            data.history[(data.history_head + HISTORY_SIZE - i) % HISTORY_SIZE];
    data.history_head = (data.history_head + HISTORY_SIZE - 1) % HISTORY_SIZE;
    --data.history_count;
    ++generation;
    return true;
}
void Model::toggle_timer() { if (remaining()) { data.timer_running = !data.timer_running; ++generation; } }
unsigned Model::remaining() const { return data.duration - data.elapsed; }
bool Model::advance(unsigned seconds) {
    if (!data.timer_running || !seconds) return false;
    unsigned step = seconds < remaining() ? seconds : remaining();
    data.elapsed += step;
    ++generation;
    if (!remaining()) { data.timer_running = 0; return true; }
    return false;
}
}
