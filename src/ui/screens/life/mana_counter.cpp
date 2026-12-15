#include "mana_counter.h"

#include <Arduino.h>
#include <math.h>

#include "config.h"
#include "core/state_manager.h"
#include "data/constants.h"
#include "ui/screens/menu/menu.h"
#include "board_config.h"

// With no usable hardware back button the screen has to carry its own, which
// costs the top strip and forces a smaller pentagon.
#if defined(NAV_BUTTON_GPIO) && (NAV_BUTTON_GPIO >= 0)
#define MANA_HAS_HW_BACK 1
#else
#define MANA_HAS_HW_BACK 0
#endif

extern StateStore player_store;

// ---------------------------------------------------------------- appearance

struct ManaColorDef
{
  const char *code; // single-letter pip
  const char *name;
  uint32_t bg;
  uint32_t fg; // text on that background
};

// Colour-pie order, clockwise from the top.
static const ManaColorDef MANA_DEFS[MANA_COLOR_COUNT] = {
    {"W", "White", 0xF3F0DC, 0x2A2A22},
    {"U", "Blue", 0x1A6BB5, 0xFFFFFF},
    {"B", "Black", 0x3A3A42, 0xE8E4EE},
    {"R", "Red", 0xC4302B, 0xFFFFFF},
    {"G", "Green", 0x1D7A4C, 0xFFFFFF},
    {"C", "Colorless", 0x9AA0A6, 0x1E1E1E},
};

#define MANA_MAX 99

// ------------------------------------------------------------------- state

static lv_obj_t *mana_screen = NULL;
static lv_obj_t *pip_btn[MANA_COLOR_COUNT];
static lv_obj_t *pip_label[MANA_COLOR_COUNT];
static lv_obj_t *centre_label = NULL;
static lv_obj_t *centre_sub = NULL;
static lv_obj_t *mode_label = NULL;
static lv_obj_t *sign_label = NULL;
static lv_obj_t *sign_btn = NULL;

static int mana_pool[MANA_COLOR_COUNT];
static int devotion[MANA_COLOR_COUNT]; // colorless slot unused
static ManaMode mana_mode = MANA_MODE_POOL;

// Sign applied by a pip tap. An explicit, visible toggle beats an invisible
// left/right split on a ~90px circular pip: a hidden hit zone is undiscoverable,
// and a tap that appears to do nothing reads as a broken counter.
static int tap_sign = +1;

static int *active_values()
{
  return (mana_mode == MANA_MODE_POOL) ? mana_pool : devotion;
}

/// Colorless has no meaning for devotion, so the centre becomes a total there.
static bool centre_is_counter()
{
  return mana_mode == MANA_MODE_POOL;
}

// The counter the knob adjusts: whichever was tapped last. Colorless only
// counts in pool mode, so it cannot stay selected in devotion mode.
static int selected = MANA_W;

static bool selectable(int idx)
{
  return idx < MANA_COLORLESS || centre_is_counter();
}

// ------------------------------------------------------------------- storage

static void mana_load()
{
  for (int i = 0; i < MANA_COLOR_COUNT; i++)
  {
    char key[16];
    snprintf(key, sizeof(key), KEY_MANA_POOL_FMT, i);
    mana_pool[i] = player_store.getInt(key, 0);
    snprintf(key, sizeof(key), KEY_DEVOTION_FMT, i);
    devotion[i] = player_store.getInt(key, 0);
  }
  mana_mode = (ManaMode)player_store.getInt(KEY_MANA_MODE, MANA_MODE_POOL);
}

static void mana_save_one(int idx)
{
  char key[16];
  if (mana_mode == MANA_MODE_POOL)
  {
    snprintf(key, sizeof(key), KEY_MANA_POOL_FMT, idx);
    player_store.putInt(key, mana_pool[idx]);
  }
  else
  {
    snprintf(key, sizeof(key), KEY_DEVOTION_FMT, idx);
    player_store.putInt(key, devotion[idx]);
  }
}

static void mana_save_all()
{
  for (int i = 0; i < MANA_COLOR_COUNT; i++)
    mana_save_one(i);
}

// ------------------------------------------------------------------ display

static void refresh()
{
  if (!mana_screen)
    return;

  int *v = active_values();

  for (int i = 0; i < MANA_COLORLESS; i++)
  {
    if (pip_label[i])
    {
      char buf[16];
      snprintf(buf, sizeof(buf), "%s\n%d", MANA_DEFS[i].code, v[i]);
      lv_label_set_text(pip_label[i], buf);
    }
  }

  if (centre_label && centre_sub)
  {
    if (centre_is_counter())
    {
      // Centre IS the colorless counter in pool mode.
      char buf[8];
      snprintf(buf, sizeof(buf), "%d", mana_pool[MANA_COLORLESS]);
      lv_label_set_text(centre_label, buf);
      lv_label_set_text(centre_sub, "C");
    }
    else
    {
      // Generic/colorless symbols never contribute to devotion, so the centre
      // shows the total across colours instead.
      int total = 0;
      for (int i = 0; i < MANA_COLORLESS; i++)
        total += devotion[i];
      char buf[8];
      snprintf(buf, sizeof(buf), "%d", total);
      lv_label_set_text(centre_label, buf);
      lv_label_set_text(centre_sub, "TOTAL");
    }
  }

  if (mode_label)
    lv_label_set_text(mode_label, mana_mode == MANA_MODE_POOL ? "POOL" : "DEVOTION");

  if (sign_label)
    lv_label_set_text(sign_label, tap_sign > 0 ? "+1" : "-1");
  if (sign_btn)
    lv_obj_set_style_bg_color(sign_btn,
                              lv_color_hex(tap_sign > 0 ? 0x2E6B3A : 0x7A2E2E), 0);

#if HAS_ROTARY_ENCODER
  // Ring the counter the knob adjusts. An outline, not a border: it sits
  // outside the pip, so it shows on the pale White pip too.
  for (int i = 0; i < MANA_COLOR_COUNT; i++)
  {
    if (!pip_btn[i])
      continue;
    lv_obj_set_style_outline_width(pip_btn[i], (i == selected && selectable(i)) ? 4 : 0, 0);
    lv_obj_set_style_outline_pad(pip_btn[i], 3, 0);
    lv_obj_set_style_outline_color(pip_btn[i], lv_color_white(), 0);
  }
#endif
}

void manaCounterClearAll()
{
  int *v = active_values();
  for (int i = 0; i < MANA_COLOR_COUNT; i++)
    v[i] = 0;
  mana_save_all();
  refresh();
}

void manaCounterAdjust(int delta)
{
  if (!mana_screen)
    return;
  int *v = active_values();
  int after = v[selected] + delta;
  if (after < 0)
    after = 0;
  if (after > MANA_MAX)
    after = MANA_MAX;
  if (after == v[selected])
    return;
  v[selected] = after;
  mana_save_one(selected);
  refresh();
}

// ------------------------------------------------------------------- events

static void pip_event(lv_event_t *e)
{
  lv_event_code_t code = lv_event_get_code(e);
  int idx = (int)(intptr_t)lv_event_get_user_data(e);
  int *v = active_values();

  if (code == LV_EVENT_SHORT_CLICKED)
  {
#if !HAS_ROTARY_ENCODER
    // With a knob a tap only selects the counter; the knob changes it.
    if (tap_sign > 0)
    {
      if (v[idx] < MANA_MAX)
        v[idx]++;
    }
    else if (v[idx] > 0)
    {
      v[idx]--;
    }
    mana_save_one(idx);
#endif
    selected = idx;
    refresh();
  }
  else if (code == LV_EVENT_LONG_PRESSED)
  {
    v[idx] = 0; // long press zeroes just this colour
    mana_save_one(idx);
    selected = idx;
    refresh();
  }
}

static void centre_event(lv_event_t *e)
{
  lv_event_code_t code = lv_event_get_code(e);

  if (code == LV_EVENT_SHORT_CLICKED)
  {
    if (centre_is_counter())
    {
#if !HAS_ROTARY_ENCODER
      if (tap_sign > 0)
      {
        if (mana_pool[MANA_COLORLESS] < MANA_MAX)
          mana_pool[MANA_COLORLESS]++;
      }
      else if (mana_pool[MANA_COLORLESS] > 0)
      {
        mana_pool[MANA_COLORLESS]--;
      }
      mana_save_one(MANA_COLORLESS);
#endif
      selected = MANA_COLORLESS;
    }
    refresh();
  }
  else if (code == LV_EVENT_LONG_PRESSED)
  {
    manaCounterClearAll(); // empty the pool / clear devotion
  }
}

static void mode_event(lv_event_t *e)
{
  mana_mode = (mana_mode == MANA_MODE_POOL) ? MANA_MODE_DEVOTION : MANA_MODE_POOL;
  player_store.putInt(KEY_MANA_MODE, (int)mana_mode);

  // Colorless is meaningless for devotion: refresh() relabels the centre as a
  // total, and the knob moves off it.
  if (!selectable(selected))
    selected = MANA_W;
  refresh();
}

// -------------------------------------------------------------------- build

void teardownManaCounter()
{
  if (mana_screen)
  {
    lv_obj_del(mana_screen);
    mana_screen = NULL;
  }
  for (int i = 0; i < MANA_COLOR_COUNT; i++)
  {
    pip_btn[i] = NULL;
    pip_label[i] = NULL;
  }
  centre_label = NULL;
  centre_sub = NULL;
  mode_label = NULL;
  sign_label = NULL;
  sign_btn = NULL;
}

void renderManaCounter()
{
  teardownManaCounter();
  hideLifeScreen();
  mana_load();
  if (!selectable(selected))
    selected = MANA_W;

  mana_screen = lv_obj_create(lv_scr_act());
  lv_obj_set_size(mana_screen, SCREEN_WIDTH, SCREEN_HEIGHT);
  lv_obj_center(mana_screen);
  lv_obj_set_style_bg_color(mana_screen, lv_color_hex(0x000000), 0);
  lv_obj_set_style_border_width(mana_screen, 0, 0);
  lv_obj_set_style_pad_all(mana_screen, 0, 0);
  lv_obj_clear_flag(mana_screen, LV_OBJ_FLAG_SCROLLABLE);

  const int cx = SCREEN_WIDTH / 2;
  const int cy = SCREEN_HEIGHT / 2;

  // Percentages keep one layout across the 360 and 466 boards. With a hardware
  // back button there is no top chrome to dodge, so the pentagon grows.
#if MANA_HAS_HW_BACK
  const int pip_d = (SCREEN_WIDTH * 23) / 100;
  const int ring_r = (SCREEN_WIDTH * 31) / 100;
  const int centre_d = (SCREEN_WIDTH * 24) / 100;
#else
  const int pip_d = (SCREEN_WIDTH * 19) / 100;
  const int ring_r = (SCREEN_WIDTH * 27) / 100;
  const int centre_d = (SCREEN_WIDTH * 21) / 100;
#endif

  // Five coloured pips around the pie, W at the top.
  for (int i = 0; i < MANA_COLORLESS; i++)
  {
    float ang = (float)(-M_PI / 2.0 + i * (2.0 * M_PI / 5.0));
    int px = cx + (int)(cosf(ang) * ring_r) - pip_d / 2;
    int py = cy + (int)(sinf(ang) * ring_r) - pip_d / 2;

    lv_obj_t *btn = lv_btn_create(mana_screen);
    lv_obj_set_size(btn, pip_d, pip_d);
    lv_obj_set_pos(btn, px, py);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(MANA_DEFS[i].bg), 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, pip_event, LV_EVENT_SHORT_CLICKED, (void *)(intptr_t)i);
    lv_obj_add_event_cb(btn, pip_event, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)i);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_obj_set_style_text_color(lbl, lv_color_hex(MANA_DEFS[i].fg), 0);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(lbl);

    pip_btn[i] = btn;
    pip_label[i] = lbl;
  }

  // Centre: colorless counter in pool mode, total in devotion mode.
  lv_obj_t *cbtn = lv_btn_create(mana_screen);
  lv_obj_set_size(cbtn, centre_d, centre_d);
  lv_obj_align(cbtn, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_radius(cbtn, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(cbtn, lv_color_hex(MANA_DEFS[MANA_COLORLESS].bg), 0);
  lv_obj_set_style_border_width(cbtn, 0, 0);
  lv_obj_set_style_shadow_width(cbtn, 0, 0);
  lv_obj_add_event_cb(cbtn, centre_event, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_add_event_cb(cbtn, centre_event, LV_EVENT_LONG_PRESSED, NULL);
  pip_btn[MANA_COLORLESS] = cbtn;

  centre_label = lv_label_create(cbtn);
  lv_obj_set_style_text_color(centre_label, lv_color_hex(MANA_DEFS[MANA_COLORLESS].fg), 0);
  lv_obj_set_style_text_font(centre_label, &lv_font_montserrat_28, 0);
  lv_obj_align(centre_label, LV_ALIGN_CENTER, 0, -6);

  centre_sub = lv_label_create(cbtn);
  lv_obj_set_style_text_color(centre_sub, lv_color_hex(MANA_DEFS[MANA_COLORLESS].fg), 0);
  lv_obj_set_style_text_font(centre_sub, &lv_font_montserrat_14, 0);
  lv_obj_align(centre_sub, LV_ALIGN_CENTER, 0, 16);

  // Two pills along the bottom, below the R and B pips. On a round panel the
  // corners are cut off, so controls stay near the vertical centre line.
  const int pill_w = (SCREEN_WIDTH * 30) / 100;
  const int pill_h = (SCREEN_HEIGHT * 9) / 100;
  const int pill_dx = (SCREEN_WIDTH * 18) / 100;
  const int pill_dy = -(SCREEN_HEIGHT * 4) / 100;

#if !HAS_ROTARY_ENCODER // with a knob, taps only select: no sign to choose
  // Sign toggle: what a pip tap does. Green +1 / red -1, legible at a glance.
  sign_btn = lv_btn_create(mana_screen);
  lv_obj_set_size(sign_btn, pill_w, pill_h);
  lv_obj_align(sign_btn, LV_ALIGN_BOTTOM_MID, -pill_dx, pill_dy);
  lv_obj_set_style_radius(sign_btn, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(sign_btn, 0, 0);
  lv_obj_add_event_cb(sign_btn, [](lv_event_t *e)
                      {
    tap_sign = -tap_sign;
    refresh(); }, LV_EVENT_CLICKED, NULL);

  sign_label = lv_label_create(sign_btn);
  lv_obj_set_style_text_color(sign_label, lv_color_hex(0xFFFFFF), 0);
  lv_obj_set_style_text_font(sign_label, &lv_font_montserrat_20, 0);
  lv_obj_center(sign_label);
#endif

  // Mode toggle: pool <-> devotion. Centred when there is no sign toggle.
  lv_obj_t *mode_btn = lv_btn_create(mana_screen);
  lv_obj_set_size(mode_btn, pill_w, pill_h);
  lv_obj_align(mode_btn, LV_ALIGN_BOTTOM_MID, HAS_ROTARY_ENCODER ? 0 : pill_dx, pill_dy);
  lv_obj_set_style_radius(mode_btn, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(mode_btn, lv_color_hex(0x2E2E38), 0);
  lv_obj_set_style_border_width(mode_btn, 0, 0);
  lv_obj_add_event_cb(mode_btn, mode_event, LV_EVENT_CLICKED, NULL);

  mode_label = lv_label_create(mode_btn);
  lv_obj_set_style_text_color(mode_label, lv_color_hex(0xBBBBC4), 0);
  lv_obj_set_style_text_font(mode_label, &lv_font_montserrat_14, 0);
  lv_obj_center(mode_label);

#if !MANA_HAS_HW_BACK
  // Back sits ABOVE the W pip, in the strip freed by the smaller pentagon.
  lv_obj_t *back = lv_btn_create(mana_screen);
  lv_obj_set_size(back, (SCREEN_WIDTH * 17) / 100, (SCREEN_HEIGHT * 7) / 100);
  lv_obj_align(back, LV_ALIGN_TOP_MID, 0, (SCREEN_HEIGHT * 2) / 100);
  lv_obj_set_style_radius(back, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(back, lv_color_hex(0x2E2E38), 0);
  lv_obj_set_style_border_width(back, 0, 0);
  lv_obj_add_event_cb(back, [](lv_event_t *e)
                      {
    teardownManaCounter();
    setMenuPage(1);
    renderMenu(MENU_CONTEXTUAL, false); }, LV_EVENT_CLICKED, NULL);

  lv_obj_t *back_lbl = lv_label_create(back);
  lv_label_set_text(back_lbl, LV_SYMBOL_LEFT);
  lv_obj_set_style_text_color(back_lbl, lv_color_hex(0xBBBBC4), 0);
  lv_obj_center(back_lbl);
#endif

  refresh();
}
