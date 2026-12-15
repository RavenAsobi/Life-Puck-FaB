#pragma once
#include "Arduino.h"
#include "board_config.h"

#if HAS_PWR_LATCH_GPIO
  #define LCD_BL_PIN 5
  #define PWR_KEY_Input_PIN 6
  #define PWR_Control_PIN 7
#else
  // No power-latch GPIO. On the 1.43C power is a hardware latch (ECJ23001 + PWR
  // key K2) the ESP32 cannot see or drive, and GPIO 5/6/7 are the battery LED,
  // unused, and the charge-status input. The knob board has a slide switch.
  // The BOOT button (GPIO0) is the only user button reachable from firmware...
  #if HAS_LED_RING && (LED_RING_GPIO == 0)
    // ...except on the knob board, where GPIO0 is the LED ring's data line and
    // pinMode(0, INPUT) would disconnect the ring. No wake button there.
    #define PWR_WAKE_BUTTON_PIN -1
  #else
    #define PWR_WAKE_BUTTON_PIN 0
  #endif
#endif

#define Device_Wake_Time 2 * 1000  // 2 seconds (assuming loop rate is 50Hz)
#define Device_Sleep_Time 3 * 1000 // 3 seconds (assuming loop rate is 50Hz)

// Button state enum for clarity
enum ButtonState
{
  BUTTON_NOT_PRESSED = 1,
  BUTTON_PRESSED = 0
};

// Battery state enum for power management
enum BatteryState
{
  BAT_OFF = 0,
  BAT_ON = 1,
  BAT_READY_FOR_SLEEP = 2,
  BAT_CHARGING = 3
};

void fall_asleep(void);
void wake_up(void);
void power_init(void);
void power_loop(void);
BatteryState get_battery_state(void);