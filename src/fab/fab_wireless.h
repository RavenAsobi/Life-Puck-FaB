#pragma once
#include <stdint.h>
namespace fab {
void wireless_init();
bool wireless_start();
void wireless_stop();
void wireless_loop(uint32_t now);
bool wireless_active();
bool wireless_updating();
const char *wireless_ssid();
const char *wireless_password();
unsigned wireless_clients();
const char *wireless_version();
}
