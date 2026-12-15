#pragma once
#include "../peripherals/tca9554_power.h"
#include "../touch/Touch_CST816.h"
#include "board_config.h"

// Backlight GPIO comes from board_config.h (5 on the 1.85 boards, 21 on the knob).
#define LCD_Backlight_PIN LCD_PIN_BL
#define PWM_Channel 1   // PWM Channel
// PWM frequency. The knob board's backlight only lights at 5kHz, as in its vendor demo.
#if defined(BOARD_KNOB)
  #define Frequency 5000
#else
  #define Frequency 20000
#endif
#define Resolution 10   // PWM resolution ratio     MAX:13
#define Dutyfactor 500  // PWM Dutyfactor
#define Backlight_MAX 100

#define EXAMPLE_LCD_WIDTH (360)
#define EXAMPLE_LCD_HEIGHT (360)
#define EXAMPLE_LCD_COLOR_BITS (16)

#define ESP_PANEL_HOST_SPI_ID_DEFAULT (SPI2_HOST)
#define ESP_PANEL_LCD_SPI_MODE (0)                  // 0/1/2/3, typically set to 0
// QSPI pixel clock: the knob board uses its vendor demo's 50MHz.
#if defined(BOARD_KNOB)
  #define ESP_PANEL_LCD_SPI_CLK_HZ (50 * 1000 * 1000)
#else
  #define ESP_PANEL_LCD_SPI_CLK_HZ (80 * 1000 * 1000)
#endif
#define ESP_PANEL_LCD_SPI_TRANS_QUEUE_SZ (10)       // Typically set to 10
#define ESP_PANEL_LCD_SPI_CMD_BITS (32)             // Typically set to 32
#define ESP_PANEL_LCD_SPI_PARAM_BITS (8)            // Typically set to 8

// QSPI pins: the knob board takes them from board_config.h; the 1.85 boards keep
// their original values.
#if defined(BOARD_KNOB) || defined(BOARD_1_85B)
  #define ESP_PANEL_LCD_SPI_IO_TE    LCD_PIN_TE
  #define ESP_PANEL_LCD_SPI_IO_SCK   LCD_PIN_SCK
  #define ESP_PANEL_LCD_SPI_IO_DATA0 LCD_PIN_DATA0
  #define ESP_PANEL_LCD_SPI_IO_DATA1 LCD_PIN_DATA1
  #define ESP_PANEL_LCD_SPI_IO_DATA2 LCD_PIN_DATA2
  #define ESP_PANEL_LCD_SPI_IO_DATA3 LCD_PIN_DATA3
  #define ESP_PANEL_LCD_SPI_IO_CS    LCD_PIN_CS
  #define EXAMPLE_LCD_PIN_NUM_RST    LCD_PIN_RST
#else
  #define ESP_PANEL_LCD_SPI_IO_TE (18)
  #define ESP_PANEL_LCD_SPI_IO_SCK (40)
  #define ESP_PANEL_LCD_SPI_IO_DATA0 (46)
  #define ESP_PANEL_LCD_SPI_IO_DATA1 (45)
  #define ESP_PANEL_LCD_SPI_IO_DATA2 (42)
  #define ESP_PANEL_LCD_SPI_IO_DATA3 (41)
  #define ESP_PANEL_LCD_SPI_IO_CS (21)
  #define EXAMPLE_LCD_PIN_NUM_RST (-1) // EXIO2
#endif
#define EXAMPLE_LCD_PIN_NUM_BK_LIGHT (-1)

#define EXAMPLE_LCD_BK_LIGHT_ON_LEVEL (1)
#define EXAMPLE_LCD_BK_LIGHT_OFF_LEVEL !EXAMPLE_LCD_BK_LIGHT_ON_LEVEL

// Max bytes in one SPI transaction.
#if defined(BOARD_KNOB) || defined(BOARD_1_85B)
  // 16KB: above the knob board's 10.8KB LVGL draw buffer, and small enough for
  // the driver's DMA bounce buffer to fit (32KB exhausted DMA-capable RAM).
  #define ESP_PANEL_HOST_SPI_MAX_TRANSFER_SIZE (16 * 1024)
#else
  #define ESP_PANEL_HOST_SPI_MAX_TRANSFER_SIZE (2048) // *** SAFE default value ***
#endif

extern uint8_t LCD_Backlight;

void ST77916_Init();

void LCD_Init();
void LCD_addWindow(uint16_t Xstart, uint16_t Ystart, uint16_t Xend, uint16_t Yend, uint16_t *color);

// backlight
void Backlight_Init();
void Set_Backlight(uint8_t Light);

#include <lvgl.h>
// Register the display whose flush should be completed from the DMA
// transfer-done callback (see Display_ST77916.cpp).
#define LCD_ASYNC_FLUSH_READY 1   // this driver calls lv_display_flush_ready() from its DMA callback
void LCD_SetFlushDisplay(lv_display_t *disp);
