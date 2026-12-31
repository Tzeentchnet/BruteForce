#include "menu/menu_model.h"

#include <stdio.h>
#include <string.h>

#define TABLE (&g_menu_table)
#define CAPTURE_MS 5000
/* A choice is saved and applied when the player stops at it, so stepping
 * through the resolutions does not render at each. */
#define SETTLE_MS 250

/* ---- rows ------------------------------------------------------------------ */

static const MenuAction s_game_actions[] = {
    MENU_ACTION_DEFAULTS, MENU_ACTION_RESTART, MENU_ACTION_QUIT
};

static int options_in_tab(int tab, int wanted, int *option)
{
    int count = 0, i;

    for (i = 0; i < TABLE->option_count; ++i) {
        if (TABLE->options[i].tab != tab)
            continue;
        if (count == wanted && option != NULL)
            *option = i;
        ++count;
    }
    return count;
}

int menu_list_count(int tab)
{
    if (tab == TABLE->bindings_tab)
        return TABLE->control_count;
    return (tab == TABLE->presets.tab) + options_in_tab(tab, -1, NULL);
}

int menu_row_count(int tab)
{
    return menu_list_count(tab) + (tab == TABLE->bindings_tab ? 1 : tab == TABLE->game_tab ? 3 : 0);
}

MenuRow menu_row(int tab, int row)
{
    MenuRow result = { MENU_ROW_OPTION, 0 };
    int options;

    if (tab == TABLE->bindings_tab) {
        result.kind = row < TABLE->control_count ? MENU_ROW_CONTROL : MENU_ROW_ACTION;
        result.index = row < TABLE->control_count ? row : MENU_ACTION_RESET_KEYS;
        return result;
    }
    if (tab == TABLE->presets.tab && row-- == 0) {
        result.kind = MENU_ROW_PRESET;
        return result;
    }
    options = options_in_tab(tab, row, &result.index);
    if (row >= options) {
        result.kind = MENU_ROW_ACTION;
        result.index = s_game_actions[row - options];
    }
    return result;
}

MenuRow menu_focused_row(const MenuModel *model)
{
    return menu_row(model->tab, model->focus[model->tab]);
}

const char *menu_action_label(MenuAction action)
{
    switch (action) {
    case MENU_ACTION_RESET_KEYS: return "Reset keys and buttons";
    case MENU_ACTION_DEFAULTS: return "Restore all defaults";
    case MENU_ACTION_RESTART: return "Restart game";
    case MENU_ACTION_QUIT: return "Quit game";
    default: return "";
    }
}

const char *menu_action_help(MenuAction action)
{
    switch (action) {
    case MENU_ACTION_RESET_KEYS:
        return "Gives every control its default keys and controller button.";
    case MENU_ACTION_DEFAULTS:
        return "Sets every option on every tab to its default, the keys and buttons too.";
    case MENU_ACTION_RESTART:
        return "Closes the game and starts it again, for the options that need it. Anything since "
               "your last save is lost.";
    case MENU_ACTION_QUIT:
        return "Closes the game. Anything since your last save is lost.";
    default:
        return "";
    }
}

/* ---- state ----------------------------------------------------------------- */

static void changed(MenuModel *model)
{
    ++model->revision;
}

static void set_note(MenuModel *model, const char *text)
{
    snprintf(model->note, sizeof model->note, "%s", text);
    changed(model);
}

static void values_changed(MenuModel *model, uint64_t now)
{
    model->changed = now ? now : 1;
    changed(model);
}

static void commit(MenuModel *model)
{
    int saved;

    if (!model->changed)
        return;
    model->changed = 0;
    /* A copy first: applying can change the window, which reports back. */
    {
        MenuValues before = model->applied;
        model->applied = model->values;
        model->host.apply(model->host.context, &before, &model->values);
    }
    if (!memcmp(&model->saved, &model->values, sizeof model->saved))
        return;
    saved = model->can_save &&
            model->host.save(model->host.context, &model->saved, &model->values);
    if (saved)
        model->saved = model->values;
    else
        set_note(model, "The settings file can't be written, so this lasts until the game closes.");
}

void menu_model_init(MenuModel *model, const MenuHost *host, const MenuValues *started)
{
    memset(model, 0, sizeof *model);
    model->host = *host;
    if (started != NULL)
        model->started = *started;
    else
        menu_values_defaults(&model->started);
    model->values = model->saved = model->applied = model->asked = model->started;
}

void menu_model_window(MenuModel *model, int fullscreen)
{
    int option = menu_option_index("window");
    int choice = fullscreen ? 1 : 0;

    /* What the window is, not a choice to save; a choice just made goes first. */
    if (model->changed || model->values.option[option] == choice)
        return;
    model->values.option[option] = model->saved.option[option] =
        model->applied.option[option] = choice;
    changed(model);
}

void menu_model_open(MenuModel *model, MenuDevice device, int fullscreen)
{
    MenuValues values;

    model->screen = MENU_LIST;
    model->device = device;
    model->note[0] = '\0';
    /* The launcher or RecompLauncher may have changed the file meanwhile. */
    model->can_save = model->host.load(model->host.context, &values);
    if (model->can_save) {
        MenuValues before = model->applied;
        int window = menu_option_index("window");
        values.option[window] = fullscreen ? 1 : 0;
        before.option[window] = values.option[window];
        model->values = model->saved = model->applied = values;
        model->host.apply(model->host.context, &before, &model->values);
    } else {
        set_note(model, "The settings file can't be read. Changes last until the game closes.");
    }
    menu_model_window(model, fullscreen);
    changed(model);
}

int menu_any_pending(const MenuModel *model)
{
    int i;

    for (i = 0; i < TABLE->option_count; ++i)
        if (menu_option_pending(&model->started, &model->values, i))
            return 1;
    return 0;
}

static void ask(MenuModel *model, MenuAction action)
{
    model->screen = MENU_ASK;
    model->ask = action;
    model->ask_focus = 0;
    changed(model);
}

static void close_menu(MenuModel *model)
{
    commit(model);
    if (menu_any_pending(model) && memcmp(&model->asked, &model->values, sizeof model->asked)) {
        model->asked = model->values;
        ask(model, MENU_ACTION_PENDING);
        return;
    }
    model->screen = MENU_CLOSED;
    changed(model);
}

void menu_model_answer(MenuModel *model, int answer)
{
    MenuAction action = model->ask;
    int i;

    if (model->screen != MENU_ASK)
        return;
    model->screen = MENU_LIST;
    changed(model);
    if (!answer) {
        if (action == MENU_ACTION_PENDING)
            model->screen = MENU_CLOSED;
        return;
    }
    switch (action) {
    case MENU_ACTION_RESET_KEYS:
        for (i = 0; i < TABLE->control_count; ++i) {
            menu_keys_default(i, &model->values.keys[i]);
            model->values.pad[i] = menu_pad_default(i);
        }
        values_changed(model, 0);
        set_note(model, "Every control has its default keys and button.");
        break;
    case MENU_ACTION_DEFAULTS:
        menu_values_defaults(&model->values);
        values_changed(model, 0);
        set_note(model, "Every option has its default.");
        break;
    default:
        commit(model);
        model->host.leave(model->host.context, action != MENU_ACTION_QUIT);
        break;
    }
}

/* ---- options --------------------------------------------------------------- */

static void step_option(MenuModel *model, int option, int by, int wrap, uint64_t now)
{
    const MenuOption *o = &TABLE->options[option];
    int choice = model->values.option[option] + by;

    if (menu_option_unused(&model->values, option) != NULL)
        return;
    if (wrap)
        choice = (choice + o->choice_count) % o->choice_count;
    if (choice < 0 || choice >= o->choice_count || choice == model->values.option[option])
        return;
    model->values.option[option] = choice;
    values_changed(model, now);
}

static const char *preset_unused(const MenuValues *values)
{
    return menu_option_unused(values, TABLE->presets.option[0]);
}

/* The presets are the first choices. After them comes the player's own mix,
 * which stays there to go back to once a preset has replaced it. */
static void step_preset(MenuModel *model, int by, int wrap, uint64_t now)
{
    const MenuPresets *all = &TABLE->presets;
    int current = menu_preset(&model->values), choice = current + by, count, i;

    if (preset_unused(&model->values) != NULL)
        return;
    if (current == all->count) {
        for (i = 0; i < MENU_PRESET_OPTIONS; ++i)
            model->own[i] = model->values.option[all->option[i]];
        model->has_own = 1;
    }
    count = all->count + model->has_own;
    if (wrap)
        choice = (choice + count) % count;
    if (choice < 0 || choice >= count || choice == current)
        return;
    for (i = 0; i < MENU_PRESET_OPTIONS; ++i)
        model->values.option[all->option[i]] =
            choice == all->count ? model->own[i] : all->presets[choice].choice[i];
    values_changed(model, now);
}

MenuChoiceRow menu_choice_row(const MenuModel *model, MenuRow row)
{
    MenuChoiceRow result = { 0 };

    if (row.kind == MENU_ROW_PRESET) {
        const MenuPresets *all = &TABLE->presets;
        int current = menu_preset(&model->values);
        result.label = all->label;
        result.value = current == all->count ? all->custom : all->presets[current].label;
        result.unused = preset_unused(&model->values);
        result.left = current > 0;
        result.right = current + 1 < all->count + model->has_own;
    } else {
        const MenuOption *o = &TABLE->options[row.index];
        int choice = model->values.option[row.index];
        result.label = o->label;
        result.value = o->choices[choice].label;
        result.unused = menu_option_unused(&model->values, row.index);
        result.left = choice > 0;
        result.right = choice + 1 < o->choice_count;
        result.pending = menu_option_pending(&model->started, &model->values, row.index);
    }
    return result;
}

int menu_row_is_default(const MenuModel *model)
{
    MenuRow row = menu_focused_row(model);
    MenuKeyList own;

    if (row.kind == MENU_ROW_PRESET)
        return menu_preset(&model->values) == TABLE->presets.default_preset;

    if (row.kind == MENU_ROW_OPTION)
        return model->values.option[row.index] == TABLE->options[row.index].default_choice;
    if (row.kind != MENU_ROW_CONTROL)
        return 1;
    if (model->column)
        return model->values.pad[row.index] == menu_pad_default(row.index);
    menu_keys_default(row.index, &own);
    return menu_keys_equal(&model->values.keys[row.index], &own);
}

static void name_control(char *text, size_t size, int control, int column, const MenuValues *values)
{
    MenuKeyList keys;

    if (column) {
        snprintf(text, size, "%s", values->pad[control] == MENU_PAD_NONE
                 ? "no button" : TABLE->pads[values->pad[control]].name);
        return;
    }
    menu_keys_effective(values, control, &keys);
    menu_keys_text(&keys, ", ", text, size);
    if (!text[0])
        snprintf(text, size, "no key");
}

/* Says what the control has now and which other controls that changed. */
static void note_binding(MenuModel *model, const MenuValues *before, int control)
{
    char text[200], keys[100];
    size_t used;
    int i;

    name_control(keys, sizeof keys, control, model->column, &model->values);
    used = (size_t)snprintf(text, sizeof text, "%s: %s.", TABLE->controls[control].label, keys);
    for (i = 0; i < TABLE->control_count && used < sizeof text; ++i) {
        if (i == control || (model->column ? before->pad[i] == model->values.pad[i]
                             : menu_keys_equal(&before->keys[i], &model->values.keys[i])))
            continue;
        name_control(keys, sizeof keys, i, model->column, &model->values);
        used += (size_t)snprintf(text + used, sizeof text - used, " %s now has %s.",
                                 TABLE->controls[i].label, keys);
    }
    set_note(model, text);
}

static void reset_row(MenuModel *model, uint64_t now)
{
    MenuRow row = menu_focused_row(model);
    MenuValues before = model->values;
    int clear = menu_row_is_default(model);

    if (row.kind == MENU_ROW_PRESET) {
        step_preset(model, TABLE->presets.default_preset - menu_preset(&model->values), 0, now);
        return;
    }
    if (row.kind == MENU_ROW_OPTION) {
        if (!clear && menu_option_unused(&model->values, row.index) == NULL) {
            model->values.option[row.index] = TABLE->options[row.index].default_choice;
            values_changed(model, now);
        }
        return;
    }
    if (row.kind != MENU_ROW_CONTROL)
        return;
    /* A second time leaves the control without a key or button. */
    if (model->column) {
        if (TABLE->controls[row.index].pad == NULL)
            return;
        menu_pad_assign(&model->values, row.index,
                        clear ? MENU_PAD_NONE : menu_pad_default(row.index));
    } else {
        MenuKeyList keys = { 0 };
        if (!clear)
            menu_keys_default(row.index, &keys);
        menu_keys_assign(&model->values, row.index, &keys);
    }
    values_changed(model, now);
    note_binding(model, &before, row.index);
}

/* ---- binding a key or button ----------------------------------------------- */

static void start_capture(MenuModel *model, int add, uint64_t now)
{
    MenuRow row = menu_focused_row(model);

    if (model->column && TABLE->controls[row.index].pad == NULL) {
        set_note(model, "A controller's sticks are set whole: Move with and Look with, on the "
                        "Controls tab.");
        return;
    }
    if (add && !model->column) {
        MenuKeyList keys;
        menu_keys_effective(&model->values, row.index, &keys);
        if (keys.count >= MENU_KEYS_PER_CONTROL) {
            set_note(model, "A control has at most four keys.");
            return;
        }
    }
    model->screen = MENU_CAPTURE;
    model->capture_add = add && !model->column;
    model->capture_ready = 0;
    model->capture_until = now + CAPTURE_MS;
    model->note[0] = '\0';
    changed(model);
}

static void end_capture(MenuModel *model)
{
    model->screen = MENU_LIST;
    changed(model);
}

void menu_model_capture_key(MenuModel *model, int vk, uint64_t now)
{
    MenuRow row = menu_focused_row(model);
    MenuValues before = model->values;
    MenuKeyList keys = { 0 };
    int key = menu_key_from_vk(vk), i;

    if (model->screen != MENU_CAPTURE)
        return;
    if (vk == 0x1B) {                       /* Escape opens the menu, always */
        end_capture(model);
        return;
    }
    if (model->column)                      /* it waits for the controller */
        return;
    if (key < 0) {
        set_note(model, "The game can't read that key.");
        return;
    }
    if (model->capture_add)
        menu_keys_effective(&model->values, row.index, &keys);
    for (i = 0; i < keys.count; ++i)
        if (keys.key[i] == key)
            break;
    if (i == keys.count && keys.count < MENU_KEYS_PER_CONTROL)
        keys.key[keys.count++] = key;
    menu_keys_assign(&model->values, row.index, &keys);
    end_capture(model);
    values_changed(model, now);
    note_binding(model, &before, row.index);
}

void menu_model_capture_released(MenuModel *model)
{
    model->capture_ready = 1;
}

void menu_model_capture_pad(MenuModel *model, int pad, uint64_t now)
{
    MenuRow row = menu_focused_row(model);
    MenuValues before = model->values;

    /* The button that began the capture is still held at first. */
    if (model->screen != MENU_CAPTURE || !model->capture_ready)
        return;
    if (model->column) {
        menu_pad_assign(&model->values, row.index, pad);
        values_changed(model, now);
        end_capture(model);
        note_binding(model, &before, row.index);
    } else {
        /* It waits for a key, which a handheld may not have: any button ends it. */
        end_capture(model);
    }
}

int menu_capture_seconds(const MenuModel *model, uint64_t now)
{
    return now >= model->capture_until ? 0 : (int)((model->capture_until - now + 999) / 1000);
}

/* ---- input ----------------------------------------------------------------- */

void menu_model_select_tab(MenuModel *model, int tab)
{
    if (model->screen != MENU_LIST || tab < 0 || tab >= TABLE->tab_count || tab == model->tab)
        return;
    model->tab = tab;
    model->note[0] = '\0';
    changed(model);
}

void menu_model_focus_row(MenuModel *model, int row, int column)
{
    if (model->screen != MENU_LIST || row < 0 || row >= menu_row_count(model->tab) ||
        (model->focus[model->tab] == row && model->column == column))
        return;
    model->focus[model->tab] = row;
    model->column = column;
    model->note[0] = '\0';
    changed(model);
}

static void list_input(MenuModel *model, MenuInput input, uint64_t now)
{
    MenuRow row = menu_focused_row(model);
    int rows = menu_row_count(model->tab), focus = model->focus[model->tab];
    int list = menu_list_count(model->tab), next;

    switch (input) {
    case MENU_INPUT_UP:                     /* the actions are side by side: one step */
        next = focus > list ? list : focus;
        next = next > 0 ? next - 1 : list < rows ? list : rows - 1;
        menu_model_focus_row(model, next, model->column);
        return;
    case MENU_INPUT_DOWN:
        next = focus < list && focus + 1 < rows ? focus + 1 : 0;
        menu_model_focus_row(model, next, model->column);
        return;
    case MENU_INPUT_TAB_PREV:
        menu_model_select_tab(model, (model->tab + TABLE->tab_count - 1) % TABLE->tab_count);
        return;
    case MENU_INPUT_TAB_NEXT:
        menu_model_select_tab(model, (model->tab + 1) % TABLE->tab_count);
        return;
    case MENU_INPUT_BACK:
    case MENU_INPUT_CLOSE:
        close_menu(model);
        return;
    case MENU_INPUT_RESET:
        reset_row(model, now);
        return;
    default:
        break;
    }
    if (row.kind == MENU_ROW_PRESET) {
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT)
            step_preset(model, input == MENU_INPUT_LEFT ? -1 : 1, 0, now);
        else if (input == MENU_INPUT_ACCEPT)
            step_preset(model, 1, 1, now);
    } else if (row.kind == MENU_ROW_OPTION) {
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT)
            step_option(model, row.index, input == MENU_INPUT_LEFT ? -1 : 1, 0, now);
        else if (input == MENU_INPUT_ACCEPT)
            step_option(model, row.index, 1, 1, now);
    } else if (row.kind == MENU_ROW_CONTROL) {
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT)
            menu_model_focus_row(model, focus, input == MENU_INPUT_RIGHT);
        else if (input == MENU_INPUT_ACCEPT || (input == MENU_INPUT_ADD && !model->column))
            start_capture(model, input == MENU_INPUT_ADD, now);
    } else if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT) {
        next = focus + (input == MENU_INPUT_LEFT ? -1 : 1);
        if (next >= list)
            menu_model_focus_row(model, next, model->column);
    } else if (input == MENU_INPUT_ACCEPT) {
        ask(model, (MenuAction)row.index);
    }
}

void menu_model_input(MenuModel *model, MenuInput input, MenuDevice device, uint64_t now)
{
    if (input == MENU_INPUT_NONE || model->screen == MENU_CLOSED)
        return;
    if (model->device != device) {
        model->device = device;
        changed(model);
    }
    if (model->screen == MENU_LIST) {
        list_input(model, input, now);
    } else if (model->screen == MENU_ASK) {
        if (input == MENU_INPUT_LEFT || input == MENU_INPUT_RIGHT ||
            input == MENU_INPUT_UP || input == MENU_INPUT_DOWN) {
            model->ask_focus = input == MENU_INPUT_RIGHT || input == MENU_INPUT_DOWN;
            changed(model);
        } else if (input == MENU_INPUT_ACCEPT) {
            menu_model_answer(model, model->ask_focus);
        } else if (input == MENU_INPUT_BACK || input == MENU_INPUT_CLOSE) {
            menu_model_answer(model, 0);
        }
    }
}

void menu_model_tick(MenuModel *model, uint64_t now)
{
    if (model->changed && now - model->changed >= SETTLE_MS)
        commit(model);
    if (model->screen == MENU_CAPTURE) {
        static int shown;
        int seconds = menu_capture_seconds(model, now);
        if (seconds == 0)
            end_capture(model);
        else if (seconds != shown)
            changed(model);
        shown = seconds;
    }
}

/* ---- text ------------------------------------------------------------------ */

static int in_presets(int option)
{
    int i;

    for (i = 0; i < MENU_PRESET_OPTIONS; ++i)
        if (TABLE->presets.option[i] == option)
            return 1;
    return 0;
}

/* The options that wait for a restart, as "A, B and C". Returns how many. */
static int name_pending(const MenuModel *model, int presets_only, char *text, size_t size)
{
    size_t used = 0;
    int i, count = 0, left;

    text[0] = '\0';
    for (i = 0; i < TABLE->option_count; ++i)
        count += (!presets_only || in_presets(i)) &&
                 menu_option_pending(&model->started, &model->values, i);
    left = count;
    for (i = 0; i < TABLE->option_count && used < size; ++i) {
        if ((presets_only && !in_presets(i)) ||
            !menu_option_pending(&model->started, &model->values, i))
            continue;
        --left;
        used += (size_t)snprintf(text + used, size - used, "%s%s", TABLE->options[i].label,
                                 left > 1 ? ", " : left == 1 ? " and " : "");
    }
    return count;
}

void menu_ask_text(const MenuModel *model, const char **title, char *text, size_t size,
                   const char *answers[2])
{
    size_t used;

    answers[0] = "Cancel";
    switch (model->ask) {
    case MENU_ACTION_RESET_KEYS:
        *title = "Reset keys and buttons?";
        snprintf(text, size, "Every control gets its default keys and controller button.");
        answers[1] = "Reset";
        return;
    case MENU_ACTION_DEFAULTS:
        *title = "Restore all defaults?";
        snprintf(text, size, "Every option on every tab gets its default, the keys and buttons too.");
        answers[1] = "Restore";
        return;
    case MENU_ACTION_RESTART:
        *title = "Restart the game?";
        snprintf(text, size, "Anything since your last save is lost.");
        answers[1] = "Restart";
        return;
    case MENU_ACTION_QUIT:
        *title = "Quit the game?";
        snprintf(text, size, "Anything since your last save is lost.");
        answers[1] = "Quit";
        return;
    default:
        break;
    }
    *title = "Restart to apply?";
    answers[0] = "Keep playing";
    answers[1] = "Restart now";
    name_pending(model, 0, text, size);
    used = strlen(text);
    if (used < size)
        snprintf(text + used, size - used, " will change when the game next starts. If you restart "
                 "now, anything since your last save is lost.");
}

void menu_status_text(const MenuModel *model, char *text, size_t size, int *warn)
{
    MenuRow row = menu_focused_row(model);
    const char *reason;

    text[0] = '\0';
    *warn = 0;
    if (model->note[0]) {
        snprintf(text, size, "%s", model->note);
        return;
    }
    *warn = 1;
    if (row.kind == MENU_ROW_PRESET) {
        char names[120];
        int count = name_pending(model, 1, names, sizeof names);
        reason = preset_unused(&model->values);
        if (reason != NULL)
            snprintf(text, size, "%s", reason);
        else if (count)
            snprintf(text, size, "%s change%s when the game restarts.", names, count == 1 ? "s" : "");
        return;
    }
    if (row.kind != MENU_ROW_OPTION)
        return;
    reason = menu_option_unused(&model->values, row.index);
    if (reason != NULL)
        snprintf(text, size, "%s", reason);
    else if (menu_option_pending(&model->started, &model->values, row.index))
        snprintf(text, size, "Changes when the game restarts.");
    else if (TABLE->options[row.index].restart) {
        *warn = 0;
        snprintf(text, size, "A change needs a restart.");
    } else if (TABLE->options[row.index].restart_value != NULL &&
               menu_option_is(&model->started, TABLE->options[row.index].key,
                              TABLE->options[row.index].restart_value)) {
        *warn = 0;
        snprintf(text, size, "A change needs a restart.");
    }
}
