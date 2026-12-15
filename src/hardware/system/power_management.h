#ifndef POWER_MANAGEMENT_H
#define POWER_MANAGEMENT_H

#include <Arduino.h>

// Power management functions
void power_management_init();
void power_reload_settings();
void power_check_inactivity();
void power_reset_inactivity_timer();
bool power_should_ignore_touch(); // Check if touches should be ignored after wake
bool power_should_ignore_wake_touch(); // Check if current touch woke the display
void power_clear_wake_touch_flag(); // Clear the wake touch flag
void power_set_brightness(int level); // Level 0-100 (for compatibility)
void power_sleep_display();
void power_wake_display();
bool power_display_is_sleeping();
void power_keep_display_awake(bool keep_awake);
void power_apply_battery_saver();
void power_suspend(bool suspend); // Suspend/resume power management (for calibration)

#endif // POWER_MANAGEMENT_H

