/**
 * @file commander_damage.h
 * @brief Commander damage tracker (MTG Commander).
 *
 * 21 or more combat damage from a single commander loses the game, so damage
 * is tracked per opponent rather than as one total. Opponents sit where they
 * would around a four-player table: left, across, right.
 *
 * Commander damage is also ordinary life loss, so in one-player mode every
 * change here comes off the life total too, through the same grouped
 * life-change path as taps and the knob (so it shows in history).
 *
 *   tap an opponent     select it
 *   knob / + / -        adjust the selected opponent by 1 (hold to repeat)
 *   long-press centre   clear all commander damage (life is not touched)
 */

#pragma once

#define COMMANDER_OPPONENTS 3
#define COMMANDER_LETHAL 21

void renderCommanderDamage();
void teardownCommanderDamage();

/// Adjust the selected opponent's damage (knob detents or +/- taps).
void commanderDamageAdjust(int delta);

/// Zero every opponent - part of a game reset. Does not touch life.
void commanderDamageClearAll();
