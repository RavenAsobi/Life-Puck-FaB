#include "commander_damage.h"

#include <Arduino.h>
#include <lvgl.h>
#include <math.h>

#include "board_config.h"
#include "config.h"
#include "core/state_manager.h"
#include "data/constants.h"
#include "ui/screens/life/life_counter.h"
#include "ui/screens/menu/menu.h"

LV_FONT_DECLARE(lv_font_montserrat_72);

// Same rule as the mana screen: with no hardware back button the screen has to
// carry its own.
#if defined(NAV_BUTTON_GPIO) && (NAV_BUTTON_GPIO >= 0)
#define CMDR_HAS_HW_BACK 1
#else
#define CMDR_HAS_HW_BACK 0
#endif

extern StateStore player_store;

// ---------------------------------------------------------------- appearance

struct OpponentDef
{
  const char *caption;
  uint32_t color;
  float angle_deg; // tile position: 0 = right, 90 = down (screen convention)
};

// Seated as around a four-player table, with you at the bottom. The colours
// stay clear of the green/yellow/red used by the life arc and the lethal state.
static const OpponentDef OPPONENTS[COMMANDER_OPPONENTS] = {
    {"FROM LEFT", 0x2F6FD0, 180.0f},
    {"FROM ACROSS", 0x8A4FC7, 270.0f},
    {"FROM RIGHT", 0x1F9E9A, 0.0f},
};

#define CMDR_LETHAL_COLOR 0xD32F2F
#define CMDR_MAX 99
#define CMDR_SAVE_DELAY_MS 1500 // a knob spin becomes one NVS write, not one per detent

// ------------------------------------------------------------------- state

static lv_obj_t *cmdr_screen = NULL;
static lv_obj_t *tile_btn[COMMANDER_OPPONENTS];
static lv_obj_t *tile_label[COMMANDER_OPPONENTS];
static lv_obj_t *value_label = NULL;
static lv_obj_t *caption_label = NULL;
static lv_obj_t *life_label = NULL;
static lv_timer_t *save_timer = NULL;

static int damage[COMMANDER_OPPONENTS];
static int selected = 0;
static bool loaded = false;

/// Only the one-player screen has a single life total to take damage from.
static bool damage_costs_life()
{
  return player_store.getInt(KEY_PLAYER_MODE, PLAYER_MODE_ONE_PLAYER) == PLAYER_MODE_ONE_PLAYER;
}

// ------------------------------------------------------------------- storage

static void cmdr_load()
{
  for (int i = 0; i < COMMANDER_OPPONENTS; i++)
  {
    char key[16];
    snprintf(key, sizeof(key), KEY_CMDR_DAMAGE_FMT, i);
    damage[i] = (int)player_store.getInt(key, 0);
    if (damage[i] < 0 || damage[i] > CMDR_MAX)
      damage[i] = 0;
  }
  selected = (int)player_store.getInt(KEY_CMDR_SELECTED, 0);
  if (selected < 0 || selected >= COMMANDER_OPPONENTS)
    selected = 0;
  loaded = true;
}

static void cmdr_write()
{
  for (int i = 0; i < COMMANDER_OPPONENTS; i++)
  {
    char key[16];
    snprintf(key, sizeof(key), KEY_CMDR_DAMAGE_FMT, i);
    player_store.putInt(key, damage[i]);
  }
  player_store.putInt(KEY_CMDR_SELECTED, selected);
}

static void save_timer_cb(lv_timer_t *)
{
  save_timer = NULL; // one-shot: LVGL deletes the timer when this returns
  cmdr_write();
}

static void schedule_save()
{
  if (save_timer)
  {
    lv_timer_reset(save_timer);
    return;
  }
  save_timer = lv_timer_create(save_timer_cb, CMDR_SAVE_DELAY_MS, NULL);
  lv_timer_set_repeat_count(save_timer, 1);
}

/// Cancel a pending deferred save and write immediately instead.
static void write_now()
{
  if (save_timer)
  {
    lv_timer_del(save_timer);
    save_timer = NULL;
  }
  cmdr_write();
}

// ------------------------------------------------------------------ display

static void refresh()
{
  if (!cmdr_screen)
    return;

  for (int i = 0; i < COMMANDER_OPPONENTS; i++)
  {
    bool lethal = damage[i] >= COMMANDER_LETHAL;
    lv_obj_set_style_bg_color(tile_btn[i], lv_color_hex(lethal ? CMDR_LETHAL_COLOR : OPPONENTS[i].color), 0);
    // The ringed tile is the one the knob and +/- adjust.
    lv_obj_set_style_border_width(tile_btn[i], (i == selected) ? 5 : 0, 0);
    lv_label_set_text_fmt(tile_label[i], "%d", damage[i]);
  }

  int d = damage[selected];
  lv_label_set_text_fmt(value_label, "%d", d);
  if (d >= COMMANDER_LETHAL)
  {
    lv_obj_set_style_text_color(value_label, lv_color_hex(CMDR_LETHAL_COLOR), 0);
    lv_label_set_text(caption_label, "LETHAL");
    lv_obj_set_style_text_color(caption_label, lv_color_hex(CMDR_LETHAL_COLOR), 0);
  }
  else
  {
    lv_obj_set_style_text_color(value_label, lv_color_white(), 0);
    lv_label_set_text(caption_label, OPPONENTS[selected].caption);
    lv_obj_set_style_text_color(caption_label, lv_color_lighten(lv_color_hex(OPPONENTS[selected].color), LV_OPA_40), 0);
  }

  if (damage_costs_life())
    lv_label_set_text_fmt(life_label, "LIFE %d", event_grouper.getLifeTotal() + event_grouper.getPendingChange());
  else
    lv_label_set_text(life_label, "");
}

// ------------------------------------------------------------------- events

void commanderDamageAdjust(int delta)
{
  if (!loaded)
    cmdr_load();
  int before = damage[selected];
  int after = before + delta;
  if (after < 0)
    after = 0;
  if (after > CMDR_MAX)
    after = CMDR_MAX;
  int applied = after - before;
  if (applied == 0)
    return;

  damage[selected] = after;
  schedule_save();
  // Commander damage is life loss too, so it comes off the life total through
  // the normal grouped path. Lowering damage to fix a mistake gives it back.
  if (damage_costs_life())
    queue_life_change(PLAYER_SINGLE, -applied);
  refresh();
}

void commanderDamageClearAll()
{
  if (!loaded)
    cmdr_load(); // keeps the stored selection
  for (int i = 0; i < COMMANDER_OPPONENTS; i++)
    damage[i] = 0;
  write_now();
  refresh();
}

static void tile_event(lv_event_t *e)
{
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  if (idx == selected)
    return;
  selected = idx;
  schedule_save();
  refresh();
}

static void step_event(lv_event_t *e)
{
  commanderDamageAdjust((int)(intptr_t)lv_event_get_user_data(e));
}

// -------------------------------------------------------------------- build

void teardownCommanderDamage()
{
  if (save_timer)
    write_now();
  if (cmdr_screen)
  {
    lv_obj_del(cmdr_screen);
    cmdr_screen = NULL;
  }
  for (int i = 0; i < COMMANDER_OPPONENTS; i++)
  {
    tile_btn[i] = NULL;
    tile_label[i] = NULL;
  }
  value_label = NULL;
  caption_label = NULL;
  life_label = NULL;
}

static lv_obj_t *round_button(lv_obj_t *parent, int diameter, int cx, int cy, uint32_t color)
{
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_set_size(btn, diameter, diameter);
  lv_obj_set_pos(btn, cx - diameter / 2, cy - diameter / 2);
  lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(btn, lv_color_hex(color), 0);
  lv_obj_set_style_border_width(btn, 0, 0);
  lv_obj_set_style_border_color(btn, lv_color_white(), 0);
  lv_obj_set_style_shadow_width(btn, 0, 0);
  return btn;
}

void renderCommanderDamage()
{
  teardownCommanderDamage();
  hideLifeScreen();
  cmdr_load();

  cmdr_screen = lv_obj_create(lv_scr_act());
  lv_obj_set_size(cmdr_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_center(cmdr_screen);
  lv_obj_set_style_bg_color(cmdr_screen, lv_color_hex(0x000000), 0);
  lv_obj_set_style_border_width(cmdr_screen, 0, 0);
  lv_obj_set_style_pad_all(cmdr_screen, 0, 0);
  lv_obj_clear_flag(cmdr_screen, LV_OBJ_FLAG_SCROLLABLE);

  const int cx = SCREEN_WIDTH / 2;
  const int cy = SCREEN_HEIGHT / 2;
  // Percentages keep one layout across the 360 and 466 boards.
  const int tile_d = (SCREEN_WIDTH * 22) / 100;
  const int tile_r = (SCREEN_WIDTH * 31) / 100;
  const int step_d = (SCREEN_WIDTH * 19) / 100;
  const int step_r = (SCREEN_WIDTH * 35) / 100;

  // Centre hit area goes in first so the labels drawn over it stay
  // tap-through. Long-press clears every opponent (new game).
  lv_obj_t *centre = lv_obj_create(cmdr_screen);
  lv_obj_remove_style_all(centre);
  lv_obj_set_size(centre, (SCREEN_WIDTH * 34) / 100, (SCREEN_HEIGHT * 26) / 100);
  lv_obj_align(centre, LV_ALIGN_CENTER, 0, 0);
  lv_obj_add_flag(centre, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(centre, [](lv_event_t *)
                      { commanderDamageClearAll(); }, LV_EVENT_LONG_PRESSED, NULL);

  value_label = lv_label_create(cmdr_screen);
  lv_obj_set_style_text_font(value_label, &lv_font_montserrat_72, 0);
  lv_obj_align(value_label, LV_ALIGN_CENTER, 0, -(SCREEN_HEIGHT * 3) / 100);

  caption_label = lv_label_create(cmdr_screen);
  lv_obj_set_style_text_font(caption_label, &lv_font_montserrat_16, 0);
  lv_obj_align(caption_label, LV_ALIGN_CENTER, 0, (SCREEN_HEIGHT * 13) / 100);

  life_label = lv_label_create(cmdr_screen);
  lv_obj_set_style_text_font(life_label, &lv_font_montserrat_16, 0);
  lv_obj_set_style_text_color(life_label, lv_color_hex(0x9A9AA4), 0);
  lv_obj_align(life_label, LV_ALIGN_CENTER, 0, (SCREEN_HEIGHT * 22) / 100);

  // Opponent tiles at their seats.
  for (int i = 0; i < COMMANDER_OPPONENTS; i++)
  {
    float a = OPPONENTS[i].angle_deg * (float)M_PI / 180.0f;
    lv_obj_t *btn = round_button(cmdr_screen, tile_d, cx + (int)(cosf(a) * tile_r),
                                 cy + (int)(sinf(a) * tile_r), OPPONENTS[i].color);
    lv_obj_add_event_cb(btn, tile_event, LV_EVENT_CLICKED, (void *)(intptr_t)i);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(lbl);

    tile_btn[i] = btn;
    tile_label[i] = lbl;
  }

  // - and + below the centre: the only way to adjust on boards without a knob.
  for (int dir = -1; dir <= 1; dir += 2)
  {
    float a = (dir < 0 ? 140.0f : 40.0f) * (float)M_PI / 180.0f;
    lv_obj_t *btn = round_button(cmdr_screen, step_d, cx + (int)(cosf(a) * step_r),
                                 cy + (int)(sinf(a) * step_r), 0x2E2E38);
    lv_obj_add_event_cb(btn, step_event, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)dir);
    lv_obj_add_event_cb(btn, step_event, LV_EVENT_LONG_PRESSED_REPEAT, (void *)(intptr_t)dir);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, dir < 0 ? LV_SYMBOL_MINUS : LV_SYMBOL_PLUS);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_28, 0);
    lv_obj_center(lbl);
  }

#if !CMDR_HAS_HW_BACK
  // Back sits at the bottom, in "your" seat, below the life readout.
  lv_obj_t *back = lv_btn_create(cmdr_screen);
  lv_obj_set_size(back, (SCREEN_WIDTH * 20) / 100, (SCREEN_HEIGHT * 9) / 100);
  lv_obj_align(back, LV_ALIGN_CENTER, 0, (SCREEN_HEIGHT * 36) / 100);
  lv_obj_set_style_radius(back, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(back, lv_color_hex(0x2E2E38), 0);
  lv_obj_set_style_border_width(back, 0, 0);
  lv_obj_set_style_shadow_width(back, 0, 0);
  lv_obj_add_event_cb(back, [](lv_event_t *)
                      {
    setMenuPage(0); // Commander damage lives on the first menu page
    renderMenu(MENU_CONTEXTUAL, false); }, LV_EVENT_CLICKED, NULL);

  lv_obj_t *back_lbl = lv_label_create(back);
  lv_label_set_text(back_lbl, LV_SYMBOL_LEFT);
  lv_obj_set_style_text_color(back_lbl, lv_color_hex(0xBBBBC4), 0);
  lv_obj_center(back_lbl);
#endif

  refresh();
}
