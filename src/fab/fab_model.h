#pragma once
#include <stdint.h>
#include <stddef.h>

namespace fab {
constexpr unsigned COUNTER_COUNT = 6;
constexpr unsigned TOKEN_SLOTS = 8;
constexpr unsigned FAVORITE_SLOTS = 8;
constexpr unsigned HISTORY_SIZE = 96;
constexpr uint32_t STATE_MAGIC = 0x46414232;
enum class Format : uint32_t { CC, SilverAge, Custom };
enum class Domain : uint32_t { Life, Counter, TokenQuantity, TokenLife, TokenTapped };
struct TokenState { uint32_t id; int32_t quantity, life, tapped; };
struct Event {
    Domain domain;
    uint32_t target;
    int32_t before, after;
    uint32_t second;
};
struct Snapshot {
    uint32_t magic, version;
    Format format;
    int32_t life[2], initial[2];
    int32_t counters[2][COUNTER_COUNT];
    TokenState tokens[TOKEN_SLOTS];
    uint32_t favorites[FAVORITE_SLOTS];
    uint32_t recent_token;
    uint32_t elapsed, duration, timer_running;
    uint32_t history_head, history_count;
    Event history[HISTORY_SIZE];
};
class Model {
public:
    Model();
    const Snapshot &state() const { return data; }
    bool restore(const Snapshot &saved);
    void start(Format format, int p1, int p2, unsigned minutes);
    bool change_life(unsigned player, int delta, bool extend_previous = false);
    bool change_counter(unsigned player, unsigned counter, int delta);
    int find_token_group(uint32_t id) const;
    int use_token(uint32_t id, bool separate_group = false);
    bool change_token(unsigned slot, Domain field, int delta);
    bool remove_token(unsigned slot);
    bool toggle_favorite(uint32_t id);
    bool is_favorite(uint32_t id) const;
    bool undo();
    bool undo_last(Domain domain, unsigned target);
    bool undo_token(unsigned slot);
    void clear_history();
    const Event *history(unsigned newest_first) const;
    void toggle_timer();
    bool advance(unsigned seconds); // true only when a running countdown expires
    unsigned remaining() const;
    uint32_t revision() const { return generation; }
private:
    Snapshot data{};
    uint32_t generation = 0;
    bool record(Domain domain, unsigned target, int before, int after);
    void forget_token_history(unsigned slot);
    bool undo_at(unsigned newest_first);
};
extern const char *const counter_names[COUNTER_COUNT];
uint32_t snapshot_checksum(const Snapshot &state);
}
