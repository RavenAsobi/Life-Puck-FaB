// Runs the actual embedded LVGL screens with an off-screen RGB565 display.
#include "fab_app.h"
#include "fab_platform.h"
#include "fab_model.h"
#include "fab_catalog.h"
#include "fab_storage.h"
#include "fab_wireless.h"
#include "fab_records.h"
#include "fab_assets.h"
#include <lvgl.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <map>
#include <vector>

static fab::Snapshot stored{};
static bool has_saved = false;
static std::map<uint32_t, unsigned> saved_art;
static bool fail_save = false;
static unsigned save_attempts = 0;
static unsigned random_calls = 0;
static std::string journal;
static bool wifi_enabled = false;
static bool display_kept_awake = false;
static uint32_t now = 0;
static unsigned flush_count = 0;
static lv_indev_t *pointer_device = nullptr;
static lv_indev_state_t pointer_state = LV_INDEV_STATE_RELEASED;
static lv_point_t pointer_position{0,0};
static uint16_t frame[360 * 360], draw_buffer[360 * 15];
namespace fab {
static JudgeState durable_judge{};
static DisplayChoice durable_display{};
static unsigned full_writes=0, clock_writes=0, rotations=0;
static uint32_t saved_fraction=0;
static bool rotation_error=false, csv_error=false, judge_error=false;
bool platform_load(Model &m,uint32_t &fraction) {fraction=saved_fraction;return has_saved && m.restore(stored);}
bool platform_load_judge(JudgeState &state) {state=durable_judge;return true;}
bool platform_save_judge(const JudgeState &state) {if(judge_error)return false;durable_judge=state;return true;}
void platform_load_display(DisplayChoice &choice) {choice=durable_display;}
bool platform_save_display(const DisplayChoice &choice) {durable_display=choice;return true;}
Diagnostics platform_diagnostics() {return {126976,86016,6422528,3216,3574784,43201,"Watchdog"};}
bool storage_begin_match() {if(rotation_error)return false;++rotations;return true;}
unsigned platform_load_token_art(uint32_t id) { return saved_art[id]; }
bool platform_save_token_art(uint32_t id, unsigned variant) { saved_art[id] = variant; return true; }
bool platform_save(const Model &m,uint32_t fraction,bool full) {
    ++save_attempts;
    if (fail_save) return false;
    if (full) { ++full_writes; stored=m.state(); }
    else { ++clock_writes; stored.elapsed=m.state().elapsed;stored.timer_running=m.state().timer_running; }
    saved_fraction=fraction;
    has_saved=true;
    return true;
}
void platform_activity() {}
void platform_keep_display_awake(bool keep_awake) { display_kept_awake = keep_awake; }
uint32_t platform_random() {
    // One die -> 4; two dice -> 1 and 6, without consuming RNG for animation.
    static const uint32_t words[] = {3, 0, 5};
    assert(random_calls < 3);
    return words[random_calls++];
}
float platform_battery() { return 72; }
int platform_brightness() { return 75; }
void platform_brightness(int) {}
bool platform_sound() { return false; }
void platform_sound(bool) {}
unsigned platform_dim_seconds() { return 60; }
void platform_dim_seconds(unsigned) {}
unsigned platform_sleep_seconds() { return 300; }
void platform_sleep_seconds(unsigned) {}
void platform_alert() {}
void platform_calibrate() {}
void platform_reset_calibration() {}
void platform_restart() {}
const char *platform_player_name(unsigned player) {return player?"Player 2":"Player 1";}
bool platform_player_names(const char *,const char *) {return true;}
void storage_init(const Model &) {}
bool storage_ready() {return true;}
void storage_record(const Snapshot &before,const Snapshot &after,const char *action) {journal+=record_transition(before,after,action,platform_player_name(0),platform_player_name(1));}
void storage_loop(uint32_t) {}
bool storage_flush() {return !csv_error;}
const char *storage_current_record() {return "match-00000001.csv";}
bool storage_record_limited() {return false;}
bool storage_record_error() {return csv_error;}
void wireless_init() {}
bool wireless_start() {wifi_enabled=true;return true;}
void wireless_stop() {wifi_enabled=false;}
void wireless_loop(uint32_t) {}
bool wireless_active() {return wifi_enabled;}
bool wireless_updating() {return false;}
const char *wireless_ssid() {return "FAB-PUCK-TEST";}
const char *wireless_password() {return "TESTPASSWORD";}
unsigned wireless_clients() {return 0;}
const char *wireless_version() {return "2.1.0";}
}
static void flush(lv_display_t *display, const lv_area_t *a, uint8_t *bytes) {
    ++flush_count;
    const uint16_t *pixels = reinterpret_cast<uint16_t *>(bytes);
    for (int y = a->y1; y <= a->y2; ++y)
        for (int x = a->x1; x <= a->x2; ++x) frame[y * 360 + x] = *pixels++;
    lv_display_flush_ready(display);
}
static void step() {
    now += 25; lv_tick_inc(25); fab::app_loop(now); lv_timer_handler();
}
static void collect_buttons(lv_obj_t *parent, std::vector<lv_area_t> &areas) {
    for (unsigned i = 0; i < lv_obj_get_child_count(parent); ++i) {
        auto *child = lv_obj_get_child(parent, i);
        if (lv_obj_has_class(child, &lv_button_class)) {
            lv_area_t a; lv_obj_get_coords(child, &a);
            for (const auto &b : areas) {
                bool overlap = a.x1 < b.x2 && b.x1 < a.x2 && a.y1 < b.y2 && b.y1 < a.y2;
                if (overlap) { fprintf(stderr, "Overlapping button hit areas (%ld,%ld)-(%ld,%ld) and (%ld,%ld)-(%ld,%ld)\n", long(a.x1),long(a.y1),long(a.x2),long(a.y2),long(b.x1),long(b.y1),long(b.x2),long(b.y2)); abort(); }
            }
            areas.push_back(a);
        }
        collect_buttons(child, areas);
    }
}
static void capture(const char *name) {
    for (int i = 0; i < 5; ++i) step();
    lv_refr_now(nullptr);
    std::vector<lv_area_t> hit_areas; collect_buttons(lv_screen_active(), hit_areas);
    char path[256]; snprintf(path, sizeof(path), ".pio/fab-host/%s.ppm", name);
    FILE *file = fopen(path, "wb"); assert(file);
    fprintf(file, "P6\n360 360\n255\n");
    for (int y = 0; y < 360; ++y) for (int x = 0; x < 360; ++x) {
        uint16_t p = frame[y * 360 + x];
        unsigned char rgb[] = {static_cast<unsigned char>(((p >> 11) & 31) * 255 / 31),
                               static_cast<unsigned char>(((p >> 5) & 63) * 255 / 63),
                               static_cast<unsigned char>((p & 31) * 255 / 31)};
        if ((x - 180) * (x - 180) + (y - 180) * (y - 180) > 180 * 180) rgb[0] = rgb[1] = rgb[2] = 0;
        fwrite(rgb, 1, 3, file);
    }
    fclose(file);
    lv_mem_monitor_t memory; lv_mem_monitor(&memory);
    printf("%s: LVGL used %u bytes, biggest free block %u\n", name,
           unsigned(memory.total_size - memory.free_size), unsigned(memory.free_biggest_size));
    printf("  Peak LVGL allocation: %u bytes\n", unsigned(memory.max_used));
}
static lv_obj_t *find_button(lv_obj_t *parent, const char *label) {
    for (unsigned i = 0; i < lv_obj_get_child_count(parent); ++i) {
        auto *child = lv_obj_get_child(parent, i);
        if (lv_obj_has_class(child, &lv_button_class)) {
            for (unsigned j = 0; j < lv_obj_get_child_count(child); ++j) {
                auto *text = lv_obj_get_child(child, j);
                if (lv_obj_has_class(text, &lv_label_class) && !strcmp(lv_label_get_text(text), label)) return child;
            }
        }
        if (auto *found = find_button(child, label)) return found;
    }
    return nullptr;
}
static void click(const char *label) {
    auto *button = find_button(lv_screen_active(), label);
    if (!button) { fprintf(stderr, "Cannot find button: %s\n", label); abort(); }
    lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr); step(); step();
}
static lv_obj_t *find_text(lv_obj_t *parent, const char *label) {
    if (lv_obj_has_class(parent, &lv_label_class) && !strcmp(lv_label_get_text(parent), label)) return parent;
    for (unsigned i = 0; i < lv_obj_get_child_count(parent); ++i)
        if (auto *found = find_text(lv_obj_get_child(parent, i), label)) return found;
    return nullptr;
}
static void touch(int x, int y) {
    pointer_position.x = x; pointer_position.y = y;
    pointer_state = LV_INDEV_STATE_PRESSED; lv_indev_read(pointer_device); step();
    pointer_state = LV_INDEV_STATE_RELEASED; lv_indev_read(pointer_device); step(); step();
}
static void drag_horizontal(int start, int end, int y) {
    pointer_state = LV_INDEV_STATE_PRESSED;
    for (int step_index = 0; step_index <= 6; ++step_index) {
        pointer_position = {start + (end - start) * step_index / 6, y};
        lv_indev_read(pointer_device); step();
    }
}
static void release_swipe() {
    pointer_state = LV_INDEV_STATE_RELEASED; lv_indev_read(pointer_device); step();
}
static void swipe_horizontal(int start, int end, int y = 170) {
    drag_horizontal(start, end, y);
    release_swipe();
}
int main() {
    lv_init();
    auto *display = lv_display_create(360, 360);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw_buffer, nullptr, sizeof(draw_buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    pointer_device = lv_indev_create();
    lv_indev_set_type(pointer_device, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(pointer_device, display);
    lv_indev_set_read_cb(pointer_device, [](lv_indev_t *, lv_indev_data_t *data) { data->point = pointer_position; data->state = pointer_state; });
    lv_obj_set_style_bg_color(lv_screen_active(), lv_color_black(), 0);
    unsigned created_cards = 0;
    for(size_t i=0;i<fab::token_catalog_size;++i) {
        created_cards += fab::token_catalog[i].created_card;
        uint32_t id=fab::token_catalog[i].id;const auto *art=fab::art_image(&id,1);
        assert(art && art->header.w==360 && art->header.h==360 && art->data_size==259200);
    }
    assert(created_cards == 6 && fab::token_catalog_size - created_cards == 47);
    const uint32_t ashwing_id = 0x8C789C09u, corpse_id = 0x5635945Au;
    assert(fab::find_token(corpse_id)->created_card && strcmp(fab::find_token(corpse_id)->health, "3") == 0);
    const auto *ashwing = fab::art_image(&ashwing_id, 1);
    const uint16_t ashwing_sample = reinterpret_cast<const uint16_t *>(ashwing->data)[180 * 360 + 60];
    // Independently decoded from the original JPEG at (60, 180).
    assert(abs(int((ashwing_sample >> 11) * 255 / 31) - 116) < 8);
    assert(abs(int(((ashwing_sample >> 5) & 63) * 255 / 63) - 101) < 8);
    assert(abs(int((ashwing_sample & 31) * 255 / 31) - 72) < 8);
    const uint32_t mixed_ids[] = {ashwing_id, corpse_id};
    assert(fab::art_image(mixed_ids, 2));
    const auto *cached_ashwing = fab::art_image(&ashwing_id, 1);
    const auto *cached_corpse = fab::art_image(&corpse_id, 1);
    assert(cached_corpse != cached_ashwing && cached_corpse->data != cached_ashwing->data);
    assert(fab::art_image(&ashwing_id, 1) == cached_ashwing);
    assert(reinterpret_cast<const uint16_t *>(cached_ashwing->data)[180 * 360 + 60] == ashwing_sample);
    fab::art_init();
    unsigned artwork_count = 0, variant_cards = 0;
    for (size_t i = 0; i < fab::token_catalog_size; ++i) {
        const uint32_t id = fab::token_catalog[i].id;
        const unsigned count = fab::art_variants(id);
        artwork_count += count;
        variant_cards += count > 1;
        std::vector<uint32_t> image_hashes;
        for (unsigned variant = 0; variant < count; ++variant) {
            const auto *art = fab::art_image(&id, 1, variant);
            assert(art && art->data_size == 259200);
            uint32_t hash = 2166136261u;
            for (unsigned byte = 0; byte < art->data_size; ++byte) hash = (hash ^ art->data[byte]) * 16777619u;
            for (auto previous : image_hashes) assert(hash != previous);
            image_hashes.push_back(hash);
        }
    }
    assert(artwork_count == 92 && variant_cards == 19);
    fab::art_release();
    for(unsigned count=2;count<=4;++count) {
        unsigned areas[4]{};
        for(int y=0;y<360;++y)for(int x=0;x<360;++x) {
            int dx=2*x-359,dy=2*y-359;if(dx*dx+dy*dy<=360*360)++areas[fab::art_sector(count,x,y)];
        }
        for(unsigned i=1;i<count;++i)assert(abs(int(areas[i])-int(areas[0]))<200);
    }
    fab::app_init(now);
    capture("boot");
    assert(!find_button(lv_screen_active(), "Start"));
    for (int i = 0; i < 60; ++i) step();
    capture("mode_selection");
    fab::app_boot_short(); fab::app_home(); step();
    assert(find_button(lv_screen_active(), "Player") && find_button(lv_screen_active(), "Judge"));
    touch(51, 244); // The whole lower half selects Judge.
    capture("judge_home");
    const uint32_t before_judge = fab::snapshot_checksum(fab::app_model().state());
    touch(246, 244); capture("judge_extra_time_input");
    assert(lv_obj_has_state(find_button(lv_screen_active(), "Start"), LV_STATE_DISABLED));
    click("1"); click("8"); click("1");
    assert(lv_obj_has_state(find_button(lv_screen_active(), "Start"), LV_STATE_DISABLED));
    assert(!display_kept_awake);
    click(LV_SYMBOL_BACKSPACE); click("0"); click("Start"); capture("judge_extra_time_max");
    assert(display_kept_awake && find_text(lv_screen_active(), "180:00"));
    fab::app_boot_short(); fab::app_home(); step();
    assert(find_button(lv_screen_active(), "Stop") && display_kept_awake);
    click("Stop"); click("Cancel");
    assert(find_button(lv_screen_active(), "Stop") && display_kept_awake);
    click("Stop"); click("Confirm");
    assert(find_button(lv_screen_active(), "Countdown") && !display_kept_awake);
    click("Countdown"); click("1"); click("Start");
    capture("judge_extra_time_running");
    assert(find_text(lv_screen_active(), "01:00") && display_kept_awake);
    now += 59000; step();
    assert(find_text(lv_screen_active(), "00:01") && display_kept_awake);
    click("Stop"); // Expiry closes a pending stop confirmation.
    now += 1000; step(); capture("judge_extra_time_expired");
    assert(find_text(lv_screen_active(), "00:00") && !display_kept_awake);
    click("Done");
    assert(find_button(lv_screen_active(), "Countdown"));
    click("Start call"); capture("judge_table");
    click("1"); click("2"); click("9"); click(LV_SYMBOL_BACKSPACE); click("8"); click("Set");
    click("Round 1"); click("4"); click("Set");
    assert(find_button(lv_screen_active(), "Table 128") && find_button(lv_screen_active(), "Round 4"));
    fab::app_boot_short(); step();
    assert(find_button(lv_screen_active(), "Start call"));
    click("Start call");
    assert(find_button(lv_screen_active(), "Finish call"));
    assert(!find_button(lv_screen_active(), "Table 128"));
    for (int i = 0; i < 84; ++i) step();
    assert(find_text(lv_screen_active(), "00:02"));
    click("Finish call"); capture("judge_review");
    assert(find_text(lv_screen_active(), "Call time  00:02"));
    fab::app_home(); step(); assert(find_button(lv_screen_active(), "Save"));
    click("+"); click("+"); click("+"); click("Save");
    click("Records 1"); capture("judge_records");
    assert(find_text(lv_screen_active(), "Round 4  /  Table 128"));
    assert(find_text(lv_screen_active(), "00:02  /  +3 min"));
    assert(!fab::app_start_timer() && !fab::app_new_game(fab::Format::CC, 40, 40, 55));
    assert(before_judge == fab::snapshot_checksum(fab::app_model().state()));
    assert(fab::judge_csv()=="round,table,call_seconds,extension_minutes\r\n4,128,2,3\r\n");
    click("Phone"); click("Enable Wi-Fi"); click("Stop Wi-Fi"); click("Back");
    assert(find_text(lv_screen_active(),"00:02  /  +3 min"));
    fab::app_init(now); now+=1600; step(); click("Judge");
    assert(find_button(lv_screen_active(),"Round 4") && find_button(lv_screen_active(),"Table 128"));
    click("Records 1"); assert(find_text(lv_screen_active(),"00:02  /  +3 min"));
    click("Back"); click("Mode"); click("Judge");
    assert(find_button(lv_screen_active(), "Records 1"));
    click("Start call"); click("Finish call"); click("Discard");
    assert(find_button(lv_screen_active(), "Records 1"));
    click("Start call"); click("Countdown"); click("1"); click("Start");
    click("Stop"); click("Confirm");
    assert(find_button(lv_screen_active(), "Finish call"));
    click("Finish call"); click("Discard");
    for (int i = 0; i < 3; ++i) {
        click("Start call"); click("Finish call"); click("Save");
    }
    click("Records 4"); assert(!find_text(lv_screen_active(), "00:02  /  +3 min"));
    click(LV_SYMBOL_RIGHT); assert(find_text(lv_screen_active(), "00:02  /  +3 min"));
    click("Clear"); click("Cancel");
    assert(find_text(lv_screen_active(), "00:02  /  +3 min"));
    click("Clear"); click("Confirm"); assert(find_text(lv_screen_active(), "No calls recorded"));
    assert(fab::judge_csv()=="round,table,call_seconds,extension_minutes\r\n");
    click("Back"); click("Start call"); click("Countdown"); click("1"); click("Start");
    fab::app_init(now); now+=1600; step(); click("Judge");
    assert(find_text(lv_screen_active(),"Call and countdown\ninterrupted by restart."));
    assert(!display_kept_awake);
    capture("judge_interrupted"); click("OK");
    assert(find_button(lv_screen_active(),"Start call"));
    fab::judge_error=true;
    click("Start call"); click("Finish call"); click("Save");
    assert(find_text(lv_screen_active(),"Save failed - retrying") && !fab::durable_judge.count);
    fab::judge_error=false;now+=2010;step();step();
    assert(fab::durable_judge.count==1);
    click("Records 1");click("Clear");click("Confirm");
    click("Back"); click("Mode"); touch(49, 110); // The whole upper half selects Player.
    assert(find_text(lv_screen_active(), "ME    40") && find_text(lv_screen_active(), "YOU    40"));
    capture("new_game"); click("Silver Age"); capture("silver_age");
    click("Start"); capture("confirm"); click("Confirm");
    capture("match"); fab::app_flush(); assert(stored.life[0] == 20 && stored.life[1] == 20);
    assert(find_text(lv_screen_active(), "Player 1") && find_text(lv_screen_active(), "Player 2"));
    auto *timer_text = find_text(lv_screen_active(), LV_SYMBOL_PLAY " 35:00"); assert(timer_text);
    assert(lv_obj_get_style_transform_rotation(lv_obj_get_parent(timer_text), 0) == 0);
    fab::app_boot_short(); step(); assert(fab::app_model().state().timer_running);
    fab::app_boot_short(); step(); assert(!fab::app_model().state().timer_running);
    for (int i = 0; i < 4; ++i) step();
    unsigned settled = flush_count; for (int i = 0; i < 40; ++i) step();
    assert(flush_count == settled); // A paused, unchanged match does not redraw.
    touch(283,263); fab::app_flush(); assert(stored.life[0] == 21);
    click("Undo");
    touch(77,97); fab::app_flush(); assert(stored.life[1] == 21); // Opponent is now the rotated upper panel.
    click("Undo");
    click("-"); fab::app_flush(); assert(stored.life[0] == 19);
    click("Undo"); fab::app_flush(); assert(stored.life[0] == 20);
    touch(180,180); // Start the actual central timer control.
    for (int i = 0; i < 44; ++i) step();
    fab::app_flush(); assert(stored.timer_running && stored.elapsed >= 1);
    touch(283,263);
    for (int i = 0; i < 44; ++i) step();
    assert(stored.life[0] == 21); // User edits save promptly even with the timer running.
    click("Undo");
    click(LV_SYMBOL_LIST); capture("hub");
    unsigned elapsed_before = stored.elapsed;
    click("Dice"); capture("dice_choice"); click("1 D6");
    assert(find_text(lv_screen_active(), "Rolling..."));
    touch(180, 180); // A tap during the roll must not dismiss it.
    capture("dice_rolling"); assert(find_text(lv_screen_active(), "Rolling..."));
    for (int i = 0; i < 44; ++i) step();
    assert(random_calls == 1 && find_text(lv_screen_active(), "RESULT  4"));
    capture("dice_one");
    for (int i = 0; i < 45; ++i) step();
    assert(find_text(lv_screen_active(), "RESULT  4")); // Result persists.
    touch(180, 180); assert(find_button(lv_screen_active(), "2 D6"));
    click("2 D6");
    pointer_state = LV_INDEV_STATE_PRESSED; lv_indev_read(pointer_device);
    for (int i = 0; i < 44; ++i) step();
    pointer_state = LV_INDEV_STATE_RELEASED; lv_indev_read(pointer_device); step();
    // A press begun during animation cannot dismiss the freshly settled result.
    assert(random_calls == 3 && find_text(lv_screen_active(), "1 + 6 = 7"));
    capture("dice_two");
    touch(180, 266); // Tap on the result itself; no click-through to life controls.
    assert(find_button(lv_screen_active(), "1 D6"));
    fab::app_flush();
    assert(stored.life[0] == 20 && stored.life[1] == 20 && stored.elapsed > elapsed_before && stored.timer_running);
    click("Back");
    click("Counters"); capture("counters");
    click("Player 1"); assert(find_button(lv_screen_active(), "Player 2"));
    click("Player 2"); click("Blood Debt\n0");
    click("+"); click("+"); capture("blood_debt"); fab::app_flush(); assert(stored.counters[0][0] == 2);
    click("Clear"); click("Cancel"); fab::app_flush(); assert(stored.counters[0][0] == 2);
    click("Back"); click("Back"); click("Tokens"); capture("token_groups");
    click("A - F"); capture("token_library"); click("Agility");
    auto *preview_title = find_text(lv_screen_active(), "Agility");
    assert(preview_title);
    swipe_horizontal(112, 252);
    swipe_horizontal(252, 112);
    assert(find_text(lv_screen_active(), "Agility") == preview_title);
    assert(!find_text(lv_screen_active(), "Ash"));
    assert(fab::app_model().find_token_group(0xD310FAD0u) < 0);
    click("Tokens"); click("Aether Ashwing");
    assert(fab::app_model().find_token_group(ashwing_id) < 0);
    assert(!find_button(lv_screen_active(), "+") && !find_button(lv_screen_active(), "Artwork"));
    capture("token_library_preview");
    fab::app_boot_short(); step(); capture("token_rules");
    assert(find_text(lv_screen_active(), fab::find_token(ashwing_id)->rules));
    assert(fab::app_model().state().timer_running && fab::app_model().find_token_group(ashwing_id) < 0);
    fab::app_boot_short(); step();
    assert(find_button(lv_screen_active(), "Add to table") && frame[180 * 360 + 60] == ashwing_sample);
    click("Add to table");
    fab::app_boot_short(); step(); assert(fab::app_model().state().timer_running);
    assert(fab::app_model().find_token_group(ashwing_id) == 0);
    touch(252, 292); capture("token");
    assert(find_text(lv_screen_active(), "Aether Ashwing   #C9A66C x2#"));
    assert(frame[180 * 360 + 60] == ashwing_sample); // Artwork outside the labels keeps its RGB565 color.
    click("Tokens"); assert(find_button(lv_screen_active(),"Aether Ashwing"));
    click("Aether Ashwing"); // The library always opens the artwork preview.
    click("Edit on table");
    click("..."); capture("token_options"); click("Favorite"); click("Tap");
    click("New group"); fab::app_flush(); assert(stored.tokens[0].tapped == 1 && stored.tokens[1].tapped == 0);
    click("Match"); fab::app_flush(); assert(stored.life[0] == 20 && stored.counters[0][0] == 2);
    click(LV_SYMBOL_LIST); click("History"); capture("history");
    click(LV_SYMBOL_HOME); click(LV_SYMBOL_SETTINGS); capture("settings");
    click("Diagnostics"); capture("diagnostics"); click("Back");
    click("Power"); capture("power"); click("Back"); click("Back");
    click(LV_SYMBOL_SETTINGS);click("Phone");capture("phone_connect_off");
    click("Enable Wi-Fi");capture("phone_connect_on");assert(find_text(lv_screen_active(),"http://192.168.4.1"));
    click("Stop Wi-Fi");click("Back");click("Back");
    uint32_t display_ids[4]={fab::token_catalog[0].id,fab::token_catalog[1].id,fab::token_catalog[2].id,fab::token_catalog[3].id};
    for(unsigned count=1;count<=4;++count) {assert(fab::app_show_tokens(display_ids,count));step();char name[32];snprintf(name,sizeof(name),"token_display_%u",count);capture(name);}
    for (unsigned i = 1; i < 4; ++i) assert(fab::app_model().find_token_group(display_ids[i]) < 0);
    // The upper-right sector samples the original Ashwing JPEG at (131, 311).
    uint16_t split_sample = frame[155 * 360 + 245];
    assert(abs(int((split_sample >> 11) * 255 / 31) - 97) < 8);
    assert(abs(int((split_sample & 31) * 255 / 31) - 55) < 8);
    uint32_t duplicate_ids[2]={display_ids[0],display_ids[0]};
    uint32_t checksum=fab::snapshot_checksum(fab::app_model().state());
    assert(!fab::app_show_tokens(duplicate_ids,2) && !fab::app_show_tokens(display_ids,5));
    assert(checksum==fab::snapshot_checksum(fab::app_model().state()));
    assert(find_text(lv_screen_active(), "Ashwing") && find_text(lv_screen_active(), "x3 T*"));
    touch(256,77); assert(find_text(lv_screen_active(), "Aether Ashwing   #C9A66C x2#"));
    click("Tokens"); assert(find_button(lv_screen_active(),"Display up to 4"));
    for(unsigned slot=0;slot<fab::TOKEN_SLOTS;++slot) {
        uint32_t id=fab::app_model().state().tokens[slot].id;
        if(id && id!=display_ids[0])assert(fab::app_remove_token(slot));
    }
    // Browse and display every imported Token, including long names and subtypes.
    for (size_t i = 0; i < fab::token_catalog_size; ++i) {
        const char *name = fab::token_catalog[i].name;
        fab::app_home(); step(); click(LV_SYMBOL_LIST); click("Tokens");
        char first = name[0];
        click(first <= 'F' ? "A - F" : first <= 'L' ? "G - L" : first <= 'R' ? "M - R" : "S - Z");
        int attempts = 0;
        while (!find_button(lv_screen_active(), name) && attempts++ < 20) click(LV_SYMBOL_RIGHT);
        click(name);
        if (strstr(name, "Blasmophet")) capture("long_token_name");
        assert(find_button(lv_screen_active(), fab::app_model().find_token_group(fab::token_catalog[i].id) < 0
                                            ? "Add to table" : "Edit on table"));
        click("Tokens");
    }
    for (int i = 0; i < 80; ++i) {
        fab::app_home(); step(); click(LV_SYMBOL_LIST); click("Tokens"); click("Favorites"); click("Aether Ashwing");
    }
    capture("after_navigation_stress");
    fab::app_home(); step(); click(LV_SYMBOL_LIST); click("Tokens"); click("A - F");
    for (unsigned i = 0; i < 15 && !find_button(lv_screen_active(), "Corrupted Corpse"); ++i)
        click(LV_SYMBOL_RIGHT);
    click("Corrupted Corpse");
    const unsigned corpse_count = fab::art_variants(corpse_id);
    assert(corpse_count == 14 && fab::art_variant(corpse_id) == 0);
    fab::Snapshot before_artwork = fab::app_model().state();
    assert(!find_button(lv_screen_active(), "Artwork"));
    click("..."); capture("token_options_artwork"); click("Artwork");
    swipe_horizontal(252, 112);
    swipe_horizontal(112, 252);
    swipe_horizontal(278, 112, 251); // Crossing the arrow row does not count as an arrow tap.
    assert(find_text(lv_screen_active(), "1 / 14"));
    touch(278, 251); capture("corpse_artwork_picker");
    char art_label[32];
    snprintf(art_label, sizeof(art_label), "2 / %u", corpse_count);
    assert(find_text(lv_screen_active(), art_label));
    touch(82, 251);
    assert(find_text(lv_screen_active(), "1 / 14"));
    click("Cancel"); assert(fab::art_variant(corpse_id) == 0);
    click("Artwork"); click(LV_SYMBOL_LEFT);
    snprintf(art_label, sizeof(art_label), "%u / %u", corpse_count, corpse_count);
    assert(find_text(lv_screen_active(), art_label));
    click("Use art"); assert(fab::art_variant(corpse_id) == corpse_count - 1);
    before_artwork.elapsed = fab::app_model().state().elapsed;
    assert(fab::snapshot_checksum(fab::app_model().state()) == fab::snapshot_checksum(before_artwork));
    assert(find_button(lv_screen_active(), "Add to table"));
    assert(fab::app_model().find_token_group(corpse_id) < 0);
    fab::app_home(); step(); click(LV_SYMBOL_LIST); click("Tokens"); click("Favorites"); click("Aether Ashwing");
    assert(!find_button(lv_screen_active(), "Artwork"));
    click("..."); click("Artwork"); click(LV_SYMBOL_RIGHT); click("Use art");
    assert(fab::art_variant(ashwing_id) == 1 && fab::art_variant(corpse_id) == corpse_count - 1);
    fab::app_flush();
    fab::app_init(now); step(); capture("boot_saved_game");
    assert(fab::art_variant(corpse_id) == corpse_count - 1);
    assert(fab::art_variant(ashwing_id) == 1);
    for (int i = 0; i < 60; ++i) step();
    click("Judge"); fab::app_boot_short(); step();
    assert(find_button(lv_screen_active(), "Table 128") && !fab::app_model().state().timer_running);
    click("Mode"); click("Player");
    capture("resume");
    click("Continue game"); fab::app_flush();
    assert(!stored.timer_running && stored.counters[0][0] == 2);
    int saved_life = stored.life[0];
    fail_save = true; unsigned attempts_before = save_attempts;
    touch(283,263);
    for (int i = 0; i < 100; ++i) step();
    assert(save_attempts > attempts_before && save_attempts - attempts_before <= 3);
    assert(stored.life[0] == saved_life);
    capture("save_warning");
    fail_save = false;
    for (int i = 0; i < 50; ++i) step();
    assert(stored.life[0] == saved_life + 1);
    assert(fab::app_start_timer());assert(fab::app_start_timer());
    assert(fab::app_model().state().timer_running);fab::app_home();step();
    assert(fab::app_model().state().timer_running);
    assert(journal.find("new_match")!=std::string::npos && journal.find("undo")!=std::string::npos && journal.find("start_timer")!=std::string::npos);
    assert(fab::app_new_game(fab::Format::Custom,31,32,45));step();
    auto rotations_before=fab::rotations;
    size_t journal_before=journal.size();
    assert(fab::app_new_game(fab::Format::Custom,31,32,45));step();
    assert(fab::rotations==rotations_before+1 && journal.find("new_match",journal_before)!=std::string::npos);
    fab::rotation_error=true;
    assert(!fab::app_new_game(fab::Format::CC,40,40,55));
    fab::rotation_error=false;
    assert(fab::app_model().state().initial[0]==31 && fab::app_model().remaining()==2700 && !fab::app_model().state().timer_running);
    for(unsigned i=0;i<fab::TOKEN_SLOTS;++i)assert(fab::app_push_token(fab::token_catalog[i].id)>=0);
    checksum=fab::snapshot_checksum(fab::app_model().state());
    uint32_t full_selection[2]={fab::token_catalog[0].id,fab::token_catalog[8].id};
    assert(fab::app_show_tokens(full_selection,2)); step();
    assert(checksum==fab::snapshot_checksum(fab::app_model().state()));
    touch(80, 160); assert(find_button(lv_screen_active(), "Add to table"));
    click("Add to table"); assert(find_text(lv_screen_active(), "Table is full (8 groups).\nRemove a group from\nOn table first."));
    click("OK"); assert(find_button(lv_screen_active(), "Add to table"));
    click("Tokens"); assert(!find_button(lv_screen_active(), "Add to table"));
    assert(fab::app_preview_token(corpse_id)); step();
    assert(fab::app_model().find_token_group(corpse_id) < 0 && find_button(lv_screen_active(), "Add to table"));
    assert(fab::app_push_token(corpse_id) < 0 && checksum == fab::snapshot_checksum(fab::app_model().state()));
    assert(fab::app_remove_token(7)); step();
    assert(fab::app_push_token(corpse_id, true) < 0);
    assert(fab::app_preview_token(corpse_id)); step(); click("Add to table");
    assert(fab::app_model().find_token_group(corpse_id) == 7 && fab::art_variant(corpse_id) == corpse_count - 1);
    assert(fab::app_change_token(7, fab::Domain::TokenLife, -1)); step();
    assert(!fab::app_boot_long());
    fab::app_home(); step(); touch(283, 263); click(LV_SYMBOL_LIST); click("Tokens"); click("On table");
    click("Display up to 4"); capture("display_picker");
    assert(find_text(lv_screen_active(),"4 / 4 selected     Page 1 / 3"));
    click("2   Agility");
    click(LV_SYMBOL_RIGHT);capture("display_picker_next");
    touch(180,167); // Fifth unique Token takes the fourth display slot.
    assert(find_text(lv_screen_active(),"4 / 4 selected     Page 2 / 3"));
    click("Display");capture("display_picker_result");
    assert(fab::durable_display.ids[3]==fab::token_catalog[4].id);
    auto *same_button=find_button(lv_screen_active(),"Tokens");
    assert(fab::app_change_token(0,fab::Domain::TokenQuantity,1));step();
    assert(find_button(lv_screen_active(),"Tokens")==same_button && find_text(lv_screen_active(),"x2"));
    fab::app_flush();fab::app_init(now);now+=1600;step();click("Player");click("Continue game");
    click(LV_SYMBOL_LIST);click("Tokens");click("On table");click("Display up to 4");
    assert(find_button(lv_screen_active(),"Agility") && find_button(lv_screen_active(),"2   Ash"));
    click("Cancel"); click(LV_SYMBOL_RIGHT);
    uint32_t before_clear = fab::snapshot_checksum(fab::app_model().state());
    assert(fab::app_boot_long()); step(); capture("token_clear_all");
    assert(find_text(lv_screen_active(), "CLEAR ALL?"));
    click("Cancel");
    assert(fab::snapshot_checksum(fab::app_model().state()) == before_clear);
    assert(fab::app_boot_long()); step(); click("Yes");
    assert(find_text(lv_screen_active(), "No tokens on table"));
    for (const auto &group : fab::app_model().state().tokens) assert(!group.id);
    assert(fab::app_model().state().life[0] == 32);
    const auto *last_change = fab::app_model().history(0);
    assert(last_change && last_change->domain == fab::Domain::Life);
    assert(fab::app_model().is_favorite(ashwing_id) && fab::art_variant(corpse_id) == corpse_count - 1);
    assert(journal.find("clear_table") != std::string::npos && journal.find("pause_timer") != std::string::npos);
    const uint32_t blasmophet_id = 0x9EE7340Du, lightning_flow_id = 0xF171F5D6u;
    assert(fab::app_preview_token(blasmophet_id)); step();
    fab::app_boot_short(); step();
    auto *long_rules = find_text(lv_screen_active(), fab::find_token(blasmophet_id)->rules);
    assert(long_rules);
    auto *rules_panel = lv_obj_get_parent(long_rules);
    pointer_state = LV_INDEV_STATE_PRESSED;
    for (int y = 235; y >= 135; y -= 20) {
        pointer_position = {180, y}; lv_indev_read(pointer_device); step();
    }
    pointer_state = LV_INDEV_STATE_RELEASED; lv_indev_read(pointer_device); step();
    assert(lv_obj_get_scroll_y(rules_panel) > 0);
    assert(fab::app_preview_token(lightning_flow_id)); step();
    fab::app_boot_short(); step();
    assert(find_text(lv_screen_active(), "No rules text."));
    const uint32_t frostbite_id = 0x429B4BA1u;
    assert(fab::app_preview_token(frostbite_id)); step();
    fab::app_boot_short(); step(); capture("token_rules_icons");
    const char *icon_rules = fab::find_token(frostbite_id)->rules;
    assert(strstr(icon_rules, "\ue001"));
    auto *icon_label = find_text(lv_screen_active(), icon_rules);
    assert(icon_label);
    const auto *rules_font = lv_obj_get_style_text_font(icon_label, 0);
    const uint8_t expected_icon_colors[][3] = {
        {29, 27, 30}, {17, 10, 118}, {113, 84, 52}, {43, 225, 237}, {80, 79, 78}, {124, 109, 77},
    };
    for (uint32_t codepoint = 0xe000; codepoint <= 0xe005; ++codepoint) {
        lv_font_glyph_dsc_t glyph{};
        assert(lv_font_get_glyph_dsc(rules_font, &glyph, codepoint, 0));
        assert(!glyph.is_placeholder && glyph.box_w == 16 && glyph.format == LV_FONT_GLYPH_FORMAT_IMAGE);
        const auto *image = static_cast<const lv_image_dsc_t *>(lv_font_get_glyph_bitmap(&glyph, nullptr));
        assert(image && image->header.cf == LV_COLOR_FORMAT_ARGB8888);
        const auto *sample = image->data + (3 * 16 + 8) * 4;
        assert(!memcmp(sample, expected_icon_colors[codepoint - 0xe000], 3));
        assert(sample[3] == 255 && image->data[3] < 8);
    }
    unsigned resource_pixels = 0;
    for (int y = 105; y < 254; ++y) for (int x = 52; x < 308; ++x) {
        uint16_t pixel = frame[y * 360 + x];
        if ((pixel >> 11) > 16 && (pixel >> 5 & 63) < 15 && (pixel & 31) < 10) ++resource_pixels;
    }
    assert(resource_pixels > 20); // The Resource glyph renders red in the RGB565 display buffer.
    fab::app_home(); step();
    unsigned history_count = fab::app_model().state().history_count;
    for (unsigned tap = 0; tap < 3; ++tap) touch(283, 263);
    const auto &match = fab::app_model();
    assert(match.state().history_count == history_count + 1 && match.state().life[0] == 35);
    assert(match.history(0)->before == 32 && match.history(0)->after == 35);
    assert(find_text(lv_screen_active(), "+3"));
    for (unsigned tap = 0; tap < 2; ++tap) touch(77, 263);
    assert(match.history(0)->before == 35 && match.history(0)->after == 33);
    now += 650; step(); touch(77, 263);
    assert(match.state().history_count == history_count + 3 && match.history(0)->before == 33);
    touch(77, 97);
    assert(match.history(0)->target == 1 && match.state().history_count == history_count + 4);
    click(LV_SYMBOL_LIST); click("History");
    click("Undo"); click("Undo"); click("Undo");
    assert(match.state().life[0] == 35 && match.state().life[1] == 32);
    assert(match.state().history_count == history_count + 1);
    click("Undo"); assert(match.state().life[0] == 32);
    assert(fab::app_boot_long()); step(); assert(find_text(lv_screen_active(), "CLEAR ALL?"));
    click("Cancel"); assert(match.state().history_count == history_count);
    assert(fab::app_boot_long()); step(); click("Yes"); capture("history_cleared");
    assert(find_text(lv_screen_active(), "No changes yet") && !match.history(0) && !stored.history_count);
    assert(match.state().life[0] == 32 && match.state().life[1] == 32);
    click("Undo"); assert(match.state().life[0] == 32 && match.state().life[1] == 32);
    assert(fab::app_preview_token(corpse_id)); step(); click("..."); click("Artwork");
    for (unsigned i = 0; i < corpse_count * 2; ++i) {
        swipe_horizontal(252, 112, 310);
        assert(find_button(lv_screen_active(), "Use art"));
        click(LV_SYMBOL_RIGHT);
    }
    assert(find_text(lv_screen_active(), art_label));
    assert(fab::art_variant(corpse_id) == corpse_count - 1);
    fab::app_home();step();
    assert(fab::app_new_game(fab::Format::CC,40,40,55));step();
    auto full_before=fab::full_writes, clocks_before=fab::clock_writes;
    for (int i=0;i<4;++i) {
        fab::app_boot_short();now+=625;fab::app_loop(now);
        fab::app_boot_short();now+=1700;fab::app_loop(now);
    }
    assert(fab::app_model().state().elapsed==2 && fab::saved_fraction==500);
    assert(fab::clock_writes>clocks_before && fab::full_writes==full_before);
    fab::app_init(now);now+=1600;step();click("Player");click("Continue game");
    fab::app_boot_short();now+=500;fab::app_loop(now);
    assert(fab::app_model().state().elapsed==3);
    now+=15000;fab::app_loop(now);
    assert(stored.elapsed==18 && fab::full_writes==full_before);
    fab::app_boot_short();
    fab::csv_error=true;assert(!fab::app_flush());
    fab::csv_error=false;assert(fab::app_flush());
    for (int i=0;i<80;++i) touch(283,263);
    assert(fab::full_writes>full_before && stored.life[0]>40);
    for (int i=0;i<3;++i) {now+=700;step();touch(77,263);}
    click(LV_SYMBOL_LIST);click("History");click(LV_SYMBOL_RIGHT);
    assert(find_text(lv_screen_active(),"Latest first     2 / 2"));
    click("Undo");assert(find_text(lv_screen_active(),"Latest first     1 / 1"));
    assert(lv_mem_test() == LV_RESULT_OK);
    printf("Actual LVGL UI interaction and navigation stress tests passed.\n");
    lv_deinit();
}
