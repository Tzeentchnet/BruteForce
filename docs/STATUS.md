# Status

What works, what is experimental, and what remains open. The
[README](../README.md) covers setup with RecompLauncher, and the
[user guide](USER_GUIDE.md#manual-setup) covers manual setup.

This is an experimental Windows release for the North American retail game.
The European (PAL) retail executable is also accepted: its code layout and
every title-specific hook site match, it recompiles to the same counts, and a
bounded run reached the intro movie and 3D gameplay with the HUD (see
[FINDINGS](FINDINGS.md#european-pal-executable)). Full campaign play on the
European executable is untested. Visual Studio 2026 Build Tools can build
the project. Unless marked otherwise, the results below were measured on the
North American executable.

- Direct3D 11 is the default renderer. Vulkan 1.3 is the other supported one, and the CPU reference remains
  available. The Vulkan backend covers
  the base and CPU-transformed extended draw contracts, four texture stages,
  register combiners, cube maps, default-off supplied mip chains, exact
  texture caching, compatible color render-target aliases, precise visibility,
  depth/stencil, opt-in window clipping, fixed numeric and native render
  scaling (first retail runs complete, no matched comparison yet),
  bounded submission, RGB565 conversion, and mandatory guest readback. Its own
  presentation path, the default for Vulkan since 2026-12-31
  (`RECOMP_VULKAN_PRESENT=0` turns it off),
  has a bounded completed-image queue, Win32 surface and swap chain, resize,
  aspect-fit blit, VSync selection, and required CPU fallback. Eligible
  vertex-program batches now run on the GPU, in a shader made for each program,
  from gathered float inputs; raw guest-stream fetch remains on the framework CPU
  path. At the captured Basic Controls state, 134 of 307,200 pixels exceed
  8/255 versus the matched D3D11 frame.
  Review places those sparse pixels in animated world content visible around
  the tutorial panel; three opaque panel regions have no pixels over 8/255.
  NVIDIA and AMD fixtures cover these shaders, whole-triangle non-finite
  rejection, verification readback, inclusive/exclusive and AA-scaled window
  clipping, CPU/PVIDEO surface preservation and dirty-conflict handling. The formerly black manual menu route now reaches
  visible Basic Controls. Complete guest-surface review of one matched
  movement pair shows the same tutorial scene and scripted camera route with
  zero unknown frames; continuous capture prevents treating its rates as a
  performance comparison. A later no-capture same-build diagnostic required
  only one manual run per renderer: D3D11 reported 26.409 stationary and
  48.193 movement flips/s, while Vulkan reported 23.164 and 17.469. Inputs
  matched within 78 ms, but the frames remain unreviewed and one pair is not
  A/B/A or distinct-world-frame evidence, and it is out of date (see the comparison of 2026-12-31 below). The native path is validation-clean
  in its NVIDIA and AMD hardware fixture, including borderless-fullscreen
  enter/restore, fail-stop surface loss, and exact composed-image checks for
  native and CPU routes. One operator-confirmed retail
  run reached visible Basic Controls through a 640x480 FIFO swap chain with
  validation enabled. Both movie observations had disabled audio; a bounded
  no-script audio-on trace subsequently opened both Bink logo files and kept
  changing CPU-owned movie frames on the native route. Direct raw-stream fetch and broader scene parity
  remain open.
  **Vulkan is a supported, non-default choice since 2026-12-31**, without the "experimental" label
  ([NEXTSTEPS F-V](NEXTSTEPS.md#f-v-vulkan-as-a-first-class-renderer-choice-planned-2026-12-14)). That work confirmed its option matrix. D3D11-only options set to `1`
  (texture decode, depth and stencil aliases) now stop Vulkan startup with
  a readable reason instead of being ignored. Vulkan now implements 8x
  anisotropic filtering with mipmaps, checked in synthetic tests on NVIDIA
  and AMD and used in the reviewed sessions below. Vulkan
  presentation now draws FSR 1, Catmull-Rom and box scaling by the same
  rules as D3D11, matching it within 2/255 in synthetic tests on NVIDIA and
  AMD. Two older presentation synchronization defects were fixed in that
  work; one left black blocks on the AMD iGPU. The user has reviewed all three in
  play, on the RTX 5070 only, and prefers Catmull-Rom (Smooth), the default. Both launchers offer Vulkan
  with native presentation, disable the options it does not use
  with the reason shown, and report a failed Vulkan start with its stage
  and reason (exit code 122 from `--play`). This is covered by launcher
  tests; the launcher's play command has also started the game on Vulkan. A start with Vulkan from
  the two launchers' own windows has not been reported; the user decided to skip the one from RecompLauncher. In the first reviewed session (2026-12-31) the
  movies, menus and the start of the tutorial looked right, and then zooming closed the
  game. That is fixed: a second session of five minutes zoomed, went to
  fullscreen and back, restarted from the menu and quit normally, without errors, and
  the user saw no visual issues ([FINDINGS](FINDINGS.md#2026-12-31-zooming-stopped-the-game-on-vulkan-and-the-first-draw-census)).
  A third session enlarged a 1280x960 picture with FSR 1 and resized the window, also without
  errors, and the user found the picture, the sound and the resizing fine. The logs showed
  that now and then a single frame appeared in 640x480. That is fixed, and a
  fourth session had none while playing
  ([FINDINGS](FINDINGS.md#2026-12-31-single-640x480-frames-while-playing-on-vulkan)).
  With VSync on, Vulkan waited for the display on the RTX 5070 and lost speed by it. That is fixed, and a
  session in the game no longer stops at the refresh rate ([FINDINGS](FINDINGS.md#2026-12-31-vsync-held-the-vulkan-renderer-back)).
  21 frames recorded in the game were then drawn by all three renderers. On the same graphics card at most 136 of
  6.2 million pixels differ by more than 8/255 between Vulkan and Direct3D 11 at 4.5x
  ([FINDINGS](FINDINGS.md#2026-12-31-recorded-frames-compared-on-all-three-renderers)).
  In three scripted runs on the RTX 5070, Direct3D 11, Vulkan and Direct3D 11, Vulkan was the faster one: 177 flips a second against 168 and 169 with the camera
  moving, each with a new picture, and 93 against 86 and 84 in the still view. It had to come within 10% of Direct3D 11 (user decision, 2026-12-31). An AMD card was not compared ([FINDINGS](FINDINGS.md#2026-12-31-vulkans-speed-against-direct3d-11)).
  The Vulkan sessions that the user reviewed were on that one RTX 5070; the integrated Radeon ran scripted play. Intel graphics and handhelds are untried. Direct3D 11 remains the default.
- A Vulkan-first default with D3D12 startup fallback remains the gated design
  direction. D3D12 and production `auto` selection are not implemented, and
  D3D11 remains selectable through both parity gates.
- Tutorial gameplay is running, but full-game correctness is not established.
  Seeded campaign saves (`tools\campaign_save.py seed`) reached the e01
  mission and m01's second zone (`M01_b`) in one retail run each
  (2026-12-16); other levels and zones are untried. Two M01_b defects are
  open ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records)).
  At native D3D11 scale the lighting is overbright from some angles; the
  launcher settings (4.5x, asynchronous visibility, mipmaps, HUD-safe
  near-zero clipping) avoid it, but which setting does is not established.
  With every setting tried, the vignette after Brutus is freed shows no
  characters and its heat-vision effect shows nothing.
- Networking is not supported.
- Asset-format research for a future Blender importer has decoded the
  resource bundles, name hash, and complete binary-XML descriptor and schema
  formats. Validation covers all 7 schemas, 759 nonempty descriptors, and
  806 compressed blocks; `tools\assets.py` decodes every descriptor on the
  disc. The decoded texture descriptors contain 12,647 sized entries whose
  aligned ranges and sizes match Xbox mip-chain expectations except for two
  entries. Mesh, texture, and animation payloads are not decoded yet, and no
  importer exists.
- Internal-resolution scaling retains a 4:3 picture; true widescreen is not
  implemented. The game reads only the 60 Hz bit of the console's video
  settings, so the console widescreen flag would not change it and the
  launchers do not offer one; their Window mode option says the game is 4:3
  ([FINDINGS](FINDINGS.md#2026-12-12-the-title-reads-only-the-60-hz-video-flag)).
  By user decision (2026-12-11) both launchers default to 2160p
  (4.5x); the performance gates and VRAM budget for 4K remain open, so
  slower graphics cards may need a lower setting. Earlier saved choices,
  including 480p, are kept. A resolution above the output acts as supersampling.
  **FSR 1 is a supported option** (no longer experimental since 2026-12-31, user decision). It can replace the smooth filter wherever the
  picture is enlarged. That covers the D3D11 resolve below the output
  (`RECOMP_GPU_UPSCALE=fsr1`), and the framework presenter's stretch at 480p
  and with the CPU renderer (`RECOMP_PRESENT_FILTER=fsr1`, toolkit patch
  0059). Both launchers offer it as Upscaling: FSR 1, with a sharpening
  choice. Smooth stays the default. FSR 1 has passed synthetic WARP and
  hardware fixtures. In two Vulkan sessions on 2026-12-31 the user found it fine, and
  prefers Smooth; it has not been reviewed on Direct3D 11. It does
  nothing at the 4K default unless the display is larger than 4K. The
  Ultra Quality (2026-12-31), Quality, Balanced and Performance resolutions
  (2026-12-30) draw 77%, 67%, 59% and 50% of the window's picture height,
  never below 480 lines, on both hardware renderers, which keeps FSR 1 within
  AMD's 2x range. **Sharper textures** (`RECOMP_GPU_UPSCALE_MIP_BIAS`), an
  option in both menus since 2026-12-31, picks sharper
  texture levels while the picture is enlarged; it is off by default, and at Quality the
  user saw no obvious difference. Both have passed synthetic tests on NVIDIA
  and, with Vulkan, AMD. One Direct3D 11 run of the game used Performance
  and captured that option on and off: textures are visibly sharper with it,
  and shimmer has not been judged
  ([captures](FINDINGS.md#2026-12-30-upscaling-mip-bias-on-and-off-retail-captures)).
  **Frame rate limit**, new on 2026-12-31 and off by default, draws no more frames than the screen
  shows, on both hardware renderers. In synthetic tests usually at least 96% of a 144 Hz screen's refreshes then show one
  new frame, and slower frames are not slowed down further. In one run of the game it held 144 Hz and
  took about 7 W of 72 off the graphics card, and little off the processor ([FINDINGS](FINDINGS.md#2026-12-31-a-frame-rate-limit-at-the-screens-refresh-rate)).
  A large part of the latter is explained: the game polls for the GPU thread at full speed. Sleeping instead
  took 4 to 5 W off the processor in one session of the game, with the same frame rate where the limit held and about 3% less where the renderer
  could not reach it. The user noticed no issues. By the user's decision the game now sleeps whenever the limit is on, and polls as before when it is off. In one Direct3D 11
  session it followed the menu within about a second. Vulkan, a handheld and a computer that wakes from sleep have not been tried with it ([FINDINGS](FINDINGS.md#2026-12-31-what-the-processor-does-while-the-renderer-waits)).
  On a fast GPU a lower resolution does not make the game faster. In one still
  tutorial scene, an RTX 5070 needed 5.0 ms per frame at 720, 960 and 1440
  lines and 5.1 ms at 2160, while each frame took 30 ms because of the CPU
  ([FINDINGS](FINDINGS.md#four-render-sizes-in-one-launch-rtx-5070)). A slow GPU
  used to be the opposite: an integrated Radeon with Vulkan managed 1 to 2 frames
  per second. **Fixed 2026-12-30, confirmed in the game.** The renderer
  interpreted the game's pixel and vertex operations for every pixel and vertex,
  and now makes a shader for each. The same Radeon runs the still scene at 35 to
  38 flips per second from 480 to 1440 lines, and scripted play at 63. The CPU is
  the limit there too
  ([FINDINGS](FINDINGS.md#a-sixth-radeon-launch-35-to-63-flips-per-second)).
  **Faster since 2026-12-30:** a needless memory check on every GPU fence took
  most of the game thread's time. Without it, scripted play on the Radeon runs at
  79 flips per second instead of 65, and the still scene at 42 instead of 39, in
  one launch each. All renderers use this code, but only Vulkan on the Radeon has
  been measured ([FINDINGS](FINDINGS.md#2026-12-30-cpu-cost-the-fence-hook-checked-memory-on-every-fence)).
  **Faster again since 2026-12-31:** the Vulkan renderer copied far more memory than
  it needed. Without that, the Radeon runs scripted play at 146 flips per second
  instead of 76, and the still scene at 99 instead of 42
  ([FINDINGS](FINDINGS.md#2026-12-30-the-renderer-thread-uncached-readback-and-copied-textures)).
  D3D11 made two needless calls per draw. Without them, an RTX 5070 runs scripted
  play at 156 flips per second instead of 115, and the still scene at 89 instead of
  52 ([FINDINGS](FINDINGS.md#2026-12-31-a-d3d11-launch-two-needless-calls-per-draw)).
  Each figure is from one launch.
  In the first launch, making the shaders stops the game for about 5 seconds when
  the tutorial loads. In a second launch the driver had kept them and this stop
  was gone
  ([FINDINGS](FINDINGS.md#a-seventh-radeon-launch-the-driver-kept-the-shaders)).
  D3D11 has not been timed on a slow GPU.
  **Fixed 2026-12-30, confirmed in the game:** at any resolution above
  480p, both hardware renderers showed each frame at that resolution for one
  screen refresh, then its 640x480 copy until the next frame. In a synthetic
  test at 30 frames per second on a 143 Hz screen, the scaled picture is now on
  screen for all refreshes instead of 21% of them. In the tutorial at the 4K
  preset it was on screen for all of the 6,000 refreshes checked. On Vulkan,
  it was on screen for all 15,300 refreshes of a tutorial run. How visible the
  defect was has not been reviewed. Vulkan could also quit when a movie ended
  and the tutorial began, at any resolution above 480p; that is fixed
  (2026-12-30), and the game has passed that point on AMD
  ([FINDINGS](FINDINGS.md#2026-12-30-scaled-frames-were-shown-for-one-refresh-only-and-a-radeon-run)). With
  Windows display scaling above 100%, the game used not to be DPI-aware: its
  picture was sized to the scaled-down desktop, and Windows stretched it to
  the screen. Framework patch 0060 now makes it per-monitor DPI aware by
  default, so fullscreen uses the panel's pixels and the window keeps its
  apparent size (`RECOMP_DPI_AWARE=0` restores the old behaviour). A retail
  check on a 1440p display at 150% confirmed it: fullscreen at 3440x1440,
  the 720p preset upscaled 2x to 1920x1440, and the mouse held inside the
  window's picture area ([UPSTREAM](UPSTREAM.md) item 63). 100% scaling and
  mixed-scale monitors have not been checked. MSAA and
  FXAA are not implemented. FSR 3.1 and FSR 4.1.2 are being worked on and are
  not in the game yet ([what is still to do](../TODO.md)). They would be Vulkan-only, because AMD provides no
  Direct3D 11 version, and FSR 4.1.2 would need a supported AMD GPU; its
  lightweight ("Lite") model is chosen by AMD's software on certain Ryzen
  laptops and handhelds, not by a setting. FSR 4.1.2 would start as a test
  option, using AMD's file supplied by the tester; the project does not
  include it
  ([NEXTSTEPS B-U](NEXTSTEPS.md#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30)).
  A small test program (2026-12-31) shows what that file offers on a PC, without
  the game. On the RTX 5070 and the integrated Radeon here it offers and runs
  FSR 3.1.6 and 2.3.4, not 4.1.2. The tester's ROG Ally
  has a Ryzen Z1 Extreme, which AMD does not list for FSR 4.1.2; it has not been tried
  ([FINDINGS](FINDINGS.md#2026-12-31-what-amds-fsr-library-offers-on-this-pc)).
  By user decision (2026-12-11) both
  launchers now turn mipmaps on by default (Texture filtering), with 8x
  anisotropy as an option. Most world textures carry mip chains that the
  game asks to be filtered; without mipmaps they are sampled at full size
  only ([FINDINGS](FINDINGS.md#mip-census)). Their match with the console is
  not yet checked; the executable and benchmarks keep them off.
- There is no frame-rate lock. The title requests 30 Hz presentation
  (interval 2), but the framework's opt-in flip hold does not enforce it for
  this title (FINDINGS, 2026-12-11 flip-pacing trial), so the launchers offer
  no 30 fps option.
- Experimental rendering and performance options remain default-off unless
  explicitly documented otherwise. Asynchronous visibility reports and the
  persistent pixel-shader cache are now launcher defaults, by user decision
  after a player reported frame rates swinging between 6 and 60 fps. That
  player's world scenes spent 2.0–2.6 s of every 10 s waiting on synchronous
  visibility reads. The change rests on the earlier reviewed campaigns, not on
  new performance evidence; the performance gates and the cache's
  output-identity gate remain open. Settings saved by earlier launchers move
  to the new defaults once, because they stored every option; choices saved
  from now on are kept. The executable started without a launcher keeps the
  old behaviour.
- The game's text, menus and speech can be in English, Spanish, French,
  German or Italian, the five languages on the supported disc. Both launchers
  offer a **Language** setting (default English), which sets the console
  language through framework patch 0050 (`RECOMP_LANGUAGE`). Speech follows
  it because patch 0051 lets the game format its hard-disk cache and record
  the language there; before it, speech stayed English and Spanish stalled in
  the opening movies ([UPSTREAM](UPSTREAM.md) items 53 and 54). Spanish was
  verified to the world with Spanish text and voice bundles, and switching
  language between starts rebuilds the cache once. French, German and Italian
  have not been run.
- **New (2026-12-31): an options menu in the game.**
  Escape, or RB + Start on a controller, opens it over the picture. It has every
  option that the launchers have, in four tabs (Game, Controls, Keys & buttons,
  Advanced), each explained in plain words. **Graphics preset** (Low, Medium,
  High, Ultra) sets the resolution, upscaling and texture filtering together; the
  defaults are High. Both launchers now use the same
  tabs, names and texts, because all three come from one table. The window,
  resolution, upscaling, VSync, frame rate limit, keys, buttons and mouse aim change at once
  (resolution not to or from 480p); texture filtering, the renderer, the
  language, sound and the Advanced tab need a restart, which the menu offers. The text grows with the window: about 29
  pixels high on a 1280x800 handheld and never below 16. The game does not pause
  behind the menu, and by default RB reaches the game before Start does, so
  opening the menu with RB + Start may use a special ability. All of this has
  passed synthetic tests with simulated keys and controllers. The first version
  was used in one D3D11 run of the game with a keyboard and mouse: it opened over
  the game, and upscaling changed while playing. The mouse wheel did not scroll
  its longest list, which is fixed since but not yet confirmed in the game. In a
  second D3D11 run, the presets changed the resolution and upscaling while the
  game ran, and the menu's Quit game closed the game. After that run, Restore all
  defaults, Restart game and Quit game became buttons below the options. A real
  controller, a handheld, touch and restarting from the menu have not been tried
  ([SETTINGS](SETTINGS.md#options-menu-in-the-game)).
- Controls can be remapped in both launchers and in the new menu. Keyboard keys
  and mouse buttons, up to four per control, go to the game through selected
  upstream PR #405 (`RECOMP_KEY_*`); a retail run confirmed the game applies
  them. Controller buttons and stick routing
  go through framework patch 0055 (`RECOMP_PAD_MAP_*`), which is covered by a
  synthetic fixture but has not been run with a controller attached.
  **Mouse aim** (off by default) turns the camera and aims by as much as the
  mouse moves, with speed and invert-Y settings. It goes through the
  framework's mouse layer (selected PR #406). Patch 0056 keeps the hidden
  pointer in the window's client area, so bound mouse buttons still reach the
  game, and patch 0057 actually hides it. Pushing the right stick, as mouse
  aim first did, topped out at the game's 90°/s: its look code speeds up only
  while the stick is held at full speed
  ([FINDINGS](FINDINGS.md#2026-12-12-the-players-look-code-and-its-turn-ramp)).
  Now patch 0058 hands the movement to a hook in that look code, which turns
  the player 0.05° per count at speed 4. A retail run with injected movement
  matched that exactly at every speed tried, up to 900°/s, in both axes, and
  ignored movement while F9 had released the mouse
  ([FINDINGS](FINDINGS.md#2026-12-12-direct-mouse-look-turns-one-to-one)).
  With a real mouse, speed 8 (0.2° per count) felt natural, so it is now the
  default, and the scale runs to 10. With mouse aim on, the left mouse
  button also fires (right trigger) and the right button zooms (right stick
  click) while those keep their default keys; this is not yet checked in a
  retail run.
- Closing the game window no longer risks an access violation in the
  DirectSound thread while audio shuts down; framework patch 0049 detaches
  the APU first. The old exit crashed in four of six local closes; the fix had
  no crash in eight. Once the guest has started, the executable now exits
  without removing its MMIO handler or unmapping guest memory, because guest
  threads can still be polling the APU.
- [RecompLauncher](https://recomplauncher.com) can set the game up from the
  player's disc image and start it, using the build tools listed in the
  README; releases are source zips because the game is built on the player's
  PC. Settings, saves, caches and logs share one
  [data folder](USER_GUIDE.md#data-folder). Releases carry the manifest; the
  current one is `v0.1.8` (tagged 2026-12-31). It brings the options menu in the
  game with the graphics presets, a faster renderer, Vulkan as a supported
  choice, the FSR 1 modes, the frame rate limit, and the picture and sound fixes
  listed in [COMPLETED](COMPLETED.md#d-pipeline-and-compatibility). Players who
  come from an earlier release must set up again, because the game code is
  recompiled. `v0.1.7` (2026-12-27) fixed the Python check
  described below. `v0.1.6` (2026-12-26) fixed setup on Python 3.15 and added
  the Vulkan renderer choice (experimental until `v0.1.8`), FSR 1 upscaling and a DPI-aware
  window. `v0.1.5` (2026-12-12) added the language setting,
  key and controller remapping with game-action names, mouse aim, the D3D11
  glow and CPU briefing fixes, and the 4K and mipmap defaults, on
  xboxrecomp v0.19.0. `v0.1.4` was never published, and its draft is deleted;
  its changes are in `v0.1.5`. The launcher moves a saved 480p to the new
  4K default once (settings version 6). A player's report shows RecompLauncher starting
  `v0.1.0`'s setup step. That setup stopped at the Python check when Python
  was installed without being on PATH; `v0.1.2` fixes this. A later player's
  log shows a RecompLauncher-installed game started with Play and running into
  the tutorial's world scenes; its release version is not recorded in the
  log. RecompLauncher's catalog
  [lists the game](https://recomplauncher.com/game/bruteforce), at `v0.1.5`
  when checked on 2026-12-26.
- Setup with Python 3.15 fails in every release up to `v0.1.5`: disc
  extraction stops with an `is_reserved` error. `v0.1.6` fixes this, and
  RecompLauncher's setup command has completed on Python 3.15.3 with the fix.
  The same change names missing build tools before a build starts, starts CMake
  from a batch shim, and records why a build stage failed in its log
  ([COMPLETED](COMPLETED.md#d-pipeline-and-compatibility)).
- Releases `v0.1.2` to `v0.1.6` can report Python as missing when it is
  installed under a folder with accented letters, such as an accented Windows
  user name. `v0.1.7` fixes this, and its message also names a Python that is
  too old
  ([COMPLETED](COMPLETED.md#d-pipeline-and-compatibility)).
- `v0.1.6` also fixes two reported problems. The crash when reinforcements arrive in the first mission
  (issues #7 and #11) came from a missing function, which the build now
  includes; nobody has played that scene with the fix yet. Setup also
  rejected untouched North American disc images as unsupported and accepted
  only images rebuilt by an ISO tool; it now accepts both, which may resolve
  issue #6 ([FINDINGS](FINDINGS.md#2026-12-26-crash-when-mission-1s-reinforcements-arrive)).
- Open: the game sometimes stops drawing while the tutorial loads, and it
  had not recovered when the benchmark stopped it minutes later. Benchmark
  launches showed it on 2026-12-11 and 2026-12-30, and another launch on
  2026-12-30 did not. The cause is unknown; `xbox_kernel.log` now records the
  Windows error if it happens again
  ([FINDINGS](FINDINGS.md#2026-12-30-the-tutorial-load-stall-again-at-12-raster-threads)).
- **Lockup in play, likely fixed 2026-12-30, not proven.** The picture could stop
  for good while sound went on. One benchmark launch did this. The game waited for
  a signal from the renderer that a fault in the framework could lose. The fault is
  reproduced in a test program and fixed (framework patch 0065), but that launch
  did not record enough to prove the cause. Three launches since then were complete. The freeze that a player reported at a
  tutorial prompt (#11) looks the same and may be the same fault
  ([FINDINGS](FINDINGS.md#2026-12-30-a-lockup-in-play-the-pushbuffer-walk-could-lose-a-wake-up)).
- Reported and still open, with no known cause: a black screen that Synchronous
  visibility avoids (#8), and a character standing
  waist-deep in a hillside (#10).
- **The player's character cast no shadow on Direct3D 11 or Vulkan with the default settings. Fixed.** Neither
  renderer read the game's shadow map; the CPU renderer did. Both now do, at every resolution, and the user confirmed it in
  the game with both. Enemies have no shadow, which according to the user is the same on the console
  ([FINDINGS](FINDINGS.md#2026-12-31-characters-cast-no-shadows-on-the-gpu-renderers)).
- Heavy depth-of-field blur (#9) has a likely cause, which is fixed: the Direct3D 11 and Vulkan renderers gave the
  effect old memory instead of depth. The user played with the fix on both renderers and found the picture good. The player who
  reported it has not tried it yet
  ([FINDINGS](FINDINGS.md#2026-12-31-the-zooms-blur-now-goes-by-the-real-distance)).
- Two faults with **Depth/stencil aliases** on, which is off by default, are fixed. The upper-left quarter of the zoomed
  picture was blurred ([FINDINGS](FINDINGS.md#2026-12-31-the-blurred-quarter-of-the-zoomed-picture)); the user
  confirmed that fix in the game. The soldier in the tutorial's opening was dark, because his shadow map was never cleared
  ([FINDINGS](FINDINGS.md#2026-12-31-the-dark-soldier-his-shadow-map-was-never-cleared)); the user confirmed that fix
  in the game too. The options stay experimental: other scenes have not been checked again.
- Direct3D 11 and Vulkan ignored the game's polygon offset, which marks on walls also use. Fixed and tested. The user found
  bullet marks good on Vulkan and the picture good on Direct3D 11. They were not compared with the time before the fix
  ([FINDINGS](FINDINGS.md#2026-12-31-the-gpu-renderers-ignored-polygon-offset)).
- Two small drawing faults are fixed (2026-12-31) and not yet seen in the game: on Direct3D 11 the blur of the zoom was
  too bright in the last rows at the picture's edges, and the CPU renderer drew the diagonals of HUD pictures twice and text a row too tall
  ([FINDINGS](FINDINGS.md#2026-12-31-recorded-frames-compared-on-all-three-renderers)).
- **Sounds that the game places to one side now come from that side** (2027-01-01). Until then they all came out in the
  middle. Three open upstream pull requests correct it (#491, #481 and #482). A recorded session shows the difference between
  left and right, and the user approved the change after playing it. Whether each sound comes from the correct side, and how
  speech behaves, was not reported in detail. Release v0.1.8 does not have it yet
  ([FINDINGS](FINDINGS.md#2027-01-01-every-positioned-sound-comes-out-in-the-middle)).
- **Sound that stayed off after Windows lost the audio device should now come back by itself.** Seen in
  two sessions; the fix passes its tests, but has not been tried in the game with a real device change
  ([FINDINGS](FINDINGS.md#2026-12-31-the-sound-comes-back-after-windows-loses-the-audio-device)). A game started without any audio
  device still has no sound until it is restarted.
- The pinned framework is now xboxrecomp v0.19.0 (rebased 2026-12-11). Its
  clean patch replay, framework tests, synthetic fixtures and regeneration
  pass. Discovery matches the v0.18 generation exactly. Bounded one-core,
  audio-on CPU and D3D11 smokes reached Basic Controls on it, with no trap
  give-ups ([FINDINGS](FINDINGS.md#2026-12-11-v019-regeneration)). On the
  CPU renderer the opening mission briefing was black apart from its text,
  because the CPU path's clears ignored the letterbox clear rectangle;
  framework patch 0053 fixes it. Its opening fly-over shots were then much
  brighter on CPU than on D3D11, because D3D11 dropped one of the glow's
  passes in every briefing frame; that is fixed, and the two renderers now
  agree in brightness through the briefing. Whether they match the console
  there is not yet known
  ([FINDINGS](FINDINGS.md#2026-12-11-d3d11-dropped-a-glow-pass-mip-census)).
  The experimental tutorial now uses the
  framework's own software-method trap (`RECOMP_PGRAPH_TRAP=1`);
  `RECOMP_PGRAPH_IRQ=1` selects the previous local one. The previous
  v0.18.0 pin passed bounded CPU and D3D11 Basic Controls smokes. Brute Force
  also enables a default-off framework
  option that gives zero-delay guest polls a 1 ms scheduler backoff; its
  producer/worker fixture and three no-retry D3D11 startup checks pass. This
  is bring-up evidence, not full-game correctness or a performance result.
  Since 2026-12-15 it also enables framework patch 0061, which keeps the
  game's file I/O worker alive when it waits on a handle slot the game has
  counted but not yet filled. Without it, that worker can exit and leave
  startup stalled. The cause is established from the game's code and an
  independent project's report, and the fix passes a synthetic fixture.
  Eight retail boots with it on started normally, four of them with the
  other startup workarounds off, but none hit the race, so it is not yet
  observed or verified in a retail run
  ([FINDINGS](FINDINGS.md#the-io-worker-exits-on-a-null-handle)).

Detailed evidence and open gates live in
[current findings](FINDINGS.md), [next steps](NEXTSTEPS.md),
[rendering architecture](RENDERING.md), and the
[performance plan](PERFPLAN.md).
