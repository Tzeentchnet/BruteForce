#include "menu/menu_values.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/xinput_xbox.h"
#include "menu_options.h"           /* made by tools/options.py */

#define TABLE (&g_menu_table)

/* ---- names ----------------------------------------------------------------- */

/* A key or pad input name as it is compared: in lower case, without spaces and
 * dashes (squash in tools/options.py). */
static void squash(const char *name, size_t length, char *out, size_t size)
{
    size_t used = 0, i;

    for (i = 0; i < length && used + 1 < size; ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
        if (c != ' ' && c != '-' && c != '_')
            out[used++] = c;
    }
    out[used] = '\0';
}

static int in_list(const char *list, const char *word)
{
    size_t length = strlen(word);
    const char *p = list;

    while (length && (p = strstr(p, word)) != NULL) {
        if ((p == list || p[-1] == ' ') && (p[length] == ' ' || p[length] == '\0'))
            return 1;
        p += length;
    }
    return 0;
}

static int find_key(const char *name, size_t length)
{
    char plain[64];
    int i;

    squash(name, length, plain, sizeof plain);
    for (i = 0; i < TABLE->key_count; ++i)
        if (strcmp(TABLE->keys[i].name, plain) == 0 || in_list(TABLE->keys[i].also, plain))
            return i;
    return -1;
}

int menu_key_from_name(const char *name)
{
    return find_key(name, strlen(name));
}

int menu_key_from_vk(int vk)
{
    int i;

    for (i = 0; i < TABLE->key_count; ++i)
        if (TABLE->keys[i].vk == vk)
            return i;
    return -1;
}

/* -2 for a name that is no pad input. */
static int find_pad(const char *name)
{
    char plain[64], own[64];
    int i;

    squash(name, strlen(name), plain, sizeof plain);
    if (plain[0] == '\0' || strcmp(plain, "notused") == 0 || strcmp(plain, "none") == 0)
        return MENU_PAD_NONE;
    for (i = 0; i < TABLE->pad_count; ++i) {
        squash(TABLE->pads[i].name, strlen(TABLE->pads[i].name), own, sizeof own);
        if (strcmp(own, plain) == 0 || in_list(TABLE->pads[i].also, plain))
            return i;
    }
    return -2;
}

int menu_pad_from_name(const char *name)
{
    int pad = find_pad(name);

    return pad < 0 ? MENU_PAD_NONE : pad;
}

int menu_option_index(const char *key)
{
    int i;

    for (i = 0; i < TABLE->option_count; ++i)
        if (strcmp(TABLE->options[i].key, key) == 0)
            return i;
    return -1;
}

/* ---- values ---------------------------------------------------------------- */

static void read_keys(const char *text, MenuKeyList *keys)
{
    int i;

    memset(keys, 0, sizeof *keys);
    while (keys->count < MENU_KEYS_PER_CONTROL) {
        size_t length = strcspn(text, "|");
        int key = find_key(text, length);
        for (i = 0; i < keys->count && key >= 0; ++i)
            if (keys->key[i] == key)
                key = -1;
        /* Escape opens the menu and reaches no control. */
        if (key >= 0 && TABLE->keys[key].vk != 0x1B)
            keys->key[keys->count++] = key;
        if (text[length] == '\0')
            break;
        text += length + 1;
    }
}

void menu_keys_default(int control, MenuKeyList *keys)
{
    read_keys(TABLE->controls[control].keys, keys);
}

int menu_pad_default(int control)
{
    const char *pad = TABLE->controls[control].pad;

    return pad == NULL ? MENU_PAD_NONE : menu_pad_from_name(pad);
}

void menu_values_defaults(MenuValues *values)
{
    int i;

    memset(values, 0, sizeof *values);
    for (i = 0; i < TABLE->option_count; ++i)
        values->option[i] = TABLE->options[i].default_choice;
    for (i = 0; i < TABLE->control_count; ++i) {
        menu_keys_default(i, &values->keys[i]);
        values->pad[i] = menu_pad_default(i);
    }
}

void menu_values_read(MenuValues *values, const MenuSettings *settings)
{
    char name[64];
    const char *text;
    int i, j;

    menu_values_defaults(values);
    for (i = 0; i < TABLE->option_count; ++i) {
        const MenuOption *option = &TABLE->options[i];
        text = menu_settings_get(settings, option->key);
        for (j = 0; text != NULL && j < option->choice_count; ++j)
            if (strcmp(option->choices[j].value, text) == 0)
                values->option[i] = j;
    }
    for (i = 0; i < TABLE->control_count; ++i) {
        snprintf(name, sizeof name, "key_%s", TABLE->controls[i].name);
        if ((text = menu_settings_get(settings, name)) != NULL)
            read_keys(text, &values->keys[i]);
        snprintf(name, sizeof name, "pad_%s", TABLE->controls[i].name);
        if (TABLE->controls[i].pad != NULL && (text = menu_settings_get(settings, name)) != NULL) {
            int pad = find_pad(text);
            if (pad >= MENU_PAD_NONE)
                values->pad[i] = pad;
        }
    }
}

int menu_values_write(const MenuValues *before, const MenuValues *after, MenuSettings *settings)
{
    char name[64], text[256];
    int written = 0, i;

    for (i = 0; i < TABLE->option_count; ++i) {
        if (before->option[i] == after->option[i])
            continue;
        if (!menu_settings_set(settings, TABLE->options[i].key,
                               TABLE->options[i].choices[after->option[i]].value))
            return -1;
        ++written;
    }
    for (i = 0; i < TABLE->control_count; ++i) {
        if (!menu_keys_equal(&before->keys[i], &after->keys[i])) {
            snprintf(name, sizeof name, "key_%s", TABLE->controls[i].name);
            menu_keys_text(&after->keys[i], "|", text, sizeof text);
            if (!menu_settings_set(settings, name, text))
                return -1;
            ++written;
        }
        if (before->pad[i] != after->pad[i]) {
            snprintf(name, sizeof name, "pad_%s", TABLE->controls[i].name);
            if (!menu_settings_set(settings, name, after->pad[i] == MENU_PAD_NONE
                                   ? "" : TABLE->pads[after->pad[i]].name))
                return -1;
            ++written;
        }
    }
    /* RecompLauncher's conditions compare exact values, so the launcher and this
     * menu keep one that says whether the renderer is a hardware one. */
    if (written && !menu_settings_set(settings, "hardware_renderer",
                                      menu_option_is(after, "renderer", "cpu") ? "0" : "1"))
        return -1;
    return written;
}

const char *menu_option_value(const MenuValues *values, const char *key)
{
    int option = menu_option_index(key);

    return option < 0 ? "" : TABLE->options[option].choices[values->option[option]].value;
}

int menu_option_is(const MenuValues *values, const char *key, const char *value)
{
    return strcmp(menu_option_value(values, key), value) == 0;
}

const char *menu_option_unused(const MenuValues *values, int option)
{
    const MenuOption *o = &TABLE->options[option];
    int renderer = menu_option_is(values, "renderer", "vulkan") ? MENU_RENDERER_VULKAN
                 : menu_option_is(values, "renderer", "cpu") ? MENU_RENDERER_CPU
                 : MENU_RENDERER_D3D11;
    int i;

    if (o->unused[renderer] != NULL)
        return o->unused[renderer];
    for (i = 0; i < o->need_count; ++i)
        if (!menu_option_is(values, o->needs[i].key, o->needs[i].value))
            return o->needs[i].reason;
    return NULL;
}

int menu_option_pending(const MenuValues *started, const MenuValues *values, int option)
{
    const MenuOption *o = &TABLE->options[option];

    if (started->option[option] == values->option[option])
        return 0;
    if (o->restart)
        return 1;
    return o->restart_value != NULL &&
           (menu_option_is(started, o->key, o->restart_value) ||
            menu_option_is(values, o->key, o->restart_value));
}

int menu_preset(const MenuValues *values)
{
    const MenuPresets *all = &TABLE->presets;
    int i, j;

    for (i = 0; i < all->count; ++i) {
        for (j = 0; j < MENU_PRESET_OPTIONS; ++j)
            if (values->option[all->option[j]] != all->presets[i].choice[j])
                break;
        if (j == MENU_PRESET_OPTIONS)
            return i;
    }
    return all->count;
}

/* ---- bindings -------------------------------------------------------------- */

int menu_keys_equal(const MenuKeyList *a, const MenuKeyList *b)
{
    return a->count == b->count &&
           memcmp(a->key, b->key, (size_t)a->count * sizeof a->key[0]) == 0;
}

static int has_key(const MenuKeyList *keys, int key)
{
    int i;

    for (i = 0; i < keys->count; ++i)
        if (keys->key[i] == key)
            return 1;
    return 0;
}

/* The mouse button that also works the control while mouse aim is on
 * (MOUSE_AIM_BUTTONS in tools/launcher.py), or -1. */
static int aim_button(int control)
{
    if (strcmp(TABLE->controls[control].name, "right_trigger") == 0)
        return menu_key_from_name("mouse1");
    if (strcmp(TABLE->controls[control].name, "right_thumb") == 0)
        return menu_key_from_name("mouse2");
    return -1;
}

void menu_keys_effective(const MenuValues *values, int control, MenuKeyList *keys)
{
    int button = menu_option_is(values, "mouse_aim", "1") ? aim_button(control) : -1;
    MenuKeyList own;
    int i;

    *keys = values->keys[control];
    menu_keys_default(control, &own);
    if (button < 0 || keys->count >= MENU_KEYS_PER_CONTROL || !menu_keys_equal(keys, &own))
        return;
    for (i = 0; i < TABLE->control_count; ++i)
        if (has_key(&values->keys[i], button))
            return;
    keys->key[keys->count++] = button;
}

void menu_keys_assign(MenuValues *values, int control, const MenuKeyList *keys)
{
    MenuKeyList own;
    int i, j, button = aim_button(control);

    for (i = 0; i < TABLE->control_count; ++i) {
        MenuKeyList *other = &values->keys[i];
        int kept = 0;
        if (i == control)
            continue;
        for (j = 0; j < other->count; ++j)
            if (!has_key(keys, other->key[j]))
                other->key[kept++] = other->key[j];
        other->count = kept;
        while (kept < MENU_KEYS_PER_CONTROL)    /* values are compared whole */
            other->key[kept++] = 0;
    }
    /* The default keys with the mouse button are kept as the default keys, so
     * the button still follows mouse aim. */
    menu_keys_default(control, &own);
    values->keys[control] = *keys;
    if (button >= 0 && menu_option_is(values, "mouse_aim", "1") &&
        own.count < MENU_KEYS_PER_CONTROL) {
        MenuKeyList with = own;
        with.key[with.count++] = button;
        if (menu_keys_equal(keys, &with))
            values->keys[control] = own;
    }
}

void menu_pad_assign(MenuValues *values, int control, int pad)
{
    int old = values->pad[control], i;

    for (i = 0; i < TABLE->control_count; ++i) {
        if (i == control || TABLE->controls[i].pad == NULL || values->pad[i] != pad ||
            pad == MENU_PAD_NONE)
            continue;
        values->pad[i] = old;
        old = MENU_PAD_NONE;
    }
    values->pad[control] = pad;
}

void menu_keys_text(const MenuKeyList *keys, const char *separator, char *text, size_t size)
{
    size_t used = 0;
    int i;

    text[0] = '\0';
    for (i = 0; i < keys->count && used < size; ++i) {
        int added = snprintf(text + used, size - used, "%s%s", i ? separator : "",
                             TABLE->keys[keys->key[i]].label);
        if (added < 0)
            break;
        used += (size_t)added;
    }
}

/* ---- the running game ------------------------------------------------------ */

static void set_upper(MenuVariable set, void *context, const char *prefix, const char *name,
                      const char *value)
{
    char variable[96];
    char *p;

    snprintf(variable, sizeof variable, "%s%s", prefix, name);
    for (p = variable; *p; ++p)
        if (*p >= 'a' && *p <= 'z')
            *p = (char)(*p - 'a' + 'A');
    set(context, variable, value);
}

void menu_environment(const MenuValues *values, MenuVariable set, void *context)
{
    static const char *const ratios[][2] = {
        { "native", "1" }, { "ultra_quality", "1.3" }, { "quality", "1.5" },
        { "balanced", "1.7" }, { "performance", "2" },
    };
    static const char *const sticks[] = { "left_stick", "right_stick" };
    const char *filter = menu_option_value(values, "present_filter");
    const char *sharpness = menu_option_value(values, "fsr_sharpness");
    const char *resolution = menu_option_value(values, "resolution");
    const char *ratio = "";
    int aim = menu_option_is(values, "mouse_aim", "1");
    char text[256];
    int i, j;

    set(context, "RECOMP_PRESENT_FILTER", filter);
    set(context, "RECOMP_PRESENT_FSR_SHARPNESS", sharpness);
    set(context, "RECOMP_PRESENT_VSYNC", menu_option_value(values, "vsync"));
    set(context, "RECOMP_GPU_FRAME_LIMIT", menu_option_value(values, "frame_limit"));
    set(context, "RECOMP_GPU_UPSCALE", strcmp(filter, "fsr1") == 0 ? "fsr1" : "catmull");
    set(context, "RECOMP_GPU_FSR_SHARPNESS", sharpness);
    set(context, "RECOMP_GPU_UPSCALE_MIP_BIAS", menu_option_value(values, "upscale_textures"));
    for (i = 0; i < 5; ++i)
        if (strcmp(resolution, ratios[i][0]) == 0)
            ratio = ratios[i][1];
    set(context, "RECOMP_GPU_SCALE", *ratio ? "native" : resolution);
    set(context, "RECOMP_GPU_SCALE_RATIO", ratio);

    for (i = 0; i < TABLE->control_count; ++i) {
        const MenuControl *control = &TABLE->controls[i];
        MenuKeyList keys, own;
        size_t used = 0;

        menu_keys_effective(values, i, &keys);
        menu_keys_default(i, &own);
        text[0] = '\0';
        if (!menu_keys_equal(&keys, &own)) {
            for (j = 0; j < keys.count; ++j)
                used += (size_t)snprintf(text + used, sizeof text - used, "%s%s", j ? ", " : "",
                                         TABLE->keys[keys.key[j]].name);
            if (keys.count == 0)
                snprintf(text, sizeof text, "none");
        }
        set_upper(set, context, "RECOMP_KEY_", control->name, text);
        if (control->pad != NULL)
            set_upper(set, context, "RECOMP_PAD_MAP_", control->name,
                      values->pad[i] == menu_pad_default(i) ? ""
                      : values->pad[i] == MENU_PAD_NONE ? "none"
                      : TABLE->pads[values->pad[i]].source);
    }
    for (i = 0; i < 2; ++i) {
        const MenuOption *option;
        snprintf(text, sizeof text, "pad_%s", sticks[i]);
        j = menu_option_index(text);
        option = &TABLE->options[j];
        set_upper(set, context, "RECOMP_PAD_MAP_", sticks[i],
                  values->option[j] == option->default_choice
                  ? "" : option->choices[values->option[j]].value);
    }

    set(context, "RECOMP_MKB", aim ? "1" : "0");
    set(context, "RECOMP_MKB_KEYS", aim ? "0" : "");
    set(context, "RECOMP_MKB_LOOK", aim ? "direct" : "");
    snprintf(text, sizeof text, "%.4g", 32.0 / atoi(menu_option_value(values, "mouse_speed")));
    set(context, "RECOMP_MKB_SENS", aim ? text : "");
    set(context, "RECOMP_MKB_INVERT_Y", aim ? menu_option_value(values, "mouse_invert_y") : "");
}

void menu_chord(const MenuValues *values, unsigned *hold, unsigned *press)
{
    if (menu_option_is(values, "menu_buttons", "back_start")) {
        *hold = XBOX_GAMEPAD_BACK;
        *press = XBOX_GAMEPAD_START;
    } else if (menu_option_is(values, "menu_buttons", "l3_r3")) {
        *hold = XBOX_GAMEPAD_LEFT_THUMB;
        *press = XBOX_GAMEPAD_RIGHT_THUMB;
    } else {
        *hold = XBOX_PAD_ANALOG(XBOX_BUTTON_WHITE);     /* RB */
        *press = XBOX_GAMEPAD_START;
    }
}
