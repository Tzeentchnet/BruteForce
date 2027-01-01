# FSR TODO

The short, checkable list for the FSR work, in the order it should be done. The plan with its
gates and decisions is in [NEXTSTEPS B-U](docs/NEXTSTEPS.md#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30),
the design is in [RENDERING](docs/RENDERING.md#upscaling), and the labels U4 to U10 are the plan's steps. When an
item is finished, record it in [COMPLETED](docs/COMPLETED.md#b-internal-upscaling) and remove it here.

Other work is not listed here: performance is in [PERFPLAN](docs/PERFPLAN.md#open-work), the rest in
[NEXTSTEPS](docs/NEXTSTEPS.md).

## Where it stands (2026-12-31)

| Version | Renderers | State |
| --- | --- | --- |
| FSR 1 | Direct3D 11, Vulkan, CPU | In the game and supported, no longer experimental. Ultra Quality, Quality, Balanced and Performance with Direct3D 11 and Vulkan; the CPU renderer's 480p picture can be enlarged with it too |
| FSR 3.1 | Vulkan only | Not started. It needs motion data that the renderer does not produce yet |
| FSR 4.1.2, with the lightweight model ("Lite") | Vulkan only, on the AMD chips that AMD lists | Only a separate test program. AMD's library picks the lightweight model itself; there is no option to add for it |

Rules that hold for every item:

- AMD's closed library is for testing with a copy the tester supplies. Never commit it, put it in a release or download it in setup.
- Every new option is off by default, and off means an unchanged picture. Only the user changes a default.
- What the game reads back, and the order of flush, semaphore, report and flip, stay as they are.
- Each run of the game needs the user's approval.

## 1. Decide whether to build it (U6)

Two recordings of the tutorial found 99.3% and 98.7% of the solid world's pixels again in the frame before, at 0.22 and
0.32 ms a frame ([results](docs/FINDINGS.md#2026-12-31-zooming-stopped-the-game-on-vulkan-and-the-first-draw-census)).

- [ ] Record one Vulkan session with combat in a mission, with `RECOMP_GPU_DRAW_CENSUS` and the camera log on.
- [ ] Find out which near and far distances the world's depth is drawn with. The log has 0.1 with both 250 and 60,000.
- [ ] Put the share of matched pixels when standing still, moving and fighting in one table, blended draws included. They are the
  weak part: 61% and 36% matched so far.
- [ ] **User:** decide from the table whether to go on.
- [ ] Only if matching is too weak or too slow: add a draw identity to the framework
  ([UPSTREAM](docs/UPSTREAM.md#performance-and-gpu-back-end-candidates) item 67).

## 2. Produce what FSR 3.1 and FSR 4 need (U4, U7)

- [ ] Mark where the world ends and the HUD begins (U4), with markers from the game and not by guessing
  ([UPSTREAM](docs/UPSTREAM.md#performance-and-gpu-back-end-candidates) item 40). Widescreen (E5) needs the same markers.
- [ ] Draw the HUD at the window's size, with FSR 1 first (U4). FSR 1 keeps no history, so a wrong boundary is easy to see.
- [ ] Copy the depth to a picture with one float per pixel. Vulkan can already read 24-bit depth in a shader.
- [ ] Move all world draws by the same part of a pixel each frame (jitter).
- [ ] Write motion vectors: run the vertex program again with the frame before's constants, and use the camera where no draw matches.
- [ ] Pass on the camera's near, far and field of view, the time between frames, and a reset when the shot changes.
- [ ] Mark pixels covered by blended draws (reactive mask).
- [ ] Tests: a square moved by a known distance gives exactly that vector; a still scene gives zero whatever the jitter; off is
  identical; no validation errors on NVIDIA and AMD; the game's visibility counts with jitter on and off.

## 3. FSR 3.1 (U8)

- [ ] Choose the commit of AMD's MIT source, with its licence and notices in `THIRD_PARTY_NOTICES.md`.
- [ ] Compile it to SPIR-V with the pinned DXC when the game is built, as the FSR 1 passes are.
- [ ] Run it from the Vulkan renderer with `RECOMP_GPU_UPSCALE=fsr3`. If it can't run, stop with a readable reason.
- [ ] Lower the texture bias by a further 1, which AMD asks for.
- [ ] Tests for resizing, a missing device feature and injected failures, on NVIDIA and AMD. Record GPU time and memory.
- [ ] **User:** compare it with FSR 1 and native in the game: ghosting behind characters, particles, thin edges, HUD, cuts.

## 4. FSR 4.1.2 and the lightweight model (U9)

- [ ] **Tester, possible now:** run the [test program](docs/USER_GUIDE.md#testing-amds-fsr-library-on-another-pc) on the ROG Ally
  and send `fsr-report.txt`. AMD does not list its Ryzen Z1 Extreme, so expect FSR 3.1.6.
- [ ] Find somebody with a chip that AMD lists for the lightweight model, such as the ROG Xbox Ally (Ryzen Z2 A) or the
  ROG Xbox Ally X (Ryzen AI Z2 Extreme), unless the ROG Ally is offered 4.1.2 after all.
- [ ] Measure the GPU time per frame at different render sizes on a handheld. AMD gives 5.6 ms for the lightweight model on the
  Z2 A at 1920x1080, so a smaller picture must save more than that to raise the frame rate.
- [ ] After FSR 3.1 works: load AMD's library from a folder the tester names, accept only the known file, and turn on the device
  features it needs only when it is chosen. Log the version in use.
- [ ] Check that a missing or unknown file, or a chip without support, stops with a readable reason.
- [ ] A tester confirms version, picture and GPU time. Claim support only for the models that somebody has run.
- [ ] **User:** decide whether players get it at all. That first needs an answer to the licence question (GPL, decision 1 of the plan).

## 5. Options and guide (U10)

- [ ] Add FSR 3.1 to **Upscaling**, with the reason shown where it can't be used (Direct3D 11, CPU). FSR 4 stays a test variable.
- [ ] Describe hardware and cost in the [settings guide](docs/SETTINGS.md), and remake its pictures.
- [ ] **User:** decide whether a graphics preset should use it.

## FSR 1, optional at any time

- [ ] Smooth edges before FSR 1 (FXAA) and sharpen alone at 1:1 (U5), each judged on captures.
- [ ] On Direct3D 11, enlarge movie frames from the game's own pixels, as Vulkan does (U5).
- [ ] Log an enlargement beyond 2x also in the framework's presenter (480p and the CPU renderer on Direct3D 11).
- [ ] Look at **Sharper textures** at Performance, where it does most. It is still marked experimental: at Quality the user saw no
  obvious difference, and nobody has judged whether fine patterns shimmer.
- [ ] Offer the presenter's FSR 1 to the framework ([UPSTREAM](docs/UPSTREAM.md) item 62). Filing it needs the user's approval.
