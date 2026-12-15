#if defined(BOARD_1_85B)
#include "fab_platform.h"
#include "fab_checkpoint.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_random.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <LittleFS.h>
#include <bootloader_random.h>
#include "fab_wireless.h"
#include "fab_storage.h"
#include "config.h"
#include <memory>
#include <new>
#include "core/state_manager.h"
#include "hardware/system/power_management.h"
#include "hardware/system/battery_state.h"
#include "hardware/audio/simple_audio.h"
#include "ui/screens/menu/menu.h"
#include "ui/screens/settings/touch_calibration.h"
#include "data/constants.h"
namespace fab {
namespace {
uint32_t epoch = 0;
bool read_blob(const char *key, void *out, size_t size) {
    Preferences store;
    return store.begin("fab185b",true) && store.isKey(key) && store.getBytesLength(key)==size &&
           store.getBytes(key,out,size)==size;
}
bool write_blob(const char *key, const void *data, size_t size) {
    Preferences store;
    return store.begin("fab185b",false) && store.putBytes(key,data,size)==size;
}
}
bool platform_load(Model &model, uint32_t &fraction) {
    epoch = fraction = 0;
    Preferences store;
    if (!store.begin("fab185b", true) || !store.isKey("match")) return false;
    const size_t size = store.getBytesLength("match");
    if (size != sizeof(LegacyState) && size != sizeof(StoredState)) return false;
    std::unique_ptr<StoredState> saved(new(std::nothrow) StoredState{});
    if (!saved || store.getBytes("match", saved.get(), size) != size) return false;
    uint64_t clock = saved->epoch && store.isKey("clock") ? store.getULong64("clock", 0) : 0;
    if (!restore_checkpoint(model,*saved,clock,fraction)) return false;
    epoch = saved->epoch;
    return true;
}
bool platform_save(const Model &model, uint32_t fraction, bool full) {
    if (!full && epoch) {
        Preferences store;
        uint64_t clock = clock_checkpoint(epoch,model.state(),fraction);
        return store.begin("fab185b", false) && store.putULong64("clock",clock)==sizeof(clock);
    }
    uint32_t next = epoch ? epoch + 1 : esp_random();
    if (!next) next = 1;
    std::unique_ptr<StoredState> saved(new(std::nothrow) StoredState{
        {model.state(),snapshot_checksum(model.state())},next,fraction});
    if (!saved || !write_blob("match",saved.get(),sizeof(*saved))) return false;
    epoch = next;
    return true;
}
bool platform_load_judge(JudgeState &state) {
    return read_blob("judge_v1",&state,sizeof(state)) && state.version==1 &&
           state.count<=JUDGE_RECORD_LIMIT && state.round && state.round<=9999 &&
           state.table<=9999 && state.flags<=7;
}
bool platform_save_judge(const JudgeState &state) {
    return write_blob("judge_v1",&state,sizeof(state));
}
void platform_load_display(DisplayChoice &choice) {
    if (!read_blob("display",&choice,sizeof(choice))) choice = {};
}
bool platform_save_display(const DisplayChoice &choice) {
    return write_blob("display",&choice,sizeof(choice));
}
Diagnostics platform_diagnostics() {
    const char *reason = "Other";
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: reason="Power on"; break;
    case ESP_RST_EXT: reason="External"; break;
    case ESP_RST_SW: reason="Software"; break;
    case ESP_RST_PANIC: reason="Panic"; break;
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: reason="Watchdog"; break;
    case ESP_RST_DEEPSLEEP: reason="Deep sleep"; break;
    case ESP_RST_BROWNOUT: reason="Brownout"; break;
    case ESP_RST_USB: reason="USB"; break;
    default: break;
    }
    constexpr auto caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    size_t total=storage_ready()?LittleFS.totalBytes():0, used=total?LittleFS.usedBytes():0;
    return {uint32_t(heap_caps_get_free_size(caps)),uint32_t(heap_caps_get_largest_free_block(caps)),
            uint32_t(ESP.getFreePsram()),uint32_t(uxTaskGetStackHighWaterMark(nullptr)),
            uint32_t(total>=used?total-used:0),uint32_t(esp_timer_get_time()/1000000),reason};
}
unsigned platform_load_token_art(uint32_t id) {
    char key[12];
    snprintf(key, sizeof(key), "art%08lX", (unsigned long)id);
    Preferences store;
    if (!store.begin("fab185b", true)) return 0;
    if (store.isKey(key)) return store.getUChar(key, 0);
    // The original artwork picker saved only the Corrupted Corpse selection.
    if (id == 0x5635945Au && store.isKey("corpse_art")) return store.getUChar("corpse_art", 0);
    return 0;
}
bool platform_save_token_art(uint32_t id, unsigned variant) {
    char key[12];
    snprintf(key, sizeof(key), "art%08lX", (unsigned long)id);
    Preferences store;
    return store.begin("fab185b", false) && store.putUChar(key, variant) == sizeof(uint8_t);
}
void platform_activity() { power_reset_inactivity_timer(); }
void platform_keep_display_awake(bool keep_awake) { power_keep_display_awake(keep_awake); }
uint32_t platform_random() {
    if (wireless_active()) return esp_random();
    // This offline 1.85B app has no RF/ADC client: battery readings use the
    // I2C BQ27220. Briefly mix SAR noise into the RNG without powering Wi-Fi.
    bootloader_random_enable();
    uint32_t word = esp_random();
    bootloader_random_disable();
    return word;
}
float platform_battery() { return battery_get_percent(); }
int platform_brightness() { return player_store.getInt(KEY_BRIGHTNESS, 70); }
void platform_brightness(int value) { power_set_brightness(value); }
bool platform_sound() { return simple_audio_is_enabled(); }
void platform_sound(bool value) { simple_audio_set_enabled(value); }
unsigned platform_dim_seconds() { return player_store.getInt("auto_dim_time", 60); }
void platform_dim_seconds(unsigned seconds) { player_store.putInt("auto_dim_time", seconds); power_reload_settings(); }
unsigned platform_sleep_seconds() { return player_store.getInt("sleep_time", 300); }
void platform_sleep_seconds(unsigned seconds) { player_store.putInt("sleep_time", seconds); power_reload_settings(); }
void platform_alert() { simple_audio_beep(1100, 120); }
void platform_calibrate() { renderMenu(MENU_TOUCH_CALIBRATION, false); }
void platform_reset_calibration() { resetTouchCalibrationToDefaults(); confirmTouchCalibration(); }
void platform_restart() { storage_flush(); ESP.restart(); }
const char *platform_player_name(unsigned player) {
    static char names[2][25]{};
    if (!names[0][0]) {
        Preferences settings;
        if (settings.begin("fabweb", true)) {
            settings.getString("me", FAB_PLAYER_ME_NAME).toCharArray(names[0], sizeof(names[0]));
            settings.getString("you", FAB_PLAYER_YOU_NAME).toCharArray(names[1], sizeof(names[1]));
            settings.end();
        } else { strcpy(names[0], FAB_PLAYER_ME_NAME); strcpy(names[1], FAB_PLAYER_YOU_NAME); }
    }
    return player < 2 ? names[player] : "";
}
bool platform_player_names(const char *me, const char *you) {
    if (!me || !you || !*me || !*you || strlen(me)>24 || strlen(you)>24) return false;
    for (const char *name : {me,you}) for (const char *p=name; *p; ++p) if (*p<32 || *p>126) return false;
    Preferences settings; if(!settings.begin("fabweb",false))return false;
    bool ok=settings.putString("me",me)>0 && settings.putString("you",you)>0; settings.end();
    if (ok) {
        // These buffers are initialized by the getter and stay at stable addresses.
        strcpy(const_cast<char *>(platform_player_name(0)),me);
        strcpy(const_cast<char *>(platform_player_name(1)),you);
    }
    return ok;
}
}
#endif
