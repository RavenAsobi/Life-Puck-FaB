// ============================================
// Own Header (first!)
// ============================================
#include "power_key.h"

// ============================================
// System & Framework Headers
// ============================================
#include <Arduino.h>
#include <lvgl.h>
#include <esp_sleep.h>

// ============================================
// Core System
// ============================================
#include "core/state_manager.h"

// ============================================
// Hardware (related modules)
// ============================================
#include "../display/display_driver.h"
#include "../system/shutdown.h"

// ============================================
// Data Layer
// ============================================
#include "data/constants.h"

// ============================================
// Board Configuration
// ============================================
#include "board_config.h"
#if defined(BOARD_1_85B)
#include "fab/fab_app.h"
#endif


// ### CORRECTION: Remove old, invalid declaration ###
// extern esp_panel::board::Board *board;

static BatteryState BAT_State = BAT_OFF;
static uint32_t button_press_start = 0;

// Helper Functions
bool is_button_pressed(void)
{
#if HAS_PWR_LATCH_GPIO
    return (digitalRead(PWR_KEY_Input_PIN) == ButtonState::BUTTON_PRESSED);
#else
    // No firmware-readable power button on this board.
    return false;
#endif
}

// Helper function: Wait for button to be held for a specified duration (in ms)
bool wait_for_button_hold(uint16_t hold_ms)
{
    uint16_t wake_btn_hold_duration = 0;
    uint16_t required_count = hold_ms / 10;
    while (is_button_pressed())
    {
        vTaskDelay(10);
        wake_btn_hold_duration++;
        if (wake_btn_hold_duration >= required_count)
        {
            return true; // Button held long enough
        }
    }
    return false; // Released before required hold
}

#if !HAS_PWR_LATCH_GPIO

void wake_up(void)
{
    // No latch GPIO (1.43C hardware latch, knob slide switch): already powered,
    // nothing to hold and no readable power button.
    BAT_State = BAT_ON;
    printf("[wake_up] Hardware power latch (no GPIO hold) - state ON\n");
}

#else

void wake_up(void)
{
    pinMode(PWR_KEY_Input_PIN, INPUT);
    pinMode(PWR_Control_PIN, OUTPUT);

#ifdef BOARD_1_85C
    // C-Modell: Hat einen Schalter - sofort einschalten ohne Verzögerung
    // Schalter bleibt in Position, keine Prüfung nötig
    digitalWrite(PWR_Control_PIN, HIGH);
    BAT_State = BAT_ON;
    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
    printf("[wake_up] Wakeup reason: %d (C-Modell mit Schalter - sofort)\n", wakeup_reason);
#else
    // Nicht-C-Modell: Hat einen Button - 100ms Sicherheitsverzögerung
    // Verhindert versehentliches Einschalten (z.B. im Rucksack)
    digitalWrite(PWR_Control_PIN, LOW);
    vTaskDelay(100);
    if (!digitalRead(PWR_KEY_Input_PIN)) {
        BAT_State = BAT_ON;
        digitalWrite(PWR_Control_PIN, HIGH);
        esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
        printf("[wake_up] Wakeup reason: %d (Nicht-C-Modell mit Button - 100ms Check)\n", wakeup_reason);
    }
#endif
}

#endif // HAS_PWR_LATCH_GPIO

void fall_asleep(void)
{
#if defined(BOARD_1_85B)
    fab::app_flush();
#endif
    // Power down display and touch
    // ### KORREKTUR: Alten Code durch neuen Treiber-Aufruf ersetzen ###
    Set_Backlight(0); // Schaltet die Hintergrundbeleuchtung aus
    printf("[fall_asleep] Backlight OFF\n");

#if HAS_PWR_LATCH_GPIO
    digitalWrite(PWR_Control_PIN, LOW);
    printf("[fall_asleep] Display/touch power OFF\n");

    // Disable internal pullups/pulldowns on wake pin to reduce leakage
    pinMode(PWR_KEY_Input_PIN, INPUT);
    gpio_pulldown_dis((gpio_num_t)PWR_KEY_Input_PIN);
    gpio_pullup_dis((gpio_num_t)PWR_KEY_Input_PIN);

    // Enable wakeup on external pin
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PWR_KEY_Input_PIN, HIGH);
#else
    // No power-control GPIO. Wake on the BOOT button (active low) where there is
    // one; on the 1.43C holding the PWR key still cuts power independently.
#if PWR_WAKE_BUTTON_PIN >= 0
    pinMode(PWR_WAKE_BUTTON_PIN, INPUT);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)PWR_WAKE_BUTTON_PIN, LOW);
#else
    // No wake pin on this board - see power_key.h. Sleep still works, it just
    // cannot be woken by a button (the knob board has none exposed anyway).
#endif
#endif
    printf("[fall_asleep] Entering deep sleep NOW\n");
    esp_deep_sleep_start();
}

void power_loop(void)
{
#if !HAS_PWR_LATCH_GPIO
    // No firmware-readable power button, nothing to poll.
    return;
#else
    if (BAT_State != BAT_OFF)
    {
        if (!digitalRead(PWR_KEY_Input_PIN))
        {
            if (BAT_State == BAT_READY_FOR_SLEEP)
            {
                if (button_press_start == 0)
                {
                    button_press_start = millis();
                }
                uint32_t held_time = millis() - button_press_start;
                if (held_time >= Device_Sleep_Time)
                {
                    fall_asleep();
                }
            }
        }
        else
        {
            if (BAT_State == BAT_ON)
                BAT_State = BAT_READY_FOR_SLEEP;
            button_press_start = 0;
        }
    }
#endif // HAS_PWR_LATCH_GPIO
}

void power_init(void)
{
    wake_up();
}
