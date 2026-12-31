#ifndef BRUTEFORCE_MENU_SETTINGS_H
#define BRUTEFORCE_MENU_SETTINGS_H

#include <wchar.h>

/* The settings file the launcher and RecompLauncher share:
 * {"version": N, "settings": {"key": "text", ...}}. */
typedef struct MenuSettings {
    struct MenuSettingsEntry { char *key, *value; } *entries;
    int count, capacity;
} MenuSettings;

/* Reads the file; one that does not exist is empty settings. Returns 0 for one
 * of another version or form, which must then not be written over. */
int menu_settings_load(MenuSettings *settings, const wchar_t *path, int version);
/* The same from text, for tests. */
int menu_settings_parse(MenuSettings *settings, const char *text, int version);
/* Replaces the file in one step, so another program never reads half of it. */
int menu_settings_save(const MenuSettings *settings, const wchar_t *path, int version);
const char *menu_settings_get(const MenuSettings *settings, const char *key);   /* or NULL */
int menu_settings_set(MenuSettings *settings, const char *key, const char *value);
void menu_settings_free(MenuSettings *settings);

#endif
