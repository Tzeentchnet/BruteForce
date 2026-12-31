#ifndef BRUTEFORCE_MENU_VALUES_H
#define BRUTEFORCE_MENU_VALUES_H

#include <stddef.h>

#include "menu/menu_settings.h"
#include "menu/menu_table.h"

/* The options as the menu works with them, and what they mean to the running
 * game. The launcher has the same rules in tools/launcher.py; tests/test_menu.py
 * compares the two. */

#define MENU_PAD_NONE (-1)          /* a control no pad input presses */

typedef struct MenuKeyList {
    int count;
    int key[MENU_KEYS_PER_CONTROL]; /* rows of the table's keys */
} MenuKeyList;

typedef struct MenuValues {
    int option[MENU_MAX_OPTIONS];       /* the row of the option's choices */
    MenuKeyList keys[MENU_MAX_CONTROLS];
    int pad[MENU_MAX_CONTROLS];         /* a row of the table's pads, or MENU_PAD_NONE */
} MenuValues;

void menu_values_defaults(MenuValues *values);
/* What the settings do not hold, or hold wrongly, keeps its default. */
void menu_values_read(MenuValues *values, const MenuSettings *settings);
/* Puts what differs between the two into the settings. Returns how many did,
 * or -1 without memory. */
int menu_values_write(const MenuValues *before, const MenuValues *after, MenuSettings *settings);

int menu_option_index(const char *key);     /* -1 for a name that is no option */
const char *menu_option_value(const MenuValues *values, const char *key);
int menu_option_is(const MenuValues *values, const char *key, const char *value);
/* Why the option has no effect with these values, or NULL. */
const char *menu_option_unused(const MenuValues *values, int option);
/* Whether the option waits for a restart of a game that started with other values. */
int menu_option_pending(const MenuValues *started, const MenuValues *values, int option);

/* The preset whose options all have these values, or the count for a mix of
 * the player's own. */
int menu_preset(const MenuValues *values);

int menu_key_from_vk(int vk);       /* a row of the table's keys, or -1 */
int menu_key_from_name(const char *name);
int menu_pad_from_name(const char *name);
void menu_keys_default(int control, MenuKeyList *keys);
int menu_pad_default(int control);
int menu_keys_equal(const MenuKeyList *a, const MenuKeyList *b);
/* The keys that work the control: with mouse aim on, a mouse button also fires
 * and one zooms, while those controls have their default keys and the button
 * has no other use. */
void menu_keys_effective(const MenuValues *values, int control, MenuKeyList *keys);
/* Gives the control these keys, taking them from any other. */
void menu_keys_assign(MenuValues *values, int control, const MenuKeyList *keys);
/* Gives the control this input. The control that had it gets the old one. */
void menu_pad_assign(MenuValues *values, int control, int pad);
/* "W, Numpad8", or "Not set". */
void menu_keys_text(const MenuKeyList *keys, const char *separator, char *text, size_t size);

/* The variables of the options that apply at once, as the launcher sets them.
 * An empty value is a variable that is not set. */
typedef void (*MenuVariable)(void *context, const char *name, const char *value);
void menu_environment(const MenuValues *values, MenuVariable set, void *context);

/* The pad buttons that open the menu, as masks of xbox_InputPadButtons. */
void menu_chord(const MenuValues *values, unsigned *hold, unsigned *press);

#endif
