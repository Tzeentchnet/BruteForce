/* The in-game options menu without the game: its settings file, its rules, its
 * keys, mouse and controller through the window's callbacks, and its picture.
 * The framework is stood in for. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/menu/menu.c"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __func__, __LINE__, #c); return 0; } } while (0)

/* ---- the framework --------------------------------------------------------- */

static RecompWindowOverlay s_overlay;
static XBOX_GAMEPAD s_pad;
static unsigned s_hold, s_press;
static int s_suspended, s_fullscreen, s_scale;
static struct { int keys, pads, mouse, scale, upscale, present, vulkan, exits; } s_calls;
static char s_bias_text[16];
static char s_limit_text[16];
static char s_scale_text[32], s_ratio_text[32];
static int s_aim;

int xbox_FramebufferWindowSetOverlay(const RecompWindowOverlay *overlay) { s_overlay = *overlay; return 1; }
int xbox_FramebufferWindowIsFullscreen(void) { return s_fullscreen; }
void xbox_FramebufferWindowSetFullscreen(int on) { s_fullscreen = on; }
void xbox_FramebufferWindowSetScale(int scale) { s_scale = scale; }
void xbox_InputSetSuspended(int on) { s_suspended = on; }
void xbox_InputReserveChord(unsigned hold, unsigned press) { s_hold = hold; s_press = press; }
void xbox_InputKeyboardReload(void) { ++s_calls.keys; }
void xbox_InputPadRemapReload(void) { ++s_calls.pads; }
void mkb_set_enabled(int on) { ++s_calls.mouse; s_aim = on; }
void recomp_exit_hook_run(const char *why) { (void)why; ++s_calls.exits; fputs("exit hooks ran\n", stderr); }
int bruteforce_vulkan_present_reload_options(void) { ++s_calls.vulkan; return 1; }
int gpu_scale_request_upscale(const char *filter, const char *sharpness)
{ (void)filter; (void)sharpness; ++s_calls.upscale; return 1; }
int gpu_scale_request_mip_bias(const char *text)
{ snprintf(s_bias_text, sizeof s_bias_text, "%s", text ? text : ""); return 1; }
int gpu_frame_limit_request(const char *text)
{ snprintf(s_limit_text, sizeof s_limit_text, "%s", text ? text : ""); return 1; }
void gpu_present_set_options(const char *vsync, const char *filter, const char *sharpness)
{ (void)vsync; (void)filter; (void)sharpness; ++s_calls.present; }
int gpu_scale_request(const char *scale, const char *ratio)
{
    ++s_calls.scale;
    snprintf(s_scale_text, sizeof s_scale_text, "%s", scale);
    snprintf(s_ratio_text, sizeof s_ratio_text, "%s", ratio != NULL ? ratio : "");
    return 1;
}
int xbox_InputHostPads(XBOX_GAMEPAD *pad) { *pad = s_pad; return 1; }
unsigned xbox_InputPadButtons(const XBOX_GAMEPAD *pad)
{
    unsigned buttons = pad->wButtons;
    int i;
    for (i = 0; i < 8; ++i)
        if (pad->bAnalogButtons[i] >= 64)
            buttons |= XBOX_PAD_ANALOG(i);
    return buttons;
}

/* ---- helpers --------------------------------------------------------------- */

static int message(unsigned m, uintptr_t w, intptr_t l)
{
    return s_overlay.message(s_overlay.context, GetForegroundWindow(), m, w, l);
}

static int press_key(unsigned vk)
{
    int taken = message(WM_KEYDOWN, vk, 1);
    message(WM_KEYUP, vk, 1);
    return taken;
}

static RecompOverlayImage s_image;

static int refresh(void)
{
    return s_overlay.frame(s_overlay.context, GetForegroundWindow(), 1280, 800, &s_image);
}

static void press_pad(unsigned buttons)
{
    int i;
    memset(&s_pad, 0, sizeof s_pad);
    s_pad.wButtons = (WORD)buttons;
    for (i = 0; i < 8; ++i)
        s_pad.bAnalogButtons[i] = buttons & XBOX_PAD_ANALOG(i) ? 255 : 0;
    refresh();
    memset(&s_pad, 0, sizeof s_pad);
    refresh();
}

#define RB XBOX_PAD_ANALOG(XBOX_BUTTON_WHITE)

static int focus_option(const char *key)
{
    int option = menu_option_index(key), tab = g_menu_table.options[option].tab, i;

    menu_model_select_tab(&s_menu.model, tab);
    for (i = 0; i < menu_row_count(tab); ++i) {
        MenuRow row = menu_row(tab, i);
        if (row.kind == MENU_ROW_OPTION && row.index == option) {
            menu_model_focus_row(&s_menu.model, i, 0);
            return option;
        }
    }
    return -1;
}

static int control_index(const char *name)
{
    int i;
    for (i = 0; i < g_menu_table.control_count; ++i)
        if (strcmp(g_menu_table.controls[i].name, name) == 0)
            return i;
    return -1;
}

static const char *shown(const char *key) { return menu_option_value(&s_menu.model.values, key); }

static const char *stored(const char *key)
{
    static char text[256];
    MenuSettings settings;
    const char *value = NULL;

    text[0] = '\0';
    if (menu_settings_load(&settings, s_menu.path, g_menu_table.settings_version)) {
        value = menu_settings_get(&settings, key);
        if (value != NULL)
            snprintf(text, sizeof text, "%s", value);
        menu_settings_free(&settings);
    }
    return value != NULL ? text : NULL;
}

static const char *env(const char *name) { const char *v = getenv(name); return v ? v : ""; }

/* Until a change settles, and is saved and applied. */
static void settle(void) { Sleep(270); refresh(); }

/* ---- tests ----------------------------------------------------------------- */

static int check_settings_text(void)
{
    static const char *const bad[] = {
        "", "[]", "{}", "{\"version\": 8}", "{\"settings\": {}}",
        "{\"version\": 7, \"settings\": {}}", "{\"version\": 8, \"settings\": {}} x",
        "{\"version\": 8, \"settings\": {\"a\": 1}}", "{\"version\": 8, \"settings\": {\"a\": \"b\",}}",
        "{\"version\": 8, \"settings\": {\"a\": \"b}}", "{\"version\": 8, \"settings\": {\"a\": \"\\x\"}}",
        "{\"version\": 8, \"settings\": {\"a\": \"\\ud800\"}}", "{\"version\": 8, \"other\": {}}",
        "{\"version\": 8, \"settings\": {}, \"settings\": {}}",
        "{\"version\": \"8\", \"settings\": {}}", "{\"version\": 8, \"settings\": {\"a\": \"\\",
    };
    MenuSettings settings;
    int i;

    for (i = 0; i < (int)(sizeof bad / sizeof bad[0]); ++i) {
        if (menu_settings_parse(&settings, bad[i], 8)) {
            fprintf(stderr, "FAIL accepted: %s\n", bad[i]);
            return 0;
        }
        CHECK(settings.count == 0 && settings.entries == NULL);
    }
    CHECK(menu_settings_parse(&settings, " { \"settings\" : { \"a\" : \"x\\u00e9\\ud83d\\ude00\\\"\\\\/\" ,"
                              "\"b\":\"\" } , \"version\" : 8 }\r\n", 8));
    CHECK(settings.count == 2 && strcmp(menu_settings_get(&settings, "a"),
                                        "x\xC3\xA9\xF0\x9F\x98\x80\"\\/") == 0);
    CHECK(menu_settings_get(&settings, "c") == NULL && menu_settings_set(&settings, "c", "1"));
    CHECK(menu_settings_set(&settings, "b", "new") && settings.count == 3);
    CHECK(menu_settings_save(&settings, s_menu.path, 8));
    menu_settings_free(&settings);
    CHECK(menu_settings_load(&settings, s_menu.path, 8) && settings.count == 3 &&
          strcmp(menu_settings_get(&settings, "b"), "new") == 0 &&
          strcmp(menu_settings_get(&settings, "a"), "x\xC3\xA9\xF0\x9F\x98\x80\"\\/") == 0);
    menu_settings_free(&settings);
    CHECK(!menu_settings_load(&settings, s_menu.path, 9));
    CHECK(DeleteFileW(s_menu.path) && menu_settings_load(&settings, s_menu.path, 8) &&
          settings.count == 0);
    menu_settings_free(&settings);
    return 1;
}

static int check_bindings(void)
{
    MenuValues v;
    MenuKeyList keys;
    char text[100];
    int fire = control_index("right_trigger"), a = control_index("a"), b = control_index("b"), i;

    menu_values_defaults(&v);
    menu_keys_effective(&v, fire, &keys);
    menu_keys_text(&keys, ", ", text, sizeof text);
    CHECK(strcmp(text, "3") == 0);
    v.option[menu_option_index("mouse_aim")] = 1;
    menu_keys_effective(&v, fire, &keys);
    menu_keys_text(&keys, ", ", text, sizeof text);
    CHECK(strcmp(text, "3, Mouse Left") == 0);
    /* The same keys assigned are still the defaults, and follow mouse aim. */
    menu_keys_assign(&v, fire, &keys);
    CHECK(v.keys[fire].count == 1);
    /* The button given to another control stays there. */
    memset(&keys, 0, sizeof keys);
    keys.count = 1;
    keys.key[0] = menu_key_from_name("LMB");
    CHECK(keys.key[0] >= 0);
    menu_keys_assign(&v, a, &keys);
    menu_keys_effective(&v, fire, &keys);
    CHECK(keys.count == 1);
    /* Taking a key from the other control. */
    menu_keys_default(b, &keys);
    menu_keys_assign(&v, a, &keys);
    CHECK(v.keys[b].count == 0 && v.keys[a].count == 1);
    /* Pad inputs trade places; none can be used by two controls. */
    menu_pad_assign(&v, a, menu_pad_default(b));
    CHECK(v.pad[a] == menu_pad_default(b) && v.pad[b] == menu_pad_default(a));
    menu_pad_assign(&v, a, MENU_PAD_NONE);
    CHECK(v.pad[a] == MENU_PAD_NONE && v.pad[b] == menu_pad_default(a));
    /* Every default name is known, and each key's own label finds it again. */
    for (i = 0; i < g_menu_table.control_count; ++i) {
        menu_keys_default(i, &keys);
        CHECK(keys.count >= 1);
        CHECK(g_menu_table.controls[i].pad == NULL || menu_pad_default(i) >= 0);
    }
    for (i = 0; i < g_menu_table.key_count; ++i)
        CHECK(menu_key_from_name(g_menu_table.keys[i].label) == i);
    for (i = 0; i < g_menu_table.pad_count; ++i)
        CHECK(menu_pad_from_name(g_menu_table.pads[i].name) == i);
    CHECK(menu_key_from_name("") == -1 && menu_key_from_name("no such key") == -1);
    for (i = 0; i < g_menu_table.pad_count; ++i) {      /* and every source has a button */
        int j, found = 0;
        for (j = 0; j < (int)(sizeof s_pad_sources / sizeof s_pad_sources[0]); ++j)
            found += strcmp(s_pad_sources[j].source, g_menu_table.pads[i].source) == 0;
        CHECK(found == 1);
    }
    return 1;
}

static int check_keyboard(void)
{
    int option, i;

    CHECK(!message(WM_KEYDOWN, 'W', 1) && !message(WM_KEYUP, 'W', 1) && !refresh());
    /* Escape opens the menu and never reaches the game. */
    CHECK(message(WM_KEYDOWN, VK_ESCAPE, 1) && s_suspended && refresh());
    CHECK(s_image.width == 1280 && s_image.height == 800 && s_image.pixels != NULL);
    CHECK(message(WM_KEYDOWN, VK_ESCAPE, 1 | 1 << 30) && s_menu.model.screen == MENU_LIST);
    CHECK(message(WM_KEYUP, VK_ESCAPE, 1));
    memset(&s_calls, 0, sizeof s_calls);    /* the launcher sets the variables before */
    /* The arrows, tabs and the keys the game would take. */
    CHECK(message(WM_KEYDOWN, 'S', 1) && s_menu.model.focus[0] == 1 && message(WM_KEYUP, 'S', 1));
    press_key(VK_UP);
    press_key(VK_UP);
    CHECK(s_menu.model.focus[0] == menu_list_count(0));
    /* The actions are buttons side by side: left and right go between them, up
     * and down leave them. */
    CHECK(menu_row_count(0) == menu_list_count(0) + 3);
    press_key(VK_LEFT);
    CHECK(s_menu.model.focus[0] == menu_list_count(0));
    for (i = 0; i < 4; ++i)
        press_key(VK_RIGHT);
    CHECK(s_menu.model.focus[0] == menu_row_count(0) - 1);
    press_key(VK_UP);
    CHECK(s_menu.model.focus[0] == menu_list_count(0) - 1);
    press_key(VK_DOWN);
    press_key(VK_RIGHT);
    CHECK(s_menu.model.focus[0] == menu_list_count(0) + 1);
    press_key(VK_DOWN);
    CHECK(s_menu.model.focus[0] == 0 && s_menu.model.screen == MENU_LIST);
    press_key(VK_TAB);
    CHECK(s_menu.model.tab == 1);
    press_key('Q');
    press_key('Q');
    CHECK(s_menu.model.tab == g_menu_table.tab_count - 1);
    press_key('E');
    /* A choice is saved and applied when it settles, not at each step. */
    option = focus_option("resolution");
    for (i = 0; i < 2; ++i)
        press_key(VK_LEFT);
    refresh();
    CHECK(strcmp(shown("resolution"), "2.25") == 0 && s_calls.scale == 0 && stored("resolution") == NULL);
    settle();
    CHECK(s_calls.scale == 1 && strcmp(s_scale_text, "2.25") == 0 && strcmp(s_ratio_text, "") == 0);
    CHECK(strcmp(stored("resolution"), "2.25") == 0 && strcmp(stored("hardware_renderer"), "1") == 0);
    CHECK(!menu_option_pending(&s_menu.model.started, &s_menu.model.values, option));
    for (i = 0; i < 9; ++i)
        press_key(VK_LEFT);                 /* stops at the first */
    CHECK(strcmp(shown("resolution"), "1") == 0 &&
          menu_option_pending(&s_menu.model.started, &s_menu.model.values, option));
    press_key(VK_DELETE);
    CHECK(strcmp(shown("resolution"), "4.5") == 0);
    focus_option("window");
    press_key(VK_RETURN);
    settle();
    CHECK(s_fullscreen && strcmp(stored("window"), "fullscreen") == 0);
    s_fullscreen = 0;                       /* F11: shown, not saved */
    refresh();
    CHECK(strcmp(shown("window"), "windowed") == 0 && strcmp(stored("window"), "fullscreen") == 0);
    focus_option("window_scale");
    press_key(VK_RIGHT);
    /* An option without effect does not change. */
    focus_option("fsr_sharpness");
    press_key(VK_RIGHT);
    CHECK(strcmp(shown("fsr_sharpness"), "0.2") == 0);
    focus_option("present_filter");
    press_key(VK_RIGHT);
    focus_option("fsr_sharpness");
    press_key(VK_RIGHT);
    focus_option("upscale_textures");
    press_key(VK_RIGHT);
    focus_option("frame_limit");
    press_key(VK_RIGHT);
    /* Closing saves at once. The key that closed it is not the game's yet. */
    CHECK(message(WM_KEYDOWN, VK_ESCAPE, 1) && s_menu.model.screen == MENU_CLOSED);
    CHECK(strcmp(stored("fsr_sharpness"), "0") == 0 && strcmp(stored("present_filter"), "fsr1") == 0);
    CHECK(s_scale == 3 && s_calls.present >= 1 && s_calls.upscale == s_calls.present &&
          s_calls.vulkan == s_calls.present);
    CHECK(strcmp(env("RECOMP_GPU_UPSCALE"), "fsr1") == 0 &&
          strcmp(env("RECOMP_PRESENT_FSR_SHARPNESS"), "0") == 0);
    CHECK(strcmp(stored("upscale_textures"), "auto") == 0 && strcmp(s_bias_text, "auto") == 0 &&
          strcmp(env("RECOMP_GPU_UPSCALE_MIP_BIAS"), "auto") == 0);
    CHECK(strcmp(stored("frame_limit"), "refresh") == 0 && strcmp(s_limit_text, "refresh") == 0 &&
          strcmp(env("RECOMP_GPU_FRAME_LIMIT"), "refresh") == 0);
    CHECK(message(WM_KEYDOWN, VK_ESCAPE, 1 | 1 << 30) && s_menu.model.screen == MENU_CLOSED);
    CHECK(!refresh() && !s_suspended && message(WM_KEYUP, VK_ESCAPE, 1));
    CHECK(!message(WM_KEYDOWN, 'W', 1) && !message(WM_KEYUP, 'W', 1));
    return 1;
}

/* The presets: several options as one choice, on the game's first row. */
static int check_presets(void)
{
    const char *text;
    char status[260];
    int warn;

    press_key(VK_ESCAPE);
    menu_model_select_tab(&s_menu.model, 0);
    menu_model_focus_row(&s_menu.model, 0, 0);
    CHECK(menu_focused_row(&s_menu.model).kind == MENU_ROW_PRESET);
    /* The options as they were left are no preset. A step left takes the last
     * one, and a step right gives the player's own mix back. */
    CHECK(strcmp(shown("resolution"), "4.5") == 0 && strcmp(shown("present_filter"), "fsr1") == 0);
#define PRESET() menu_choice_row(&s_menu.model, menu_row(0, 0))
    text = PRESET().value;
    CHECK(strcmp(text, "Custom") == 0 && PRESET().left && !PRESET().right);
    press_key(VK_RIGHT);
    CHECK(strcmp(PRESET().value, "Custom") == 0);
    press_key(VK_LEFT);
    CHECK(strcmp(PRESET().value, "Ultra") == 0 && strcmp(shown("texture_filtering"), "aniso") == 0 &&
          strcmp(shown("present_filter"), "linear") == 0 && PRESET().right);
    menu_status_text(&s_menu.model, status, sizeof status, &warn);
    CHECK(warn && strcmp(status, "Texture filtering changes when the game restarts.") == 0);
    press_key(VK_RIGHT);
    CHECK(strcmp(PRESET().value, "Custom") == 0 && strcmp(shown("present_filter"), "fsr1") == 0 &&
          strcmp(shown("texture_filtering"), "mips") == 0);
    /* Enter goes round, through the player's own too. */
    press_key(VK_RETURN);
    CHECK(strcmp(PRESET().value, "Low") == 0 && strcmp(shown("resolution"), "performance") == 0 &&
          !PRESET().left);
    settle();
    CHECK(strcmp(s_scale_text, "native") == 0 && strcmp(s_ratio_text, "2") == 0 &&
          strcmp(env("RECOMP_GPU_UPSCALE"), "fsr1") == 0);
    CHECK(strcmp(stored("resolution"), "performance") == 0 && stored("graphics_preset") == NULL);
    menu_status_text(&s_menu.model, status, sizeof status, &warn);
    CHECK(!status[0]);
    press_key(VK_LEFT);                     /* the first: nothing before it */
    CHECK(strcmp(PRESET().value, "Low") == 0);
    press_key(VK_RIGHT);
    CHECK(strcmp(PRESET().value, "Medium") == 0 && strcmp(shown("resolution"), "native") == 0);
    CHECK(!menu_row_is_default(&s_menu.model));
    press_key(VK_DELETE);
    CHECK(strcmp(PRESET().value, "High") == 0 && menu_row_is_default(&s_menu.model));
    /* Its options change it. Without a hardware renderer it has no effect. */
    focus_option("resolution");
    press_key(VK_LEFT);
    CHECK(strcmp(PRESET().value, "Custom") == 0);
    press_key(VK_RIGHT);
    CHECK(strcmp(PRESET().value, "High") == 0);
    focus_option("renderer");
    press_key(VK_LEFT);
    press_key(VK_RIGHT);
    press_key(VK_RIGHT);
    menu_model_focus_row(&s_menu.model, 0, 0);
    CHECK(PRESET().unused != NULL);
    press_key(VK_LEFT);
    CHECK(strcmp(PRESET().value, "High") == 0);
    focus_option("renderer");
    press_key(VK_DELETE);
    focus_option("present_filter");
    press_key(VK_RIGHT);
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_CLOSED && strcmp(stored("resolution"), "4.5") == 0);
    refresh();
    return 1;
}

static int check_restart_question(void)
{
    const char *title, *answers[2];
    char text[500];

    press_key(VK_ESCAPE);
    focus_option("language");
    press_key(VK_RIGHT);
    focus_option("texture_filtering");
    press_key(VK_RIGHT);
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_ASK && s_menu.model.ask == MENU_ACTION_PENDING);
    menu_ask_text(&s_menu.model, &title, text, sizeof text, answers);
    CHECK(strncmp(text, "Texture filtering and Language will change", 42) == 0);
    CHECK(refresh() && strcmp(stored("language"), "es") == 0);
    press_key(VK_RETURN);                   /* the safe answer */
    CHECK(s_menu.model.screen == MENU_CLOSED && s_calls.exits == 0);
    /* It is asked once for the same changes. */
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_LIST);
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_CLOSED);
    /* Back at the values the game runs with, nothing waits. */
    press_key(VK_ESCAPE);
    focus_option("language");
    press_key(VK_LEFT);
    focus_option("texture_filtering");
    press_key(VK_LEFT);
    CHECK(!menu_any_pending(&s_menu.model));
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_CLOSED);
    refresh();
    return 1;
}

static int check_pad(void)
{
    int a = control_index("a"), start = control_index("start"), i;

    CHECK(s_hold == RB && s_press == XBOX_GAMEPAD_START);
    press_pad(XBOX_GAMEPAD_START);          /* the game's own */
    CHECK(s_menu.model.screen == MENU_CLOSED && !s_suspended);
    press_pad(RB);
    CHECK(s_menu.model.screen == MENU_CLOSED);
    s_pad.bAnalogButtons[XBOX_BUTTON_WHITE] = 255;
    refresh();
    s_pad.wButtons = XBOX_GAMEPAD_START;
    refresh();
    CHECK(s_menu.model.screen == MENU_LIST && s_suspended && s_menu.model.device == MENU_DEVICE_PAD);
    refresh();
    CHECK(s_menu.model.screen == MENU_LIST);
    press_pad(0);
    /* A held direction repeats; a stick works as the D-pad. */
    menu_model_select_tab(&s_menu.model, g_menu_table.bindings_tab);
    menu_model_focus_row(&s_menu.model, 0, 0);
    s_pad.sThumbLY = -30000;
    refresh();
    CHECK(s_menu.model.focus[g_menu_table.bindings_tab] == 1);
    refresh();
    CHECK(s_menu.model.focus[g_menu_table.bindings_tab] == 1);
    Sleep(REPEAT_FIRST_MS + 20);
    refresh();
    CHECK(s_menu.model.focus[g_menu_table.bindings_tab] == 2);
    s_pad.sThumbLY = -14000;                /* still held */
    Sleep(REPEAT_NEXT_MS + 20);
    refresh();
    CHECK(s_menu.model.focus[g_menu_table.bindings_tab] == 3);
    s_pad.sThumbLY = 0;
    refresh();
    Sleep(REPEAT_NEXT_MS + 20);
    refresh();
    CHECK(s_menu.model.focus[g_menu_table.bindings_tab] == 3);
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_BLACK));
    press_pad(RB);
    CHECK(s_menu.model.tab == g_menu_table.bindings_tab);

    /* A key for A: the button that asked is not an answer. */
    menu_model_focus_row(&s_menu.model, a, 0);
    s_pad.bAnalogButtons[XBOX_BUTTON_A] = 255;
    refresh();
    refresh();
    CHECK(s_menu.model.screen == MENU_CAPTURE);
    s_pad.bAnalogButtons[XBOX_BUTTON_A] = 0;
    refresh();
    CHECK(s_menu.model.screen == MENU_CAPTURE && message(WM_KEYDOWN, 'X', 1));
    CHECK(s_menu.model.screen == MENU_LIST && s_menu.model.values.keys[control_index("b")].count == 0);
    message(WM_KEYUP, 'X', 1);
    /* And another one, a mouse button; no fifth. */
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_X));
    CHECK(s_menu.model.screen == MENU_CAPTURE && message(WM_XBUTTONDOWN, XBUTTON1 << 16, 0));
    CHECK(message(WM_XBUTTONUP, XBUTTON1 << 16, 0) && s_menu.model.values.keys[a].count == 2);
    settle();
    CHECK(strcmp(stored("key_a"), "X|Mouse 4") == 0 && strcmp(stored("key_b"), "") == 0);
    CHECK(strcmp(env("RECOMP_KEY_A"), "x, mouse4") == 0 && strcmp(env("RECOMP_KEY_B"), "none") == 0);
    CHECK(s_calls.keys >= 1);
    /* A key the game cannot read, then the time runs out. */
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_A));
    message(WM_KEYDOWN, VK_LWIN, 1);
    CHECK(s_menu.model.screen == MENU_CAPTURE && s_menu.model.note[0]);
    s_menu.model.capture_until = GetTickCount64();
    refresh();
    CHECK(s_menu.model.screen == MENU_LIST && s_menu.model.values.keys[a].count == 2);

    /* A button for A: Start, which gets A's. */
    press_pad(XBOX_GAMEPAD_DPAD_RIGHT);
    CHECK(s_menu.model.column == 1);
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_A));
    CHECK(s_menu.model.screen == MENU_CAPTURE);
    press_pad(XBOX_GAMEPAD_START);
    CHECK(s_menu.model.screen == MENU_LIST && s_menu.model.values.pad[start] == menu_pad_default(a));
    settle();
    CHECK(strcmp(stored("pad_a"), "Start") == 0 && strcmp(stored("pad_start"), "A") == 0 &&
          strcmp(env("RECOMP_PAD_MAP_A"), "start") == 0 && s_calls.pads >= 1);
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_Y));      /* the default */
    CHECK(s_menu.model.values.pad[start] == menu_pad_default(start));
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_Y));      /* again: none */
    CHECK(s_menu.model.values.pad[a] == MENU_PAD_NONE);
    /* The sticks' controls have keys only. */
    menu_model_focus_row(&s_menu.model, control_index("left_stick_up"), 1);
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_A));
    CHECK(s_menu.model.screen == MENU_LIST && s_menu.model.note[0]);

    /* Mouse aim starts with its own speed. */
    focus_option("mouse_aim");
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_A));
    settle();
    CHECK(s_aim && s_calls.mouse == 1 && strcmp(env("RECOMP_MKB_SENS"), "4") == 0);
    focus_option("mouse_speed");
    press_pad(XBOX_GAMEPAD_DPAD_RIGHT);
    settle();
    CHECK(s_calls.mouse == 2 && strcmp(env("RECOMP_MKB_SENS"), "5.333") == 0);
    focus_option("menu_buttons");
    press_pad(XBOX_GAMEPAD_DPAD_RIGHT);
    settle();
    CHECK(s_hold == XBOX_GAMEPAD_BACK);

    /* Everything back, after a question. */
    menu_model_select_tab(&s_menu.model, g_menu_table.game_tab);
    for (i = 0; menu_row(g_menu_table.game_tab, i).kind != MENU_ROW_ACTION; ++i)
        ;
    menu_model_focus_row(&s_menu.model, i, 0);
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_A));
    CHECK(s_menu.model.screen == MENU_ASK && s_menu.model.ask == MENU_ACTION_DEFAULTS);
    press_pad(XBOX_GAMEPAD_DPAD_RIGHT);
    press_pad(XBOX_PAD_ANALOG(XBOX_BUTTON_A));
    refresh();
    CHECK(s_menu.model.screen == MENU_LIST && strcmp(stored("mouse_aim"), "0") == 0 && !s_aim &&
          strcmp(stored("key_a"), "Z") == 0 && strcmp(env("RECOMP_KEY_A"), "") == 0 && s_hold == RB);
    /* The button that closes the menu is not the game's until it is up. */
    s_pad.bAnalogButtons[XBOX_BUTTON_B] = 255;
    refresh();
    CHECK(s_menu.model.screen == MENU_CLOSED && s_suspended);
    refresh();
    CHECK(s_suspended);
    s_pad.bAnalogButtons[XBOX_BUTTON_B] = 0;
    refresh();
    CHECK(!s_suspended);
    return 1;
}

static int point_at(MenuHitKind kind, int value, int column)
{
    int i;
    for (i = s_menu.view.hit_count - 1; i >= 0; --i) {
        const MenuHit *hit = &s_menu.view.hits[i];
        if (hit->kind == kind && hit->value == value && hit->column == column)
            return MAKELPARAM((hit->area.left + hit->area.right) / 2,
                              (hit->area.top + hit->area.bottom) / 2);
    }
    return -1;
}

static void wheel(int delta)
{
    message(WM_MOUSEWHEEL, (WPARAM)(uint32_t)MAKELONG(0, delta), 0);
}

/* A list longer than the window: the wheel moves it under the pointer, and the
 * scroll bar can be dragged. */
static int check_scrolling(void)
{
    int tab = g_menu_table.bindings_tab, rows = menu_list_count(tab), at, y, i;
    int *focus = &s_menu.model.focus[tab], *scroll = &s_menu.view.scroll[tab], most;

    menu_model_select_tab(&s_menu.model, tab);
    menu_model_focus_row(&s_menu.model, 0, 0);
    refresh();
    most = rows - s_menu.view.visible;
    CHECK(*scroll == 0 && most > 10);
    /* The pointer rests on the third row, in the controller column. */
    at = point_at(MENU_HIT_STEP, 2, 1);
    message(WM_MOUSEMOVE, 0, at);
    CHECK(*focus == 2 && s_menu.model.column == 1);
    refresh();
    wheel(-120);
    CHECK(*scroll == 3 && *focus == 5 && s_menu.model.column == 1);
    wheel(-120);                            /* before the next picture */
    CHECK(*scroll == 6 && *focus == 8);
    CHECK(refresh() && s_menu.view.first == 6);
    /* A move of the pointer by a pixel does not take the list back. */
    message(WM_MOUSEMOVE, 0, at + 1);
    refresh();
    CHECK(*scroll == 6 && *focus == 8);
    /* A touch pad's small steps add up; a turn back starts again. */
    wheel(-30);
    CHECK(*scroll == 6);
    wheel(-30);
    CHECK(*scroll == 7);
    wheel(30);
    CHECK(*scroll == 7);
    wheel(10);
    CHECK(*scroll == 6);
    for (i = 0; i < 20; ++i) {
        wheel(-120);
        refresh();
    }
    CHECK(*scroll == most && *focus == most + 2);
    for (i = 0; i < 20; ++i)
        wheel(120);
    refresh();
    CHECK(*scroll == 0 && *focus == 2);
    /* Off the list, the focus stays until it would leave the picture. */
    message(WM_MOUSEMOVE, 0, MAKELPARAM(1, 1));
    wheel(-120);
    refresh();
    CHECK(*scroll == 3 && *focus == 3);
    /* The arrow keys go on from there, and scroll as they did. */
    press_key(VK_UP);
    refresh();
    CHECK(*scroll == 2 && *focus == 2);

    /* The handle, dragged to the end, past it and back. */
    at = point_at(MENU_HIT_HANDLE, 0, 0);
    CHECK(at != -1 && message(WM_LBUTTONDOWN, MK_LBUTTON, at));
    y = GET_Y_LPARAM(at);
    message(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(GET_X_LPARAM(at), y + 5000));
    refresh();
    CHECK(*scroll == most && *focus == most);
    message(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(GET_X_LPARAM(at) - 400, y));
    refresh();
    CHECK(*scroll == 2);
    CHECK(message(WM_LBUTTONUP, 0, at));
    message(WM_MOUSEMOVE, 0, MAKELPARAM(GET_X_LPARAM(at), y + 5000));
    refresh();
    CHECK(*scroll == 2 && !s_menu.dragging);
    /* Beside the handle: a page. */
    at = point_at(MENU_HIT_SCROLL, s_menu.view.visible, 0);
    CHECK(at != -1);
    message(WM_LBUTTONDOWN, MK_LBUTTON, at);
    message(WM_LBUTTONUP, 0, at);
    refresh();
    CHECK(*scroll == 2 + s_menu.view.visible);
    /* With a button below in focus, the wheel moves the list alone. */
    menu_model_focus_row(&s_menu.model, rows, 0);
    refresh();
    CHECK(*scroll == 2 + s_menu.view.visible);
    message(WM_MOUSEMOVE, 0, point_at(MENU_HIT_STEP, rows, 1));
    wheel(120);
    refresh();
    CHECK(*scroll == s_menu.view.visible - 1 && *focus == rows);
    /* A list that fits stays, and so does one behind a question. */
    for (tab = 0; tab < g_menu_table.tab_count; ++tab) {
        menu_model_select_tab(&s_menu.model, tab);
        refresh();
        if (menu_list_count(tab) <= s_menu.view.visible)
            break;
    }
    CHECK(tab < g_menu_table.tab_count);
    wheel(-120);
    refresh();
    CHECK(s_menu.view.scroll[tab] == 0);
    menu_model_select_tab(&s_menu.model, g_menu_table.game_tab);
    menu_model_focus_row(&s_menu.model, menu_row_count(g_menu_table.game_tab) - 1, 0);
    refresh();
    i = s_menu.view.scroll[g_menu_table.game_tab];
    press_key(VK_RETURN);
    CHECK(s_menu.model.screen == MENU_ASK);
    refresh();
    wheel(120);
    CHECK(s_menu.view.scroll[g_menu_table.game_tab] == i);
    press_key(VK_ESCAPE);
    return 1;
}

static int check_mouse(void)
{
    int option = menu_option_index("vsync"), before, at, row, i;

    CHECK(!message(WM_LBUTTONDOWN, 0, 0) && !message(WM_LBUTTONUP, 0, 0) &&
          !message(WM_MOUSEMOVE, 0, 0) && !message(WM_MOUSEWHEEL, 0, 0));
    press_key(VK_ESCAPE);
    focus_option("vsync");
    row = s_menu.model.focus[0];
    menu_model_focus_row(&s_menu.model, 0, 0);
    refresh();
    CHECK(message(WM_MOUSEMOVE, 0, point_at(MENU_HIT_ROW, 3, 0)) && s_menu.model.focus[0] == 3);
    refresh();
    before = s_menu.model.values.option[option];
    at = point_at(MENU_HIT_STEP, row, 1);
    CHECK(at != -1 && message(WM_LBUTTONDOWN, 0, at) && message(WM_LBUTTONUP, 0, at));
    CHECK(s_menu.model.values.option[option] == before + 1 && s_menu.model.focus[0] == row);
    refresh();
    message(WM_LBUTTONDOWN, 0, point_at(MENU_HIT_STEP, row, -1));
    CHECK(s_menu.model.values.option[option] == before);
    /* The presets' arrows. */
    refresh();
    i = menu_preset(&s_menu.model.values);
    message(WM_LBUTTONDOWN, 0, point_at(MENU_HIT_STEP, 0, -1));
    CHECK(menu_preset(&s_menu.model.values) == i - 1 && s_menu.model.focus[0] == 0);
    refresh();
    message(WM_LBUTTONDOWN, 0, point_at(MENU_HIT_STEP, 0, 1));
    CHECK(menu_preset(&s_menu.model.values) == i);
    refresh();
    /* An action's button, in view above the end of the list. */
    CHECK(s_menu.view.scroll[0] == 0 && s_menu.view.visible < menu_list_count(0));
    at = point_at(MENU_HIT_STEP, menu_list_count(0) + 1, 1);
    CHECK(at != -1 && message(WM_MOUSEMOVE, 0, at));
    CHECK(s_menu.model.focus[0] == menu_list_count(0) + 1);
    refresh();
    CHECK(s_menu.view.scroll[0] == 0);
    message(WM_LBUTTONDOWN, 0, at);
    CHECK(s_menu.model.screen == MENU_ASK && s_menu.model.ask == MENU_ACTION_RESTART);
    message(WM_LBUTTONUP, 0, at);
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_LIST && s_calls.exits == 0);
    refresh();
    if (!check_scrolling())
        return 0;
    refresh();
    message(WM_LBUTTONDOWN, 0, point_at(MENU_HIT_TAB, g_menu_table.bindings_tab, 0));
    CHECK(s_menu.model.tab == g_menu_table.bindings_tab);
    menu_model_focus_row(&s_menu.model, 0, 0);
    refresh();
    message(WM_LBUTTONDOWN, 0, point_at(MENU_HIT_STEP, 2, 1));
    CHECK(s_menu.model.screen == MENU_CAPTURE && s_menu.model.column == 1);
    message(WM_LBUTTONDOWN, 0, 0);          /* gives up */
    CHECK(s_menu.model.screen == MENU_LIST);
    refresh();
    message(WM_LBUTTONDOWN, 0, point_at(MENU_HIT_INPUT, MENU_INPUT_BACK, 0));
    CHECK(s_menu.model.screen == MENU_CLOSED && message(WM_LBUTTONUP, 0, 0));
    refresh();
    return 1;
}

static int check_files(void)
{
    MenuSettings settings;
    HANDLE file;
    DWORD written;

    /* A change made in RecompLauncher while the game runs, seen on opening. */
    CHECK(menu_settings_load(&settings, s_menu.path, 8));
    CHECK(menu_settings_set(&settings, "vsync", "0") && menu_settings_set(&settings, "pad_b", "B") &&
          menu_settings_save(&settings, s_menu.path, 8));
    menu_settings_free(&settings);
    press_key(VK_ESCAPE);
    CHECK(strcmp(shown("vsync"), "0") == 0 && strcmp(env("RECOMP_PRESENT_VSYNC"), "0") == 0);
    press_key(VK_ESCAPE);
    /* A file of a newer version is not written over. */
    file = CreateFileW(s_menu.path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    CHECK(file != INVALID_HANDLE_VALUE &&
          WriteFile(file, "{\"version\": 9, \"settings\": {}}", 30, &written, NULL));
    CloseHandle(file);
    press_key(VK_ESCAPE);
    CHECK(s_menu.model.screen == MENU_LIST && s_menu.model.note[0]);
    focus_option("vsync");
    press_key(VK_LEFT);
    settle();
    CHECK(strcmp(env("RECOMP_PRESENT_VSYNC"), "1") == 0 && s_menu.model.note[0]);
    press_key(VK_ESCAPE);
    CHECK(menu_settings_load(&settings, s_menu.path, 9) && settings.count == 0);
    menu_settings_free(&settings);
    CHECK(DeleteFileW(s_menu.path));
    refresh();
    return 1;
}

/* Every tab at the sizes of handhelds, desktops and the smallest window: each
 * focused row is in the picture, the actions are below the list, and the text is
 * at least 16 pixels high. */
static int check_sizes(void)
{
    static const int sizes[][2] = { { 1280, 800 }, { 1920, 1080 }, { 640, 480 }, { 3840, 2160 },
                                    { 1280, 720 }, { 1024, 768 }, { 3440, 1440 }, { 800, 1280 },
                                    { 200, 100 }, { 64, 64 } };
    MenuView view = { 0 };
    int i, tab, row, j;

    for (i = 0; i < (int)(sizeof sizes / sizeof sizes[0]); ++i) {
        int w = sizes[i][0], h = sizes[i][1];
        for (tab = 0; tab < g_menu_table.tab_count; ++tab) {
            s_menu.model.screen = MENU_LIST;
            s_menu.model.tab = tab;
            for (row = 0; row < menu_row_count(tab); row += w == 3840 ? 7 : 3) {
                int found = 0, list_bottom = 0, actions = 0;
                s_menu.model.focus[tab] = row;
                ++s_menu.model.revision;
                CHECK(menu_view_draw(&view, &s_menu.model, w, h, 0));
                CHECK(view.hit_count < (int)(sizeof view.hits / sizeof view.hits[0]));
                for (j = 0; j < view.hit_count; ++j)
                    if ((view.hits[j].kind == MENU_HIT_ROW || view.hits[j].kind == MENU_HIT_STEP) &&
                        view.hits[j].value == row)
                        found = 1;
                CHECK(found);
                for (j = 0; j < view.hit_count; ++j)
                    if (view.hits[j].kind == MENU_HIT_ROW && view.hits[j].area.bottom > list_bottom)
                        list_bottom = view.hits[j].area.bottom;
                for (j = 0; j < view.hit_count; ++j)
                    if (view.hits[j].kind == MENU_HIT_STEP &&
                        view.hits[j].value >= menu_list_count(tab)) {
                        CHECK(h < 480 || view.hits[j].area.top > list_bottom);
                        ++actions;
                    }
                CHECK(actions == menu_row_count(tab) - menu_list_count(tab));
            }
        }
        CHECK(view.unit >= 16 && view.pixels[0] == 150u << 24);
    }
    menu_view_free(&view);
    s_menu.model.screen = MENU_CLOSED;
    return 1;
}

/* ---- for tests/test_menu.py and for looking at ------------------------------ */

static void print_variable(void *context, const char *name, const char *value)
{
    (void)context;
    printf("%s=%s\n", name, value);
}

/* Each file's variables, and which options have no effect. */
static int print_environments(int count, wchar_t **paths)
{
    int i, j;

    for (i = 0; i < count; ++i) {
        MenuSettings settings;
        MenuValues values;

        if (!menu_settings_load(&settings, paths[i], g_menu_table.settings_version))
            return 1;
        menu_values_read(&values, &settings);
        menu_settings_free(&settings);
        printf("[%d]\n", i);
        menu_environment(&values, print_variable, NULL);
        for (j = 0; j < g_menu_table.option_count; ++j)
            if (menu_option_unused(&values, j) != NULL)
                printf("unused %s: %s\n", g_menu_table.options[j].key, menu_option_unused(&values, j));
    }
    return 0;
}

static void shade(uint32_t *out, const uint32_t *over, int w, int h, int plain)
{
    int x, y, c;

    /* Something bright and busy behind the menu. */
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            uint32_t p = over[y * w + x], a = 255 - (p >> 24), result = 0;
            int back[3];
            back[0] = 90 + 120 * y / h;
            back[1] = 120 + ((x * 24 / w + y * 14 / h) & 1) * 60;
            back[2] = 200 - 120 * y / h;
            if (plain)
                back[0] = back[1] = back[2] = 110 - 50 * y / h;
            for (c = 0; c < 3; ++c)
                result |= (((p >> (8 * c)) & 255) + (uint32_t)back[c] * a / 255) << (8 * c);
            out[(h - 1 - y) * w + x] = result;
        }
    }
}

/* menu_test --picture OUT.bmp WIDTH HEIGHT TAB ROW [keyboard] [controller] [plain]
 * [KEY=VALUE ...] [capture | close] */
static int make_picture(int argc, wchar_t **argv)
{
    int w = _wtoi(argv[1]), h = _wtoi(argv[2]), tab = _wtoi(argv[3]), row = _wtoi(argv[4]), i;
    int plain = 0;
    MenuModel *model = &s_menu.model;
    MenuView view = { 0 };
    BITMAPFILEHEADER file = { 0 };
    BITMAPINFOHEADER info = { 0 };
    uint32_t *pixels = malloc((size_t)w * h * 4);
    FILE *out = NULL;

    menu_model_open(model, MENU_DEVICE_PAD, 0);
    model->tab = tab;
    model->focus[tab] = row;
    for (i = 5; i < argc; ++i) {
        if (!wcscmp(argv[i], L"keyboard")) model->device = MENU_DEVICE_KEYBOARD;
        else if (!wcscmp(argv[i], L"controller")) model->column = 1;
        else if (!wcscmp(argv[i], L"plain")) plain = 1;
        else if (!wcscmp(argv[i], L"capture")) {
            model->screen = MENU_CAPTURE;
            model->capture_until = 5000;
        } else if (!wcscmp(argv[i], L"close")) {
            menu_model_input(model, MENU_INPUT_BACK, model->device, 1);
        } else {
            char key[40];
            wchar_t *value = wcschr(argv[i], L'=');
            int option, choice;
            *value++ = L'\0';
            snprintf(key, sizeof key, "%ls", argv[i]);
            option = menu_option_index(key);
            snprintf(key, sizeof key, "%ls", value);
            for (choice = 0; choice < g_menu_table.options[option].choice_count; ++choice)
                if (!strcmp(g_menu_table.options[option].choices[choice].value, key))
                    model->values.option[option] = choice;
        }
    }
    ++model->revision;
    if (pixels == NULL || !menu_view_draw(&view, model, w, h, 0) ||
        _wfopen_s(&out, argv[0], L"wb") != 0)
        return 1;
    shade(pixels, view.pixels, w, h, plain);
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof file + sizeof info;
    file.bfSize = file.bfOffBits + (DWORD)(w * h * 4);
    info.biSize = sizeof info;
    info.biWidth = w;
    info.biHeight = h;
    info.biPlanes = 1;
    info.biBitCount = 32;
    fwrite(&file, sizeof file, 1, out);
    fwrite(&info, sizeof info, 1, out);
    fwrite(pixels, 4, (size_t)w * h, out);
    fclose(out);
    return 0;
}

int wmain(int argc, wchar_t **argv)
{
    wchar_t folder[MAX_PATH];

    setvbuf(stderr, NULL, _IONBF, 0);
    if (argc >= 2 && !wcscmp(argv[1], L"--environment"))
        return print_environments(argc - 2, argv + 2);
    if (argc < 2 || !wcscmp(argv[1], L"--picture")) {
        GetTempPathW(MAX_PATH, folder);
        swprintf_s(s_menu.path, PATH_SIZE, L"%sbruteforce-menu-test-%lu.json", folder,
                   GetCurrentProcessId());
        SetEnvironmentVariableW(L"BRUTEFORCE_SETTINGS", s_menu.path);
    }
    if (argc == 3 && !wcscmp(argv[1], L"--change"))
        SetEnvironmentVariableW(L"BRUTEFORCE_SETTINGS", argv[2]);
    /* Without the launcher there is no menu. */
    if (argc >= 2 && !wcscmp(argv[1], L"--none"))
        return bruteforce_menu_install() && s_overlay.frame == NULL ? 0 : 1;
    if (argc < 2 && !check_settings_text())
        return 1;
    if (!bruteforce_menu_install() || s_overlay.frame == NULL)
        return 1;
    if (argc >= 7 && !wcscmp(argv[1], L"--picture"))
        return make_picture(argc - 2, argv + 2);
    if (argc == 3 && !wcscmp(argv[1], L"--change")) {
        /* Changes a file through the menu: Vulkan and French, then a restart. */
        press_key(VK_ESCAPE);
        focus_option("renderer");
        press_key(VK_RIGHT);
        focus_option("language");
        press_key(VK_RIGHT);
        press_key(VK_RIGHT);
        press_key(VK_ESCAPE);
        if (s_menu.model.screen != MENU_ASK)
            return 1;
        press_key(VK_RIGHT);
        press_key(VK_RETURN);
        return 1;                           /* the menu ended the process */
    }
    if (!check_bindings() || !check_keyboard() || !check_presets() || !check_restart_question() || !check_pad() ||
        !check_mouse() || !check_files() || !check_sizes())
        return 1;
    puts("options menu: ok");
    return 0;
}
