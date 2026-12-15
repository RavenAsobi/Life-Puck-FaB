#if defined(BOARD_1_85B) || defined(FAB_HOST_TEST)
#include "fab_app.h"
#include "fab_rule_icons.h"
#include "fab_model.h"
#include "fab_catalog.h"
#include "fab_platform.h"
#include "fab_dice.h"
#include "fab_assets.h"
#include "fab_storage.h"
#include "fab_wireless.h"
#include "../assets/images/ravenasobi_boot.h"
#include <lvgl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#ifndef FAB_HOST_TEST
#include <esp_system.h>
#endif

namespace fab {
namespace {
enum class Page { Splash, Dice, DiceRoll, Wireless, TokenTable, Resume, Match, Hub, NewGame, Counters, Counter, LibraryGroups,
                  Library, Token, TokenRules, TokenActions, TokenArtwork, ActiveTokens, History, Settings, Power, Confirm,
                  Roles, Judge, JudgeNumber, JudgeReview, JudgeRecords, JudgeCountdown, DisplayPicker, Diagnostics };
enum class Role { Unselected, Player, Judge };
enum JudgeNumberField { JudgeTable, JudgeRound, JudgeMinutes };
enum Action { GoHome, GoHub, GoNew, PickCC, PickSilver, PickCustom, StartMatch,
    DraftP1Minus, DraftP1Plus, DraftP2Minus, DraftP2Plus, DraftTimeMinus, DraftTimePlus,
    LifeMinus, LifePlus, Undo, Timer, GoCounters, SelectCounter, CounterMinus, CounterPlus,
    SwitchPlayer, ClearCounter, GoTokens, SelectGroup, LibraryPrevious, LibraryNext,
    SelectToken, OpenTokenGroup, TokenMinus, TokenPlus, TokenMode, TokenActions, Favorite,
    TokenDuplicate, TokenRemove, ClearTable, ClearHistory, ToggleTokenRules, GoActive, SelectActive, GoHistory, HistoryPrevious,
    HistoryNext, GoSettings, Brightness, Sound, AutoDim, Sleep, Calibrate,
    ResetCalibration, Restart, ConfirmYes, ConfirmNo, ResumeMatch, GoPower, Notice,
    GoDice, RollDice, DismissDice, GoWireless, WirelessToggle, BackTokenList, ShowTable,
    GoRoles, PickPlayer, PickJudge, JudgeHome, JudgeEditNumber, JudgeDigit, JudgeErase,
    JudgeSetNumber, JudgeToggleCall, JudgeAdjust, JudgeSave, JudgeDiscard, JudgeShowRecords,
    JudgeRecordPage, JudgeClear, JudgeStopCountdown, GoTokenArtwork, TokenArtworkStep, SaveTokenArtwork, CancelTokenArtwork,
    GoDiagnostics, ToggleDisplay, ApplyDisplay, CancelDisplay, DisplayPage };
struct Binding { Action action; int value; };
Model model;
// LVGL and WebServer dispatch sequentially on the Arduino loop task.
// Keep the event snapshot off the stack and only populate it for mutations.
Snapshot before{};
bool full_dirty = false, flush_requested = false, start_requested = false;
uint32_t timer_fraction = 0, dirty_since = 0, last_judge_attempt = 0;
lv_obj_t *draft_labels[3]{}, *number_label=nullptr, *number_submit=nullptr;
lv_obj_t *extension_label=nullptr, *brightness_label=nullptr, *sound_label=nullptr;
lv_obj_t *dim_label=nullptr, *sleep_label=nullptr, *diagnostic_label=nullptr;
uint32_t diagnostic_at = 0;
DisplayChoice remembered{}, selection{};
uint32_t available[TOKEN_SLOTS]{};
unsigned available_count=0, selected_count=0, picker_page=0;
Page picker_return = Page::ActiveTokens;
lv_obj_t *table_tags[4]{};
bool display_dirty=false;
uint32_t display_attempt=0;
Page page = Page::Match, next_page = Page::Match, confirm_return = Page::Match;
bool redraw = false, suspended = false, loaded = false, user_dirty = false;
bool save_failed = false;
Action confirmation = StartMatch;
lv_obj_t *root = nullptr, *life_labels[2]{}, *change_labels[2]{}, *life_arcs[2]{};
lv_obj_t *timer_label = nullptr, *value_label = nullptr, *battery_label = nullptr;
lv_obj_t *token_stats_label = nullptr;
Binding bindings[48];
unsigned binding_count = 0, selected_player = 0, selected_counter = 0;
int selected_token = -1, library_group = 0, library_page = 0, history_page = 0;
uint32_t preview_token_id = 0;
bool token_life_mode = false;
unsigned token_art_preview = 0;
bool artwork_needs_update = false;
lv_obj_t *token_image = nullptr, *token_art_detail = nullptr;
Format draft_format = Format::CC;
int draft_life[2] = {40, 40}, draft_minutes = 55;
uint32_t last_now = 0, timer_base = 0, last_clock_draw = 0, last_save = 0, last_edit = 0;
uint32_t last_save_attempt = 0;
uint32_t saved_revision = 0;
int brightness = 70;
bool sound = false;
int drawn_life[2] = {INT_MIN, INT_MIN}, drawn_change[2] = {INT_MIN, INT_MIN};
unsigned drawn_seconds = UINT_MAX;
int drawn_running = -1, drawn_save_error = -1;
const uint32_t BG = 0x111214, PANEL = 0x202227, INK = 0xF4EBDD, MUTED = 0xA5A19A;
const uint32_t GOLD = 0xC9A66C, RED = 0xC05F61, BLUE = 0x72A7AF;
constexpr uint32_t TOKEN_BAND = 0x261F1A, TOKEN_TRIM = 0x9A8058;
constexpr int TOKEN_TITLE_WIDTH = 248;
const char *confirm_text = "";
const char *player_names[2]{};
Page token_return = Page::LibraryGroups;
bool match_ready = false;
Role role = Role::Unselected;
bool player_entered = false;
constexpr unsigned JUDGE_RECORDS_PER_PAGE = 3, JUDGE_MAX_MINUTES = 180;
JudgeState judge{};
auto &judge_records = judge.records;
auto &judge_call = judge.pending;
auto &judge_count = judge.count;
auto &judge_round = judge.round;
auto &judge_table = judge.table;
unsigned judge_number = 0, judge_record_page = 0;
bool judge_dirty=false, judge_failed=false;
uint32_t interrupted=0;
JudgeNumberField judge_number_field = JudgeTable;
bool judge_running = false, judge_pending = false;
uint32_t judge_started = 0;
lv_obj_t *judge_clock_label = nullptr;
unsigned judge_drawn_seconds = UINT_MAX;
uint32_t judge_countdown_started = 0, judge_countdown_duration = 0;
uint32_t display_ids[4]{};
unsigned display_count = 0;
uint32_t boot_started = 0, dice_started = 0, dice_frame = 0;
unsigned dice_count = 1;
uint8_t dice_result[2] = {1, 1};
bool dice_rolling = false, dice_dismiss_armed = false;
lv_obj_t *dice_faces[2]{}, *dice_pips[2][7]{};
lv_obj_t *dice_caption = nullptr, *dice_hint = nullptr;
const uint32_t DICE_DURATION = 1000, DICE_FRAME_MS = 80;

constexpr uint32_t LIFE_TAP_WINDOW_MS = 600;
int previous_life_tap = 0;
uint32_t previous_life_tap_at = 0;

void request(Page target) { previous_life_tap = 0; next_page = target; redraw = true; }
uint32_t viewed_token_id() {
    return selected_token < 0 ? preview_token_id : model.state().tokens[selected_token].id;
}
void open_token(int slot, Page back) {
    selected_token = slot;
    token_return = back;
    token_life_mode = false;
    request(Page::Token);
}
void preview_token(uint32_t id, Page back) {
    preview_token_id = id;
    open_token(-1, back);
}
const char *format_name(Format format) { return format == Format::CC ? "CLASSIC CONSTRUCTED" : format == Format::SilverAge ? "SILVER AGE" : "CUSTOM"; }
void style_text(lv_obj_t *obj, const lv_font_t *font, uint32_t color) {
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
}
lv_obj_t *text(lv_obj_t *parent, const char *str, int x, int y, int width,
               const lv_font_t *font = &lv_font_montserrat_16, uint32_t color = INK) {
    auto *label = lv_label_create(parent);
    style_text(label, font, color);
    lv_label_set_text(label, str);
    lv_obj_set_width(label, width);
    lv_obj_align(label, LV_ALIGN_CENTER, x, y);
    lv_obj_clear_flag(label, LV_OBJ_FLAG_CLICKABLE);
    return label;
}
void handle(Action action, int value);
bool persistence_warning() {
    return save_failed || judge_failed || display_dirty || storage_record_error() || storage_record_limited();
}
void commit(const Snapshot &previous, const char *action) {
    const bool fresh = !strcmp(action,"new_match");
    if (!fresh && !memcmp(&previous, &model.state(), sizeof(previous))) return;
    storage_record(previous, model.state(), action);
    if (!user_dirty) dirty_since = last_now;
    user_dirty = true;
    last_edit = last_now;
    if (strcmp(action,"start_timer") && strcmp(action,"pause_timer")) full_dirty=true;
}
void record_expired_clock() {
    before=model.state();
    before.timer_running=1;
    storage_record(before,model.state(),"time_expired");
    flush_requested=true;
}
void save_judge() {
    if (!judge_dirty) return;
    judge.flags=(judge_running ? JudgeState::Call : 0u) |
                (judge_countdown_duration ? JudgeState::Countdown : 0u) |
                (judge_pending ? JudgeState::Review : 0u) | interrupted;
    last_judge_attempt=last_now;
    bool old_failure=judge_failed;
    judge_failed=!platform_save_judge(judge);
    judge_dirty=judge_failed;
    if (old_failure!=judge_failed && role==Role::Judge && !redraw && (page==Page::Judge || page==Page::JudgeRecords)) request(page);
}
bool edits_match(Action action) {
    switch (action) {
    case LifeMinus: case LifePlus: case Undo: case Timer: case CounterMinus: case CounterPlus:
    case OpenTokenGroup: case TokenMinus: case TokenPlus: case TokenMode: case Favorite:
    case TokenDuplicate: case ClearCounter: case TokenRemove: case ClearTable: case ClearHistory:
        return true;
    default: return false;
    }
}
void clicked(lv_event_t *event) {
    if (redraw || suspended || start_requested) return;
    auto *input=lv_indev_active();
    if (page == Page::TokenArtwork && input && lv_indev_get_press_moved(input)) return;
    const Binding b = *static_cast<Binding *>(lv_event_get_user_data(event));
    platform_activity();
    const Action effective = b.action == ConfirmYes ? confirmation : b.action;
    if (!edits_match(effective) || (b.action!=ConfirmYes &&
        (effective==ClearCounter || effective==TokenRemove || (effective==TokenMode && !b.value)))) {
        handle(b.action,b.value);
        return;
    }
    before = model.state();
    handle(b.action,b.value);
    const char *action = effective==Undo ? "undo" : effective==ClearTable ? "clear_table" :
                         effective==Timer ? (before.timer_running?"pause_timer":"start_timer") : "touch";
    commit(before,action);
    if (b.action==ConfirmYes && (effective==ClearHistory || effective==ClearTable)) flush_requested=true;
}
lv_obj_t *button(lv_obj_t *parent, const char *label, int x, int y, int w, int h,
                 Action action, int value = 0, uint32_t accent = PANEL) {
    auto *obj = lv_button_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_align(obj, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_radius(obj, h / 2, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(accent), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0x3A3938), 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x554739), LV_STATE_PRESSED);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    if (binding_count < sizeof(bindings) / sizeof(bindings[0])) {
        bindings[binding_count] = {action, value};
        lv_obj_add_event_cb(obj, clicked, LV_EVENT_CLICKED, &bindings[binding_count++]);
    }
    const lv_font_t *font = w < 68 && strlen(label) > 2 ? &lv_font_montserrat_14 : &lv_font_montserrat_16;
    auto *txt = text(obj, label, 0, 0, w - 10, font);
    if (label[0] && !label[1] && (label[0] == '+' || label[0] == '-')) style_text(txt, &lv_font_montserrat_28, INK);
    lv_label_set_long_mode(txt, LV_LABEL_LONG_WRAP);
    return obj;
}
void heading(const char *title, const char *subtitle = "") {
    text(root, title, 0, -125, 238, &lv_font_montserrat_22, GOLD);
    if (subtitle[0]) text(root, subtitle, 0, -96, 256, &lv_font_montserrat_12, MUTED);
}
void footer(Action action = GoHub, const char *label = "Back") {
    button(root, label, 0, 132, 112, 46, action);
}
void message(const char *title, Action action, Page back) {
    confirm_text = title; confirmation = action; confirm_return = back; request(Page::Confirm);
}
void arc(int start, int end, int value, uint32_t color, lv_obj_t **result = nullptr) {
    auto *a = lv_arc_create(root);
    lv_obj_remove_style_all(a);
    lv_obj_set_size(a, 346, 346); lv_obj_center(a);
    lv_arc_set_range(a, 0, 100); lv_arc_set_bg_angles(a, start, end);
    lv_arc_set_value(a, value);
    lv_obj_set_style_arc_width(a, 4, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, lv_color_hex(0x303037), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_width(a, 5, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(a, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    if (result) *result = a;
}
void update_match() {
    const auto &s = model.state();
    for (unsigned p = 0; p < 2; ++p) {
        bool changed = drawn_life[p] != s.life[p];
        if (life_labels[p] && changed) lv_label_set_text_fmt(life_labels[p], "%ld", static_cast<long>(s.life[p]));
        if (life_arcs[p] && changed) {
            int percent = s.life[p] * 100 / s.initial[p];
            lv_arc_set_value(life_arcs[p], percent > 100 ? 100 : percent);
        }
        if (change_labels[p]) {
            const Event *last = nullptr;
            for (unsigned i = 0; i < s.history_count; ++i) {
                const Event *e = model.history(i);
                if (e->domain == Domain::Life && e->target == p) { last = e; break; }
            }
            int delta = last ? last->after - last->before : INT_MIN;
            if (delta != drawn_change[p]) {
                if (last) lv_label_set_text_fmt(change_labels[p], "%+ld", static_cast<long>(delta));
                else lv_label_set_text(change_labels[p], "LIFE");
                drawn_change[p] = delta;
            }
        }
        drawn_life[p] = s.life[p];
    }
    if (timer_label) {
        unsigned seconds = model.remaining();
        if (drawn_seconds != seconds || drawn_running != int(s.timer_running) || drawn_save_error != int(persistence_warning())) {
            const char *symbol = persistence_warning() ? LV_SYMBOL_WARNING : s.timer_running ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY;
            lv_label_set_text_fmt(timer_label, "%s %02u:%02u", symbol, seconds / 60, seconds % 60);
            lv_obj_set_style_text_color(timer_label, lv_color_hex(seconds <= 300 ? RED : INK), 0);
            drawn_seconds = seconds;
            drawn_running = s.timer_running; drawn_save_error = persistence_warning();
        }
    }
}
void render_match() {
    arc(10, 170, 100, BLUE, &life_arcs[0]);
    arc(190, 350, 100, RED, &life_arcs[1]);
    for (unsigned p = 0; p < 2; ++p) {
        auto *panel = lv_obj_create(root); lv_obj_remove_style_all(panel);
        lv_obj_set_size(panel, 282, 112);
        lv_obj_align(panel, LV_ALIGN_CENTER, 0, p == 0 ? 83 : -83);
        lv_obj_remove_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
        if (p == 1) {
            lv_obj_set_style_transform_pivot_x(panel, 141, 0);
            lv_obj_set_style_transform_pivot_y(panel, 56, 0);
            lv_obj_set_style_transform_rotation(panel, 1800, 0);
        }
        uint32_t color = p == 0 ? BLUE : RED;
        text(panel, player_names[p], 0, -43, 160, &lv_font_montserrat_12, color);
        life_labels[p] = text(panel, "40", 0, -1, 128, &lv_font_montserrat_64);
        change_labels[p] = text(panel, "LIFE", 0, 43, 100, &lv_font_montserrat_12, MUTED);
        button(panel, "-", -103, 0, 58, 62, LifeMinus, p);
        button(panel, "+", 103, 0, 58, 62, LifePlus, p);
    }
    button(root, "Undo", -113, 0, 54, 44, Undo);
    auto *clock = button(root, "", 0, 0, 134, 44, Timer);
    timer_label = text(clock, "55:00", 0, 0, 126, &lv_font_montserrat_22);
    button(root, LV_SYMBOL_LIST, 113, 0, 54, 44, GoHub);
    // Tiny mode label is informational; the timer and tools have large targets.
    update_match();
}
void render_hub() {
    heading("FAB PUCK", format_name(model.state().format));
    button(root, "New game", -69, -28, 126, 78, GoNew);
    button(root, "Counters", 69, -28, 126, 78, GoCounters);
    button(root, "Tokens", -69, 58, 126, 78, GoTokens);
    button(root, "History", 69, 58, 126, 78, GoHistory);
    button(root, "Mode", -105, -104, 58, 40, GoRoles);
    button(root, LV_SYMBOL_SETTINGS, 105, -104, 44, 44, GoSettings);
    button(root, "Dice", -62, 128, 112, 42, GoDice);
    button(root, "Match", 62, 128, 112, 42, GoHome);
}
void render_dice_choice() {
    heading("DICE", "Choose one or two six-sided dice");
    button(root, "1 D6", 0, -26, 248, 62, RollDice, 1);
    button(root, "2 D6", 0, 47, 248, 62, RollDice, 2);
    footer();
}
void show_die(unsigned die, unsigned face) {
    // TL, ML, BL, TR, MR, BR, centre. Bits describe standard D6 pips.
    static const uint8_t masks[] = {0, 64, 33, 97, 45, 109, 63};
    for (unsigned pip = 0; pip < 7; ++pip) {
        if (masks[face] & (1u << pip)) lv_obj_remove_flag(dice_pips[die][pip], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(dice_pips[die][pip], LV_OBJ_FLAG_HIDDEN);
    }
}
void update_dice() {
    if (!dice_rolling) return;
    uint32_t elapsed = uint32_t(last_now - dice_started);
    bool finished = elapsed >= DICE_DURATION;
    unsigned frame = elapsed / DICE_FRAME_MS;
    if (!finished && frame == dice_frame) return;
    dice_frame = frame;
    for (unsigned i = 0; i < dice_count; ++i) {
        show_die(i, finished ? dice_result[i] : (frame * (i ? 5u : 1u) + i * 3u) % 6u + 1u);
        int bounce = finished ? 0 : (frame % 3 == 0 ? -7 : frame % 3 == 1 ? 5 : 0);
        lv_obj_align(dice_faces[i], LV_ALIGN_CENTER, dice_count == 1 ? 0 : (i ? 64 : -64), -12 + bounce);
    }
    if (finished) {
        dice_rolling = false;
        if (dice_count == 1) lv_label_set_text_fmt(dice_caption, "RESULT  %u", unsigned(dice_result[0]));
        else lv_label_set_text_fmt(dice_caption, "%u + %u = %u", unsigned(dice_result[0]), unsigned(dice_result[1]), unsigned(dice_result[0] + dice_result[1]));
        lv_label_set_text(dice_hint, "Tap to close");
        platform_activity(); // Keep the result visible for the normal inactivity period.
    }
}
void render_dice_roll() {
    auto *surface = button(root, "", 0, 0, 360, 360, DismissDice, 0, BG);
    lv_obj_set_style_border_width(surface, 0, 0);
    lv_obj_set_style_bg_color(surface, lv_color_hex(BG), LV_STATE_PRESSED);
    lv_obj_add_event_cb(surface, [](lv_event_t *) { dice_dismiss_armed = !dice_rolling; }, LV_EVENT_PRESSED, nullptr);
    text(surface, dice_count == 1 ? "1 D6" : "2 D6", 0, -125, 238, &lv_font_montserrat_22, GOLD);
    for (unsigned i = 0; i < dice_count; ++i) {
        int size = dice_count == 1 ? 128 : 104;
        auto *face = dice_faces[i] = lv_obj_create(surface);
        lv_obj_remove_style_all(face);
        lv_obj_set_size(face, size, size);
        lv_obj_align(face, LV_ALIGN_CENTER, dice_count == 1 ? 0 : (i ? 64 : -64), -12);
        lv_obj_set_style_radius(face, 18, 0);
        lv_obj_set_style_bg_color(face, lv_color_hex(INK), 0);
        lv_obj_set_style_bg_opa(face, LV_OPA_COVER, 0);
        lv_obj_clear_flag(face, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(face, LV_OBJ_FLAG_SCROLLABLE);
        const int coords[7][2] = {{-1,-1},{-1,0},{-1,1},{1,-1},{1,0},{1,1},{0,0}};
        for (unsigned p = 0; p < 7; ++p) {
            auto *pip = dice_pips[i][p] = lv_obj_create(face);
            lv_obj_remove_style_all(pip);
            lv_obj_set_size(pip, dice_count == 1 ? 18 : 15, dice_count == 1 ? 18 : 15);
            lv_obj_align(pip, LV_ALIGN_CENTER, coords[p][0] * size / 4, coords[p][1] * size / 4);
            lv_obj_set_style_radius(pip, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(pip, lv_color_hex(i ? 0x9D343C : BG), 0);
            lv_obj_set_style_bg_opa(pip, LV_OPA_COVER, 0);
            lv_obj_clear_flag(pip, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(pip, LV_OBJ_FLAG_SCROLLABLE);
        }
        show_die(i, i + 1);
    }
    dice_caption = text(surface, "Rolling...", 0, 86, 250, &lv_font_montserrat_24, GOLD);
    dice_hint = text(surface, "", 0, 130, 200, &lv_font_montserrat_14, MUTED);
}
void update_draft() {
    lv_label_set_text_fmt(draft_labels[0],"ME    %d",draft_life[0]);
    lv_label_set_text_fmt(draft_labels[1],"YOU    %d",draft_life[1]);
    lv_label_set_text_fmt(draft_labels[2],"%d min",draft_minutes);
}
void render_new_game() {
    heading("NEW GAME", "Set both starting life totals");
    button(root, "CC", -86, -61, 76, 44, PickCC, 0, draft_format == Format::CC ? 0x6F3C3E : PANEL);
    button(root, "Silver Age", 15, -61, 116, 44, PickSilver, 0, draft_format == Format::SilverAge ? 0x6F3C3E : PANEL);
    button(root, "...", 108, -61, 48, 44, PickCustom);
    draft_labels[0]=text(root, "", 0, -8, 170, &lv_font_montserrat_24, BLUE);
    button(root, "-", -106, -8, 54, 46, DraftP1Minus); button(root, "+", 106, -8, 54, 46, DraftP1Plus);
    draft_labels[1]=text(root, "", 0, 45, 170, &lv_font_montserrat_24, RED);
    button(root, "-", -106, 45, 54, 46, DraftP2Minus); button(root, "+", 106, 45, 54, 46, DraftP2Plus);
    draft_labels[2]=text(root, "", 0, 95, 104);
    update_draft();
    button(root, "-5", -79, 95, 52, 42, DraftTimeMinus); button(root, "+5", 79, 95, 52, 42, DraftTimePlus);
    button(root, "Back", -56, 137, 94, 42, GoHub);
    button(root, "Start", 56, 137, 94, 42, StartMatch, 0, 0x683A3D);
}
void render_counters() {
    heading("INDICATORS");
    button(root, player_names[selected_player], 0, -83, 200, 42, SwitchPlayer);
    for (unsigned i = 0; i < COUNTER_COUNT; ++i) {
        char buf[60]; snprintf(buf, sizeof(buf), "%s\n%ld", counter_names[i], static_cast<long>(model.state().counters[selected_player][i]));
        button(root, buf, i % 2 ? 68 : -68, -35 + (i / 2) * 56, 128, 50, SelectCounter, i);
    }
    footer();
}
void update_value() {
    if (!value_label) return;
    if (page == Page::Counter) {
        lv_label_set_text_fmt(value_label, "%d", int(model.state().counters[selected_player][selected_counter]));
        return;
    }
    if (page != Page::Token || selected_token < 0) return;
    const auto &token = model.state().tokens[selected_token];
    const auto *definition = find_token(token.id);
    if (!definition) return;
    char amount[24];
    if (token_life_mode)
        snprintf(amount, sizeof(amount), "%s %ld", definition->health[0] ? "Life" : "Counter", long(token.life));
    else
        snprintf(amount, sizeof(amount), "x%ld", long(token.quantity));
    const auto *font = lv_obj_get_style_text_font(value_label, 0);
    int line_width = lv_text_get_width(definition->name, strlen(definition->name), font, 0)
                   + lv_text_get_width(amount, strlen(amount), font, 0)
                   + lv_text_get_width("   ", 3, font, 0);
    lv_label_set_text_fmt(value_label, "%s%s#C9A66C %s#", definition->name,
                          line_width <= TOKEN_TITLE_WIDTH ? "   " : "\n", amount);
    if (definition->power[0] || definition->defense[0] || definition->health[0]) {
        char life[12];
        snprintf(life, sizeof(life), "%ld", long(token.life));
        lv_label_set_text_fmt(token_stats_label, "PWR %s   DEF %s   LIFE %s%s",
                              definition->power[0] ? definition->power : "-",
                              definition->defense[0] ? definition->defense : "-",
                              definition->health[0] ? life : "-", token.tapped ? "   TAPPED" : "");
    } else {
        lv_label_set_text_fmt(token_stats_label, "%s%s", definition->type, token.tapped ? "   TAPPED" : "");
    }
}
void render_counter() {
    char subtitle[60]; snprintf(subtitle,sizeof(subtitle),"%s / MANUAL",player_names[selected_player]);
    heading(counter_names[selected_counter], subtitle);
    arc(0, 359, 100, selected_player ? RED : BLUE);
    value_label = text(root, "0", 0, -14, 220, &lv_font_montserrat_72);
    button(root, "-", -90, 57, 76, 62, CounterMinus);
    button(root, "+", 90, 57, 76, 62, CounterPlus);
    button(root, LV_SYMBOL_LEFT, 0, 57, 64, 54, Undo);
    button(root, "Clear", 0, -70, 104, 38, ClearCounter);
    footer(GoCounters);
    update_value();
}
int alphabet_group(const TokenDefinition &token) {
    const char initial = token.name[0];
    if (initial <= 'F') return 2;
    if (initial <= 'L') return 3;
    if (initial <= 'R') return 4;
    return 5;
}
bool library_matches(const TokenDefinition &t) {
    if (library_group == 0) return model.is_favorite(t.id);
    if (library_group == 1) return t.id == model.state().recent_token;
    return alphabet_group(t) == library_group;
}
void render_library_groups() {
    heading("TOKEN LIBRARY", "Favorites, recent and A-Z");
    const char *names[] = {"Favorites", "Recent", "A - F", "G - L", "M - R", "S - Z"};
    for (int i = 0; i < 6; ++i) button(root, names[i], i % 2 ? 68 : -68, -43 + (i / 2) * 57, 128, 50, SelectGroup, i);
    button(root, "On table", -62, 128, 112, 42, GoActive);
    button(root, "Back", 62, 128, 112, 42, GoHub);
}
void render_library() {
    heading("CHOOSE TOKEN");
    unsigned count = 0;
    for (size_t i = 0; i < token_catalog_size; ++i) if (library_matches(token_catalog[i])) ++count;
    unsigned pages = (count + 2) / 3;
    if (!pages) pages = 1;
    if (library_page >= static_cast<int>(pages)) library_page = pages - 1;
    unsigned match = 0, row = 0;
    for (size_t i = 0; i < token_catalog_size; ++i) {
        if (!library_matches(token_catalog[i])) continue;
        if (match++ < unsigned(library_page * 3)) continue;
        if (row == 3) break;
        button(root, token_catalog[i].name, 0, -50 + row * 60, 256, 54, SelectToken, i);
        ++row;
    }
    if (!count) text(root, library_group ? "No recent token" : "No favorites yet\nBrowse A-Z to add one", 0, -15, 236);
    char buf[40]; snprintf(buf, sizeof(buf), "%d / %u", library_page + 1, pages);
    text(root, buf, 0, -96, 72, &lv_font_montserrat_12, MUTED);
    button(root, LV_SYMBOL_LEFT, -82, 126, 54, 42, LibraryPrevious);
    button(root, LV_SYMBOL_RIGHT, 82, 126, 54, 42, LibraryNext, pages);
    button(root, "Back", 0, 126, 92, 42, GoTokens);
}
void shade_art_label(lv_obj_t *label) {
    lv_obj_set_style_bg_color(label, lv_color_hex(BG), 0);
    lv_obj_set_style_bg_opa(label, 210, 0);
    lv_obj_set_style_radius(label, 8, 0);
}
void draw_token_band() {
    // Only the top edge of this large circle enters the round viewport.
    constexpr int diameter = 1100;
    auto *band = lv_obj_create(root);
    lv_obj_remove_style_all(band);
    lv_obj_set_size(band, diameter, diameter);
    lv_obj_align(band, LV_ALIGN_TOP_MID, 0, 204);
    lv_obj_set_style_radius(band, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(band, lv_color_hex(TOKEN_BAND), 0);
    lv_obj_set_style_bg_opa(band, 238, 0);
    lv_obj_set_style_border_color(band, lv_color_hex(TOKEN_TRIM), 0);
    lv_obj_set_style_border_width(band, 1, 0);
    lv_obj_clear_flag(band, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(band, LV_OBJ_FLAG_SCROLLABLE);
}
const lv_font_t *token_title_font(const char *name) {
    if (lv_text_get_width(name, strlen(name), &lv_font_montserrat_20, 0) + 44 <= TOKEN_TITLE_WIDTH)
        return &lv_font_montserrat_20;
    if (lv_text_get_width(name, strlen(name), &lv_font_montserrat_16, 0) <= TOKEN_TITLE_WIDTH)
        return &lv_font_montserrat_16;
    return &lv_font_montserrat_14;
}
void show_token_image(uint32_t id, int variant = -1) {
    if (const auto *art = art_image(&id, 1, variant)) {
        lv_image_set_src(token_image, art);
        lv_obj_remove_flag(token_image, LV_OBJ_FLAG_HIDDEN);
    } else lv_obj_add_flag(token_image, LV_OBJ_FLAG_HIDDEN);
}
void update_token_artwork() {
    const uint32_t id = viewed_token_id();
    show_token_image(id, int(token_art_preview));
    lv_label_set_text_fmt(token_art_detail, "%u / %u", token_art_preview + 1, art_variants(id));
}
void render_token() {
    const uint32_t id = viewed_token_id();
    const auto *definition = find_token(id);
    if (!definition) { request(token_return); return; }
    token_image = lv_image_create(root);
    lv_obj_center(token_image);
    show_token_image(id);
    draw_token_band();
    button(root, "Tokens", -42, 151, 76, 32, BackTokenList, TOKEN_BAND);
    button(root, "Match", 42, 151, 76, 32, GoHome, TOKEN_BAND);
    if (selected_token < 0) {
        text(root, definition->name, 0, 58, TOKEN_TITLE_WIDTH, token_title_font(definition->name));
        text(root, definition->type, 0, 82, 244, &lv_font_montserrat_12);
        const bool on_table = model.find_token_group(id) >= 0;
        button(root, on_table ? "Edit on table" : "Add to table", -24, 112, 144, 36, OpenTokenGroup, 0, 0x34555D);
        button(root, "...", 84, 112, 54, 36, TokenActions, 0, TOKEN_BAND);
        return;
    }
    value_label = text(root, "", 0, 59, TOKEN_TITLE_WIDTH, token_title_font(definition->name));
    lv_label_set_recolor(value_label, true);
    token_stats_label = text(root, "", 0, 85, 251, &lv_font_montserrat_12, INK);
    button(root, "-", -72, 112, 61, 36, TokenMinus, TOKEN_BAND);
    button(root, "...", 0, 112, 62, 36, TokenActions, TOKEN_BAND);
    button(root, "+", 72, 112, 61, 36, TokenPlus, TOKEN_BAND);
    update_value();
}
void render_token_rules() {
    const auto *definition = find_token(preview_token_id);
    if (!definition) { request(token_return); return; }
    text(root, "RULES", 0, -130, 176, &lv_font_montserrat_14, GOLD);
    text(root, definition->name, 0, -100, TOKEN_TITLE_WIDTH, &lv_font_montserrat_18);
    auto *body = lv_obj_create(root);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, 252, 155);
    lv_obj_align(body, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(body, lv_color_hex(MUTED), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(body, LV_OPA_70, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(body, 3, LV_PART_SCROLLBAR);
    auto *rules = text(body, definition->rules[0] ? definition->rules : "No rules text.", 0, 0, 238, &token_rules_font);
    lv_obj_set_style_text_align(rules, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_line_space(rules, 4, 0);
    lv_obj_align(rules, LV_ALIGN_TOP_LEFT, 4, 3);
    text(root, definition->type, 0, 95, 244, &lv_font_montserrat_12, MUTED);
    button(root, "Tokens", -62, 132, 106, 42, BackTokenList);
    button(root, "Artwork", 62, 132, 106, 42, ToggleTokenRules, 0, 0x34555D);
}
void render_token_artwork() {
    const uint32_t id = viewed_token_id();
    const auto *definition = find_token(id);
    if (!definition) { request(token_return); return; }
    token_image = lv_image_create(root);
    lv_obj_center(token_image);
    shade_art_label(text(root, definition->name, 0, -122, 225, &lv_font_montserrat_22));
    token_art_detail = text(root, "", 0, 71, 86, &lv_font_montserrat_16);
    shade_art_label(token_art_detail);
    button(root, LV_SYMBOL_LEFT, -98, 71, 58, 46, TokenArtworkStep, -1);
    button(root, LV_SYMBOL_RIGHT, 98, 71, 58, 46, TokenArtworkStep, 1);
    button(root, "Cancel", -62, 130, 108, 44, CancelTokenArtwork);
    button(root, "Use art", 62, 130, 108, 44, SaveTokenArtwork, 0, 0x34555D);
    update_token_artwork();
}
void render_token_actions() {
    const uint32_t id = viewed_token_id();
    const auto *d = find_token(id);
    if (!d) { request(token_return); return; }
    heading("TOKEN OPTIONS");
    text(root, d->type, 0, -101, 232, &lv_font_montserrat_12, MUTED);
    char buf[80]; snprintf(buf, sizeof(buf), "PWR %s   DEF %s   LIFE %s", d->power[0] ? d->power : "-", d->defense[0] ? d->defense : "-", d->health[0] ? d->health : "-");
    text(root, buf, 0, -81, 260, &lv_font_montserrat_14, MUTED);
    const bool multiple_artworks = art_variants(id) > 1;
    const char *favorite = model.is_favorite(id) ? "Unfavorite" : "Favorite";
    if (selected_token < 0) {
        if (multiple_artworks) button(root, "Artwork", 0, -34, 176, 46, GoTokenArtwork, 0, 0x34555D);
        button(root, favorite, 0, multiple_artworks ? 22 : -34, 176, 46, Favorite);
        footer(SelectActive, "Token");
        return;
    }
    const auto &t = model.state().tokens[selected_token];
    if (multiple_artworks) button(root, "Artwork", 0, -51, 176, 38, GoTokenArtwork, 0, 0x34555D);
    const int first = multiple_artworks ? -10 : -36;
    const int second = multiple_artworks ? 37 : 22;
    const int third = multiple_artworks ? 84 : 80;
    const int height = multiple_artworks ? 42 : 52;
    button(root, favorite, -68, first, 128, height, Favorite);
    button(root, t.tapped ? "Ready" : "Tap", 68, first, 128, height, TokenMode, 1);
    button(root, "New group", -68, second, 128, height, TokenDuplicate);
    button(root, token_life_mode ? "Quantity" : (d->health[0] ? "Life" : "Counter"), 68, second, 128, height, TokenMode, 0);
    button(root, "Undo", -68, third, 128, multiple_artworks ? height : 48, Undo);
    button(root, "Remove", 68, third, 128, multiple_artworks ? height : 48, TokenRemove);
    button(root,"Display",-62,132,112,44,ShowTable);
    button(root,"Token",62,132,112,44,SelectActive);
}
void render_token_tag(unsigned index, const char *name, const char *amount, int x, int y) {
    const auto *font = &lv_font_montserrat_14;
    constexpr int padding = 9, max_width = 122;
    const int gap = amount[0] ? 5 : 0;
    int amount_width = lv_text_get_width(amount, strlen(amount), font, 0);
    int name_width = lv_text_get_width(name, strlen(name), font, 0);
    int available = max_width - 2 * padding - gap - amount_width;
    if (name_width > available) name_width = available;
    auto *tag = table_tags[index];
    if (tag) {
        lv_obj_set_size(tag,name_width+gap+amount_width+2*padding,29);
        auto *caption=lv_obj_get_child(tag,0);
        lv_obj_set_width(caption,name_width);
        lv_label_set_text(caption,name);
        lv_label_set_text(lv_obj_get_child(tag,1),amount);
        return;
    }
    table_tags[index]=tag=lv_obj_create(root);
    lv_obj_remove_style_all(tag);
    lv_obj_set_size(tag, name_width + gap + amount_width + 2 * padding, 29);
    lv_obj_align(tag, LV_ALIGN_CENTER, x, y);
    lv_obj_set_style_bg_color(tag, lv_color_hex(TOKEN_BAND), 0);
    lv_obj_set_style_bg_opa(tag, 238, 0);
    lv_obj_set_style_radius(tag, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(tag, lv_color_hex(TOKEN_TRIM), 0);
    lv_obj_set_style_border_width(tag, 1, 0);
    lv_obj_clear_flag(tag, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(tag, LV_OBJ_FLAG_SCROLLABLE);
    auto *caption = text(tag, name, 0, 0, name_width, font);
    lv_obj_set_height(caption, font->line_height);
    lv_label_set_long_mode(caption, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(caption, LV_ALIGN_LEFT_MID, padding - 1, 0);
    {
        auto *counter = text(tag, amount, 0, 0, LV_SIZE_CONTENT, font, GOLD);
        lv_obj_align(counter, LV_ALIGN_RIGHT_MID, 1 - padding, 0);
    }
}
void update_table_tags();
void render_token_table() {
    memset(table_tags,0,sizeof(table_tags));
    if (!display_count) { request(Page::ActiveTokens); return; }
    auto *surface=lv_image_create(root);
    const auto *art=art_image(display_ids,display_count);
    if (art) lv_image_set_src(surface,art);
    else { lv_obj_set_size(surface,360,360); lv_obj_set_style_bg_color(surface,lv_color_hex(PANEL),0); lv_obj_set_style_bg_opa(surface,LV_OPA_COVER,0); }
    lv_obj_center(surface); lv_obj_add_flag(surface,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(surface,[](lv_event_t *) {
        lv_point_t point{}; auto *input=lv_indev_active(); if(!input)return;
        lv_indev_get_point(input,&point);
        uint32_t id = display_ids[art_sector(display_count, point.x, point.y)];
        int slot = model.find_token_group(id);
        if (slot < 0) preview_token(id, Page::TokenTable);
        else open_token(slot, Page::ActiveTokens);
    },LV_EVENT_CLICKED,nullptr);
    if (display_count == 1) draw_token_band();
    update_table_tags();
    button(root,"Tokens",0,-136,102,38,GoActive);
}
void update_table_tags() {
    for(unsigned i=0;i<display_count;++i) {
        const auto *definition=find_token(display_ids[i]); int quantity=0; unsigned tapped=0,groups=0;
        for(const auto &token:model.state().tokens) if(token.id==display_ids[i]) {quantity+=token.quantity;tapped+=!!token.tapped;++groups;}
        char amount[18]{};
        if (groups) snprintf(amount, sizeof(amount), "x%d%s", quantity, tapped ? (tapped == groups ? " T" : " T*") : "");
        if (display_count == 1) {
            if (!table_tags[i]) table_tags[i]=text(root, "", 0, 85, TOKEN_TITLE_WIDTH, &lv_font_montserrat_20);
            auto *caption=table_tags[i];
            lv_label_set_recolor(caption, true);
            if (groups) lv_label_set_text_fmt(caption, "%s   #C9A66C %s#", definition->name, amount);
            else lv_label_set_text(caption, definition->name);
            continue;
        }
        static const int positions[3][4][2] = {
            {{76, 76}, {-76, 76}},
            {{83, -78}, {0, 109}, {-83, -78}},
            {{76, -103}, {76, 104}, {-76, 104}, {-76, -103}}
        };
        const auto &position = positions[display_count - 2][i];
        const char *name = strcmp(definition->name, "Aether Ashwing") == 0 ? "Ashwing" : definition->name;
        render_token_tag(i, name, amount, position[0], position[1]);
    }
}
int index_of(const uint32_t *ids, unsigned count, uint32_t id) {
    for (unsigned i=0;i<count;++i) if (ids[i]==id) return i;
    return -1;
}
void open_picker() {
    available_count=selected_count=picker_page=0;
    selection={};
    picker_return=page;
    for (const auto &t:model.state().tokens)
        if (t.id && index_of(available,available_count,t.id)<0) available[available_count++]=t.id;
    if (!available_count) { message("Choose a Token first.",Notice,page); return; }
    for (uint32_t id:remembered.ids)
        if (id && index_of(available,available_count,id)>=0 && index_of(selection.ids,selected_count,id)<0)
            selection.ids[selected_count++]=id;
    if (!selected_count) {
        selected_count=available_count>4?4:available_count;
        memcpy(selection.ids,available,selected_count*sizeof(uint32_t));
    }
    request(Page::DisplayPicker);
}
void render_picker() {
    char title[48];
    unsigned pages=(available_count+2)/3;
    snprintf(title,sizeof(title),"%u / 4 selected     Page %u / %u",selected_count,picker_page+1,pages);
    heading("DISPLAY TOKENS",title);
    for (unsigned row=0;row<3;++row) {
        unsigned i=picker_page*3+row;
        if (i>=available_count) break;
        const auto *token=find_token(available[i]);
        int pos=index_of(selection.ids,selected_count,available[i]);
        char label[100];
        if (pos>=0) snprintf(label,sizeof(label),"%d   %s",pos+1,token->name);
        else snprintf(label,sizeof(label),"%s",token->name);
        auto *b=button(root,label,0,-59+int(row)*46,260,42,ToggleDisplay,i,pos<0?PANEL:0x34555D);
        style_text(lv_obj_get_child(b,0),&lv_font_montserrat_14,pos<0?INK:GOLD);
    }
    if (picker_page) button(root,LV_SYMBOL_LEFT,-98,78,62,36,DisplayPage,-1);
    if (picker_page+1<pages) button(root,LV_SYMBOL_RIGHT,98,78,62,36,DisplayPage,1);
    text(root,selected_count==4?"Deselect to swap":"Tap to select",0,78,130,&lv_font_montserrat_12,MUTED);
    button(root,"Cancel",-55,123,98,42,CancelDisplay);
    auto *show=button(root,"Display",55,123,98,42,ApplyDisplay,0,0x34555D);
    if (!selected_count) lv_obj_add_state(show,LV_STATE_DISABLED);
}
void render_active() {
    heading("ON THE TABLE");
    button(root,"Display up to 4",0,-82,180,34,ShowTable);
    unsigned seen = 0, row = 0, count = 0;
    for (const auto &t : model.state().tokens) if (t.id) ++count;
    unsigned pages = (count + 2) / 3; if (!pages) pages = 1;
    if (library_page >= int(pages)) library_page = pages - 1;
    unsigned start = library_page * 3;
    for (unsigned i = 0; i < TOKEN_SLOTS; ++i) {
        const auto &t = model.state().tokens[i]; if (!t.id) continue;
        if (seen++ < start) continue; if (row == 3) break;
        const auto *d = find_token(t.id); char buf[110];
        snprintf(buf, sizeof(buf), "%s\n#%u  x%ld  %s %ld%s", d->name, i + 1, static_cast<long>(t.quantity), d->health[0] ? "Life" : "Ctr", static_cast<long>(t.life), t.tapped ? "  TAPPED" : "");
        auto *group = button(root, buf, 0, -33 + row++ * 54, 256, 46, SelectActive, i + 1);
        style_text(lv_obj_get_child(group, 0), &lv_font_montserrat_14, INK);
    }
    if (!count) text(root, "No tokens on table", 0, -10, 240);
    button(root, LV_SYMBOL_LEFT, -82, 126, 54, 42, LibraryPrevious);
    button(root, LV_SYMBOL_RIGHT, 82, 126, 54, 42, LibraryNext, pages);
    button(root, "Back", 0, 126, 92, 42, GoTokens);
}
void render_history() {
    int pages=(model.state().history_count+2)/3;
    if (pages<1) pages=1;
    if (history_page>=pages) history_page=pages-1;
    char detail[50];
    snprintf(detail,sizeof(detail),"Latest first     %d / %d",history_page+1,pages);
    heading("HISTORY",detail);
    for (int i=0;i<3;++i) {
        const Event *e=model.history(history_page*3+i);
        if (!e) break;
        char first[120], second[90];
        if (e->domain==Domain::Life || e->domain==Domain::Counter) {
            bool life=e->domain==Domain::Life;
            snprintf(first,sizeof(first),"%s  /  %s",player_names[life?e->target:e->target/COUNTER_COUNT],
                     life?"Life":counter_names[e->target%COUNTER_COUNT]);
        } else {
            const auto *token=find_token(model.state().tokens[e->target].id);
            const char *field=e->domain==Domain::TokenQuantity?"Qty":e->domain==Domain::TokenTapped?"State":
                              token && *token->health?"Life":"Counter";
            snprintf(first,sizeof(first),"%s  #%u  /  %s",token?token->name:"Token",unsigned(e->target+1),field);
        }
        char change[40];
        if (e->domain==Domain::TokenTapped)
            snprintf(change,sizeof(change),"%s",e->after?"Ready > Tapped":"Tapped > Ready");
        else snprintf(change,sizeof(change),"%d > %d   (%+d)",int(e->before),int(e->after),int(e->after-e->before));
        snprintf(second,sizeof(second),"%02u:%02u     %s",unsigned(e->second/60),unsigned(e->second%60),change);
        int y=-62+i*60;
        auto *label=text(root,first,0,y,272,&lv_font_montserrat_14);
        lv_label_set_long_mode(label,LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_height(label,18);
        text(root,second,0,y+22,268,&lv_font_montserrat_14,
             e->domain==Domain::TokenTapped?GOLD:e->after>e->before?0x88D6AC:0xF58F8F);
    }
    if (!model.state().history_count) text(root, "No changes yet", 0, 0, 200);
    button(root, LV_SYMBOL_LEFT, -82, 126, 54, 42, HistoryPrevious);
    button(root, "Undo", 0, 126, 92, 42, Undo);
    button(root, LV_SYMBOL_RIGHT, 82, 126, 54, 42, HistoryNext);
    button(root, LV_SYMBOL_HOME, 105, -104, 44, 44, GoHub);
}
void update_diagnostics() {
    auto d=platform_diagnostics();
    diagnostic_at=last_now;
    char info[280];
    snprintf(info,sizeof(info),
        "RAM free   %u KiB\nLargest block   %u KiB\nPSRAM free   %u KiB\nStack min free   %u B\n"
        "Storage free   %u KiB\nUptime   %uh %02um %02us\nImage errors   %u\nLast reset   %s",
        unsigned(d.ram/1024),unsigned(d.largest/1024),unsigned(d.psram/1024),unsigned(d.stack),
        unsigned(d.storage/1024),unsigned(d.uptime/3600),unsigned(d.uptime/60%60),unsigned(d.uptime%60),
        art_failures(),d.reset);
    lv_label_set_text(diagnostic_label,info);
}
void render_diagnostics() {
    char title[56];
    snprintf(title,sizeof(title),"FAB PUCK   v%s",wireless_version());
    heading("DIAGNOSTICS",title);
    diagnostic_label=text(root,"",0,10,280,&lv_font_montserrat_16);
    lv_obj_set_style_text_line_space(diagnostic_label,5,0);
    update_diagnostics();
    footer(GoSettings);
}
void update_settings() {
    float percent=platform_battery();
    char buf[60];
    if (save_failed) snprintf(buf,sizeof(buf),"Match save failed - retrying");
    else if (judge_failed) snprintf(buf,sizeof(buf),"Judge save failed - retrying");
    else if (storage_record_error()) snprintf(buf,sizeof(buf),"CSV storage error");
    else if (storage_record_limited()) snprintf(buf,sizeof(buf),"CSV recording limit");
    else if (display_dirty) snprintf(buf,sizeof(buf),"Display preset pending");
    else if (isfinite(percent)) snprintf(buf,sizeof(buf),"BATTERY  %.0f%%",percent);
    else snprintf(buf,sizeof(buf),"BATTERY  --");
    lv_label_set_text(battery_label,buf);
    lv_obj_set_style_text_color(battery_label,lv_color_hex(persistence_warning()?RED:MUTED),0);
    lv_label_set_text_fmt(brightness_label,"Brightness %d%%",brightness);
    lv_label_set_text(sound_label,sound?"Sound: on":"Sound: off");
}
void render_settings() {
    heading("DEVICE SETTINGS");
    battery_label=text(root,"",0,-97,254,&lv_font_montserrat_14,MUTED);
    brightness_label=lv_obj_get_child(button(root,"",0,-65,244,38,Brightness),0);
    sound_label=lv_obj_get_child(button(root,"",0,-22,244,38,Sound),0);
    button(root,"Calibrate",-66,21,124,38,Calibrate);
    button(root,"Reset touch",66,21,124,38,ResetCalibration);
    button(root,"Power",-62,64,112,38,GoPower);
    button(root,"Phone",62,64,112,38,GoWireless);
    button(root,"Diagnostics",-46,114,126,40,GoDiagnostics,0,0x34555D);
    button(root,"Back",69,114,86,40,GoHub);
    update_settings();
}
void render_wireless() {
    heading("PHONE MANAGER",wireless_active()?"Connect your phone to this Wi-Fi":"Offline until you enable Wi-Fi");
    if(wireless_active()) {
        text(root,wireless_ssid(),0,-53,270,&lv_font_montserrat_18,GOLD);
        text(root,"Password",0,-22,170,&lv_font_montserrat_12,MUTED);
        text(root,wireless_password(),0,1,250,&lv_font_montserrat_20);
        text(root,"http://192.168.4.1",0,40,260,&lv_font_montserrat_20,GOLD);
        button(root,"Stop Wi-Fi",0,82,190,44,WirelessToggle);
    } else {
        text(root,storage_ready()?"Tokens, favorites, settings,\nmatch CSV and firmware updates":"Storage not installed.\nFlash the artwork filesystem\nto enable images and records.",0,-10,260,&lv_font_montserrat_16,MUTED);
        button(root,"Enable Wi-Fi",0,78,200,50,WirelessToggle);
    }
    footer(role==Role::Judge?JudgeShowRecords:GoSettings);
}
void update_power() {
    unsigned dim=platform_dim_seconds(), sleep=platform_sleep_seconds();
    if (dim) lv_label_set_text_fmt(dim_label,"Dim after %us",dim);
    else lv_label_set_text(dim_label,"Auto-dim: off");
    if (sleep) lv_label_set_text_fmt(sleep_label,"Screen off after %us",sleep);
    else lv_label_set_text(sleep_label,"Screen off: never");
}
void render_power() {
    heading("POWER", "Tap to cycle through options");
    dim_label=lv_obj_get_child(button(root,"",0,-42,252,56,AutoDim),0);
    sleep_label=lv_obj_get_child(button(root,"",0,24,252,56,Sleep),0);
    update_power();
    text(root, "Touch wakes the screen.\nThe clock keeps running.", 0, 85, 244, &lv_font_montserrat_14, MUTED);
    button(root,"Back",-62,132,112,46,GoSettings);
    button(root,"Restart",62,132,112,46,Restart);
}
void render_roles() {
    lv_obj_set_style_clip_corner(root, true, 0);
    auto *player = button(root, "Player", 0, -90, 360, 180, PickPlayer, 0, 0x602D35);
    auto *judge = button(root, "Judge", 0, 90, 360, 180, PickJudge, 0, 0x244951);
    lv_obj_t *halves[] = {player, judge};
    for (auto *half : halves) {
        lv_obj_set_style_radius(half, 0, 0);
        lv_obj_set_style_border_width(half, 0, 0);
        style_text(lv_obj_get_child(half, 0), &lv_font_montserrat_36, INK);
    }
}
unsigned judge_call_elapsed() {
    return uint32_t(last_now - judge_started) / 1000;
}
void update_judge_clock(unsigned seconds) {
    if (seconds == judge_drawn_seconds) return;
    judge_drawn_seconds = seconds;
    char clock[24];
    snprintf(clock, sizeof(clock), "%02u:%02u", seconds / 60, seconds % 60);
    lv_label_set_text(judge_clock_label, clock);
}
unsigned judge_countdown_remaining() {
    uint32_t elapsed = last_now - judge_countdown_started;
    if (elapsed >= judge_countdown_duration) return 0;
    return (judge_countdown_duration - elapsed + 999) / 1000;
}
void render_judge() {
    heading("JUDGE",judge_failed ? "Save failed - retrying" : "");
    char label[32];
    if (judge_running) {
        snprintf(label, sizeof(label), "Round %u  /  Table %u", judge_round, judge_table);
        text(root, label, 0, -76, 238, &lv_font_montserrat_18, BLUE);
    } else {
        snprintf(label, sizeof(label), "Round %u", judge_round);
        button(root, label, -62, -73, 112, 42, JudgeEditNumber, JudgeRound);
        if (judge_table) snprintf(label, sizeof(label), "Table %u", judge_table);
        else snprintf(label, sizeof(label), "Set table");
        button(root, label, 62, -73, 112, 42, JudgeEditNumber, JudgeTable);
    }
    judge_clock_label = text(root, "", 0, -5, 240, &lv_font_montserrat_48);
    update_judge_clock(judge_running ? judge_call_elapsed() : 0);
    button(root, judge_running ? "Finish call" : "Start call", -66, 64, 122, 52, JudgeToggleCall);
    button(root, "Countdown", 66, 64, 122, 52, JudgeEditNumber, JudgeMinutes, 0x34555D);
    button(root, "Mode", -62, 130, 106, 42, GoRoles);
    snprintf(label, sizeof(label), "Records %u", judge_count);
    button(root, label, 62, 130, 106, 42, JudgeShowRecords);
}
void update_number() {
    bool minutes=judge_number_field==JudgeMinutes;
    bool valid=judge_number && (!minutes || judge_number<=JUDGE_MAX_MINUTES);
    if (judge_number) lv_label_set_text_fmt(number_label,minutes?"%u min":"%u",judge_number);
    else lv_label_set_text(number_label,"-");
    lv_obj_set_style_text_color(number_label,lv_color_hex(judge_number&&!valid?RED:BLUE),0);
    lv_obj_set_style_bg_color(number_submit,lv_color_hex(valid?0x34555D:PANEL),0);
    if (valid) lv_obj_remove_state(number_submit,LV_STATE_DISABLED);
    else lv_obj_add_state(number_submit,LV_STATE_DISABLED);
}
void render_judge_number() {
    bool minutes = judge_number_field == JudgeMinutes;
    heading(minutes ? "COUNTDOWN" : judge_number_field == JudgeRound ? "ROUND NUMBER" : "TABLE NUMBER");
    if (minutes) {
        char range[24];
        snprintf(range, sizeof(range), "1-%u minutes", JUDGE_MAX_MINUTES);
        text(root, range, 0, -102, 180, &lv_font_montserrat_12, MUTED);
    }
    number_label=text(root,"",0,minutes?-75:-83,180,&lv_font_montserrat_28);
    for (int digit = 1; digit <= 9; ++digit) {
        char input[] = {char('0' + digit), '\0'};
        button(root, input, ((digit - 1) % 3 - 1) * 70, -40 + ((digit - 1) / 3) * 44,
               60, 38, JudgeDigit, digit);
    }
    button(root, LV_SYMBOL_BACKSPACE, -70, 92, 60, 38, JudgeErase);
    button(root, "0", 0, 92, 60, 38, JudgeDigit);
    number_submit=button(root,minutes?"Start":"Set",70,92,60,38,JudgeSetNumber);
    update_number();
    button(root, "Cancel", 0, 138, 100, 38, JudgeHome);
}
void render_judge_countdown() {
    bool running = judge_countdown_duration != 0;
    heading(running ? "COUNTDOWN" : "TIME IS UP");
    judge_clock_label = text(root, "", 0, -8, 340, &lv_font_montserrat_72, running ? INK : RED);
    update_judge_clock(judge_countdown_remaining());
    footer(running ? JudgeStopCountdown : JudgeHome, running ? "Stop" : "Done");
}
void render_judge_review() {
    char label[48];
    snprintf(label, sizeof(label), "Round %u  /  Table %u", judge_call.round, judge_call.table);
    heading("TIME EXTENSION", label);
    snprintf(label, sizeof(label), "Call time  %02u:%02u", judge_call.seconds / 60, judge_call.seconds % 60);
    text(root, label, 0, -47, 250, &lv_font_montserrat_20, BLUE);
    text(root, "Approved extension", 0, -7, 194, &lv_font_montserrat_14, MUTED);
    snprintf(label, sizeof(label), "%u min", judge_call.extension);
    extension_label=text(root, label, 0, 38, 126, &lv_font_montserrat_28);
    button(root, "-", -98, 38, 60, 46, JudgeAdjust, -1);
    button(root, "+", 98, 38, 60, 46, JudgeAdjust, 1);
    button(root, "Discard", -63, 118, 112, 48, JudgeDiscard);
    button(root, "Save", 63, 118, 112, 48, JudgeSave, 0, 0x34555D);
}
void render_judge_records() {
    heading("CALL RECORDS", judge_failed?"Save failed":"Saved calls");
    if (!judge_count) text(root, "No calls recorded", 0, 2, 250);
    unsigned first = judge_record_page * JUDGE_RECORDS_PER_PAGE;
    for (unsigned row = 0; row < JUDGE_RECORDS_PER_PAGE && first + row < judge_count; ++row) {
        const auto &record = judge_records[judge_count - 1 - first - row];
        char label[48];
        int y = -53 + int(row) * 56;
        snprintf(label, sizeof(label), "Round %u  /  Table %u", record.round, record.table);
        text(root, label, 0, y, 250, &lv_font_montserrat_18);
        snprintf(label, sizeof(label), "%02u:%02u  /  +%u min",
                 record.seconds / 60, record.seconds % 60, record.extension);
        text(root, label, 0, y + 22, 238, &lv_font_montserrat_14, BLUE);
    }
    button(root,"Phone",-98,-96,68,34,GoWireless);
    if (judge_count) button(root,"Clear",98,-96,66,34,JudgeClear);
    if (judge_record_page) button(root, LV_SYMBOL_LEFT, -83, 130, 46, 42, JudgeRecordPage, -1);
    button(root, "Back", 0, 130, 104, 42, JudgeHome);
    if (first + JUDGE_RECORDS_PER_PAGE < judge_count)
        button(root, LV_SYMBOL_RIGHT, 83, 130, 46, 42, JudgeRecordPage, 1);
}
void render() {
    artwork_needs_update = false;
    drawn_life[0] = drawn_life[1] = drawn_change[0] = drawn_change[1] = INT_MIN;
    drawn_seconds = UINT_MAX;
    drawn_running = drawn_save_error = -1;
    life_labels[0] = life_labels[1] = change_labels[0] = change_labels[1] = nullptr;
    life_arcs[0] = life_arcs[1] = nullptr;
    timer_label = value_label = battery_label = token_stats_label = nullptr;
    judge_clock_label = nullptr;
    judge_drawn_seconds = UINT_MAX;
    dice_caption = dice_hint = nullptr;
    memset(dice_faces, 0, sizeof(dice_faces));
    memset(dice_pips, 0, sizeof(dice_pips));
    binding_count = 0;
    if (!root) {
        root = lv_obj_create(lv_screen_active()); lv_obj_remove_style_all(root);
        lv_obj_set_size(root, 360, 360); lv_obj_center(root);
        lv_obj_set_style_bg_color(root, lv_color_hex(BG), 0);
        lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(root, 180, 0);
        lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    } else lv_obj_clean(root);
    lv_obj_set_style_clip_corner(root, false, 0);
    switch (page) {
    case Page::Splash: {
        auto *image = lv_image_create(root);
        lv_image_set_src(image, &ravenasobi_boot);
        lv_obj_center(image);
        break;
    }
    case Page::Dice: render_dice_choice(); break;
    case Page::Roles: render_roles(); break;
    case Page::Judge: render_judge(); break;
    case Page::JudgeNumber: render_judge_number(); break;
    case Page::JudgeReview: render_judge_review(); break;
    case Page::JudgeRecords: render_judge_records(); break;
    case Page::JudgeCountdown: render_judge_countdown(); break;
    case Page::DiceRoll: render_dice_roll(); break;
    case Page::Wireless: render_wireless(); break;
    case Page::TokenTable: render_token_table(); break;
    case Page::DisplayPicker: render_picker(); break;
    case Page::Diagnostics: render_diagnostics(); break;
    case Page::Match: render_match(); break;
    case Page::Hub: render_hub(); break;
    case Page::NewGame: render_new_game(); break;
    case Page::Counters: render_counters(); break;
    case Page::Counter: render_counter(); break;
    case Page::LibraryGroups: render_library_groups(); break;
    case Page::Library: render_library(); break;
    case Page::Token: render_token(); break;
    case Page::TokenRules: render_token_rules(); break;
    case Page::TokenActions: render_token_actions(); break;
    case Page::TokenArtwork: render_token_artwork(); break;
    case Page::ActiveTokens: render_active(); break;
    case Page::History: render_history(); break;
    case Page::Settings: render_settings(); break;
    case Page::Power: render_power(); break;
    case Page::Resume:
        heading("WELCOME BACK", "Saved game found; clock is paused");
        button(root, "Continue game", 0, -26, 248, 62, ResumeMatch);
        button(root, "New game", 0, 47, 248, 62, GoNew);
        button(root, "Tools", 0, 117, 120, 46, GoHub);
        break;
    case Page::Confirm:
        heading(confirmation == ClearTable || confirmation == ClearHistory ? "CLEAR ALL?" :
                confirmation == Notice ? "NOTICE" : "PLEASE CONFIRM");
        text(root, confirm_text, 0, -24, 252, &lv_font_montserrat_20);
        if (confirmation == Notice) button(root, "OK", 0, 66, 116, 58, ConfirmNo);
        else {
            button(root, "Cancel", -65, 66, 116, 58, ConfirmNo);
            button(root, confirmation == ClearTable || confirmation == ClearHistory ? "Yes" : "Confirm",
                   65, 66, 116, 58, ConfirmYes, 0, 0x683A3D);
        }
        break;
    }
}
void handle(Action action, int value) {
    if (action != LifeMinus && action != LifePlus) previous_life_tap = 0;
    switch (action) {
    case GoRoles:
        if (wireless_updating()) break;
        if (wireless_active()) wireless_stop();
        role = Role::Unselected;
        request(Page::Roles);
        break;
    case PickPlayer:
        role = Role::Player;
        request(player_entered && match_ready ? Page::Match : loaded ? Page::Resume : Page::NewGame);
        player_entered = true;
        break;
    case PickJudge:
        role=Role::Judge;
        if (interrupted) {
            const char *msg = interrupted==(JudgeState::Call|JudgeState::Countdown)
                ? "Call and countdown\ninterrupted by restart."
                : interrupted==JudgeState::Call ? "Call interrupted\nby restart." : "Countdown interrupted\nby restart.";
            message(msg,Notice,judge_pending?Page::JudgeReview:Page::Judge);
        } else request(judge_pending?Page::JudgeReview:Page::Judge);
        break;
    case JudgeHome: request(judge_pending ? Page::JudgeReview : Page::Judge); break;
    case JudgeEditNumber:
        judge_number_field = static_cast<JudgeNumberField>(value);
        judge_number = 0;
        request(Page::JudgeNumber);
        break;
    case JudgeDigit:
        if (judge_number <= 999) judge_number = judge_number * 10 + unsigned(value);
        update_number();
        break;
    case JudgeErase:
        judge_number /= 10;
        update_number();
        break;
    case JudgeSetNumber:
        if (!judge_number) break;
        if (judge_number_field == JudgeMinutes) {
            if (judge_number > JUDGE_MAX_MINUTES) break;
            judge_dirty=true;
            judge_countdown_started = last_now;
            judge_countdown_duration = judge_number * 60000u;
            platform_keep_display_awake(true);
            request(Page::JudgeCountdown);
            break;
        }
        judge_dirty=true;
        if (judge_number_field == JudgeRound) judge_round = judge_number;
        else judge_table = judge_number;
        request(Page::Judge);
        break;
    case JudgeStopCountdown:
        message("Stop the countdown?", JudgeStopCountdown, Page::JudgeCountdown);
        break;
    case JudgeToggleCall:
        if (judge_pending) break;
        if (judge_running) {
            judge_dirty=true;
            judge_call = {judge_round, judge_table, judge_call_elapsed(), 0};
            judge_running = false;
            judge_pending = true;
            request(Page::JudgeReview);
        } else if (judge_count == JUDGE_RECORD_LIMIT) {
            message("Call records are full.\nClear them to start another call.", Notice, Page::Judge);
        } else if (!judge_table) {
            judge_number_field = JudgeTable;
            judge_number = 0;
            request(Page::JudgeNumber);
        } else {
            judge_dirty=true;
            judge_started = last_now;
            judge_running = true;
            request(Page::Judge);
        }
        break;
    case JudgeAdjust: {
        int minutes = int(judge_call.extension) + value;
        if (minutes >= 0 && unsigned(minutes) <= JUDGE_MAX_MINUTES) judge_call.extension = unsigned(minutes);
        lv_label_set_text_fmt(extension_label,"%u min",unsigned(judge_call.extension));
        break;
    }
    case JudgeSave:
        if (!judge_pending || judge_count == JUDGE_RECORD_LIMIT) break;
        judge_dirty=true;
        judge_records[judge_count++] = judge_call;
        judge_pending = false;
        request(Page::Judge);
        break;
    case JudgeDiscard:
        judge_dirty=true;
        judge_pending = false;
        request(Page::Judge);
        break;
    case JudgeShowRecords:
        judge_record_page = 0;
        request(Page::JudgeRecords);
        break;
    case JudgeRecordPage:
        if (value < 0 && judge_record_page) --judge_record_page;
        if (value > 0 && (judge_record_page + 1) * JUDGE_RECORDS_PER_PAGE < judge_count)
            ++judge_record_page;
        request(Page::JudgeRecords);
        break;
    case JudgeClear:
        message("Clear all judge call records?", JudgeClear, Page::JudgeRecords);
        break;
    case GoWireless: request(Page::Wireless); break;
    case WirelessToggle:
        if(wireless_active())wireless_stop();
        else if(!wireless_start()) {message("Wi-Fi could not start.\nPlease try again.",Notice,Page::Wireless);break;}
        request(Page::Wireless);break;
    case BackTokenList: request(token_return); break;
    case ShowTable: open_picker(); break;
    case CancelDisplay: request(picker_return); break;
    case DisplayPage:
        if (value<0 && picker_page) --picker_page;
        if (value>0 && (picker_page+1)*3<available_count) ++picker_page;
        request(page); break;
    case ToggleDisplay: {
        if (unsigned(value)>=available_count) break;
        uint32_t id=available[value];
        int pos=index_of(selection.ids,selected_count,id);
        if (pos>=0) {
            for (unsigned i=pos+1;i<selected_count;++i) selection.ids[i-1]=selection.ids[i];
            selection.ids[--selected_count]=0;
        } else if (selected_count<4) selection.ids[selected_count++]=id;
        else break;
        request(page);
        break;
    }
    case ApplyDisplay:
        if (selected_count && app_show_tokens(selection.ids,selected_count) &&
            memcmp(&remembered,&selection,sizeof(selection))) {
            remembered=selection;
            display_dirty=true;
            display_attempt=last_now-2000u;
        }
        break;
    case GoDice: request(Page::Dice); break;
    case RollDice:
        dice_count = value == 2 ? 2 : 1;
        for (unsigned i = 0; i < dice_count; ++i) dice_result[i] = roll_d6(platform_random);
        dice_started = last_now; dice_frame = UINT32_MAX;
        dice_rolling = true; dice_dismiss_armed = false;
        request(Page::DiceRoll); break;
    case DismissDice:
        if (!dice_rolling && dice_dismiss_armed) request(Page::Dice);
        break;
    case GoHome: case ResumeMatch: request(Page::Match); break;
    case GoHub: request(Page::Hub); break;
    case GoNew:
        draft_format = model.state().format; draft_life[0] = model.state().initial[0]; draft_life[1] = model.state().initial[1];
        draft_minutes = model.state().duration / 60; request(Page::NewGame); break;
    case PickCC: case PickSilver:
        draft_format = action == PickCC ? Format::CC : Format::SilverAge;
        draft_life[0] = draft_life[1] = action == PickCC ? 40 : 20;
        draft_minutes = action == PickCC ? 55 : 35; request(Page::NewGame); break;
    case PickCustom: draft_format = Format::Custom; request(Page::NewGame); break;
    case DraftP1Minus: case DraftP1Plus: case DraftP2Minus: case DraftP2Plus: {
        int p = action == DraftP2Minus || action == DraftP2Plus;
        int delta = action == DraftP1Plus || action == DraftP2Plus ? 1 : -1;
        if (draft_life[p] + delta >= 1 && draft_life[p] + delta <= 999) draft_life[p] += delta;
        update_draft(); break;
    }
    case DraftTimeMinus: case DraftTimePlus:
        draft_minutes += action == DraftTimePlus ? 5 : -5;
        if (draft_minutes < 1) draft_minutes = 1; if (draft_minutes > 180) draft_minutes = 180;
        update_draft(); break;
    case StartMatch: message("Start a new game?\nLife, counters and table\ntokens will be reset.", StartMatch, Page::NewGame); break;
    case LifeMinus: case LifePlus: {
        int direction = action == LifePlus ? 1 : -1;
        int tap = direction * (value + 1);
        bool extend = tap == previous_life_tap && uint32_t(last_now - previous_life_tap_at) <= LIFE_TAP_WINDOW_MS;
        previous_life_tap = model.change_life(value, direction, extend) ? tap : 0;
        previous_life_tap_at = last_now;
        update_match();
        break;
    }
    case Undo:
        if (page == Page::Match) {
            for (unsigned i = 0; i < model.state().history_count; ++i) {
                const Event *e = model.history(i);
                if (e->domain == Domain::Life) { model.undo_last(Domain::Life, e->target); break; }
            }
            update_match();
        } else if (page == Page::Counter) {
            model.undo_last(Domain::Counter, selected_player * COUNTER_COUNT + selected_counter); update_value();
        } else if (page == Page::Token || page == Page::TokenActions) {
            model.undo_token(selected_token);
            if (page == Page::Token) update_value(); else request(page);
        } else { model.undo(); request(page); }
        break;
    case Timer: model.toggle_timer(); update_match(); break;
    case GoCounters: request(Page::Counters); break;
    case SelectCounter: selected_counter = value; request(Page::Counter); break;
    case CounterMinus: case CounterPlus: model.change_counter(selected_player, selected_counter, action == CounterPlus ? 1 : -1); update_value(); break;
    case SwitchPlayer: selected_player = 1 - selected_player; request(Page::Counters); break;
    case ClearCounter: message("Clear this counter?\nOther values stay saved.", ClearCounter, Page::Counter); break;
    case GoTokens: library_page = 0; request(Page::LibraryGroups); break;
    case SelectGroup: library_group = value; library_page = 0; request(Page::Library); break;
    case LibraryPrevious: if (library_page > 0) --library_page; request(page); break;
    case LibraryNext: if (library_page + 1 < value) ++library_page; request(page); break;
    case SelectToken: preview_token(token_catalog[value].id, Page::Library); break;
    case ToggleTokenRules: request(page == Page::TokenRules ? Page::Token : Page::TokenRules); break;
    case OpenTokenGroup: {
        const auto id = viewed_token_id();
        int slot = model.find_token_group(id);
        if (slot < 0) slot = model.use_token(id);
        if (slot >= 0) open_token(slot, token_return);
        else message("Table is full (8 groups).\nRemove a group from\nOn table first.", Notice, Page::Token);
        break;
    }
    case TokenMinus: case TokenPlus:
        model.change_token(selected_token, token_life_mode ? Domain::TokenLife : Domain::TokenQuantity, action == TokenPlus ? 1 : -1); update_value(); break;
    case TokenActions: request(Page::TokenActions); break;
    case GoTokenArtwork:
        token_art_preview = art_variant(viewed_token_id());
        request(Page::TokenArtwork);
        break;
    case TokenArtworkStep: {
        unsigned count = art_variants(viewed_token_id());
        token_art_preview = (int(token_art_preview) + int(count) + value) % count;
        artwork_needs_update = true;
        break;
    }
    case SaveTokenArtwork:
        if (art_select(viewed_token_id(), token_art_preview)) request(Page::Token);
        else message("Could not save artwork.", Notice, Page::TokenArtwork);
        break;
    case CancelTokenArtwork: request(Page::TokenActions); break;
    case TokenMode:
        if (value) { model.change_token(selected_token, Domain::TokenTapped, 0); request(Page::TokenActions); }
        else { token_life_mode = !token_life_mode; request(Page::Token); }
        break;
    case Favorite:
        if (!model.toggle_favorite(viewed_token_id()))
            message("Favorites are full.\nRemove a favorite first.", Notice, Page::TokenActions);
        else request(Page::TokenActions);
        break;
    case TokenDuplicate: {
        int slot = model.use_token(model.state().tokens[selected_token].id, true);
        if (slot >= 0) { selected_token = slot; request(Page::Token); }
        else message("Table is full.\nRemove a group first.", Notice, Page::TokenActions);
        break;
    }
    case TokenRemove: message("Remove this token group?", TokenRemove, Page::TokenActions); break;
    case GoActive: library_page = 0; request(Page::ActiveTokens); break;
    case SelectActive:
        if (value) open_token(value - 1, Page::ActiveTokens);
        else request(Page::Token);
        break;
    case GoHistory: history_page = 0; request(Page::History); break;
    case HistoryPrevious: if (history_page) --history_page; request(Page::History); break;
    case HistoryNext: if (unsigned((history_page + 1) * 3) < model.state().history_count) ++history_page; request(Page::History); break;
    case GoDiagnostics: request(Page::Diagnostics); break;
    case GoSettings: request(Page::Settings); break;
    case GoPower: request(Page::Power); break;
    case AutoDim: {
        unsigned current = platform_dim_seconds();
        platform_dim_seconds(current == 0 ? 30 : current <= 30 ? 60 : current <= 60 ? 120 : 0);
        update_power(); break;
    }
    case Sleep: {
        unsigned current = platform_sleep_seconds();
        platform_sleep_seconds(current == 0 ? 120 : current <= 120 ? 300 : current <= 300 ? 600 : 0);
        update_power(); break;
    }
    case Brightness: brightness = brightness >= 100 ? 25 : brightness + 25; if (brightness > 100) brightness = 100; platform_brightness(brightness); update_settings(); break;
    case Sound: sound = !sound; platform_sound(sound); update_settings(); break;
    case Calibrate: app_flush(); app_suspend(true); platform_calibrate(); break;
    case ResetCalibration: message("Restore the default\ntouch calibration?", ResetCalibration, Page::Settings); break;
    case Restart: message("Save and restart?\nThe timer will pause.", Restart, Page::Settings); break;
    case ConfirmNo:
        if (role==Role::Judge && interrupted && confirmation==Notice) {interrupted=0;judge_dirty=true;}
        request(confirm_return); break;
    case ConfirmYes:
        if (confirmation == StartMatch) start_requested=true;
        else if (confirmation == ClearCounter) { model.change_counter(selected_player, selected_counter, -model.state().counters[selected_player][selected_counter]); request(Page::Counter); }
        else if (confirmation == TokenRemove) { model.remove_token(selected_token); library_page = 0; request(Page::ActiveTokens); }
        else if (confirmation == ClearTable) {
            for (unsigned slot = 0; slot < TOKEN_SLOTS; ++slot) model.remove_token(slot);
            display_count = 0;
            library_page = 0;
            request(Page::ActiveTokens);
        }
        else if (confirmation == ClearHistory) {
            model.clear_history();
            history_page = 0;
            request(Page::History);
        }
        else if (confirmation == ResetCalibration) { platform_reset_calibration(); request(Page::Settings); }
        else if (confirmation == Restart) { if (app_flush()) platform_restart(); else { confirm_text = "Save failed.\nRestart was cancelled."; confirmation = Notice; request(Page::Confirm); } }
        else if (confirmation == JudgeClear) {
            for (auto &record:judge_records) record={};
            judge_call={};
            judge_dirty=true;
            judge_count=judge_record_page=0;
            request(Page::JudgeRecords);
        }
        else if (confirmation == JudgeStopCountdown) {
            judge_countdown_duration = 0;
            judge_dirty = true;
            platform_keep_display_awake(false);
            request(Page::Judge);
        }
        else request(confirm_return);
        break;
    default: break;
    }
}
}
void app_init(uint32_t now) {
    previous_life_tap = 0;
    last_now = timer_base = last_save = last_edit = now;
    brightness = platform_brightness(); sound = platform_sound();
    loaded = platform_load(model,timer_fraction); saved_revision = model.revision();
    match_ready=loaded;
    role = Role::Unselected;
    player_entered = false;
    judge_running = judge_pending = false;
    if (judge_countdown_duration) platform_keep_display_awake(false);
    judge_countdown_duration = 0;
    judge_number=judge_record_page=0;
    judge_dirty=judge_failed=false;
    if (!platform_load_judge(judge)) judge=JudgeState{};
#ifndef FAB_HOST_TEST
    printf("[FAB] v%s match=%s judge records=%u reset=%d\n",wireless_version(),
           loaded?"restored":"none",unsigned(judge.count),int(esp_reset_reason()));
#endif
    judge_pending=(judge.flags & JudgeState::Review)!=0;
    interrupted=judge.flags & (JudgeState::Call|JudgeState::Countdown);
    display_count=0;
    platform_load_display(remembered);
    display_dirty=false;
    full_dirty=user_dirty=save_failed=flush_requested=start_requested=suspended=false;
    last_save_attempt=now-1000u;
    player_names[0]=platform_player_name(0);player_names[1]=platform_player_name(1);
    storage_init(model);
    art_init();
    wireless_init();
    boot_started = now; redraw = false; dice_rolling = false;
    page = Page::Splash;
    render();
}
void app_tick(uint32_t now) {
    last_now=now;
    uint32_t delta=now-timer_base;
    timer_base=now;
    if (!model.state().timer_running) return;
    const uint64_t total=uint64_t(timer_fraction)+delta;
    timer_fraction=total%1000;
    if (model.advance(total/1000)) {
        timer_fraction=0;
        record_expired_clock();
        if (sound) platform_alert();
    }
}
void app_loop(uint32_t now) {
    app_tick(now);
    if (start_requested) {
        start_requested=false;
        if (!app_new_game(draft_format,draft_life[0],draft_life[1],draft_minutes))
            message("CSV creation failed.\nRetry new game.",Notice,Page::NewGame);
    } else wireless_loop(now);
    storage_loop(now);
    if (!suspended && page == Page::Splash && uint32_t(now - boot_started) >= 1500)
        request(Page::Roles);
    if (judge_countdown_duration) {
        unsigned seconds = judge_countdown_remaining();
        if (!seconds) {
            judge_countdown_duration = 0;
            judge_dirty = true;
            platform_keep_display_awake(false);
            request(Page::JudgeCountdown);
        } else if (!suspended && page == Page::JudgeCountdown) {
            update_judge_clock(seconds);
        }
    }
    if (!suspended && redraw) {
        page=next_page;
        redraw=false;
        render();
        // Complete hit testing geometry before the first touch of the new page.
        lv_obj_update_layout(root);
    }
    if (!suspended && page == Page::TokenArtwork && artwork_needs_update) {
        artwork_needs_update = false;
        update_token_artwork();
    }
    if (!suspended && page == Page::DiceRoll) update_dice();
    if (!suspended && page == Page::Judge && judge_running) update_judge_clock(judge_call_elapsed());
    if (!suspended && page == Page::Match && uint32_t(now - last_clock_draw) >= 250) { update_match(); last_clock_draw = now; }
    static uint32_t settings_at=0;
    if (!suspended && page==Page::Settings && uint32_t(now-settings_at)>=2000) {
        settings_at=now;
        update_settings();
    }
    if (judge_dirty && (!judge_failed || uint32_t(now-last_judge_attempt)>=2000)) save_judge();
    if (display_dirty && uint32_t(now-display_attempt)>=2000) {
        display_attempt=now;
        display_dirty=!platform_save_display(remembered);
    }
    if (!suspended && page==Page::Diagnostics && uint32_t(now-diagnostic_at)>=3000) update_diagnostics();
    bool edits_ready = user_dirty && (uint32_t(now-last_edit)>=900 || uint32_t(now-dirty_since)>=5000);
    bool checkpoint = !user_dirty && uint32_t(now-last_save)>=15000;
    if (flush_requested || ((model.revision()!=saved_revision || save_failed) &&
        (edits_ready || checkpoint || save_failed) && uint32_t(now-last_save_attempt)>=1000)) app_flush();
}
bool app_flush() {
    flush_requested=false;
    last_save_attempt=last_now;
    save_failed=!platform_save(model,timer_fraction,full_dirty || !loaded);
    if (!save_failed) {
        loaded=true; saved_revision=model.revision(); last_save=last_now;
        full_dirty=user_dirty=false;
    }
    save_judge();
    if (display_dirty) display_dirty=!platform_save_display(remembered);
    const bool csv=storage_flush();
    return !save_failed && !judge_failed && !display_dirty && csv;
}
void app_home() {
    suspended = false;
    if (root) lv_obj_remove_flag(root, LV_OBJ_FLAG_HIDDEN);
    if (role == Role::Judge) {
        if (interrupted) { handle(PickJudge,0); return; }
        if (judge_countdown_duration) request(Page::JudgeCountdown);
        else request(judge_pending ? Page::JudgeReview : Page::Judge);
    }
    else if (role == Role::Player) request(match_ready ? Page::Match : Page::NewGame);
    else if (page != Page::Splash) request(Page::Roles);
}
void app_settings() {
    if (role != Role::Player) { app_home(); return; }
    suspended = false;
    if (root) lv_obj_remove_flag(root, LV_OBJ_FLAG_HIDDEN);
    request(Page::Settings);
}
void app_suspend(bool value) { suspended = value; if (value && root) lv_obj_add_flag(root, LV_OBJ_FLAG_HIDDEN); }
const Model &app_model() { return model; }
void app_boot_short() {
    if (role != Role::Player || suspended || redraw) return;
    if (page == Page::TokenRules || (page == Page::Token && selected_token < 0)) {
        handle(ToggleTokenRules, 0);
    } else if (page == Page::Match && match_ready && model.remaining()) {
        before = model.state();
        handle(Timer, 0);
        commit(before, before.timer_running ? "pause_timer" : "start_timer");
    }
}
bool app_boot_long() {
    if (role != Role::Player || suspended || redraw) return false;
    if (page == Page::Confirm && (confirmation == ClearTable || confirmation == ClearHistory)) return true;
    if (page == Page::History) {
        message("Clear all match history?", ClearHistory, Page::History);
        return true;
    }
    if (page != Page::ActiveTokens) return false;
    message("Remove all Tokens from the table?", ClearTable, Page::ActiveTokens);
    return true;
}
bool app_judge_timing() { return judge_running || judge_countdown_duration!=0; }
bool app_start_timer() {
    if(role != Role::Player || !match_ready || suspended || !model.remaining())return false;
    if(!model.state().timer_running) {
        before=model.state();model.toggle_timer();commit(before,"start_timer");
    }
    if(page==Page::Resume)request(Page::Match);
    return true;
}
bool app_favorite(uint32_t id) {if(suspended || role != Role::Player)return false;before=model.state();bool ok=model.toggle_favorite(id);commit(before,"favorite");if(ok && (page==Page::Library || page==Page::TokenActions))request(page);return ok;}
bool app_preview_token(uint32_t id) {
    if (suspended || role != Role::Player || !find_token(id)) return false;
    preview_token(id, Page::LibraryGroups);
    return true;
}
int app_push_token(uint32_t id, bool existing_only) {
    if(suspended || role != Role::Player || !find_token(id))return -1;
    if (existing_only && model.find_token_group(id) < 0) return -1;
    before=model.state();int slot=model.use_token(id);commit(before,"push_token");
    if (slot >= 0) open_token(slot, Page::LibraryGroups);
    return slot;
}
bool app_change_token(unsigned slot,Domain field,int delta) {
    if(suspended || role != Role::Player)return false;
    before=model.state();bool ok=model.change_token(slot,field,delta);commit(before,"phone_token");
    if (ok && !redraw) {
        if (page==Page::TokenTable) update_table_tags();
        else if (page==Page::Token && selected_token>=0) update_value();
        else if (page==Page::ActiveTokens || page==Page::TokenActions) request(page);
    }
    return ok;
}
bool app_remove_token(unsigned slot) {
    if(suspended || role != Role::Player)return false;
    before=model.state();bool ok=model.remove_token(slot);commit(before,"remove_token");
    if(ok) {display_count=0;request(Page::ActiveTokens);}return ok;
}
bool app_show_tokens(const uint32_t *ids,unsigned count) {
    if(suspended || role != Role::Player || !ids || count<1 || count>4)return false;
    for(unsigned i=0;i<count;++i) {
        if(!find_token(ids[i]))return false;
        for(unsigned j=0;j<i;++j)if(ids[i]==ids[j])return false;
    }
    memcpy(display_ids, ids, count * sizeof(*ids));
    display_count = count;
    request(Page::TokenTable);
    return true;
}
bool app_new_game(Format format,int me,int you,unsigned minutes) {
    if(suspended || role != Role::Player || static_cast<unsigned>(format)>2 || me<1 || me>999 || you<1 || you>999 || minutes<1 || minutes>180)return false;
    if (!storage_begin_match()) return false;
    before=model.state();
    model.start(format,me,you,minutes);
    match_ready=true; display_count=0; timer_base=last_now; timer_fraction=0;
    commit(before,"new_match");
    flush_requested=true;
    request(Page::Match);
    return true;
}
std::string judge_csv() {
    std::string csv="round,table,call_seconds,extension_minutes\r\n";
    char line[64];
    for (unsigned i=0;i<judge_count;++i) {
        const auto &r=judge_records[i];
        snprintf(line,sizeof(line),"%u,%u,%u,%u\r\n",unsigned(r.round),unsigned(r.table),unsigned(r.seconds),unsigned(r.extension));
        csv+=line;
    }
    return csv;
}
void app_refresh() {if(!suspended)request(page);}
void app_settings_changed() {brightness=platform_brightness();sound=platform_sound();app_refresh();}
}
#endif
