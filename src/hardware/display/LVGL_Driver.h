#pragma once

// ============================================
// System & Framework Headers
// ============================================
#include <lvgl.h>
#include <esp_heap_caps.h>

// ============================================
// Config
// ============================================
#include "config/lv_conf.h"
#include <board_config.h> 

// ============================================
// Hardware Drivers (same level/nearby)
// ============================================
#include "display_driver.h"
#include "../touch/touch_cst816.h"


#ifndef LCD_WIDTH
    #define LCD_WIDTH   360  // Fallback
#endif

#ifndef LCD_HEIGHT
    #define LCD_HEIGHT    360  // Fallback
#endif

// Partial render buffers live in DMA-capable internal RAM, and lv_color_t is 3
// bytes in this build: 80 lines at 360px is 86.4KB per buffer. The other boards
// use fewer lines so that RAM is not exhausted at static init.
#if defined(BOARD_1_43C)
  #define LVGL_BUF_LEN  (LCD_WIDTH * 40)
#elif defined(BOARD_KNOB) || defined(BOARD_1_85B)
  // esp_lcd needs DMA-capable RAM for its transfer buffer too: with 80 lines
  // there was none left and every transfer failed. 10 lines (2 x 10.8KB) is fine.
  #define LVGL_BUF_LEN  (LCD_WIDTH * 10)
#else
  #define LVGL_BUF_LEN  (LCD_WIDTH * 80)
#endif
#define EXAMPLE_LVGL_TICK_PERIOD_MS  10

// Corrected function signatures for LVGL v9
void Lvgl_Display_Flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map);
void Lvgl_Touchpad_Read(lv_indev_t *indev, lv_indev_data_t *data);

void Lvgl_Init(void);
void Lvgl_Loop(void);


// === 7-Parameter Touch Calibration Matrix API ===
extern float g_cal_matrix[7];
void updateTouchCalibrationMatrix(const float* matrix);
const float* getDefaultCalibrationMatrix();
