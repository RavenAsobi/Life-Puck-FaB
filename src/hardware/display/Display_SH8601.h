/**
 * @file Display_SH8601.h
 * @brief SH8601 AMOLED driver for ESP32-S3-Touch-AMOLED-1.43C (466x466, QSPI)
 *
 * Exposes exactly the same API as Display_ST77916.h so the rest of the
 * codebase (LVGL_Driver, main.cpp, brightness settings) is unchanged.
 *
 * Key differences vs. the ST77916 boards:
 *   - No PWM backlight. AMOLED brightness is a MIPI command (0x51).
 *     GPIO5 on this board is the battery LED, NOT a backlight - never PWM it.
 *   - Panel needs an 8px column gap (esp_lcd_panel_set_gap).
 *   - Reset is a direct GPIO (13), not a TCA9554 expander pin.
 */

#pragma once

#include "board_config.h"
#include "../touch/Touch_CST816.h"

#define EXAMPLE_LCD_WIDTH (LCD_WIDTH)
#define EXAMPLE_LCD_HEIGHT (LCD_HEIGHT)
#define EXAMPLE_LCD_COLOR_BITS (16)

#define ESP_PANEL_HOST_SPI_ID_DEFAULT (SPI2_HOST)
#define ESP_PANEL_LCD_SPI_MODE (0)
// Waveshare BSP runs this panel at 40MHz.
#define ESP_PANEL_LCD_SPI_CLK_HZ (40 * 1000 * 1000)

// Brightness is 0..100 like the ST77916 path, mapped to 0..255 for cmd 0x51.
#define Backlight_MAX 100

extern uint8_t LCD_Backlight;

void SH8601_Init();

void LCD_Init();
void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend, uint16_t *color);

// Brightness (kept named Backlight_* for API compatibility with the LCD boards)
void Backlight_Init();
void Set_Backlight(uint8_t Light);
