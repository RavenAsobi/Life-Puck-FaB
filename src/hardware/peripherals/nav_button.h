/**
 * @file nav_button.h
 * @brief Physical BOOT button as a navigation control.
 *
 * Frees the on-screen back button from every overlay, which matters a lot on a
 * 1.43" round panel where chrome competes with the actual controls.
 *
 *   short press  -> back one level (or open the menu from the life screen)
 *   long press   -> close everything, back to the life screen
 *
 * See NAV_BUTTON_GPIO in board_config.h for the strapping-pin caveat.
 */

#pragma once

void nav_button_init(void);

/// Poll from loop(). Debounced; fires actions on release / long-press.
void nav_button_loop(void);
