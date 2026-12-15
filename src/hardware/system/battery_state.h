#pragma once
#include <Arduino.h>
#include "board_config.h"

/// ADC pin connected to battery voltage divider (board-specific, see board_config.h)
#define BAT_ADC_PIN BAT_ADC_GPIO
/// Calibration offset for accurate voltage measurement
#if defined(BOARD_1_43C)
  // 1.43C: noch nicht gegen ein Referenz-Multimeter kalibriert -> neutral lassen
  #define Measurement_offset 1.0
#else
  #define Measurement_offset 0.990476
#endif

/// Current battery voltage reading (updated by battery functions)
extern float BAT_analogVolts;

/**
 * @brief Initialize battery monitoring system
 * 
 * Configures ADC pin and sets up initial battery state.
 * Call once during system initialization.
 */
void battery_init(void);

/**
 * @brief Get current battery voltage
 * @return Battery voltage in volts (float)
 */
float battery_get_volts(void);

/**
 * @brief Get current battery charge percentage
 * @return Battery charge level (0.0-100.0%)
 */
float battery_get_percent(void);

// BQ27220 status/current on 1.85B; legacy voltage heuristic on ADC boards.
// Voltage and percentage return NAN when a gauge sample is unavailable.
bool battery_is_discharging(void);
