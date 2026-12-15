/**
 * @file battery_state.cpp
 * @brief Battery voltage monitoring and percentage calculation
 */

#include "battery_state.h"
#include <math.h>

#if HAS_BATTERY_GAUGE_BQ27220
#include <Wire.h>

namespace {
float gauge_percent = NAN;
bool gauge_discharging = false;
bool gauge_sampled = false;
uint32_t gauge_last_read = 0;

bool gauge_read_word(uint8_t reg, uint16_t &value)
{
  Wire.beginTransmission(BAT_GAUGE_I2C_ADDRESS);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)BAT_GAUGE_I2C_ADDRESS, (uint8_t)2) != 2) return false;
  const uint8_t low = Wire.read();
  const uint8_t high = Wire.read();
  value = low | (uint16_t(high) << 8);
  return true;
}

void gauge_update()
{
  // Both UI and power management poll this API. Share a single fresh sample
  // so touch on the same I2C bus is not starved by repeated gauge reads.
  const uint32_t now = millis();
  if (gauge_sampled && uint32_t(now - gauge_last_read) < 1000) return;
  gauge_sampled = true;
  gauge_last_read = now;
  uint16_t mv, soc, status, current;
  if (!gauge_read_word(0x08, mv) || !gauge_read_word(0x2C, soc) ||
      !gauge_read_word(0x0A, status) || !gauge_read_word(0x0C, current) ||
      !(status & (1u << 3)) || mv < 2000 || mv > 5000 || soc > 100) {
    // Missing battery, NACK, short read or invalid data must not look like
    // an empty battery and cause a false low-battery shutdown.
    BAT_analogVolts = NAN;
    gauge_percent = NAN;
    gauge_discharging = false;
    return;
  }
  BAT_analogVolts = mv / 1000.0f;
  gauge_percent = soc;
  gauge_discharging = (status & 1u) && static_cast<int16_t>(current) < 0;
}
}
#endif

/// Current battery voltage reading (updated by measurement functions)
float BAT_analogVolts = 0;

void battery_init(void)
{
#if HAS_BATTERY_GAUGE_BQ27220
  gauge_sampled = false;
  gauge_update();
  printf("[Battery] BQ27220 at 0x%02X: %s\n", BAT_GAUGE_I2C_ADDRESS,
         isfinite(BAT_analogVolts) ? "ready" : "no valid battery reading");
#else
  // Set ADC resolution to 12 bits (0-4095) for precise voltage measurement
  analogReadResolution(12);
#endif
}

float battery_get_volts(void)
{
#if HAS_BATTERY_GAUGE_BQ27220
  gauge_update();
#else
  // Read raw ADC value in millivolts
  int Volts = analogReadMilliVolts(BAT_ADC_PIN);
  // Apply voltage divider calculation and calibration offset
  // Divider ratio is board-specific (board_config.h):
  //   1.85x -> 3:1, 1.43C -> 200K/200K = 2:1
  BAT_analogVolts = (float)(Volts * BAT_DIVIDER_RATIO / 1000.0) / Measurement_offset;
#endif
  return BAT_analogVolts;
}

float battery_get_percent()
{
#if HAS_BATTERY_GAUGE_BQ27220
  gauge_update();
  return gauge_percent;
#else
  float volts = battery_get_volts();
  // Li-Po battery voltage range: 3.0V (empty) to 4.16V (full measured)
  // Updated from 4.2V to 4.16V for more accurate percentage calculation
  // based on actual measured max voltage of this hardware
  float min_voltage = 3.0;
  float max_voltage = 4.16;
  // Calculate linear percentage based on voltage range
  float percent = ((volts - min_voltage) / (max_voltage - min_voltage)) * 100.0;
  // Clamp to valid percentage range
  if (percent > 100.0)
    percent = 100.0;
  if (percent < 0.0)
    percent = 0.0;
  return percent;
#endif
}

bool battery_is_discharging()
{
#if HAS_BATTERY_GAUGE_BQ27220
  gauge_update();
  return gauge_discharging;
#else
  return battery_get_volts() >= 1.0f;
#endif
}
