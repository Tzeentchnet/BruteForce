#ifndef BRUTEFORCE_MENU_VIEW_H
#define BRUTEFORCE_MENU_VIEW_H

#include <windows.h>
#include <stdint.h>

#include "menu/menu_model.h"

/* Draws the options menu with GDI into a picture of the window's size, so its
 * text is as sharp as the screen allows whatever size the game renders at.
 * Sizes follow the window: on a 7-inch 1280 x 800 handheld the text is 3 mm
 * high. */

typedef enum MenuHitKind {
    MENU_HIT_NONE,
    MENU_HIT_TAB,               /* value: the tab */
    MENU_HIT_ROW,               /* value: the row, column: of the bindings */
    MENU_HIT_STEP,              /* a row's arrows, or an action's button; value: the row,
                                 * column: -1 or 1 */
    MENU_HIT_INPUT,             /* value: a MenuInput */
    MENU_HIT_SCROLL,            /* beside the scroll bar's handle; value: rows to move by */
    MENU_HIT_HANDLE,            /* the scroll bar's handle */
    MENU_HIT_ANSWER             /* value: 0 or 1 */
} MenuHitKind;

typedef struct MenuHit {
    RECT area;
    MenuHitKind kind;
    int value, column;
} MenuHit;

enum { MENU_FONT_TEXT, MENU_FONT_BOLD, MENU_FONT_HELP, MENU_FONT_SMALL, MENU_FONT_TITLE,
       MENU_FONT_COUNT };

typedef struct MenuView {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ old_bitmap;
    uint32_t *pixels;           /* premultiplied B8G8R8A8, the top row first */
    int width, height;
    HFONT fonts[MENU_FONT_COUNT];
    int unit;                   /* the text's height, which every size follows */
    int scroll[MENU_MAX_TABS];  /* the list's first row in view */
    int first, visible;         /* as drawn: that row, and how many fit */
    RECT track;                 /* the scroll bar, and its handle's top */
    int handle_top;
    MenuHit hits[128];
    int hit_count;
    unsigned drawn;             /* the model's revision in the picture */
    uint64_t revision;          /* of the picture */
} MenuView;

/* Draws the menu when it or the size changed. Returns 0 when it cannot. */
int menu_view_draw(MenuView *view, const MenuModel *model, int width, int height, uint64_t now);
/* What is at a point of the window; MENU_HIT_NONE when nothing is. */
MenuHit menu_view_hit(const MenuView *view, int x, int y);
/* Moves the list by rows, for the mouse, and keeps the focus in view: on the
 * row under the pointer when that is over the list, or the nearest one. */
void menu_view_scroll(MenuView *view, MenuModel *model, int rows, int pointer_x, int pointer_y);
/* The rows to move by for the handle's top to be at y. */
int menu_view_scroll_to(const MenuView *view, const MenuModel *model, int y);
void menu_view_free(MenuView *view);

#endif
