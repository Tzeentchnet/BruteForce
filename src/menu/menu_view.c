#include "menu/menu_view.h"

#include <stdio.h>
#include <string.h>

#define TABLE (&g_menu_table)

#define COLOR_PANEL   RGB(18, 21, 25)
#define COLOR_ROW     RGB(47, 54, 63)       /* the focused row */
#define COLOR_LINE    RGB(66, 74, 84)
#define COLOR_TEXT    RGB(240, 242, 244)
#define COLOR_DIM     RGB(170, 178, 187)
#define COLOR_OFF     RGB(118, 126, 135)    /* an option without effect */
#define COLOR_ACCENT  RGB(247, 166, 58)
#define PANEL_ALPHA   244u
#define SHADE_ALPHA   150u                  /* over the game around the panel */

typedef struct Paint {
    MenuView *view;
    const MenuModel *model;
    HDC dc;
    int u;                      /* view->unit */
} Paint;

static int px(const Paint *p, double units)
{
    return (int)(units * p->u + 0.5);
}

static void add_hit(Paint *p, RECT area, MenuHitKind kind, int value, int column)
{
    MenuView *view = p->view;

    if (view->hit_count < (int)(sizeof view->hits / sizeof view->hits[0])) {
        MenuHit *hit = &view->hits[view->hit_count++];
        hit->area = area;
        hit->kind = kind;
        hit->value = value;
        hit->column = column;
    }
}

static RECT box(int left, int top, int right, int bottom)
{
    RECT r;

    r.left = left; r.top = top; r.right = right; r.bottom = bottom;
    return r;
}

static void fill(Paint *p, RECT r, COLORREF color)
{
    SetDCBrushColor(p->dc, color);
    FillRect(p->dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

static int to_wide(const char *text, wchar_t *wide, int size)
{
    int count = MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, size);

    if (count == 0) {
        wide[size - 1] = L'\0';
        return (int)wcslen(wide);
    }
    return count - 1;
}

/* Draws the text in the area and returns its height; flags are DrawText's. */
static int put_text(Paint *p, int font, COLORREF color, const char *text, RECT area, UINT flags)
{
    wchar_t wide[700];
    int count = to_wide(text, wide, 700);

    SelectObject(p->dc, p->view->fonts[font]);
    SetTextColor(p->dc, color);
    return DrawTextW(p->dc, wide, count, &area, flags | DT_NOPREFIX);
}

static int line_text(Paint *p, int font, COLORREF color, const char *text, RECT area, UINT align)
{
    return put_text(p, font, color, text, area,
                    align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static int text_width(Paint *p, int font, const char *text)
{
    wchar_t wide[300];
    int count = to_wide(text, wide, 300);
    SIZE size = { 0, 0 };

    SelectObject(p->dc, p->view->fonts[font]);
    GetTextExtentPoint32W(p->dc, wide, count, &size);
    return size.cx;
}

static void arrow(Paint *p, RECT area, int right, COLORREF color)
{
    int h = px(p, 0.36), w = px(p, 0.45);
    int x = (area.left + area.right) / 2, y = (area.top + area.bottom) / 2;
    POINT points[3];

    points[0].x = right ? x - w / 2 : x + w / 2; points[0].y = y - h;
    points[1].x = right ? x + w / 2 : x - w / 2; points[1].y = y;
    points[2].x = points[0].x;                   points[2].y = y + h;
    SelectObject(p->dc, GetStockObject(DC_BRUSH));
    SelectObject(p->dc, GetStockObject(DC_PEN));
    SetDCBrushColor(p->dc, color);
    SetDCPenColor(p->dc, color);
    Polygon(p->dc, points, 3);
}

/* A button's name in a frame, as on a controller or keyboard. Returns the x
 * after it. */
static int keycap(Paint *p, int x, int middle, const char *name)
{
    int height = px(p, 1.15), pad = px(p, 0.38);
    int width = text_width(p, MENU_FONT_SMALL, name) + 2 * pad;
    RECT r;

    if (width < height)
        width = height;
    r = box(x, middle - height / 2, x + width, middle - height / 2 + height);
    SelectObject(p->dc, GetStockObject(DC_BRUSH));
    SelectObject(p->dc, GetStockObject(DC_PEN));
    SetDCBrushColor(p->dc, COLOR_ROW);
    SetDCPenColor(p->dc, COLOR_DIM);
    RoundRect(p->dc, r.left, r.top, r.right, r.bottom, height / 2, height / 2);
    line_text(p, MENU_FONT_SMALL, COLOR_TEXT, name, r, DT_CENTER);
    return r.right;
}

/* ---- the parts ------------------------------------------------------------- */

static int draw_tabs(Paint *p, RECT area)
{
    const MenuModel *model = p->model;
    int height = px(p, 2.1), middle = area.top + height / 2;
    int pad = px(p, 0.7), widths[MENU_MAX_TABS], total = 0, room, x, i;
    int pads = model->device == MENU_DEVICE_PAD;
    int caps = px(p, 2.6);

    for (i = 0; i < TABLE->tab_count; ++i) {
        widths[i] = text_width(p, MENU_FONT_BOLD, TABLE->tabs[i].name);
        total += widths[i];
    }
    room = area.right - area.left - 2 * caps;
    if (total + 2 * pad * TABLE->tab_count > room)
        pad = (room - total) / (2 * TABLE->tab_count);
    if (pad < 2)
        pad = 2;
    x = area.left + caps;
    keycap(p, area.left, middle, pads ? "LB" : "Q");
    add_hit(p, box(area.left, area.top, x, area.top + height), MENU_HIT_INPUT, MENU_INPUT_TAB_PREV, 0);
    for (i = 0; i < TABLE->tab_count; ++i) {
        RECT tab = box(x, area.top, x + widths[i] + 2 * pad, area.top + height);
        int chosen = i == model->tab;
        line_text(p, MENU_FONT_BOLD, chosen ? COLOR_ACCENT : COLOR_DIM, TABLE->tabs[i].name, tab,
                  DT_CENTER);
        if (chosen)
            fill(p, box(tab.left + pad / 2, tab.bottom - px(p, 0.14), tab.right - pad / 2, tab.bottom),
                 COLOR_ACCENT);
        add_hit(p, tab, MENU_HIT_TAB, i, 0);
        x = tab.right;
    }
    keycap(p, x + px(p, 0.4), middle, pads ? "RB" : "E");
    add_hit(p, box(x, area.top, x + caps, area.top + height), MENU_HIT_INPUT, MENU_INPUT_TAB_NEXT, 0);
    fill(p, box(area.left, area.top + height, area.right, area.top + height + 1), COLOR_LINE);
    return area.top + height + 1;
}

typedef struct Hint { const char *pad, *key, *text; MenuInput input; } Hint;

static void draw_hints(Paint *p, RECT area)
{
    const MenuModel *model = p->model;
    MenuRow row = menu_focused_row(model);
    Hint hints[5];
    int count = 0, x = area.left, middle = (area.top + area.bottom) / 2, i;
    int standard = menu_row_is_default(model);

    if (row.kind == MENU_ROW_CONTROL) {
        int bindable = !model->column || TABLE->controls[row.index].pad != NULL;
        if (bindable)
            hints[count++] = (Hint){ "A", "Enter", "Change", MENU_INPUT_ACCEPT };
        if (!model->column)
            hints[count++] = (Hint){ "X", "Insert", "Add a key", MENU_INPUT_ADD };
        if (bindable)
            hints[count++] = (Hint){ "Y", "Delete", standard ? "Clear" : "Default", MENU_INPUT_RESET };
    } else if (row.kind == MENU_ROW_ACTION) {
        hints[count++] = (Hint){ "A", "Enter", "Choose", MENU_INPUT_ACCEPT };
    } else if (menu_choice_row(model, row).unused == NULL) {
        hints[count++] = (Hint){ "A", "Enter", "Change", MENU_INPUT_ACCEPT };
        if (!standard)
            hints[count++] = (Hint){ "Y", "Delete", "Default", MENU_INPUT_RESET };
    }
    hints[count++] = (Hint){ "B", "Esc", "Close", MENU_INPUT_BACK };
    for (i = 0; i < count; ++i) {
        int start = x, width = text_width(p, MENU_FONT_HELP, hints[i].text);
        x = keycap(p, x, middle, model->device == MENU_DEVICE_PAD ? hints[i].pad : hints[i].key);
        x += px(p, 0.35);
        line_text(p, MENU_FONT_HELP, COLOR_DIM, hints[i].text,
                  box(x, area.top, x + width + 2, area.bottom), DT_LEFT);
        x += width;
        add_hit(p, box(start, area.top, x + px(p, 0.3), area.bottom), MENU_HIT_INPUT,
                hints[i].input, 0);
        x += px(p, 1.1);
    }
}

static void draw_help(Paint *p, RECT area)
{
    const MenuModel *model = p->model;
    MenuRow row = menu_focused_row(model);
    int line = px(p, 1.25), warn;
    char text[700], status[260];
    RECT words = box(area.left, area.top, area.right, area.bottom - line);

    fill(p, box(area.left, area.top - px(p, 0.3), area.right, area.top - px(p, 0.3) + 1), COLOR_LINE);
    if (row.kind == MENU_ROW_PRESET) {
        snprintf(text, sizeof text, "%s Default: %s.", TABLE->presets.help,
                 TABLE->presets.presets[TABLE->presets.default_preset].label);
    } else if (row.kind == MENU_ROW_OPTION) {
        const MenuOption *option = &TABLE->options[row.index];
        snprintf(text, sizeof text, "%s Default: %s.", option->help,
                 option->choices[option->default_choice].label);
    } else if (row.kind == MENU_ROW_CONTROL) {
        const MenuControl *control = &TABLE->controls[row.index];
        MenuKeyList keys;
        char names[100];
        menu_keys_default(row.index, &keys);
        menu_keys_text(&keys, ", ", names, sizeof names);
        snprintf(text, sizeof text, "%s: %s. Default: %s%s%s.%s", control->label, control->action,
                 names, control->pad ? "; controller " : "", control->pad ? control->pad : "",
                 control->pad ? "" : " A controller's sticks are set on the Controls tab.");
    } else {
        snprintf(text, sizeof text, "%s", menu_action_help((MenuAction)row.index));
    }
    put_text(p, MENU_FONT_HELP, COLOR_TEXT, text, words, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
    menu_status_text(model, status, sizeof status, &warn);
    line_text(p, MENU_FONT_HELP, warn ? COLOR_ACCENT : COLOR_DIM, status,
              box(area.left, area.bottom - line, area.right, area.bottom), DT_LEFT);
}

/* An option, or the presets. */
static void draw_choice(Paint *p, RECT r, int row, MenuChoiceRow o, int focused)
{
    int split = r.left + (r.right - r.left) * 52 / 100, side = px(p, 1.9);
    COLORREF color = !o.unused ? COLOR_TEXT : focused ? COLOR_DIM : COLOR_OFF;
    RECT value = box(split, r.top, r.right, r.bottom);
    RECT label = box(r.left + px(p, 0.7), r.top, split - px(p, 0.3), r.bottom);

    line_text(p, focused ? MENU_FONT_BOLD : MENU_FONT_TEXT, color, o.label, label, DT_LEFT);
    if (o.pending) {
        int x = label.left + text_width(p, focused ? MENU_FONT_BOLD : MENU_FONT_TEXT, o.label) +
                px(p, 0.7);
        line_text(p, MENU_FONT_SMALL, COLOR_ACCENT, "after restart",
                  box(x, r.top, split, r.bottom), DT_LEFT);
    }
    add_hit(p, r, MENU_HIT_ROW, row, 0);
    line_text(p, focused ? MENU_FONT_BOLD : MENU_FONT_TEXT, color, o.value,
              box(value.left + side, r.top, value.right - side, r.bottom), DT_CENTER);
    if (o.unused)
        return;
    if (o.left)
        arrow(p, box(value.left, r.top, value.left + side, r.bottom), 0,
              focused ? COLOR_ACCENT : COLOR_LINE);
    if (o.right)
        arrow(p, box(value.right - side, r.top, value.right, r.bottom), 1,
              focused ? COLOR_ACCENT : COLOR_LINE);
    add_hit(p, box(value.left, r.top, value.left + side, r.bottom), MENU_HIT_STEP, row, -1);
    add_hit(p, box(value.left + side, r.top, value.right, r.bottom), MENU_HIT_STEP, row, 1);
}

/* The left edges of the bindings' four columns, and the right one. */
static void control_columns(RECT r, int x[5])
{
    static const int at[5] = { 0, 23, 53, 81, 100 };
    int i;

    for (i = 0; i < 5; ++i)
        x[i] = r.left + (r.right - r.left) * at[i] / 100;
}

static void draw_control(Paint *p, RECT r, int row, int control, int focused)
{
    const MenuModel *model = p->model;
    const MenuControl *c = &TABLE->controls[control];
    int x[5], pad = px(p, 0.4), i;
    char names[2][120];
    MenuKeyList keys;

    control_columns(r, x);
    line_text(p, focused ? MENU_FONT_BOLD : MENU_FONT_TEXT, COLOR_TEXT, c->label,
              box(x[0] + px(p, 0.7), r.top, x[1], r.bottom), DT_LEFT);
    line_text(p, MENU_FONT_SMALL, COLOR_DIM, c->action, box(x[1] + pad, r.top, x[2], r.bottom), DT_LEFT);
    menu_keys_effective(&model->values, control, &keys);
    menu_keys_text(&keys, ", ", names[0], sizeof names[0]);
    snprintf(names[1], sizeof names[1], "%s", c->pad == NULL ? ""
             : model->values.pad[control] == MENU_PAD_NONE ? "Not used"
             : TABLE->pads[model->values.pad[control]].name);
    add_hit(p, r, MENU_HIT_ROW, row, model->column);
    for (i = 0; i < 2; ++i) {
        RECT cell = box(x[2 + i], r.top + 1, x[3 + i], r.bottom - 1);
        int here = focused && model->column == i;
        if (i == 0 && !names[0][0])
            snprintf(names[0], sizeof names[0], "Not set");
        if (here)
            fill(p, cell, COLOR_ACCENT);
        line_text(p, here ? MENU_FONT_BOLD : MENU_FONT_TEXT,
                  here ? COLOR_PANEL : COLOR_TEXT, names[i],
                  box(cell.left + pad, cell.top, cell.right - pad, cell.bottom), DT_LEFT);
        add_hit(p, cell, MENU_HIT_STEP, row, i);
    }
}

/* The tab's actions as buttons at the area's bottom, below a line, so they do
 * not look like options and are always in view. Returns the list's bottom. */
static int draw_actions(Paint *p, RECT area)
{
    const MenuModel *model = p->model;
    int list = menu_list_count(model->tab), count = menu_row_count(model->tab) - list;
    int gap = px(p, 0.6), top = area.bottom - px(p, 1.8), x = area.left, i;

    if (count == 0)
        return area.bottom;
    for (i = 0; i < count; ++i) {
        const char *label = menu_action_label((MenuAction)menu_row(model->tab, list + i).index);
        int focused = model->focus[model->tab] == list + i;
        int width = (area.right - area.left - 2 * gap) / 3;
        int needed = text_width(p, MENU_FONT_BOLD, label) + px(p, 1.0), round = px(p, 0.5);
        RECT r;

        if (count == 1 && width < needed)
            width = needed;
        r = box(x, top, x + width, area.bottom);
        SelectObject(p->dc, GetStockObject(DC_BRUSH));
        SelectObject(p->dc, GetStockObject(DC_PEN));
        SetDCBrushColor(p->dc, focused ? COLOR_ACCENT : COLOR_ROW);
        SetDCPenColor(p->dc, focused ? COLOR_ACCENT : COLOR_OFF);
        RoundRect(p->dc, r.left, r.top, r.right, r.bottom, round, round);
        line_text(p, MENU_FONT_BOLD, focused ? COLOR_PANEL : COLOR_TEXT, label, r, DT_CENTER);
        add_hit(p, r, MENU_HIT_STEP, list + i, 1);
        x = r.right + gap;
    }
    top -= px(p, 0.4);
    fill(p, box(area.left, top, area.right, top + 1), COLOR_LINE);
    return top - px(p, 0.2);
}

static void draw_list(Paint *p, RECT area)
{
    const MenuModel *model = p->model;
    int rows = menu_list_count(model->tab), focus = model->focus[model->tab];
    int height = px(p, 2.0), visible, bar = px(p, 0.5), first, i;
    int *scroll = &p->view->scroll[model->tab];

    if (model->tab == TABLE->bindings_tab) {
        static const char *const names[] = { "Xbox control", "In the game", "Keyboard and mouse",
                                             "Controller" };
        int x[5], line = px(p, 1.35);
        control_columns(box(area.left, 0, area.right - 2 * bar, 0), x);
        for (i = 0; i < 4; ++i)
            line_text(p, MENU_FONT_SMALL, COLOR_DIM, names[i],
                      box(x[i] + px(p, i ? 0.4 : 0.7), area.top, x[i + 1], area.top + line), DT_LEFT);
        area.top += line;
    }
    /* Rows a little closer together rather than one more out of view. */
    visible = (area.bottom - area.top) / height;
    if (visible < rows) {
        visible = (area.bottom - area.top) / px(p, 1.75);
        if (visible > rows)
            visible = rows;
        if (visible < 1)
            visible = 1;
        if (height > (area.bottom - area.top) / visible)
            height = (area.bottom - area.top) / visible;
        if (height < px(p, 1.0))
            height = px(p, 1.0);
    }
    if (focus < rows) {                         /* not on a button below */
        if (*scroll > focus)
            *scroll = focus;
        if (*scroll < focus - visible + 1)
            *scroll = focus - visible + 1;
    }
    if (*scroll > rows - visible)
        *scroll = rows - visible;
    if (*scroll < 0)
        *scroll = 0;
    first = *scroll;
    p->view->first = first;
    p->view->visible = visible;
    if (rows > visible) {
        RECT track = box(area.right - bar, area.top, area.right, area.top + visible * height);
        int room = track.bottom - track.top;
        int top = track.top + room * first / rows, size = room * visible / rows;
        fill(p, track, COLOR_ROW);
        fill(p, box(track.left, top, track.right, top + size), COLOR_DIM);
        p->view->track = track;
        p->view->handle_top = top;
        track.left -= bar;                      /* easier to hit */
        add_hit(p, box(track.left, track.top, track.right, top), MENU_HIT_SCROLL, -visible, 0);
        add_hit(p, box(track.left, top + size, track.right, track.bottom), MENU_HIT_SCROLL, visible, 0);
        add_hit(p, box(track.left, top, track.right, top + size), MENU_HIT_HANDLE, 0, 0);
    }
    if (rows > visible || model->tab == TABLE->bindings_tab)
        area.right -= 2 * bar;
    for (i = first; i < rows && i < first + visible; ++i) {
        MenuRow row = menu_row(model->tab, i);
        RECT r = box(area.left, area.top + (i - first) * height, area.right,
                     area.top + (i - first + 1) * height);
        int focused = i == focus;
        if (focused) {
            fill(p, r, COLOR_ROW);
            fill(p, box(r.left, r.top, r.left + px(p, 0.18), r.bottom), COLOR_ACCENT);
        }
        if (row.kind == MENU_ROW_OPTION || row.kind == MENU_ROW_PRESET) {
            draw_choice(p, r, i, menu_choice_row(model, row), focused);
        } else {
            draw_control(p, r, i, row.index, focused);
        }
    }
}

/* A box over the menu, for a question or while a key is awaited. The menu
 * behind it takes no clicks. */
static void draw_box(Paint *p, RECT panel, uint64_t now)
{
    const MenuModel *model = p->model;
    int width = px(p, 27), pad = px(p, 1.1), line = px(p, 1.7), i;
    const char *title, *answers[2] = { NULL, NULL };
    char text[500], name[120];
    RECT r, words;
    int height;

    p->view->hit_count = 0;
    if (model->screen == MENU_ASK) {
        menu_ask_text(model, &title, text, sizeof text, answers);
    } else {
        const MenuControl *control = &TABLE->controls[menu_focused_row(model).index];
        snprintf(name, sizeof name, "%s: %s", control->label, control->action);
        title = name;
        snprintf(text, sizeof text, "%s\n%s (%d s)",
                 model->column ? "Press a button on the controller, or move a stick."
                 : model->capture_add ? "Press another key or mouse button for this control."
                 : "Press the key or mouse button for this control.",
                 model->device == MENU_DEVICE_PAD && !model->column ? "Any controller button cancels."
                 : "Esc cancels.",
                 menu_capture_seconds(model, now));
        if (model->note[0])
            snprintf(text, sizeof text, "%s", model->note);
    }
    if (width > panel.right - panel.left - 2 * pad)
        width = panel.right - panel.left - 2 * pad;
    words = box(0, 0, width - 2 * pad, 0);
    height = put_text(p, MENU_FONT_TEXT, COLOR_TEXT, text, words, DT_WORDBREAK | DT_CALCRECT);
    height += line + 2 * pad + (answers[0] ? line + pad : 0);
    r.left = (panel.left + panel.right - width) / 2;
    r.right = r.left + width;
    r.top = (panel.top + panel.bottom - height) / 2;
    r.bottom = r.top + height;
    fill(p, r, COLOR_ACCENT);
    InflateRect(&r, -px(p, 0.1), -px(p, 0.1));
    fill(p, r, COLOR_PANEL);
    line_text(p, MENU_FONT_TITLE, COLOR_TEXT, title,
              box(r.left + pad, r.top + pad / 2, r.right - pad, r.top + pad / 2 + line), DT_LEFT);
    put_text(p, MENU_FONT_TEXT, COLOR_TEXT, text,
             box(r.left + pad, r.top + pad / 2 + line, r.right - pad, r.bottom), DT_LEFT | DT_WORDBREAK);
    for (i = 0; answers[0] && i < 2; ++i) {
        int half = (r.right - r.left - 3 * pad) / 2;
        RECT button = box(r.left + pad + i * (half + pad), r.bottom - pad / 2 - px(p, 2.0),
                          r.left + pad + i * (half + pad) + half, r.bottom - pad / 2);
        int focused = model->ask_focus == i;
        fill(p, button, focused ? COLOR_ACCENT : COLOR_ROW);
        line_text(p, MENU_FONT_BOLD, focused ? COLOR_PANEL : COLOR_TEXT, answers[i], button, DT_CENTER);
        add_hit(p, button, MENU_HIT_ANSWER, i, 0);
    }
}

/* ---- the picture ----------------------------------------------------------- */

static void free_fonts(MenuView *view)
{
    int i;

    if (view->dc != NULL)
        SelectObject(view->dc, GetStockObject(SYSTEM_FONT));
    for (i = 0; i < MENU_FONT_COUNT; ++i) {
        if (view->fonts[i] != NULL)
            DeleteObject(view->fonts[i]);
        view->fonts[i] = NULL;
    }
}

void menu_view_free(MenuView *view)
{
    free_fonts(view);
    if (view->dc != NULL) {
        SelectObject(view->dc, view->old_bitmap);
        DeleteDC(view->dc);
    }
    if (view->bitmap != NULL)
        DeleteObject(view->bitmap);
    memset(view, 0, sizeof *view);
}

static int prepare(MenuView *view, int width, int height)
{
    static const struct { double size; int weight; } fonts[MENU_FONT_COUNT] = {
        { 1.0, FW_NORMAL }, { 1.0, FW_SEMIBOLD }, { 0.92, FW_NORMAL }, { 0.8, FW_NORMAL },
        { 1.15, FW_SEMIBOLD },
    };
    int by_width = width * 9 / 16;
    int unit = ((height < by_width ? height : by_width) + 14) / 28;
    int i;

    if (unit < 16)
        unit = 16;
    if (view->width != width || view->height != height || view->bitmap == NULL) {
        BITMAPINFO info;
        void *pixels = NULL;
        int scroll[MENU_MAX_TABS];
        uint64_t revision = view->revision;

        memcpy(scroll, view->scroll, sizeof scroll);
        menu_view_free(view);
        memcpy(view->scroll, scroll, sizeof scroll);
        view->revision = revision;
        memset(&info, 0, sizeof info);
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        view->dc = CreateCompatibleDC(NULL);
        if (view->dc == NULL)
            return 0;
        view->bitmap = CreateDIBSection(view->dc, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
        if (view->bitmap == NULL || pixels == NULL)
            return 0;
        view->old_bitmap = SelectObject(view->dc, view->bitmap);
        view->pixels = pixels;
        view->width = width;
        view->height = height;
        SetBkMode(view->dc, TRANSPARENT);
    }
    if (view->unit != unit) {
        free_fonts(view);
        view->unit = unit;
    }
    for (i = 0; i < MENU_FONT_COUNT; ++i) {
        if (view->fonts[i] == NULL)
            view->fonts[i] = CreateFontW(-(int)(unit * fonts[i].size + 0.5), 0, 0, 0,
                                         fonts[i].weight, 0, 0, 0, DEFAULT_CHARSET,
                                         OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                                         VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
        if (view->fonts[i] == NULL)
            return 0;
    }
    return 1;
}

/* GDI writes no alpha: the panel gets one, the rest shades the game. */
static void finish(MenuView *view, RECT panel)
{
    int x, y;

    GdiFlush();
    for (y = 0; y < view->height; ++y) {
        uint32_t *row = view->pixels + (size_t)y * (size_t)view->width;
        int inside = y >= panel.top && y < panel.bottom;
        for (x = 0; x < view->width; ++x) {
            uint32_t c = row[x], even, odd;
            if (!inside || x < panel.left || x >= panel.right) {
                row[x] = SHADE_ALPHA << 24;
                continue;
            }
            even = (c & 0xFF00FF) * PANEL_ALPHA + 0x800080;
            odd = (c >> 8 & 0xFF) * PANEL_ALPHA + 0x80;
            even = (even + (even >> 8 & 0xFF00FF)) >> 8 & 0xFF00FF;
            odd = (odd + (odd >> 8)) >> 8 & 0xFF;
            row[x] = PANEL_ALPHA << 24 | even | odd << 8;
        }
    }
}

int menu_view_draw(MenuView *view, const MenuModel *model, int width, int height, uint64_t now)
{
    Paint paint;
    RECT panel, inner, hints, help, list;
    int wide, high, pad, y;

    if (view->bitmap != NULL && view->width == width && view->height == height &&
        view->drawn == model->revision)
        return 1;
    if (width < 64 || height < 64 || !prepare(view, width, height))
        return 0;
    view->hit_count = 0;
    paint.view = view;
    paint.model = model;
    paint.dc = view->dc;
    paint.u = view->unit;

    /* No wider than 16:9 and no taller than 3:4 of its width. */
    high = height * 95 / 100;
    wide = width * 95 / 100;
    if (wide > high * 16 / 9)
        wide = high * 16 / 9;
    if (high > wide * 8 / 10)
        high = wide * 8 / 10;
    panel = box((width - wide) / 2, (height - high) / 2, (width - wide) / 2 + wide,
                (height - high) / 2 + high);
    fill(&paint, panel, COLOR_PANEL);
    pad = px(&paint, 0.8);
    inner = box(panel.left + pad, panel.top + pad / 3, panel.right - pad, panel.bottom - pad / 3);

    y = draw_tabs(&paint, inner);
    if (TABLE->tabs[model->tab].note[0]) {
        RECT note = box(inner.left, y + px(&paint, 0.3), inner.right, panel.bottom);
        y = note.top + put_text(&paint, MENU_FONT_SMALL, COLOR_DIM, TABLE->tabs[model->tab].note,
                                note, DT_LEFT | DT_WORDBREAK);
    }
    y += px(&paint, 0.25);
    hints = box(inner.left, inner.bottom - px(&paint, 1.7), inner.right, inner.bottom);
    help = box(inner.left, hints.top - px(&paint, 5.1), inner.right, hints.top - px(&paint, 0.1));
    list = box(inner.left, y, inner.right, help.top - px(&paint, 0.6));
    list.bottom = draw_actions(&paint, list);
    draw_list(&paint, list);
    draw_help(&paint, help);
    draw_hints(&paint, hints);
    if (model->screen != MENU_LIST)
        draw_box(&paint, panel, now);
    finish(view, panel);
    view->drawn = model->revision;
    ++view->revision;
    return 1;
}

MenuHit menu_view_hit(const MenuView *view, int x, int y)
{
    MenuHit none;
    POINT point;
    int i;

    memset(&none, 0, sizeof none);
    point.x = x;
    point.y = y;
    for (i = view->hit_count - 1; i >= 0; --i)      /* the smaller ones come later */
        if (PtInRect(&view->hits[i].area, point))
            return view->hits[i];
    return none;
}

void menu_view_scroll(MenuView *view, MenuModel *model, int rows, int pointer_x, int pointer_y)
{
    int tab = model->tab, *scroll = &view->scroll[tab], column = model->column;
    int list = menu_list_count(tab), first = *scroll + rows, most = list - view->visible, focus;
    MenuHit hit;

    if (model->screen != MENU_LIST || view->visible < 1)
        return;
    if (first > most)
        first = most;
    if (first < 0)
        first = 0;
    if (first == *scroll)
        return;
    *scroll = first;
    focus = model->focus[tab];
    hit = menu_view_hit(view, pointer_x, pointer_y);
    if ((hit.kind == MENU_HIT_ROW || hit.kind == MENU_HIT_STEP) && hit.value < list) {
        focus = hit.value - view->first + first;        /* the rows are still drawn as before */
        if (hit.kind == MENU_HIT_STEP && menu_row(tab, focus).kind == MENU_ROW_CONTROL)
            column = hit.column;
    }
    if (focus < first)
        focus = first;
    if (focus < list && focus > first + view->visible - 1)
        focus = first + view->visible - 1;
    menu_model_focus_row(model, focus, column);
    view->drawn = model->revision - 1;
}

int menu_view_scroll_to(const MenuView *view, const MenuModel *model, int y)
{
    int rows = menu_list_count(model->tab), room = view->track.bottom - view->track.top;

    if (room <= 0)
        return 0;
    return ((y - view->track.top) * rows + room / 2) / room - view->scroll[model->tab];
}
