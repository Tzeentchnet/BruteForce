#ifndef BRUTEFORCE_MENU_TABLE_H
#define BRUTEFORCE_MENU_TABLE_H

/* The options table of the in-game menu. tools/options.py fills it in from
 * options.json, which the launcher and RecompLauncher's settings come from too.
 * All text is UTF-8. */

enum { MENU_RENDERER_CPU, MENU_RENDERER_D3D11, MENU_RENDERER_VULKAN, MENU_RENDERER_COUNT };

/* Room the menu keeps for each kind; tools/options.py checks the table. */
#define MENU_MAX_OPTIONS 48
#define MENU_MAX_CONTROLS 32
#define MENU_MAX_TABS 8
#define MENU_MAX_PRESETS 8
#define MENU_PRESET_OPTIONS 3
#define MENU_KEYS_PER_CONTROL 4     /* the framework's INPUT_BINDINGS_PER_CONTROL */

typedef struct MenuChoice {
    const char *value, *label;
} MenuChoice;

typedef struct MenuNeed {           /* another option's value this one needs */
    const char *key, *value, *reason;
} MenuNeed;

typedef struct MenuOption {
    const char *key, *label, *help;
    int tab;
    const MenuChoice *choices;
    int choice_count, default_choice;
    int restart;                    /* takes effect only after a restart */
    const char *restart_value;      /* or only when changed to or from this one */
    const char *unused[MENU_RENDERER_COUNT];    /* why, or NULL where it is used */
    const MenuNeed *needs;
    int need_count;
} MenuOption;

typedef struct MenuPreset {         /* one choice for several options */
    const char *label;
    int choice[MENU_PRESET_OPTIONS];    /* the row of each option's choices */
} MenuPreset;

typedef struct MenuPresets {
    const char *label, *help;
    const char *custom;             /* the name of any other mix */
    int tab;                        /* it is the tab's first row */
    int option[MENU_PRESET_OPTIONS];
    const MenuPreset *presets;
    int count, default_preset;
} MenuPresets;

typedef struct MenuTab {
    const char *name, *note;
} MenuTab;

typedef struct MenuControl {        /* one of the Xbox controller's */
    const char *name, *label, *action;
    const char *keys;               /* its default keys, joined with "|" */
    const char *pad;                /* its default pad input, or NULL */
} MenuControl;

typedef struct MenuKey {
    const char *name;               /* the framework's */
    const char *label;              /* as the settings hold it */
    int vk;
    const char *also;               /* other spellings, separated by spaces */
} MenuKey;

typedef struct MenuPad {
    const char *name;               /* as the settings hold it */
    const char *source;             /* the framework's */
    const char *also;
} MenuPad;

typedef struct MenuTable {
    int settings_version;
    const MenuTab *tabs;
    int tab_count, bindings_tab, game_tab;
    MenuPresets presets;
    const MenuOption *options;
    int option_count;
    const MenuControl *controls;
    int control_count;
    const MenuKey *keys;
    int key_count;
    const MenuPad *pads;
    int pad_count;
} MenuTable;

extern const MenuTable g_menu_table;

#endif
