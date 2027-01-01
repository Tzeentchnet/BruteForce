#include "menu/menu_apply.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gpu/frame_limit.h"
#include "gpu/render_scale.h"
#include "gpu/vulkan_present.h"
#include "input/keyboard.h"
#include "input/mkb_input.h"
#include "input/pad_remap.h"
#include "input/xinput_xbox.h"
#include "video/gpu_present.h"
#include "video/video_player.h"

enum { PART_PRESENT = 1, PART_SCALE = 2, PART_KEYS = 4, PART_PADS = 8, PART_MOUSE = 16 };

static int part_of(const char *name)
{
    static const struct { const char *prefix; int part; } parts[] = {
        { "RECOMP_GPU_SCALE", PART_SCALE }, { "RECOMP_KEY_", PART_KEYS },
        { "RECOMP_PAD_MAP_", PART_PADS }, { "RECOMP_MKB", PART_MOUSE },
    };
    int i;

    for (i = 0; i < 4; ++i)
        if (strncmp(name, parts[i].prefix, strlen(parts[i].prefix)) == 0)
            return parts[i].part;
    return PART_PRESENT;
}

static void set_variable(void *context, const char *name, const char *value)
{
    const char *current = getenv(name);

    if (strcmp(current != NULL ? current : "", value) != 0 && _putenv_s(name, value) == 0)
        *(int *)context |= part_of(name);
}

void menu_apply(const MenuValues *before, const MenuValues *after)
{
    unsigned hold, press;
    int changed = 0;

    menu_environment(after, set_variable, &changed);
    if (changed & PART_KEYS)
        xbox_InputKeyboardReload();
    if (changed & PART_PADS)
        xbox_InputPadRemapReload();
    if (changed & PART_MOUSE)
        mkb_set_enabled(menu_option_is(after, "mouse_aim", "1"));
    if (changed & PART_SCALE)
        gpu_scale_request(getenv("RECOMP_GPU_SCALE"), getenv("RECOMP_GPU_SCALE_RATIO"));
    if (changed & PART_PRESENT) {
        gpu_present_set_options(getenv("RECOMP_PRESENT_VSYNC"), getenv("RECOMP_PRESENT_FILTER"),
                                getenv("RECOMP_PRESENT_FSR_SHARPNESS"));
        gpu_scale_request_upscale(getenv("RECOMP_GPU_UPSCALE"), getenv("RECOMP_GPU_FSR_SHARPNESS"));
        gpu_scale_request_mip_bias(getenv("RECOMP_GPU_UPSCALE_MIP_BIAS"));
        gpu_frame_limit_request(getenv("RECOMP_GPU_FRAME_LIMIT"));
        bruteforce_vulkan_present_reload_options();
    }
    menu_chord(after, &hold, &press);
    xbox_InputReserveChord(hold, press);
    /* The window last: its messages come back to the menu. */
    if (!menu_option_is(before, "window_scale", menu_option_value(after, "window_scale")))
        xbox_FramebufferWindowSetScale(atoi(menu_option_value(after, "window_scale")));
    if (!menu_option_is(before, "window", menu_option_value(after, "window")))
        xbox_FramebufferWindowSetFullscreen(menu_option_is(after, "window", "fullscreen"));
}
