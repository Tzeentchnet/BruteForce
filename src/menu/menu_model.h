#ifndef BRUTEFORCE_MENU_MODEL_H
#define BRUTEFORCE_MENU_MODEL_H

#include <stdint.h>

#include "menu/menu_values.h"

/* What the options menu shows and what its buttons do. It knows no window, file
 * or renderer: those are the host's, so tests can stand in for them. */

typedef enum MenuInput {
    MENU_INPUT_NONE,
    MENU_INPUT_UP, MENU_INPUT_DOWN, MENU_INPUT_LEFT, MENU_INPUT_RIGHT,
    MENU_INPUT_ACCEPT,          /* A, Enter */
    MENU_INPUT_BACK,            /* B, Escape */
    MENU_INPUT_RESET,           /* Y, Delete: the default */
    MENU_INPUT_ADD,             /* X, Insert: another key */
    MENU_INPUT_TAB_PREV, MENU_INPUT_TAB_NEXT,   /* LB and RB, Q and E */
    MENU_INPUT_CLOSE            /* Start, the menu's own buttons */
} MenuInput;

typedef enum MenuDevice { MENU_DEVICE_PAD, MENU_DEVICE_KEYBOARD, MENU_DEVICE_MOUSE } MenuDevice;

typedef enum MenuScreen {
    MENU_CLOSED,
    MENU_LIST,
    MENU_CAPTURE,               /* waits for a key or a button to bind */
    MENU_ASK                    /* a question with two answers */
} MenuScreen;

typedef enum MenuAction {       /* rows that are no options, and questions */
    MENU_ACTION_RESET_KEYS, MENU_ACTION_DEFAULTS, MENU_ACTION_RESTART, MENU_ACTION_QUIT,
    MENU_ACTION_PENDING         /* on closing: changes that wait for a restart */
} MenuAction;

typedef enum MenuRowKind {
    MENU_ROW_OPTION, MENU_ROW_CONTROL, MENU_ROW_ACTION,
    MENU_ROW_PRESET             /* the graphics presets: several options as one */
} MenuRowKind;

typedef struct MenuRow {
    MenuRowKind kind;
    int index;                  /* of the option or control, or a MenuAction */
} MenuRow;

typedef struct MenuHost {
    void *context;
    /* Reads the settings, for the menu's opening. 0: they cannot be read. */
    int (*load)(void *context, MenuValues *values);
    /* Keeps what changed. 0: it could not be saved. */
    int (*save)(void *context, const MenuValues *before, const MenuValues *after);
    /* Gives the running game the values that apply at once. */
    void (*apply)(void *context, const MenuValues *before, const MenuValues *after);
    void (*leave)(void *context, int restart);  /* ends the game */
} MenuHost;

typedef struct MenuModel {
    MenuHost host;
    MenuScreen screen;
    MenuDevice device;          /* the one used last: whose buttons the hints name */
    int tab, focus[MENU_MAX_TABS];
    int column;                 /* in the bindings: 0 keys, 1 controller */
    int capture_add;
    int capture_ready;          /* the pad was let go since the capture began */
    uint64_t capture_until;
    MenuAction ask;
    int ask_focus;              /* 0 the safe answer, 1 the other */
    char note[200];             /* what the last button did, or "" */
    int can_save;
    MenuValues values;          /* as shown */
    MenuValues saved;           /* as in the file */
    MenuValues applied;         /* as the game has them */
    MenuValues started;         /* as the game started */
    MenuValues asked;           /* the values the closing question was last asked for */
    int own[MENU_PRESET_OPTIONS];       /* the player's mix before a preset replaced it */
    int has_own;
    uint64_t changed;           /* when the values last changed, 0 when they are saved */
    unsigned revision;          /* another number whenever the picture changes */
} MenuModel;

/* The values the game started with, or NULL for the defaults. */
void menu_model_init(MenuModel *model, const MenuHost *host, const MenuValues *started);
void menu_model_open(MenuModel *model, MenuDevice device, int fullscreen);
void menu_model_input(MenuModel *model, MenuInput input, MenuDevice device, uint64_t now);
/* While capturing: a key's virtual-key code, a row of the table's pads, or
 * that no pad input is held. */
void menu_model_capture_key(MenuModel *model, int vk, uint64_t now);
void menu_model_capture_pad(MenuModel *model, int pad, uint64_t now);
void menu_model_capture_released(MenuModel *model);
/* Once per refresh: saves and applies changes, and ends a capture. */
void menu_model_tick(MenuModel *model, uint64_t now);
/* The window's mode, which F11 also changes. */
void menu_model_window(MenuModel *model, int fullscreen);
/* The mouse or a finger. */
void menu_model_focus_row(MenuModel *model, int row, int column);
void menu_model_select_tab(MenuModel *model, int tab);
void menu_model_answer(MenuModel *model, int answer);

/* A tab's rows: its options or controls, which are a list, and then its
 * actions, which are buttons side by side below the list. */
int menu_row_count(int tab);
int menu_list_count(int tab);
MenuRow menu_row(int tab, int row);
MenuRow menu_focused_row(const MenuModel *model);
const char *menu_action_label(MenuAction action);
const char *menu_action_help(MenuAction action);
/* The question: a title, a text and its two answers, the safe one first. */
void menu_ask_text(const MenuModel *model, const char **title, char *text, size_t size,
                   const char *answers[2]);
/* The line under the help: why an option has no effect, what waits for a
 * restart, or what the last button did. "" for none; *warn for the first two. */
void menu_status_text(const MenuModel *model, char *text, size_t size, int *warn);
int menu_any_pending(const MenuModel *model);
/* A row with a choice of values: the shown one, whether there is another to
 * its left and right, and why it has no effect, or NULL. */
typedef struct MenuChoiceRow {
    const char *label, *value, *unused;
    int left, right;
    int pending;                /* the shown value waits for a restart */
} MenuChoiceRow;
MenuChoiceRow menu_choice_row(const MenuModel *model, MenuRow row);
int menu_row_is_default(const MenuModel *model);
/* Seconds left to press a key. */
int menu_capture_seconds(const MenuModel *model, uint64_t now);

#endif
