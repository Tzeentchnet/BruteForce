#include "menu/menu.h"

#include <windows.h>
#include <windowsx.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "input/keyboard.h"
#include "input/xinput_xbox.h"
#include "menu/menu_apply.h"
#include "menu/menu_model.h"
#include "menu/menu_view.h"
#include "platform/recomp_exit_hook.h"
#include "video/present_provider.h"
#include "video/video_player.h"

/* The menu in the game's window: its keys, mouse and controller, and the
 * settings file. Everything runs on the window's thread. The game goes on
 * behind the menu and reads every input at rest. */

#define REPEAT_FIRST_MS 380
#define REPEAT_NEXT_MS 95
#define STICK_ON 18000          /* of 32767 */
#define STICK_OFF 12000
#define ROWS_PER_NOTCH 3        /* of the mouse wheel */
#define PATH_SIZE 1024

/* The sticks' directions, beside the button masks of xbox_InputPadButtons. */
#define STICK_BIT(i) (1u << (24 + (i)))     /* left up, down, left, right, right up ... */

typedef struct Menu {
    MenuModel model;
    MenuView view;
    wchar_t path[PATH_SIZE];
    int suspended;              /* the game reads no input */
    unsigned pads;              /* the buttons held at the last refresh */
    MenuInput repeat;           /* a direction that is held, and when it repeats */
    uint64_t repeat_at;
    int mouse_x, mouse_y;
    int wheel;                  /* turned, but less than a row */
    int dragging, drag_offset;  /* the scroll bar's handle, and where it was taken */
    unsigned char taken[256];   /* keys whose press the menu had */
} Menu;

static Menu s_menu;

/* ---- the model's host ------------------------------------------------------ */

static int host_load(void *context, MenuValues *values)
{
    Menu *menu = context;
    MenuSettings settings;

    if (!menu_settings_load(&settings, menu->path, g_menu_table.settings_version))
        return 0;
    menu_values_read(values, &settings);
    menu_settings_free(&settings);
    return 1;
}

static int host_save(void *context, const MenuValues *before, const MenuValues *after)
{
    Menu *menu = context;
    MenuSettings settings;
    int written, ok = 1;

    /* The file as it is now: another program may have saved to it. */
    if (!menu_settings_load(&settings, menu->path, g_menu_table.settings_version))
        return 0;
    written = menu_values_write(before, after, &settings);
    if (written != 0)
        ok = written > 0 && menu_settings_save(&settings, menu->path, g_menu_table.settings_version);
    menu_settings_free(&settings);
    if (!ok)
        fprintf(stderr, "[MENU] the settings could not be saved\n");
    return ok;
}

static void host_apply(void *context, const MenuValues *before, const MenuValues *after)
{
    (void)context;
    menu_apply(before, after);
}

static void host_leave(void *context, int restart)
{
    (void)context;
    fprintf(stderr, "[MENU] %s\n", restart ? "restarting the game" : "quitting the game");
    /* As closing the window does (fb_present.c): the guest's threads still run,
     * so the exit work is done here and nothing else is waited for. */
    recomp_exit_hook_run("window");
    fflush(stdout);
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), restart ? BRUTEFORCE_RESTART_CODE : 0);
}

/* ---- opening and closing --------------------------------------------------- */

static void suspend(Menu *menu, int on)
{
    if (menu->suspended == on)
        return;
    menu->suspended = on;
    xbox_InputSetSuspended(on);
}

static void open_menu(Menu *menu, MenuDevice device)
{
    suspend(menu, 1);
    menu->repeat = MENU_INPUT_NONE;
    menu->dragging = menu->wheel = 0;
    menu_model_open(&menu->model, device, xbox_FramebufferWindowIsFullscreen());
}

static int is_open(const Menu *menu)
{
    return menu->model.screen != MENU_CLOSED;
}

/* ---- keyboard and mouse ---------------------------------------------------- */

static MenuInput key_input(unsigned vk)
{
    switch (vk) {
    case VK_UP: case 'W': return MENU_INPUT_UP;
    case VK_DOWN: case 'S': return MENU_INPUT_DOWN;
    case VK_LEFT: case 'A': return MENU_INPUT_LEFT;
    case VK_RIGHT: case 'D': return MENU_INPUT_RIGHT;
    case VK_RETURN: case VK_SPACE: return MENU_INPUT_ACCEPT;
    case VK_ESCAPE: return MENU_INPUT_BACK;
    case VK_DELETE: return MENU_INPUT_RESET;
    case VK_INSERT: return MENU_INPUT_ADD;
    case 'Q': case VK_PRIOR: return MENU_INPUT_TAB_PREV;
    case 'E': case VK_NEXT: return MENU_INPUT_TAB_NEXT;
    case VK_TAB: return GetKeyState(VK_SHIFT) < 0 ? MENU_INPUT_TAB_PREV : MENU_INPUT_TAB_NEXT;
    default: return MENU_INPUT_NONE;
    }
}

static int is_direction(MenuInput input)
{
    return input >= MENU_INPUT_UP && input <= MENU_INPUT_RIGHT;
}

/* Returns 1 when the game must not see the key. */
static int key_down(Menu *menu, unsigned vk, int repeat, uint64_t now)
{
    vk &= 255;
    if (!is_open(menu)) {
        if (repeat && menu->taken[vk])
            return 1;                   /* held since the menu was open */
        menu->taken[vk] = vk == VK_ESCAPE;
        if (vk == VK_ESCAPE && !repeat)
            open_menu(menu, MENU_DEVICE_KEYBOARD);
        return vk == VK_ESCAPE;
    }
    menu->taken[vk] = 1;
    if (menu->model.screen == MENU_CAPTURE) {
        if (!repeat)
            menu_model_capture_key(&menu->model, (int)vk, now);
    } else {
        MenuInput input = key_input(vk);
        if (!repeat || is_direction(input))
            menu_model_input(&menu->model, input, MENU_DEVICE_KEYBOARD, now);
    }
    return 1;
}

static int key_up(Menu *menu, unsigned vk)
{
    int taken = menu->taken[vk & 255];

    menu->taken[vk & 255] = 0;
    return taken || is_open(menu);
}

/* The wheel moves the list, not the focus: the pointer would take that back at
 * its next move. A fine wheel or a touch pad turns less than a notch at a time. */
static void turn_wheel(Menu *menu, int delta)
{
    int row = WHEEL_DELTA / ROWS_PER_NOTCH, rows;

    if ((delta > 0) != (menu->wheel > 0))
        menu->wheel = 0;
    menu->wheel += delta;
    rows = menu->wheel / row;
    menu->wheel -= rows * row;
    if (rows != 0)
        menu_view_scroll(&menu->view, &menu->model, -rows, menu->mouse_x, menu->mouse_y);
}

static void click(Menu *menu, int x, int y, uint64_t now)
{
    MenuModel *model = &menu->model;
    MenuHit hit = menu_view_hit(&menu->view, x, y);

    switch (hit.kind) {
    case MENU_HIT_TAB:
        menu_model_select_tab(model, hit.value);
        break;
    case MENU_HIT_ROW:
        menu_model_focus_row(model, hit.value, hit.column);
        break;
    case MENU_HIT_STEP: {
        MenuRow row = menu_row(model->tab, hit.value);
        MenuInput input = MENU_INPUT_ACCEPT;
        menu_model_focus_row(model, hit.value, row.kind == MENU_ROW_CONTROL ? hit.column : 0);
        if (row.kind == MENU_ROW_OPTION || row.kind == MENU_ROW_PRESET)
            input = hit.column < 0 ? MENU_INPUT_LEFT : MENU_INPUT_RIGHT;
        menu_model_input(model, input, MENU_DEVICE_MOUSE, now);
        break;
    }
    case MENU_HIT_INPUT:
        menu_model_input(model, (MenuInput)hit.value, MENU_DEVICE_MOUSE, now);
        break;
    case MENU_HIT_SCROLL:
        menu_view_scroll(&menu->view, model, hit.value, x, y);
        break;
    case MENU_HIT_HANDLE:
        menu->dragging = 1;
        menu->drag_offset = y - menu->view.handle_top;
        break;
    case MENU_HIT_ANSWER:
        menu_model_answer(model, hit.value);
        break;
    default:
        break;
    }
}

static int button_down(Menu *menu, unsigned vk, int x, int y, uint64_t now)
{
    if (!is_open(menu))
        return 0;
    menu->taken[vk & 255] = 1;
    if (menu->model.screen == MENU_CAPTURE)
        /* Waiting for the controller, a click gives up. */
        menu_model_capture_key(&menu->model, menu->model.column ? VK_ESCAPE : (int)vk, now);
    else if (vk == VK_LBUTTON)
        click(menu, x, y, now);
    else if (vk == VK_RBUTTON)
        menu_model_input(&menu->model, MENU_INPUT_BACK, MENU_DEVICE_MOUSE, now);
    return 1;
}

static void mouse_move(Menu *menu, int x, int y, int held)
{
    MenuModel *model = &menu->model;
    MenuHit hit;

    /* Windows also reports a move when something changes under the pointer. */
    if (x == menu->mouse_x && y == menu->mouse_y)
        return;
    menu->mouse_x = x;
    menu->mouse_y = y;
    if (menu->dragging && held) {
        menu_view_scroll(&menu->view, model,
                         menu_view_scroll_to(&menu->view, model, y - menu->drag_offset), x, y);
        return;
    }
    menu->dragging = 0;
    hit = menu_view_hit(&menu->view, x, y);
    if (model->screen == MENU_LIST && (hit.kind == MENU_HIT_ROW || hit.kind == MENU_HIT_STEP)) {
        MenuRow row = menu_row(model->tab, hit.value);
        int column = row.kind != MENU_ROW_CONTROL || hit.kind == MENU_HIT_ROW ? model->column
                                                                            : hit.column;
        menu_model_focus_row(model, hit.value, column);
    } else if (model->screen == MENU_ASK && hit.kind == MENU_HIT_ANSWER) {
        if (model->ask_focus != hit.value)
            menu_model_input(model, hit.value ? MENU_INPUT_RIGHT : MENU_INPUT_LEFT,
                             MENU_DEVICE_MOUSE, 0);
    }
}

static int on_message(void *context, void *window, unsigned message, uintptr_t w, intptr_t l)
{
    Menu *menu = context;
    uint64_t now = GetTickCount64();
    int x = GET_X_LPARAM(l), y = GET_Y_LPARAM(l);

    switch (message) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (message == WM_SYSKEYDOWN && w == VK_F4)
            return 0;                   /* Alt+F4 always closes the game */
        return key_down(menu, (unsigned)w, (l & (1 << 30)) != 0, now);
    case WM_KEYUP:
    case WM_SYSKEYUP:
        return key_up(menu, (unsigned)w);
    case WM_CHAR:
    case WM_SYSCHAR:
        return is_open(menu);           /* no beep for Alt with a letter */
    case WM_LBUTTONDOWN:
        if (!button_down(menu, VK_LBUTTON, x, y, now))
            return 0;
        if (menu->dragging)
            SetCapture((HWND)window);   /* the handle follows outside the window too */
        return 1;
    case WM_RBUTTONDOWN: return button_down(menu, VK_RBUTTON, x, y, now);
    case WM_MBUTTONDOWN: return button_down(menu, VK_MBUTTON, x, y, now);
    case WM_XBUTTONDOWN:
        return button_down(menu, HIWORD(w) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2, x, y, now);
    case WM_LBUTTONUP:
        if (menu->dragging)
            ReleaseCapture();
        menu->dragging = 0;
        return key_up(menu, VK_LBUTTON);
    case WM_RBUTTONUP: return key_up(menu, VK_RBUTTON);
    case WM_MBUTTONUP: return key_up(menu, VK_MBUTTON);
    case WM_XBUTTONUP: return key_up(menu, HIWORD(w) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2);
    case WM_MOUSEMOVE:
        if (!is_open(menu))
            return 0;
        mouse_move(menu, x, y, (w & MK_LBUTTON) != 0);
        return 1;
    case WM_MOUSEWHEEL:
        if (!is_open(menu))
            return 0;
        turn_wheel(menu, GET_WHEEL_DELTA_WPARAM(w));
        return 1;
    case WM_SETCURSOR:
        if (!is_open(menu) || LOWORD(l) != HTCLIENT)
            return 0;
        SetCursor(LoadCursor(NULL, IDC_ARROW));
        return 1;
    default:
        return 0;
    }
}

/* ---- the controller -------------------------------------------------------- */

/* All pads' buttons and stick directions as one mask. A direction that was held
 * lets go later than it begins, so a resting stick does not flicker. */
static unsigned read_pads(unsigned before)
{
    XBOX_GAMEPAD pad;
    unsigned held;
    int axis[4], i;

    if (!xbox_InputHostPads(&pad))
        return 0;
    held = xbox_InputPadButtons(&pad);
    axis[0] = pad.sThumbLY;
    axis[1] = pad.sThumbLX;
    axis[2] = pad.sThumbRY;
    axis[3] = pad.sThumbRX;
    for (i = 0; i < 4; ++i) {
        /* up and down, left and right */
        unsigned plus = STICK_BIT(i * 2 + (i & 1)), minus = STICK_BIT(i * 2 + !(i & 1));
        if (axis[i] > ((before & plus) ? STICK_OFF : STICK_ON))
            held |= plus;
        if (axis[i] < -((before & minus) ? STICK_OFF : STICK_ON))
            held |= minus;
    }
    return held;
}

static const struct { unsigned mask; MenuInput input; } s_pad_inputs[] = {
    { XBOX_GAMEPAD_DPAD_UP | STICK_BIT(0), MENU_INPUT_UP },
    { XBOX_GAMEPAD_DPAD_DOWN | STICK_BIT(1), MENU_INPUT_DOWN },
    { XBOX_GAMEPAD_DPAD_LEFT | STICK_BIT(2), MENU_INPUT_LEFT },
    { XBOX_GAMEPAD_DPAD_RIGHT | STICK_BIT(3), MENU_INPUT_RIGHT },
    { XBOX_PAD_ANALOG(XBOX_BUTTON_A), MENU_INPUT_ACCEPT },
    { XBOX_PAD_ANALOG(XBOX_BUTTON_B), MENU_INPUT_BACK },
    { XBOX_PAD_ANALOG(XBOX_BUTTON_X), MENU_INPUT_ADD },
    { XBOX_PAD_ANALOG(XBOX_BUTTON_Y), MENU_INPUT_RESET },
    { XBOX_PAD_ANALOG(XBOX_BUTTON_BLACK), MENU_INPUT_TAB_PREV },    /* LB */
    { XBOX_PAD_ANALOG(XBOX_BUTTON_WHITE), MENU_INPUT_TAB_NEXT },    /* RB */
    { XBOX_GAMEPAD_START, MENU_INPUT_CLOSE },
};

/* Each pad input's bit, by the framework's name for it. */
static const struct { const char *source; unsigned mask; } s_pad_sources[] = {
    { "south", XBOX_PAD_ANALOG(XBOX_BUTTON_A) }, { "east", XBOX_PAD_ANALOG(XBOX_BUTTON_B) },
    { "west", XBOX_PAD_ANALOG(XBOX_BUTTON_X) }, { "north", XBOX_PAD_ANALOG(XBOX_BUTTON_Y) },
    { "left_shoulder", XBOX_PAD_ANALOG(XBOX_BUTTON_BLACK) },
    { "right_shoulder", XBOX_PAD_ANALOG(XBOX_BUTTON_WHITE) },
    { "left_trigger", XBOX_PAD_ANALOG(XBOX_BUTTON_LTRIGGER) },
    { "right_trigger", XBOX_PAD_ANALOG(XBOX_BUTTON_RTRIGGER) },
    { "left_stick_click", XBOX_GAMEPAD_LEFT_THUMB }, { "right_stick_click", XBOX_GAMEPAD_RIGHT_THUMB },
    { "back", XBOX_GAMEPAD_BACK }, { "start", XBOX_GAMEPAD_START },
    { "dpad_up", XBOX_GAMEPAD_DPAD_UP }, { "dpad_down", XBOX_GAMEPAD_DPAD_DOWN },
    { "dpad_left", XBOX_GAMEPAD_DPAD_LEFT }, { "dpad_right", XBOX_GAMEPAD_DPAD_RIGHT },
    { "left_stick_up", STICK_BIT(0) }, { "left_stick_down", STICK_BIT(1) },
    { "left_stick_left", STICK_BIT(2) }, { "left_stick_right", STICK_BIT(3) },
    { "right_stick_up", STICK_BIT(4) }, { "right_stick_down", STICK_BIT(5) },
    { "right_stick_left", STICK_BIT(6) }, { "right_stick_right", STICK_BIT(7) },
};

static int pad_row(unsigned pressed)
{
    int i, j;

    for (i = 0; i < (int)(sizeof s_pad_sources / sizeof s_pad_sources[0]); ++i)
        if (pressed & s_pad_sources[i].mask)
            for (j = 0; j < g_menu_table.pad_count; ++j)
                if (strcmp(g_menu_table.pads[j].source, s_pad_sources[i].source) == 0)
                    return j;
    return -1;
}

static void poll_pads(Menu *menu, int in_front, uint64_t now)
{
    MenuModel *model = &menu->model;
    unsigned held = in_front ? read_pads(menu->pads) : 0;
    unsigned pressed = held & ~menu->pads, hold, press;
    int i;

    menu->pads = held;
    menu_chord(&model->values, &hold, &press);
    if (!is_open(menu)) {
        if (!menu->suspended && (held & hold) == hold && (pressed & press))
            open_menu(menu, MENU_DEVICE_PAD);
        else if (menu->suspended && !held)
            suspend(menu, 0);           /* the button that closed the menu is up */
        return;
    }
    if (model->screen == MENU_CAPTURE) {
        if (!held)
            menu_model_capture_released(model);
        else if (pressed && pad_row(pressed) >= 0)
            menu_model_capture_pad(model, pad_row(pressed), now);
        menu->repeat = MENU_INPUT_NONE;
        return;
    }
    if ((held & hold) == hold && (pressed & press)) {
        menu_model_input(model, MENU_INPUT_CLOSE, MENU_DEVICE_PAD, now);
        return;
    }
    for (i = 0; i < (int)(sizeof s_pad_inputs / sizeof s_pad_inputs[0]) && is_open(menu); ++i) {
        MenuInput input = s_pad_inputs[i].input;
        if (pressed & s_pad_inputs[i].mask) {
            menu_model_input(model, input, MENU_DEVICE_PAD, now);
            if (is_direction(input)) {
                menu->repeat = input;
                menu->repeat_at = now + REPEAT_FIRST_MS;
            }
        } else if (menu->repeat == input) {
            if (!(held & s_pad_inputs[i].mask)) {
                menu->repeat = MENU_INPUT_NONE;
            } else if (now >= menu->repeat_at) {
                menu_model_input(model, input, MENU_DEVICE_PAD, now);
                menu->repeat_at = now + REPEAT_NEXT_MS;
            }
        }
    }
}

static int on_frame(void *context, void *window, uint32_t width, uint32_t height,
                    RecompOverlayImage *image)
{
    Menu *menu = context;
    uint64_t now = GetTickCount64();

    poll_pads(menu, GetForegroundWindow() == (HWND)window, now);
    menu_model_tick(&menu->model, now);
    if (!is_open(menu)) {
        if (menu->view.bitmap != NULL)
            menu_view_free(&menu->view);
        return 0;
    }
    menu_model_window(&menu->model, xbox_FramebufferWindowIsFullscreen());
    if (!menu_view_draw(&menu->view, &menu->model, (int)width, (int)height, now))
        return 0;
    image->pixels = menu->view.pixels;
    image->width = width;
    image->height = height;
    image->revision = menu->view.revision;
    return 1;
}

int bruteforce_menu_install(void)
{
    RecompWindowOverlay overlay = { RECOMP_WINDOW_OVERLAY_VERSION, sizeof overlay, &s_menu,
                                    on_message, on_frame };
    MenuHost host = { &s_menu, host_load, host_save, host_apply, host_leave };
    MenuValues started;
    unsigned hold, press;
    DWORD length = GetEnvironmentVariableW(L"BRUTEFORCE_SETTINGS", s_menu.path, PATH_SIZE);

    if (length == 0)
        return 1;                       /* started without the launcher */
    if (length >= PATH_SIZE || !host_load(&s_menu, &started)) {
        fprintf(stderr, "[MENU] the settings file cannot be read: the options menu starts from the "
                        "defaults and cannot save\n");
        menu_values_defaults(&started);
    }
    menu_model_init(&s_menu.model, &host, &started);
    if (!xbox_FramebufferWindowSetOverlay(&overlay))
        return 0;
    menu_chord(&started, &hold, &press);
    xbox_InputReserveChord(hold, press);
    fprintf(stderr, "[MENU] options menu: Escape or %s\n", g_menu_table.options[
            menu_option_index("menu_buttons")].choices[
            started.option[menu_option_index("menu_buttons")]].label);
    return 1;
}
