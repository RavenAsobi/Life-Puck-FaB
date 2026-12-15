/**
 * @file mana_counter.h
 * @brief Mana pool and devotion counters.
 *
 * One screen, two modes, because the layout is identical and only the
 * bookkeeping differs:
 *
 *   MANA      W U B R G in a pentagon plus COLORLESS in the centre.
 *             Tap +1, long-press a colour to zero it, long-press the centre
 *             to empty the whole pool (which is what happens between steps).
 *
 *   DEVOTION  W U B R G only - devotion counts coloured mana symbols among
 *             permanents you control, and generic/colorless symbols never
 *             contribute. The centre shows total devotion across colours.
 *             Note hybrid symbols count towards BOTH their colours, so tap
 *             both when you play one.
 *
 * The pentagon follows the colour pie clockwise from the top (W, U, B, R, G),
 * so it reads the way the back of a card does.
 *
 * With a knob, a tap only selects a counter (ringed) and the knob adjusts it;
 * the +1/-1 toggle is not shown.
 */

#pragma once

#include <lvgl.h>

enum ManaMode
{
  MANA_MODE_POOL = 0,
  MANA_MODE_DEVOTION = 1
};

/// Colour indices. COLORLESS is only used in pool mode.
enum ManaColor
{
  MANA_W = 0,
  MANA_U,
  MANA_B,
  MANA_R,
  MANA_G,
  MANA_COLORLESS,
  MANA_COLOR_COUNT
};

void renderManaCounter();
void teardownManaCounter();

/// Zero every counter in the current mode.
void manaCounterClearAll();

/// Knob input: adjust the ringed (last tapped) counter in the current mode.
void manaCounterAdjust(int delta);
