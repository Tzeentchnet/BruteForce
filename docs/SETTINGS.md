# Brute Force settings

Every option of the game, what it does and how to change it. To set the game up,
start with the [project README](../README.md) or the
[user guide](USER_GUIDE.md#manual-setup).

The pictures show the default settings. Those of the game's menu are drawn by
the menu itself on a plain background; in the game, you see the game behind it.

## Where to change them

You can change the options in three places, and all three use the same
`settings.json` in the [data folder](USER_GUIDE.md#data-folder):

- **In the game:** press Escape, or hold RB and press Start on a controller
  ([below](#options-menu-in-the-game)).
- **On the game's page in RecompLauncher.**
- **In the [launcher window](#launcher-window).** It saves on Save or Play, and
  reads the file again when the game closes.

Names, explanations, choices and defaults are the same everywhere, because all
three come from one table, [`options.json`](../src/menu/options.json). Only
**Build configuration** is the launcher window's alone. An option that has no
effect with your other choices is greyed out, and its text says why.

## Options menu in the game

Escape opens and closes the menu. On a controller, hold RB and press Start;
**Options menu buttons** changes that to Back + Start or to both stick clicks.
RB is also the game's White button (special ability), so the game sees it when
you hold it first. It does not see the Start press.

| | Controller | Keyboard |
| --- | --- | --- |
| Move | D-pad or left stick | Arrows or W, A, S, D |
| Change a value | Left and right, or A | Left and right, or Enter |
| Reach the buttons below the options | Down from the last option, or up from the first | The same |
| Switch tabs | LB and RB | Q and E, or Tab |
| Put back the default | Y | Delete |
| Add another key to a control | X | Insert |
| Close | B, or Start | Escape |

A mouse or a touch screen works too: click or tap a tab, a value's arrows, or
the buttons named along the bottom. Turn the mouse wheel or drag the scroll bar
to move through a list that is longer than the window. The bottom of the menu
explains the option you are on and gives its default.

**The game does not pause.** It keeps running behind the menu, but gets no
keyboard, mouse or controller input until the menu is closed and the buttons
are released. Pause the game first if you are in a fight.

Changes are saved as you make them. The window, resolution, upscaling, VSync, frame rate
limit and control options apply at once. Those that need a restart are marked **after
restart**, and closing the menu asks whether to restart now.

![The question on closing the menu after changing the language: Keep playing or Restart now](images/ui/menu-restart.png)

**Restore all defaults**, **Restart game** and **Quit game** are buttons below
the options on the Game tab, always in view. Left and right move between them,
and each asks first. Restarting and quitting lose anything since your last save,
as closing the window does. **Reset keys and buttons** is in the same place on
the Keys & buttons tab.

The text grows with the window. On a 7-inch 1280 x 800 handheld it is about
3 mm high.

The menu exists only when one of the launchers starts the game, because they
name the settings file (`BRUTEFORCE_SETTINGS`). `build.py run` and `bench.py`
have no menu. If the file can't be read or written, the menu says so and your
changes last until the game closes.

## Game

![The Game tab of the game's menu](images/ui/menu-game.png)

| Option | Default | Applies | What it does |
| --- | --- | --- | --- |
| Graphics preset | High | As its options do | Sets Resolution, Upscaling and Texture filtering together; see below. |
| Resolution | 4K | At once; to or from 480p after a restart | How finely the game draws. |
| Upscaling | Smooth | At once | How a picture smaller than the window is enlarged. |
| FSR 1 sharpness | High | At once | Used only with FSR 1. |
| Sharper textures | Off | At once | Uses finer texture levels while the picture is enlarged; see below. |
| Texture filtering | Mipmaps | After a restart | Off, mipmaps, or mipmaps with 8x anisotropic filtering. |
| VSync | On | At once | Prevents tearing. It does not change the game's frame rate. |
| Frame rate limit | Off | At once | Draws no more frames than your screen can show, to save a handheld's battery; see below. |
| Window mode | Window | At once | A window or borderless fullscreen. F11 and Alt+Enter also switch, without saving. |
| Window size | 2x | At once | 1x to 3x the console's 640 x 480. It shrinks to fit the desktop. |
| Renderer | Direct3D 11 | After a restart | Direct3D 11, [Vulkan](#vulkan-in-the-launchers) or the CPU reference. |
| Language | English | After a restart | Text, menus and speech: English, Español, Français, Deutsch or Italiano, the five languages on the supported disc. |
| Sound | On | After a restart | Music, speech, effects and cutscene sound. |

**Graphics preset.** A preset sets three options at once:

| Preset | Resolution | Upscaling | Texture filtering | For |
| --- | --- | --- | --- | --- |
| Low | Performance (50%) | FSR 1 | Mipmaps | Slow graphics chips |
| Medium | Match the window | Smooth | Mipmaps | A picture as fine as the window shows |
| High (default) | 4K | Smooth | Mipmaps | Smoother edges on a smaller screen |
| Ultra | 4K | Smooth | Mipmaps + 8x anisotropic | Sharper floors and walls at an angle |

With any other mix the preset shows **Custom**. In the game's menu, your own mix
stays one step after Ultra while the game runs, so trying a preset doesn't lose
it. A preset isn't saved by name: the settings file has only the three options.
On a 4K screen, Medium and High look the same in fullscreen. How much faster the
lower presets are depends on the graphics chip; on the two that were measured,
the processor was the limit at every resolution
([FINDINGS](FINDINGS.md#four-render-sizes-in-one-launch-rtx-5070)).

The picture is always 4:3. The game reads only the console's 60 Hz video
setting, so there is no widescreen option (see
[the video flags](USER_GUIDE.md#video-and-language-variables)).

**Resolution.** The numbered choices are 4:3 picture heights: 4K is a 2880x2160
picture inside a 3840x2160 output. **Match the window** follows the window's
size. **Ultra Quality**, **Quality**, **Balanced** and **Performance** follow it
too, but draw 77%, 67%, 59% and 50% of its height (never below 480 lines) and
enlarge the result with the **Upscaling** choice. They are made for FSR 1, whose
intended range is up to 2x. On the two graphics chips measured they were not
faster, because the processor was the limit. A picture taller than the
output is averaged down to fit, which smooths edges; there is no MSAA or FXAA.
480p is the console's own size and takes another path through the renderer, so
changing to or from it needs a restart. If your graphics card refuses a new
size, the game keeps the old one and the log says so.

**Upscaling.** **Smooth** uses linear filtering in the presenter and Catmull-Rom
in the scaled GPU final pass. **Sharp pixels** uses point filtering, which
applies only at 480p and to the CPU renderer; the scaled GPU pass keeps
Catmull-Rom. **FSR 1** (experimental) uses AMD FidelityFX Super Resolution 1 in
both places. It helps only when the resolution is below the window's: with
Ultra Quality, Quality, Balanced or Performance, with 720p or 1080p on a 1440p or 4K display,
at 480p, or with the CPU renderer. At 4K on a smaller display it does nothing.

FSR 1 is the only version of FSR in the game. These four **Resolution** choices are its
quality modes. They work with Direct3D 11 and Vulkan:

| Mode | Drawn at | Enlarged by |
| --- | --- | --- |
| Ultra Quality | 77% of the window's height | 1.3x |
| Quality | 67% | 1.5x |
| Balanced | 59% | 1.7x |
| Performance | 50% | 2x |

FSR 3.1 and FSR 4, with its "Lite" model for handhelds, are planned for Vulkan only
and aren't in the game yet
([plan](NEXTSTEPS.md#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30)).

**Sharper textures** (experimental) picks the texture levels that a picture at the
window's size would use, so enlarged floors and walls lose less detail. It works
with any Upscaling choice, but only while the resolution is below the window's and
**Texture filtering** is on. Fine textures may shimmer when the view moves. Nobody
has judged that in play yet, so it is off by default. It sets
`RECOMP_GPU_UPSCALE_MIP_BIAS` ([details](RENDERING.md#the-fsr-1-path-against-amds-conditions)).

**Frame rate limit** set to **Screen's refresh rate** makes the game wait until your
screen is ready for another frame. Without it the game draws as many frames as it can, and your
screen never shows the extra ones. Keep VSync on with it. Things to know:

- It follows the screen that the window is on, such as 60, 120 or 144 Hz. If you choose a lower
  refresh rate in Windows or in your handheld's own menu, the game should follow within a second.
- While the game runs slower than the screen, the limit itself does nothing.
- The game also sleeps while it waits for the renderer, and no longer keeps a processor core busy with
  asking whether it is done. In one session on a desktop computer that took 4 to 5 W off the processor. Where the
  game could not reach the screen's rate, it drew about 3% fewer frames.
- The controls can react a little later, by less than one refresh, because the newest
  frame is no longer drawn at the last moment.
- It works with Direct3D 11 and Vulkan, not with the CPU renderer. It sets
  `RECOMP_GPU_FRAME_LIMIT`.

It is new. In one session on a desktop computer with a 144 Hz screen it took about 7 of 72 W off the graphics
card. What it saves on a handheld has not been measured ([details](FINDINGS.md#2026-12-31-a-frame-rate-limit-at-the-screens-refresh-rate)).

With Windows display scaling above 100% (for example 150% on a 1440p
display), the game is DPI aware (framework patch 0060). Fullscreen uses the
display's real pixels instead of a scaled-down desktop that Windows then
stretches. The window size is multiplied by the scaling, so the
window looks as large as before, now drawn at full resolution. The log's
`[FBWIN] DPI awareness` line gives the window's DPI and size.
`RECOMP_DPI_AWARE=0` restores the old, stretched behaviour. This was checked
in retail play on one 1440p display at 150%. The variables are described under
[D3D11, Vulkan, and benchmark diagnostics](USER_GUIDE.md#d3d11-vulkan-and-benchmark-diagnostics).
If the D3D11 presenter falls back to GDI, its filtering and VSync settings
do not apply.

**Language.** The game keeps a language-specific cache of its voice banks and
formats it again on the first start after a change. Spanish has been run into
the tutorial; French, German and Italian use the same path but have not been run
(see [FINDINGS](FINDINGS.md#2026-12-11-console-language-selection)).

## Controls

![The Controls tab of the game's menu](images/ui/menu-controls.png)

| Option | Default | Applies | What it does |
| --- | --- | --- | --- |
| Options menu buttons | RB + Start | At once | The controller buttons that open the menu. |
| Move with, Look with | Left stick, Right stick | At once | Which of your sticks works as each of the game's. |
| Mouse aim | Off | At once | The mouse looks and aims. |
| Mouse speed | 8 | At once | 1 (slowest) to 10 (fastest). |
| Invert mouse up/down | Off | At once | |

The keyboard, mouse and a controller all play as player 1, together.

**Mouse aim** turns the camera and aims by as much as the mouse moves: there is
no top speed, and a slow movement is not lost. **Mouse speed** scales a turn of
0.05° per mouse count from a third (1) to eight times (10); the default, 8, is
four times, 0.2° per count, so 450 counts (about ½ inch at 800 DPI) turn 90°.
Speed 4 felt slow with a real mouse, and 8 natural. A controller's right stick
still turns at the game's own speeds alongside the mouse. While the game window
is in front the pointer is hidden and held inside the window's picture area; F9
releases it and captures it again, and it is released whenever another window is
in front or the options menu is open. Movement made while released is ignored. A
zoomed weapon slows the stick but, as far as the code shows, not the mouse.

With mouse aim on, the left mouse button also fires (right trigger) and the
right button zooms (right stick click), and the Keys & buttons tab shows them
there. Each gets its button only while its keys are the defaults (3 for fire,
Ctrl for zoom) and no other control has that button: change those keys, or give
the button to another control, and your choice is used instead. With mouse aim
off, the buttons are not bound.

## Keys & buttons

![The first twelve controls on the Keys & buttons tab of the game's menu](images/ui/menu-keys-1.png)

![The other twelve controls](images/ui/menu-keys-2.png)

This tab sets the keys and the controller button for each Xbox control. It also
says what each control does in the game's default controller layout, as the
controller page of the game's manual gives it: the right trigger fires, the
left trigger uses the inventory item, A jumps, and so on. The "squad" parts are
squad commands: hold the D-pad toward squad members to select them, then press
A, B, X or Y. These descriptions are taken from the manual and have not been
checked control by control in the game. RecompLauncher's Keyboard and mouse and
Controller lists name each control the same way, for example "Right trigger:
Fire".

- **In the game's menu,** choose a row's key or button and press A or Enter,
  then press the new one within five seconds. X or Insert adds a key instead of
  replacing it. Y or Delete puts the default back, and again leaves the control
  without one. A button that another control had trades places with yours.

  ![The box that waits for a key, over the Keys & buttons tab](images/ui/menu-change-key.png)

- **In the launcher window,** **Change...** opens a box that takes the keys. The
  Controller column has a list of buttons, and **Reset controls** puts back the
  tab's defaults. The table scrolls, and the line under it counts the controls
  out of view.

A control takes up to four keys or mouse buttons. A key given to one control is
taken off any other that had it. Escape opens the menu and can't be bound; a
settings file that binds it gets a line in the log. A key name the game cannot
read, such as the mouse wheel, is also listed at the top of the log and skipped.
Black and White default to the left and right shoulder buttons.

A retail run confirmed the keyboard bindings reach the game; controller
remapping has been checked only by the synthetic fixture, not with a controller
attached.

## Advanced

![The Advanced tab of the game's menu](images/ui/menu-advanced.png)

These options are for testing and comparison, and all of them need a restart.
RecompLauncher shows them with its advanced options.

| Option | Default | What it does |
| --- | --- | --- |
| Sound processor | Simple | Simple mixes the sound directly. Accurate runs the Xbox's own sound programs and is experimental. |
| Shader cache | On | Keeps compiled shaders between sessions. Direct3D 11 only. |
| Near-plane clipping | HUD-safe | What is drawn at the very front of the view; see below. |
| Window clipping | Off | Applies the clipping rectangles the game sets ([details](USER_GUIDE.md#experimental-window-clipping)). |
| Vertex programs | Graphics card | CPU is slower. |
| Texture decoding | Graphics card | CPU is slower. Direct3D 11 only. |
| Visibility reports | Asynchronous | Synchronous makes the game wait for the graphics card each time. |
| Shared GPU presentation | Off | Shows the picture without a copy through main memory. Always on above 480p. Direct3D 11 only. |
| Depth texture aliases | Off | Experimental. Direct3D 11 at 480p only. |
| Depth/stencil aliases | Off | Experimental; also turns on depth texture aliases. Direct3D 11 at 480p only. |
| Build configuration | Release | Launcher window only. Choose the one that matches the most recent build. |

**Near-plane clipping: HUD-safe** uses the screen-zero near plane for ordinary
and alpha-blended programmable UI draws, but keeps zero-depth additive draws
behind a small positive plane. Positive-depth additive geometry is unaffected.
**Legacy** and **Screen-zero** remain available for comparison; the latter can
increase bloom. HUD-safe and Screen-zero cannot be combined with
`RECOMP_CLIP_NEAR_Z=0`, which stops the launch with an error. Their
original-hardware fidelity still needs retail and reference validation.

**Depth/stencil aliases** is an experimental diagnostic for the reported
excessive bloom, not a confirmed fix. It markedly darkened one stationary
gameplay view even with shared presentation off; whether that brightness is
correct remains unknown. The shadows of characters and the blur of the zoom
need neither this option nor **Depth texture aliases**. The user also observed the HUD and excessive glow
disappearing together in the live window. To isolate its effect, leave shared
GPU presentation and the other options unchanged. At another resolution than
480p both aliases are saved but not sent to the game; older launchers refused
to start instead.

## Launcher window

The same options in the launcher window, with their explanations. Its Restore
defaults and Save settings buttons are the same on every tab.

![The Game tab of the launcher window](images/ui/launcher-game.png)

![The Controls tab of the launcher window](images/ui/launcher-controls.png)

![The Keys & buttons tab of the launcher window](images/ui/launcher-keys.png)

![The Advanced tab of the launcher window](images/ui/launcher-advanced.png)

## Vulkan in the launchers

**Vulkan** is a supported renderer beside Direct3D 11, which stays the default. It needs
a graphics driver with Vulkan 1.3; the build supplies everything else. The launcher sets
`RECOMP_GPU=vulkan` with native Vulkan presentation
(`RECOMP_VULKAN_PRESENT=1`, also the game's own default). Resolution, vertex programs, visibility reports,
texture filtering, upscaling, VSync, the frame rate limit, the window options and the options menu
work as on Direct3D 11. These options are disabled for Vulkan, with the reason
shown beside them, and are sent as off:

| Option | Why it is off on Vulkan |
| --- | --- |
| Texture decoding | Vulkan decodes textures on the CPU. |
| Shader cache | Vulkan's shaders are compiled when the game is built. |
| Shared GPU presentation | Vulkan presents its own frames. |
| Depth texture and depth/stencil aliases | Direct3D 11 only while experimental. |

Your saved choices for those options are kept for when you switch back to
Direct3D 11. If Vulkan cannot start, the game stops before it runs, so its
options menu can't be reached; it never falls back to another renderer. The
launcher window then shows the stage and reason from the game's log, and
`--play` prints them and returns exit code 122. Choose Direct3D 11 in the
launcher to play without Vulkan. The user guide has the
[requirements and what to try](USER_GUIDE.md#vulkan-renderer) when it doesn't start, and
[STATUS](STATUS.md) says where it has been tried.

## What the launchers send to the game

The chosen values override the corresponding environment variables for the
launched process only; unrelated environment variables are inherited. The menu
sets the same variables in the running game before each part reads them again.

- **Controls:** only the controls you change, as `RECOMP_KEY_<CONTROL>`
  (keyboard, xboxrecomp #405) and `RECOMP_PAD_MAP_<CONTROL>` (controller,
  framework patch 0055). Any of these variables already set is replaced.
- **Mouse aim:** `RECOMP_MKB=1` with `RECOMP_MKB_KEYS=0` (the bindings keep the
  keys and buttons), `RECOMP_MKB_LOOK=direct` (the movement goes to the game's
  look code instead of the right stick), `RECOMP_MKB_SENS` (the speed: 32
  divided by the stored value, from 0.333 to 8, default 4) and
  `RECOMP_MKB_INVERT_Y`, or `RECOMP_MKB=0` when it is off. The mouse buttons go
  out as `RECOMP_KEY_RIGHT_TRIGGER=3, mouse1` and
  `RECOMP_KEY_RIGHT_THUMB=ctrl, mouse2`. `BRUTEFORCE_MOUSE_DEGREES` (default
  0.05, up to 10) sets the turn per count before the scaling. The layer's other
  variables, such as `RECOMP_MKB_TRACE`, are left as they are; `RECOMP_MKB_FULL`,
  `RECOMP_MKB_DZ`, `RECOMP_MKB_ACC` and `RECOMP_MKB_SMOOTH` only shape the older
  stick-based aim. A retail run with injected mouse movement turned exactly
  0.05° per count at `RECOMP_MKB_SENS=1`.
- **Resolution:** `RECOMP_GPU_SCALE` (4.5 for 4K), with
  `RECOMP_GPU_SCALE_RATIO` for the choices that follow the window. A scaled
  resolution turns on shared GPU presentation.

The defaults of runs without a launcher are in the
[user guide](USER_GUIDE.md#runs-without-the-launchers).

## Settings file versions

The current version is 8. An invalid file, or one of a newer version, is
reported and left unchanged. An older file is brought up to date when the
launcher or `--play` reads it, and written back, so each change is made once and
your later choices are kept, also when RecompLauncher edits the file:

- **Versions 1–3:** the old Accurate sound default becomes Simple. In version 1,
  the old inherited near-plane default becomes HUD-safe.
- **Version 4 and older** stored every option, so the old Synchronous and
  shader-cache-Off defaults cannot be told from a deliberate choice:
  Synchronous becomes Asynchronous and Off becomes On.
- **Version 5** (release v0.1.3) likewise saved 480p, the old default, as
  a choice: it becomes 4K, unless the depth or stencil aliases are on, which
  need 480p.
- **Version 7** added `hardware_renderer`, which always follows the renderer
  (`0` for CPU, `1` otherwise), so that RecompLauncher can grey out the options
  that need a hardware renderer.
- **Version 8** added `menu_buttons` and dropped the near-plane choice **Leave
  to the environment**, which became Legacy, what it meant without the variable.

Files saved before an option existed get its default. A `mouse_smoothing` value
saved by an older launcher is ignored.
