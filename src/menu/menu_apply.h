#ifndef BRUTEFORCE_MENU_APPLY_H
#define BRUTEFORCE_MENU_APPLY_H

#include "menu/menu_values.h"

/* Gives the running game the options that apply at once: their variables are
 * set as the launcher sets them, and each part that has changed ones reads them
 * again. The options that need a restart are left alone. Window thread only. */
void menu_apply(const MenuValues *before, const MenuValues *after);

#endif
