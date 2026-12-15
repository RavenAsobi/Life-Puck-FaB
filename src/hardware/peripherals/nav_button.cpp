#include "nav_button.h"

#include <Arduino.h>

#include "board_config.h"
#include "ui/screens/menu/menu.h"
#include "hardware/system/power_management.h"
#include "driver/rtc_io.h"
#if defined(BOARD_1_85B)
#include "fab/fab_app.h"
#include "fab/fab_button.h"
static fab::ButtonGesture fab_button;
static bool consume_wake_press = false;
void nav_button_init() {
    rtc_gpio_deinit(GPIO_NUM_0);
    pinMode(0, INPUT_PULLUP);
    fab_button.reset(digitalRead(0) == LOW, millis());
    printf("[nav] BOOT: short=page action, long=clear table or role home\n");
}
void nav_button_loop() {
    auto event = fab_button.update(digitalRead(0) == LOW, millis());
    if (event == fab::ButtonGesture::Pressed) {
        consume_wake_press = power_display_is_sleeping();
        power_reset_inactivity_timer();
    } else if (!consume_wake_press && event == fab::ButtonGesture::Short) fab::app_boot_short();
    else if (!consume_wake_press && event == fab::ButtonGesture::Long) {
        power_reset_inactivity_timer();
        if (!fab::app_boot_long()) navigateHome();
    }
}

#else

#if defined(NAV_BUTTON_GPIO) && (NAV_BUTTON_GPIO >= 0)

#ifndef NAV_BUTTON_DEBUG
#define NAV_BUTTON_DEBUG 1
#endif

#define NAV_DEBOUNCE_MS 40
#define NAV_LONG_PRESS_MS 900

static bool was_down = false;
static uint32_t down_at = 0;
static uint32_t last_change = 0;
static bool long_fired = false;

static inline bool raw_pressed()
{
#if NAV_BUTTON_ACTIVE_LOW
  return digitalRead(NAV_BUTTON_GPIO) == LOW;
#else
  return digitalRead(NAV_BUTTON_GPIO) == HIGH;
#endif
}

// Probe the pin against its own internal pulls. If it reads 0 with the
// internal pull-UP engaged, something external is holding it down; if it
// follows the pull, the pin is fine and the problem is configuration.
static void nav_button_probe(void)
{
  pinMode(NAV_BUTTON_GPIO, INPUT_PULLUP);
  delay(5);
  int with_up = digitalRead(NAV_BUTTON_GPIO);

  pinMode(NAV_BUTTON_GPIO, INPUT_PULLDOWN);
  delay(5);
  int with_down = digitalRead(NAV_BUTTON_GPIO);

  pinMode(NAV_BUTTON_GPIO, INPUT);
  delay(5);
  int floating = digitalRead(NAV_BUTTON_GPIO);

  printf("[nav] PROBE gpio%d: pullup=%d pulldown=%d nopull=%d\n",
         NAV_BUTTON_GPIO, with_up, with_down, floating);
  if (with_up == 0 && with_down == 0)
    printf("[nav] PROBE verdict: pin held LOW externally (stuck switch or short)\n");
  else if (with_up == 1 && with_down == 0)
    printf("[nav] PROBE verdict: pin floats with internal pulls - button open, wiring OK\n");
  else
    printf("[nav] PROBE verdict: inconclusive\n");
}

void nav_button_init(void)
{
  // A previous deep sleep configured this pad as an ext0 wake source, which
  // leaves it under RTC control with the RTC pull settings still applied.
  // Hand it back to the digital GPIO matrix before probing.
  if (rtc_gpio_is_valid_gpio((gpio_num_t)NAV_BUTTON_GPIO))
    rtc_gpio_deinit((gpio_num_t)NAV_BUTTON_GPIO);

  nav_button_probe();

#if NAV_BUTTON_ACTIVE_LOW
  pinMode(NAV_BUTTON_GPIO, INPUT_PULLUP);
#else
  pinMode(NAV_BUTTON_GPIO, INPUT_PULLDOWN);
#endif
  printf("[nav] BOOT button on GPIO%d: short=back, long=home\n", NAV_BUTTON_GPIO);
}

void nav_button_loop(void)
{
  uint32_t now = millis();
  bool down = raw_pressed();

#if NAV_BUTTON_DEBUG
  // Report the raw level once a second, and every edge, so we can tell a dead
  // pin apart from a dead action.
  static uint32_t last_dbg = 0;
  static bool dbg_last = false;
  if (down != dbg_last)
  {
    dbg_last = down;
    printf("[nav] raw edge: level=%d (pressed=%d) menu=%d\n",
           digitalRead(NAV_BUTTON_GPIO), (int)down, (int)getCurrentMenu());
  }
  if (now - last_dbg > 1000)
  {
    last_dbg = now;
    printf("[nav] poll: level=%d pressed=%d was_down=%d menu=%d\n",
           digitalRead(NAV_BUTTON_GPIO), (int)down, (int)was_down,
           (int)getCurrentMenu());
  }
#endif

  if (down != was_down)
  {
    if (now - last_change < NAV_DEBOUNCE_MS)
      return; // bouncing
    last_change = now;

    if (down)
    {
      down_at = now;
      long_fired = false;
      power_reset_inactivity_timer();
    }
    else if (!long_fired)
    {
      // Released before the long-press threshold: treat as back.
      printf("[nav] short press -> back\n");
      navigateBack();
    }
    was_down = down;
    return;
  }

  // Held: fire the long action once, without waiting for release.
  if (down && !long_fired && (now - down_at) >= NAV_LONG_PRESS_MS)
  {
    long_fired = true;
    power_reset_inactivity_timer();
    printf("[nav] long press -> home\n");
    navigateHome();
  }
}

#else // button disabled for this board

void nav_button_init(void) {}
void nav_button_loop(void) {}

#endif

#endif // dedicated FaB BOOT handling
