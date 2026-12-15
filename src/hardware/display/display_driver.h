/**
 * @file display_driver.h
 * @brief Board-agnostic display entry point.
 *
 * Include this instead of a concrete panel driver. Both drivers expose the
 * same API (LCD_Init, LCD_addWindow, Backlight_Init, Set_Backlight,
 * LCD_Backlight), so callers do not need to know which panel is fitted.
 */

#pragma once

#include "board_config.h"

#if defined(BOARD_1_43C)
  #include "Display_SH8601.h"
#else
  #include "Display_ST77916.h"
#endif
