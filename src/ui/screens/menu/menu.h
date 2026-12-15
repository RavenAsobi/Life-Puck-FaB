#pragma once
#include "data/constants.h"

void renderMenu(MenuState menuType);
void renderMenu(MenuState menuType, bool animate_menu);
void teardownAllMenus();
MenuState getCurrentMenu();

/// Set which page of the contextual (quadrant) menu is shown next.
/// current_menu_page is file-static in menu.cpp, so screens that want to
/// return to a specific page go through this.
void setMenuPage(int page);

/// Go back one level from whatever is currently open. Driven by the physical
/// BOOT button so overlays do not each need an on-screen back control.
void navigateBack();

/// Close everything and return to the life screen.
void navigateHome();
void hideLifeScreen();
void resetActiveCounter();