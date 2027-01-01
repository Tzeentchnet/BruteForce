# Next steps

The rendering architecture is in [RENDERING.md](RENDERING.md),
the performance plan is in [PERFPLAN.md](PERFPLAN.md), measured
results are in [FINDINGS.md](FINDINGS.md), and framework work is
tracked in [UPSTREAM.md](UPSTREAM.md). The current framework pin is xboxrecomp
v0.19.0 at `e71693bb389e604cefd2f39dc35cc18b1a8ff5c2` with 65 local patches
and two selected upstream pull requests: open PR #405 (keyboard rebinding)
and open PR #406 (mouse-layer fixes, aim-only mode and smoothing, three
commits). Its reconstructed tree is
`fcf5f3c2d4c89c6b9a6c43d2f87e53e54eb7d8a6`: the rebase's tree
`9575e4dbf5a410d0553bb2a40f35268203062118` plus patches 0053 (CPU clear
rectangle), 0054 (EEPROM defaults comment), 0055 (controller remapping),
0056-0058 (mouse aim), 0059 (the presenter's FSR 1), 0060 (a
DPI-aware framebuffer window), 0061 (null handles in a wait-any), 0062
(repeated refreshes keep the shared frame), 0063 (the host error behind a
failed file read or write), 0064 (a counter that moves when an allocation
changes), 0065 (the staged walk reports its position before every command),
0066 (a window overlay, with options that change while the game runs),
0067 (the audio output opens again after the device is lost), 0068 (no depth is
written while the depth test is off), 0069 (a clear of depth alone reaches the GPU renderers)
0070 (frames can be recorded and replayed), 0071 (the CPU rasterizer's fill rule),
0072 (the flush wait's limit ignores the time a computer sleeps), 0073 (a comparison of the flush waits in one session) and
0074 (a title selects the flush wait while it runs),
with presenter-capture fixture stubs added to 0052 and 0057. 0059-0074 change
runtime code only, so the current generation needs a rebuild, not a
regeneration. The tree before 0074 was
`c4bce2db2f3808eb600895081e6a49fb1d798b9d`, before 0073
`16e14b5160fdf78980693f30ca1f74c263c10f69`, before 0072
`fcf5f3c2d4c89c6b9a6c43d2f87e53e54eb7d8a6`, before 0071
`b416c5ec4cb85e6cd7adc6bbec9d9803a139e5c2`, before 0070
`c8656d4eabdb9ee90b17940280048cb4d5d1439e`, before 0069
`4440f8b133173143d70e0849791a47c9c89d5640`, before 0068
`555a11b6461a9b78ba9b1b5a10328e39d801e9f1`, before 0067
`74c3765a37f194cb7815f3c747c68f39fc5d1ac5`, before 0066
`c38022a4422f733c54aa4170f873bf18416a4a95`, before 0065
`f0bde6502d82b0725af58e706743e0075c4ccb8e`, before 0064
`01be0658a16d5f33d2bb93b05fb32dfdf1c82830`, before 0063
`483fedfc61221c770368126eb9f362ddc4ebfc0c`, before 0062
`72fca06403b68db74f1fe2976728fa10b49b71c6`, and before 0061
`2a98872c74c3f2754cba08d9ffd571c58b89b5c1`. The tree after each of those patches, the rebase's
retired and reduced patches and its test counts are in
[COMPLETED](COMPLETED.md#framework-base-generations-and-campaigns); the
rebase dispositions are in
[UPSTREAM](UPSTREAM.md#2026-12-11-rebase-onto-v0190). The experimental
tutorial uses #377's `RECOMP_PGRAPH_TRAP=1`; `RECOMP_PGRAPH_IRQ=1` selects
the legacy local trap. The v0.18 checkout is preserved locally as
`.deps/xboxrecomp-v0.18.0-preserved`.

The latest regeneration-validated generation is `20261211-182357-1ba3179b`:
its discovery is unchanged from v0.18, and bounded one-core, audio-on CPU
and D3D11 smokes reached Basic Controls, which meets the v0.19
base-acceptance gate ([FINDINGS](FINDINGS.md#2026-12-11-v019-regeneration)).
The current generation, `20261212-021054-cec1ff96`, adds only the mouse-look
entry hook `sub_0011E570`. The accepted default and visibility performance
baselines still use old generation `20261103-145850-21e3091e` on tree
`25a2a713738b7aabb1c21ef6720765ff93ccffea`; do not compare those
measurements numerically with current-generation campaigns. Do not restart
the closed texture-index campaign or reuse the interrupted no-capture
renderer sequence.

Completed generations, campaigns, fixed defects, closed candidates and
finished milestone steps are recorded in [COMPLETED.md](COMPLETED.md); this
file keeps open work, ordering and settled decisions.

Open from the base work:

- Confirm the I/O worker race in retail boots. Patch 0061
  (`RECOMP_WAIT_ANY_SKIP_NULL=1`, a title default since 2026-12-15) keeps
  `sub_00264620` alive when it waits on a slot the game has counted but not
  filled ([FINDINGS](FINDINGS.md#the-io-worker-exits-on-a-null-handle)).
  Four bounded D3D11 boots on 2026-12-15 all passed the old stall point but
  none logged the `handles null` line, and four more with patch 0047's
  backoff and one-core pinning turned off also started cleanly without it
  ([FINDINGS](FINDINGS.md#the-io-worker-exits-on-a-null-handle)). The race
  is still unobserved, and the pre-v0.19 stall did not recur in eight
  boots. Open: decide with the user whether to spend a longer
  mitigations-off series (each boot about 20 s) to observe it, and whether
  to keep patches 0047 and 0061 as title defaults meanwhile. Keep one-core
  scheduling as the console model either way.
- Extend the exact native xemu evidence, matched so far only at Basic
  Controls against v0.17 CPU and D3D11 captures, through the sun-facing and
  end-of-opening-fade states, and verify E1-E2 ownership in gameplay (A2, E).
- Native Vulkan presentation parity, matched gathered-GPU-VSH output, direct
  raw-stream fetch, wider scene/stability parity and any accepted performance
  claim remain open (F). The retained `0x80000000` surface conflict is bounded
  but its exact writer is unresolved; keep GPU-wins conflicts and mandatory
  readback (F7). The subthreshold cross-API drift at Basic Controls is not
  isolated.
- No rebase is due: on 2026-12-22 upstream `main` was still the pinned
  v0.19.0. At the next release, re-cut patch 0036 on #400 if it is included,
  and settle #440's bumper swap and #473's `RECOMP_USB=0` change first.
  Before then, consider selecting #461 (CPU stencil test) to give the M01_b
  stencil hypothesis a CPU reference
  ([UPSTREAM](UPSTREAM.md#2026-12-22-recheck-no-rebase-target-400-now-covers-the-pfb-flush)).
- The software-interrupt ABI fix is the strongest small upstream candidate,
  followed by the immediate-entry guard, firmware-exit half of patch 0032 and
  patch 0013. The remaining rebase decision is whether to retire
  0008's legacy `RECOMP_PGRAPH_IRQ` trap now that the framework trap has
  passed them, or to keep it for comparison until movement and longer
  sessions have run under `RECOMP_PGRAPH_TRAP`. Patch 0007
  is held until its accounting
  covers or deliberately excludes every exported allocator. Do not file
  another PR, amend an existing PR or comment upstream without approval.
- From the Blood Wake v0.3.3 review, actual shader precompilation and native
  fixed-function work still need title evidence and parity fixtures; audio,
  latency and HDR work remain deferred. See
  [UPSTREAM candidates](UPSTREAM.md#performance-and-gpu-back-end-candidates).

## Current boundary

Completed, superseded and closed boundary entries are in
[COMPLETED](COMPLETED.md#former-boundary-records).

- Two private xemu 0.8.139 sessions acquired and verified the exact target
  window, completed the retail Campaign route, and produced native 640x480
  screenshots through xemu's own Screenshot action. Basic Controls is
  content-matched to fresh CPU and D3D11 captures. The packed-stencil path
  reduces the fresh D3D11/xemu over-8/255 difference from 43.4320% to
  3.7119%; the single-run pair is correctness evidence, not a performance
  comparison. Stationary, turned and upward references are retained locally;
  a confirmed sun-facing view and end-of-opening fade remain an operator
  checkpoint. Split-screen reference capture and layout work are explicitly
  deferred and are not an active completion gate. Later unattended retries
  were stopped after focus failures and an undismissed Basic Controls overlay
  invalidated their camera-sweep labels; do not spend additional full boots
  on the remaining active states without an operator confirming each capture. See
  [FINDINGS](FINDINGS.md#native-xemu-reference-and-packed-stencil-match-2026-11-11).
- Default-off presenter-source capture links Windows GDI and CPU-upload
  D3D11 submissions to verified flip records in synthetic tests, including
  PVIDEO composition. In two short, unmatched retail probes it verified one
  submission per route; remaining submissions were no-client or occluded.
  The successful submissions may predate minimization. It rejects direct
  shared-GPU capture and does not establish physical scanout, visibility or
  matching guest-snapshot pixels. Matched-scene validation and benchmark
  integration remain open; see
  [FINDINGS](FINDINGS.md#presenter-source-capture-alignment).
- The new GPU-vertex tutorial capture differs from the earlier CPU capture
  by more than 8/255 in 1,612 pixels (0.52%); the two GPU variants differ
  in 285 pixels (0.09%). An older D3D11/CPU-vertex capture differs from the
  CPU by 21.64%, with much darker background regions. The causes are not
  established, and the comparisons span different framework trees. G4 is
  not met. The CPU remains the reference; the launcher and graphical
  `build.py` runs now default to D3D11.
- Common swizzled, linear, and P8 textures now decode on the GPU; compressed
  textures with stale pitch state can upload as BC blocks. The compute
  decoder matches the CPU decoder on synthetic WARP and hardware cases.
  `RECOMP_GPU_TEX_DECODE=0` restores the CPU decoder for comparison.
  The D3D11 cache now compares source and palette snapshots on every use;
  the former approximate per-frame/sparse checks require
  `RECOMP_GPU_TEX_CACHE_APPROX=1` and can miss rewrites. Synthetic WARP and
  hardware fixtures cover same-frame and sparse-blind-spot changes. The
  memory and runtime cost of the new default has not been isolated.
- P8 metadata and the framework CPU decoder now preserve programmed
  32/64/128/256-entry lengths; invalid indices fail deterministically rather
  than reading beyond the palette. Renderer inputs use checked snapshots,
  allocation/mapping identities and, optionally, explicit suballocation
  bounds. Compatible colour aliases reconcile guest changes, and a bound
  render target is sampled from an ordered GPU copy; unsafe GPU-dirty overlaps
  are rejected. Synthetic guard, reuse, reset and alias cases exercise these
  paths; actual NV2A out-of-range behavior, unregistered suballocations and
  concurrent-write atomicity remain unresolved. These results do not establish
  retail or hardware equivalence.
- Renderer-device loss is reported and stops execution instead of silently
  completing outstanding GPU work. Mocked removed/reset/hung/driver and
  pending-query cases pass. The separate presenter's loss and resource
  boundaries are also fault-injection tested; actual device removal,
  recovery and semaphore races remain unverified.
- Ordered asynchronous visibility reports pass synthetic WARP and hardware
  fixtures. A new six-leg campaign isolated only
  `RECOMP_GPU_ZPASS=async`, reviewed all 6,903 selected captures, and found
  no visible visibility artifact or asynchronous query/device error. Async
  improved mean reviewed world cadence from 27.401 to 30.606 changes/s and
  the mean 1% low from 13.757 to 15.697/s. G3 fell from 69.367% to 65.467%.
  The 1% low remains below 24/s and G3 remains far above 10%. One
  synchronous boot stalled after flip 12 and succeeded on retry; all three
  asynchronous attempts completed. These are matched guest-surface scene
  reviews, not CPU-reference or physical-presentation equivalence.
  **Settled 2026-11-29 (user decision):** async reports and the persistent
  shader cache are now player-launcher defaults (launcher settings version 5
  moves version 4 files' saved sync and cache-off values to the new
  defaults once), after a player's world scenes
  spent 2.0–2.6 s of every 10 s on synchronous reads
  ([findings](FINDINGS.md#2026-11-29-player-report-variable-frame-rate-and-exit-crash)).
  The executable's own default and benchmark baselines stay synchronous with
  no cache. Still open: G2/G3 for the whole path; the cache's strict
  output-identity gate; a reviewed in-world comparison of sync and async on the
  current generation; and confirmation, from a player log with the new
  defaults, that the 6 fps dips were cold shader compiles.
- Both variants of the new movement campaign logged unsupported texture
  format `0x2E` (`LIN_D24S8`). Its effect is known since 2026-12-31: it is the
  shadow map, and without it the player casts no shadow. Fixed
  ([FINDINGS](FINDINGS.md#2026-12-31-characters-cast-no-shadows-on-the-gpu-renderers)).
- Experimental GPU depth aliases cover exact matching D24S8 surfaces,
  with checked guest-memory initialization, clean-owner reseeding and
  conservative rejection of conflicting writes and overlaps. This is
  synthetic coverage, not a complete guest-write or readback contract.
  An initial combined
  run rejected 29,261 depth samples in periodic reports and was stopped
  after a missing-character observation. After guest-depth seeding, one
  diagnostic recorded 19,029 accepted samples and no rejections in periodic
  reports, and a captured gameplay frame showed the character. This does not
  establish correctness across all frames. GPU window clipping is available
  behind the existing opt-in flag on D3D11 and Vulkan. Vulkan's base,
  CPU-transformed extended and gathered GPU-VSH paths pass the focused
  validation-enabled NVIDIA and AMD fixture. Neither change establishes
  original-hardware equivalence.
- User captures show very bright, bloomed vegetation and sky when facing
  toward the sun, and a darker view after turning. The cause remains open;
  no global brightness or gamma adjustment was applied. The user reported
  that bloom returned during the latest comparison; captured baseline
  frames also show heavily bloomed vegetation and sky. The user also reports
  that the bloom starts as the scripted opening ends and gameplay begins,
  while the vignette/letterbox bars fade; that timing does not establish
  whether the fade causes it.
- The user later supplied live-window screenshots of nearly the same view
  with a bright HUD-visible image and a darker HUD-absent image, and reports
  that mouse movement with the window active can make the HUD and glow
  disappear together. The images differ in size and focus and are not
  frame-locked. Report-time dump timing alone does not explain the live
  observation.
- On hardware D3D11, a synthetic zero-depth glow and HUD can disappear
  together when the legacy programmable near plane changes; the existing
  screen-zero experiment keeps both visible and still clips a negative-depth
  control. Patch 0029 adds a HUD-safe mode that keeps ordinary and
  alpha-blended zero-depth UI visible while clipping zero-depth additive
  draws; positive-depth additive geometry remains visible. CPU and WARP
  fixtures pass, and the launcher now selects it by default. This is a
  targeted response to the user's 1440p UI/bloom report, not yet a reviewed
  retail result or proof of original-hardware behavior.
- A traced bright pass samples the prior GPU depth allocation as texture
  format `0x41`. The opt-in `RECOMP_GPU_STENCIL_ALIAS=1` path reconstructs
  its packed depth and stencil on the GPU. A synthetic replay of the traced
  combiner shows that stale zero stencil can brighten its output, while a
  higher GPU stencil threshold suppresses it; actual gameplay stencil values
  and original-hardware fidelity remain unverified. The CPU rasterizer
  ignores stencil.
- The opt-in `RECOMP_GPU_DIRECT_PRESENT=1` path presents a finished GPU
  snapshot through a one-slot keyed-mutex handoff, with CPU fallback for
  pinned frames and PVIDEO. WARP and hardware synthetic tests cover the
  alias, pixel transfer, queue ordering and fallback. Submitted renderer work
  is now limited to two event-query batches, with checkpoints every 128
  operations or at flips. Default-off clean-surface readback elision avoids
  copies only when native-size 32-bit guest bytes are already coherent;
  tracked-surface flips still wait for GPU completion, and initial seeds,
  guest uploads, dirty, scaled, 16-bit and diagnostic frames still read back.
  This is not general on-demand readback.
- State-aware depth/stencil revision tracking avoids reconversion for
  read-only draws and rejects ambiguous, partial, scaled and recognized
  mirrored-RAM overlaps rather than sampling stale guest bytes. Potentially
  writing draws may invalidate even if no fragment writes; pixel-level
  write detection is not established. Synthetic device-loss injection
  covers producer and Windows presenter fail-stop boundaries; automatic
  recovery and real-driver loss races remain open.

## Direction (2026-10-30)

By the user's direction the current rendering and frame rate are accepted as
a working baseline. The next goal is playable quality: fewer render
artifacts, internal upscaling so the game can run at 4K, and audio. The G1,
G2, G3 and G4 gates in [PERFPLAN.md](PERFPLAN.md) are not formally met; the
acceptance is a judgement, so keep them as regression guards. Do not trade
the baseline away while working on the items below.

The four workstreams are largely independent. Audio touches only the APU and
host output, so it can proceed alongside the renderer work. Upscaling should
follow the artifact inventory (A1), because a larger render target makes any
existing state-tracking error harder to separate from a scaling error.
True widescreen is a separate correctness feature: it can reuse the physical
surface and shared-presentation foundation, but it must not be folded into
the internal-resolution scale or treated as a framebuffer stretch.

The user selected xemu as the rendering reference and wants mipmapping at 4K.
Audio is default-on. The xemu DSP path was implemented, but the user's
crackly, mono-sounding dialogue/gunfire report failed its listening gate;
Simple stereo fold-down is now the recommended default. The licence decision
is recorded under "Decisions" at the end.

Blood Wake remains the main prior-art source, as it was for the renderer. The
adapted-code baseline is the checkout in `.deps/bloodwake-recomp` at
`e631edddfe56d22344e9f696923aeb6d78a9e7ba`; the latest reviewed source is
v0.3.3 at `6292340705d9b863351a45ba160174a346a81688`. Both use the older
xboxrecomp v0.16.0 base, not Brute Force's current v0.18.0 tree. Follow the
AGENTS rules when adapting it: copy only generic code, preserve the applicable
notice, add new adaptations to `THIRD_PARTY_NOTICES.md`, and name the exact
source revision in the UPSTREAM entry. Its title-specific hooks, addresses
and Remastered features do not apply. Its `xemu_dsp` directory is
GPL-2.0-or-later; adopting it also means choosing this project's licence
(see C4).

## Work cadence

Implement substantial related work as a milestone, then build and run the
relevant synthetic fixtures together. Use a single alternating A/B/A campaign
of at least three runs per variant on the same generation to validate the
combined result. `--scene movement --capture` collects the stationary hold,
movement, profiles, and flip-time captures in those same runs. Do not run a
separate campaign after each small patch; use targeted diagnostics only to
resolve failures. Never trade away the CPU reference or guest-visible flush,
semaphore, report, and flip ordering.

## A. Remaining render artifacts

**Known so far** (observations are in the boundary above and in
[COMPLETED](COMPLETED.md#former-boundary-records); causes are open): bloom and
over-bright vegetation and sky that begin as the scripted opening ends, a much
darker stationary background with the packed depth/stencil alias,
black-frame intervals and a missing character in some runs, an unsupported
`LIN_D24S8` (`0x2E`) texture format, and 149 distinct unhandled GPU methods in
the CPU-path census. The CPU reference's black mission briefing (patch 0053)
and D3D11's dropped briefing glow pass are fixed, and the paired briefing
frames now match within 10% in brightness
([COMPLETED](COMPLETED.md#framework-base-generations-and-campaigns)).
Whether either renderer matches hardware in the briefing's fly-over shots
still needs an xemu or hardware reference. Upstream: contribute the
0053 depth half and fixture to #222 ([UPSTREAM](UPSTREAM.md) item 55), with
approval.

1. **Inventory before fixing.** Instrumentation is implemented and
   synthetic-tested in patch 0025: `RECOMP_GPU_AUDIT=1` observes CPU and GPU
   routes without a dummy backend, including early drops, submissions,
   rejections, software culls, clears, flips and methods by subchannel.
   The benchmark now owns a unique `gpu_audit.csv` in every enabled attempt,
   records the exact audit controls in that attempt's metadata, and rejects a
   missing or incomplete post-window snapshot instead of accepting a
   success-shaped run. Synthetic retry, disabled, malformed and native-fixture
   cases pass.
   Patch 0044 adds CPU post-clip triangle counts, separately identifies GPU
   pre-clip submissions, preserves unknown visibility, and correlates dropped
   primitive types with a bounded recent-method history. It also reports
   CPU-path `0x2E`/`0x41` bindings without claiming a texture was sampled.
   Frame traces no longer reuse stale CPU vertices for GPU programs.
   A fresh v0.17 scripted
   run produced a complete post-window report with 4,486,537 requests,
   including 1,106 unsupported line requests with 4,424 vertices, 161
   distinct unhandled methods and 22 mirror-only methods. It also produced
   CPU/D3D11 stationary and movement captures, but its scenes were not
   independently reviewed and no xemu frame was matched. The older minimized
   run remains partial. A matched operator-reviewed run still needs to rank
   unhandled and mirror-only methods and compare CPU/GPU/xemu captures rather
   than treating method counts as defects. See
   [FINDINGS](FINDINGS.md#unmatched-retail-gpu-audit-and-vertex-probe)
   and [UPSTREAM item 28](UPSTREAM.md#performance-and-gpu-back-end-candidates)
   for report semantics and limitations.
2. **Partly met: use xemu as the reference (decided).** The CPU path models no
   stencil, so it cannot settle the brightness, stencil and bloom questions.
   Run the same disc in xemu and capture matched states: the tutorial
   stationary hold, the sun-facing and turned views, and the end of the
   opening fade. The disc image and every capture stay local. Matching is
   not automatic: xemu's resolution, filtering and frame timing differ, so
   run it at the native 640x480 without upscaling or extra filtering, match
   by content rather than wall-clock time, and record the xemu version, its
   settings and the capture points in FINDINGS. Where our output and xemu's
   differ, list and classify the difference; do not assume xemu is perfect
   either. `tools/compare_frames.py` now reports neutral equal-size
   comparisons. Native stationary, turned and upward captures exist, and
   Basic Controls is matched without resizing, alignment or color correction.
   The remaining reference work is a confirmed sun-facing frame, the
   end-of-opening fade. Treat these as an operator checkpoint: unattended
   retries that cannot verify the visible state are not evidence and should
   not be repeated. Native split-screen references and layout classification
   are deferred and do not block A2.
3. **Mechanism established at Basic Controls; broader brightness, bloom and
   HUD validation remains.** Use hardware D3D11 and the existing user
   captures first to investigate why the HUD and glow can disappear together.
   Match the view and capture actual programmable vertex/clip state before
   attributing this to the near plane; GPU-program traces now label submissions
   as pre-clip with post-clip output and visibility unknown. Isolate the
   screen-zero plane and packed alias
   separately, and check the stencil threshold and packed-depth conversion
   against real gameplay values. A fresh same-generation pair with every
   other control fixed reduced xemu differences above 8/255 from 43.4320%
   with packed aliases off to 3.7119% with them on. This identifies stale
   packed stencil as the large matched-panel brightness cause, but unsupported
   untracked/concurrent guest writes, partial overlaps, scaled depth-texture
   aliases and other scenes still block a default. The attempted exact scaled
   packed path passed a scale-two synthetic glare replay but failed the fresh
   4.5x retail check: two alias-on boots omitted the player at the untouched
   spawn, while the otherwise matched alias-off control showed the player.
   Current builds reject both alias options at active internal scales. Keep
   native-resolution brightness work separate; do not reopen the scaled path
   without a fixture that covers the affected full render sequence. Explain
   and minimize any further gameplay run. Do not add a global gamma or
   brightness adjustment.
4. **Display gamma ramp (hypothesis not supported by the matched panel).** Blood Wake found that
   the toolkit's NV2A registers are plain memory, so the title's write of a
   gamma ramp to the video DAC was lost and every frame was shown as if the
   ramp were the identity. Blood Wake's missions fade in from black through
   that ramp (`bw_gamma.c`). Brute Force's opening fades its letterbox bars
   and the bloom begins at that moment, so a ramp the title sets and the port
   drops is one candidate. A static scan found code that builds three
   256-byte tables and conditionally calls a D3D-section DAC-port writer.
   One isolated, unreviewed startup-to-heuristic-hold run logged one entry,
   before the first recorded flip, with the NV2A base and an identity ramp;
   no later entry was logged by that probe. This does not rule out other
   writers or establish the ramp at the matched opening fade. The opt-in
   probe's snapshots are not atomic and do not prove completed writes or
   displayed pixels. The native xemu match is reproduced by packed-stencil
   reconstruction without a gamma adjustment, so this hypothesis is not the
   current cause. See
   [FINDINGS](FINDINGS.md#static-gamma-ramp-investigation). Obtain matched
   runtime evidence before changing presentation. Only if the title writes a
   relevant ramp, apply its own ramp at present behind a switch, as Blood Wake
   does; that differs from a global adjustment.
5. **Black frames and the missing character.** Synthetic-tested classification
   distinguishes reviewer-labelled intentional fades/solid frames from
   unexplained black, dark, solid and unchanged intervals. Movement collection
   is explicitly inconclusive and exits 2; a separate complete review needs
   a real world change and presented-frame validation.
   A zero black-hash count is not proof of visible world or character.
   Review a matched movement campaign; do not infer fades from darkness.
6. **`LIN_D24S8` (`0x2E`).** The default-off, unscaled path now snapshots
   eligible guest spans and allocation identities, reseeds clean owners and
   rejects conflicts, unsupported layouts and partial overlaps rather than
   sampling stale bytes. Synthetic fixtures cover changes, guards, lifetime
   reuse, clears, rollback and scaled rejection. Same-value and unchecked
   concurrent writes, guest reads, unknown suballocations and general alias
   semantics remain open. The CPU reference does not model stencil. Whether
   `0x2E` affects visible pixels is settled: it is the shadow map, which both
   GPU renderers now read by default without this option
   ([FINDINGS](FINDINGS.md#2026-12-31-characters-cast-no-shadows-on-the-gpu-renderers)).
   Validate matched gameplay/reference states before considering a default for
   the option; never treat this conservative detection as synchronization.
7. **Points, lines and other dropped primitives.** Synthetic audit fixtures
   now preserve primitive/input counts and bounded, temporal method context;
   they do not prove a dropped request was visible or that a method caused it.
   No generic line or point rasterization was added without independently
   verified NV2A semantics. Rank the recorded line-list requests and method
   routes in matched scenes; adapt Blood Wake's optional point contract only
   after visible use and semantics are established.
8. **GPU window clipping.** Expanded CPU, WARP and hardware fixtures cover
   multiple rectangles, incomplete state, AA and render scaling, base and
   vertex paths, clears, and depth/stencil discard side effects. CPU stencil
   is unmodeled, so that side effect is checked on GPU separately. Vulkan now
   advertises the capability and passes inclusive/exclusive, incomplete-axis,
   AA-scaled, clear, depth-write, base, extended and GPU-VSH cases with
   validation on both available vendors. Keep the switch off by default until
   matched gameplay and reference evidence settle reset semantics and
   regressions.

*Done when:* the A1 inventory lists every difference from the reference with
a cause or an accepted reason; no recurring black interval or missing
character appears across a movement campaign; and the bright/dark behaviour
is explained and settled against the reference. Keep G4 open until then.

## B. Internal upscaling for 4K (opening movies validated; gameplay pending)

**Design source (observed in `.deps/bloodwake-recomp`).** Blood Wake's
Remastered mode chooses one render scale `S`, in physical pixels per guest
screen pixel, from the output picture height divided by 480, optionally times
a supersampling factor (`bw_vfx.c`). Its presets are 720p = 1.5, 1080p =
2.25, 1440p = 3 and 4K = 4.5 (`docs/SETTINGS.md`). Guest surfaces are
allocated at the scaled physical size and are recreated when the scale
changes. Scissor, clear rectangles and window clips map from logical to
physical pixels. A finished frame goes through `bw_vfx_post.c`'s final pass
into the output (an exact copy when the scale matches, a box average when it
is larger, Catmull-Rom when smaller). Anything the guest reads is averaged
back down to its own size. MSAA, anisotropic filtering and the other effects
are separate switches and are not part of this item.

**Current milestone.** The Blood Wake-derived generic scale system now lives
in `src/gpu/render_scale.c`, with its D3D11 passes in
`src/gpu/render_scale_d3d11.c`. Colour surfaces retain logical and physical
dimensions; depth follows the physical target; scale epochs resize native
output; GPU passes seed resized targets, resolve guest-sized readback and
produce exact/box/Catmull-Rom shared output. Patch 0028 lets the existing
keyed-mutex presenter accept source dimensions independent of the guest
framebuffer while preserving flip IDs, pinned/PVIDEO fallback and capture
refusal. By user decision (2026-12-11) the launchers default to 4.5x
(2160p); the executable and benchmarks keep scale 1. The main executable and
fixtures build. The synthetic D3D11 matrix passed 234 cases with hardware
coverage enabled, and 22 launcher and three presenter cases passed. Bounded
scale-1 and 4.5x runs retained CPU-decoded opening movies, including the intro
montage. One integrated 4.5x D3D11 attempt now reached the scripted movement
window without retry, logged a 2880x2160 4:3 render size, and produced reviewed
sample gameplay frames without a panel, cinematic, missing character or
solid-black image. Mipmaps and 8x anisotropy were enabled, but the bounded
runtime diagnostic observed only a tutorial texture with no additional levels
declared. A later census (2026-12-11) found that 45–82% of world texture
bindings declare and request lower levels, all of which the switch exposes
([FINDINGS](FINDINGS.md#mip-census)); whether the selected LODs match
hardware is not established. The integrated attempt was not a
matched or A/B/A campaign, and the 3440x1440 display cannot validate native
4K output; G4/G5 remain open.

1. **Complete: scale in the D3D11 back end.** See [COMPLETED](COMPLETED.md#b-internal-upscaling).
2. **Complete: readback at the guest's size.** See [COMPLETED](COMPLETED.md#b-internal-upscaling).
3. **Current choice: one global Blood Wake-style scale; validate it per
   surface.** The traced frame renders
   into 640×480, 320×240 and 160×120 colour surfaces that are then sampled,
   plus a 512×512 depth-only pass. Screen-sized targets scale. Whether the
   downsample chain, the glow composite and the 512×512 pass should scale
   is **unverified**. The current implementation scales all tracked colour
   and depth targets, folding out guest AA factors. Hypothesis: any effect
   that uses texel offsets or
   kernel sizes in guest units must stay consistent with the surface it
   samples. Verify on the title with the A1 inventory before choosing.
   2026-12-11: the user saw correct intro-mission bloom in 480p, cache-off
   bench runs, unlike the user's usual play with 4.5x and the cache
   ([FINDINGS](FINDINGS.md#2026-12-11-30-fps-flip-pacing-trial)). Isolate
   scale from cache before changing either; the user wants that bloom kept.
   Two follow-up runs (480p with the cache, 4.5x without) also looked
   correct, so neither explains it. The user last saw the bad bloom on
   v0.18 builds, which points to the v0.19 rebase.
4. **Complete fail-closed boundary: scaled depth/stencil aliases are
   rejected.** Do not restore the packed exception until a fuller
   render-sequence fixture reproduces and prevents the 4.5x missing-player
   regression. See [COMPLETED](COMPLETED.md#b-internal-upscaling).
5. **Partly implemented: quantities measured in pixels.** Z-pass visibility counts scale with the
   pixel count, so normalise them or the title's thresholds will misfire
   and are now normalized per query segment using its starting
   physical/logical pixel-area ratio in both sync and async paths, including
   target and scale changes. Confirm the title's thresholds.
   Check point size and line width, which the title may specify in pixels,
   and the half-texel offsets in screen-space draws.
6. **Complete: controls and handoff.** Workstream E owns true widescreen;
   the picture stays 4:3. The launcher default moved to 2160p on
   2026-12-11. See [COMPLETED](COMPLETED.md#b-internal-upscaling).
7. **Partly implemented: memory and robustness.** Budget VRAM for scaled targets and reject
   unsupported scales or allocation failures with a clear error; do not
   silently reduce the scale. Initialization and live native changes now
   prepare required resources before committing the configuration or epoch;
   ordinary allocation failures retain prior resources and can be retried.
   Busy shared frames defer replacement without skipping the mutex handshake;
   non-timeout mutex ownership errors stop execution. Colour
   contents migrate, but changed-size depth/stencil contents do not; guest
   reinitialization after resize is not yet verified. A VRAM budget and device
   recovery remain open in D. Since 2026-12-31 the options menu changes the
   resolution while the game runs, through the same transaction; only changes
   to or from 480p need a restart.
8. **Synthetic hardware and one retail bring-up implemented; matched gameplay pending.** Synthetic WARP and hardware fixtures: scale 1 matches the
   current output exactly; scale 2 downsampled matches scale 1 within a
   stated tolerance on a fixture with draws, partial clears, window clips
   and render-to-texture; readback is at guest size; aliases and visibility
   counts behave as designed. The CPU rasterizer stays at scale 1 as the
   reference, so G4 comparisons are made at scale 1. WARP now covers scale
   two with draws, render-to-texture, partial clears, window clips,
   guest-sized readback, CPU-written movie frames and normalized sync/async
   visibility. Focused transactional fixtures cover injected initialization,
   colour, depth, shared-frame, readback and staging failures; retries;
   output-only changes; and mixed-AA query segments on WARP and hardware as
   applicable. Hardware also exercises a hidden live presenter resize and its
   flip-only fallback. These are synthetic, not a title run. Bounded earlier
   4.5x hardware captures show all three opening movie stages. Add a
   controlled matched gameplay and live-resize campaign, including evidence
   that depth/stencil is reinitialized. The integrated 4.5x movement attempt
   establishes only successful bring-up and representative visible gameplay.
   A focused scale-two packed-stencil glare experiment and exact/mismatch
   fixtures passed, but the completed fresh 4.5x correctness check overruled
   them: the alias-on spawn omitted the player while the alias-off control
   showed it. The current build rejects the combination. Continue ordinary
   scaled gameplay and live-resize validation with aliases off; scaled alias
   work is blocked on a reproducing full-sequence fixture, not another retail
   retry.
9. **Recast G5.** "G1 holds at 2× internal resolution" becomes a measurement
   at 1080p and 4K presets, A/B/A against scale 1, reporting distinct world
   frames and the GPU, driver and scale used. Record results in FINDINGS.

10. **Mipmaps and filtering for scaled modes: implemented experimentally;
    reference and retail gates open.** `RECOMP_GPU_MIPS=1` uploads declared
    swizzled, P8 and BC chains for 2D and cube textures and exposes their
    valid levels to D3D11 sampling. `RECOMP_GPU_ANISO=1` separately opts
    eligible mipped samplers into 8x anisotropy. Both default off in the
    executable and benchmarks; by user decision (2026-12-11) the launchers
    default to mipmaps without anisotropy. The CPU
    reference and the disabled D3D11 path remain at level zero. Linear
    textures and render-target aliases remain level-zero-only; depth/stencil
    aliases reject multi-level declarations. These paths report diagnostics;
    no levels are generated. Synthetic WARP and hardware
    fixtures cover subresources, filtering, fractional clamps, bias,
    rewrites, guarded ranges and cube edges. See
    [FINDINGS](./FINDINGS.md#experimental-mipmap-sampling-synthetic-evidence-2026-11-11)
    for the evidence and the unresolved xemu/NV2A clamp interpretation.

    The retail title's supplied chains are now established: the 2026-12-11
    census found most world bindings declare, request and can reach lower
    levels ([FINDINGS](FINDINGS.md#mip-census)), so with the switch off
    they are sampled at level zero. Next compare identical
    scale-1 frames against xemu and the CPU reference with the switches off
    and on, including mip transitions and aliases. Resolve the 4.8 clamp
    interpretation and declared cube-face spacing against stronger reference
    evidence; the launcher default rests on the census, not on that
    evidence. Generate levels only if
    evidence shows the console samples levels the title did not supply.
    Measure texture-cache cost, VRAM and distinct-world-frame performance
    with controlled A/B/A runs at 1080p and 4K; native 4K-display and
    matched retail gameplay remain external gates.

11. **FSR 1 upscaling (steps 1 to 5 done 2026-12-12, synthetic only).** AMD FidelityFX
    Super Resolution 1 (EASU edge-adaptive upsampling, then RCAS
    sharpening; MIT) would replace Catmull-Rom wherever the picture is
    upscaled for display. It changes only presented pixels: guest readback,
    the CPU reference, captures of guest surfaces and every
    synchronization point stay as they are. Its use is a picture rendered
    below the output: a 1080p or 1440p preset on a 4K display, 720p or 1080p
    on the 1440p display, and 480p or CPU-renderer frames stretched by the
    presenter. The 4.5x default on a 1440p display is downsampled by the box
    filter and is unaffected. Upstream check (2026-12-12): no open or merged
    xboxrecomp PR or issue mentions FSR, FidelityFX, upscaling or
    sharpening; Blood Wake has CAS sharpening and FXAA in `bw_vfx_post.c`
    but no FSR.
    1. *Done: vendor the source.* FidelityFX-FSR v1.0.2 `ffx_a.h` and
       `ffx_fsr1.h`, unmodified, are in `src/fidelityfx_fsr` (hashes in
       its NOTICE; `tools/embed_fsr1.py` refuses changed bytes). Settled:
       runtime `D3DCompile` with an include handler over the embedded
       headers (about 60 ms once), not a build-time fxc step
       ([COMPLETED](COMPLETED.md#b-internal-upscaling)).
    2. *Done: D3D11 producer.* `RECOMP_GPU_UPSCALE=catmull|fsr1` (default
       `catmull`) and `RECOMP_GPU_FSR_SHARPNESS` (0 to 2 stops, default
       0.2) are parsed strictly at startup. EASU writes an output-sized
       `R10G10B10A2_UNORM` intermediate owned by the shared-frame
       transaction, and RCAS writes the shared frame. Both apply only
       where Catmull-Rom was chosen. The Vulkan presenter now draws the
       same passes (step 7). Step 5's flat, edge, checker, NaN, constant, resize and
       injected-failure gates are covered by synthetic WARP and hardware
       fixtures ([FINDINGS](FINDINGS.md#2026-12-12-fsr-1-d3d11-producer-synthetic)).
    3. *Done: framework presenter.* Toolkit patch 0059
       (`RECOMP_PRESENT_FILTER=fsr1`, `RECOMP_PRESENT_FSR_SHARPNESS`) covers
       the frames `gpu_present.c` enlarges itself. Its fixture and
       [UPSTREAM](UPSTREAM.md) item 62 are in place. It is not filed
       ([COMPLETED](COMPLETED.md#b-internal-upscaling)).
    4. *Done: launchers.* Upscaling (Smooth, Sharp pixels, FSR 1) sets both
       filters, and FSR 1 sharpening sets both sharpness variables, in the
       Tk launcher and `recomplauncher.json`. Smooth stays the default
       until the user has reviewed FSR in play.
    5. *Done: synthetic gates.* D3D11 with step 2, presenter with step 3,
       launchers with step 4, and failures of the producer's FSR pass at
       publish time: the `shared-resolve` hook and new constant-write
       failures before EASU and between EASU and RCAS. Each leaves the
       presenter on the CPU picture with nothing submitted
       ([FINDINGS](FINDINGS.md#2026-12-12-fsr-1-publish-failure-synthetic)).
    6. *Retail gates (in progress).* Done: `RECOMP_GPU_UPSCALE_TIMING`
       and `RECOMP_GPU_UPSCALE_CAPTURE`, which runs both filters on the same
       frame, so pairs match without a matched state across runs. One
       retail run timed FSR 1 at about 50 µs per frame and captured 17 pairs
       ([FINDINGS](FINDINGS.md#2026-12-12-fsr-1-retail-timing-and-matched-captures-at-720p)).
       It was a 1.33x upscale, not 2x: the 1440p display is at 150%
       scaling and the game was not DPI-aware ([UPSTREAM](UPSTREAM.md) item
       63). With patch 0060, a second retail run on that display gave a
       true 2x, 960x720 to 1920x1440, at about 115 µs per frame for FSR 1.
       It captured 18 matched 2x pairs in `analysis\upscale-capture-20261212-2x`
       ([FINDINGS](FINDINGS.md#2026-12-12-dpi-aware-window-and-true-2x-fsr-1-at-720p-retail)).
       Remaining: have the user review those pairs for the HUD text, movies
       and the aliased edges the title does not anti-alias. Any frame-rate claim (for example FSR
       from 1080p against the 4K preset) needs the same-generation A/B/A
       protocol, reporting distinct world frames.
    7. *Done 2026-12-14 (synthetic): Vulkan.* The Vulkan presenter
       compiles the same headers to SPIR-V and draws box, Catmull-Rom and
       FSR 1 by the D3D11 rules (F-V3 step 1;
       [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice)).
       RCAS alone at 1:1 and an FXAA pre-pass (Blood Wake prior art) are
       separate options, not part of this milestone; they and the other FSR 1
       improvements are in
       [B-U](#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30).

*Done when:* the 4K preset runs a scripted movement campaign with the output
matching the scale-1 picture on average once downsampled, no scale-specific
artifacts that the fixtures do not cover, and G5 is recorded.

### B-U. Better FSR 1, then FSR 3.1 and FSR 4.1.2 (planned 2026-12-30)

**Status (2026-12-31):** U2 is done. U3 is implemented, captured in one
retail run and now a switch in both menus, but unreviewed. U1 has its table for a
fast and a slow GPU. A lower render size does not raise the frame rate on either,
because the CPU is the limit. The user decided to go on with U6 onward (decision 5).
U6's census and U9's probe exist and pass synthetic tests. The census has two
runs of the tutorial and needs one with combat in a mission; the probe needs a GPU that is offered FSR
4.1.2. Nothing else here is implemented. This section
improves the FSR 1 path that item 11 built, then adds temporal upscaling: FSR
3.1 for any capable GPU, and FSR 4.1.2 for supported AMD GPUs, including the
handhelds and laptops that run its lightweight ("Lite") model. The design,
the inputs table and the hardware table are in
[RENDERING](RENDERING.md#upscaling); the evidence is in
[FINDINGS](FINDINGS.md#2026-12-30-fsr-1-fsr-31-and-fsr-412-feasibility-source-review).

Three facts shape the order:

- FSR 3.1 and FSR 4 need the same inputs, and the renderer produces almost
  none of them. The foundation (U6, U7) is most of the work; FSR 4.1.2 is a
  small step after it.
- AMD ships these for Vulkan and Direct3D 12 only. Temporal upscaling is
  therefore Vulkan-only here, and D3D11 keeps FSR 1.
- AMD's DLL selects the lightweight model from the GPU. There is no "Lite"
  option to add: supporting FSR 4.1.2 supports it.

Guest readback, the CPU reference, and PFB, semaphore, report and flip
ordering do not change in any step, with one exception: U3 changes which
texture levels are sampled, so with it on, readback at a scaled resolution
changes slightly. Every new option is off by default.

**FSR 1, on both renderers.** No new dependency.

1. **U1: Review and baseline.** *In progress.* The timer and the comparison
   of several render sizes in one launch are done
   ([COMPLETED](COMPLETED.md#b-internal-upscaling) item 16). Remaining:
   - The user reviews the 18 matched 2x pairs (item 11 step 6).
   - Record GPU time per frame at different render sizes on a slower GPU, with
     nothing else using it. One launch covers all sizes on the same still scene
     (`bench.py --scale-steps`,
     [USER_GUIDE](USER_GUIDE.md#d3d11-vulkan-and-benchmark-diagnostics)). The
     RTX 5070 is done: 5.0 ms per flip at 720, 960 and 1440 lines, 5.1 ms at
     2160, and a 30 ms flip interval at each, because the CPU is the limit
     ([FINDINGS](FINDINGS.md#four-render-sizes-in-one-launch-rtx-5070)).
     This PC's integrated Radeon is done too, through Vulkan
     (`RECOMP_VULKAN_DEVICE`), after its shaders were fixed
     ([COMPLETED](COMPLETED.md#b-internal-upscaling) item 19): 10.8, 10.7, 13.9
     and 15.3 ms per flip at 480, 720, 1080 and 1440 lines, and a flip interval
     of 27 to 29 ms at each. The CPU is the limit here as well
     ([FINDINGS](FINDINGS.md#a-sixth-radeon-launch-35-to-63-flips-per-second)).
     The tester's ROG Ally would be a third GPU.
   - Optional: shorten the stop when the tutorial loads in the first launch on
     the Radeon, where 33 new shaders took 4.8 seconds. The driver's cache
     removes it from the second launch on ([FINDINGS](FINDINGS.md#a-seventh-radeon-launch-the-driver-kept-the-shaders)).
     Two ways: make the clipping step of the vertex shaders cheaper to create,
     or create several at once on other threads.
   - **CPU cost (in progress).** The CPU limits the frame rate on both GPUs. The
     largest cost, on the game thread, is fixed, and so are the largest on the
     renderer thread of both renderers
     ([COMPLETED](COMPLETED.md#b-internal-upscaling) items 20 to 22). The renderer
     thread is still the limit
     ([profile](FINDINGS.md#2026-12-31-a-d3d11-launch-two-needless-calls-per-draw)).
     Scripted play now runs at 146 flips per second with Vulkan on the Radeon and at
     156 with D3D11 on the RTX 5070, in one launch each. In this order:
     1. On D3D11, compare the finished picture in place during the write-back, as
        Vulkan does for surfaces. It is copied twice per flip now.
     2. With the next launch, confirm what the cheaper GPU timing saves
        ([COMPLETED](COMPLETED.md#b-internal-upscaling) item 23). Launches with GPU
        timing up to executable `7fb7bb00ed4a` do not compare directly with later
        ones: about 1 ms of each of their flips was the timing.
     Alternating runs, as the plan asks for, need the user's approval for more
     launches.
   - Decide about vertices with w = +infinity. The CPU path draws them at w = 1,
     and both GPU renderers drop their triangles
     ([RENDERING](RENDERING.md#vertex-processing-and-pixel-combiners)). Count
     them in a launch made for another reason, then change both renderers
     together if the game has any.
   - Consider not drawing a refresh that would show the same picture again, on
     both renderers. Measure the cost of a repeated refresh first. With the CPU
     as the limit, it would mostly save power.
   - Have the user review the picture with the repeated-refresh fix
     ([COMPLETED](COMPLETED.md#b-internal-upscaling) item 17). The
     counters confirm the fix in play on both renderers.
     Review U3 only with the fix in place, because the defect hid part of
     its effect. Then measure again: timings made before the fix include an
     extra upload and filter pass per repeated refresh.

   *Gate:* a table of what a lower render size saves.
   If the game is limited by the CPU at every size, upscaling is an
   image-quality feature only, and the user decides whether U6 onward is
   still worth it. One launch per GPU is enough if nothing else uses the GPU.
   *Met on two GPUs, an RTX 5070 and an integrated Radeon with two compute
   units: the CPU is the limit at every size, up to 1440 lines on the Radeon.
   The user decided on 2026-12-31 to go on (decision 5).* AMD's own
   times for the lightweight model are 2.5 ms on a Ryzen Z2 Extreme and 5.6 ms
   on a Z2 A at 1920x1080, so on a handheld a lower render size must save more
   than that before FSR 4 can raise the frame rate.
2. **U2: Modes relative to the output.** *Done 2026-12-30*
   ([COMPLETED](COMPLETED.md#b-internal-upscaling) items 14 and 24).
   `RECOMP_GPU_SCALE_RATIO` renders at 1/1.3, 1/1.5, 1/1.7 or 1/2 of the output per
   axis on both renderers, and both launchers offer it as Ultra Quality, Quality,
   Balanced and Performance. FSR 1 beyond 2x per axis is logged. Performance has had
   one retail run on D3D11; the others, and Vulkan, have had none.
   Remaining: the framework presenter, which enlarges the 480p preset and
   CPU-renderer frames on D3D11, does not log it.
3. **U3: Mip bias.** *Implemented 2026-12-30, off by default*
   ([COMPLETED](COMPLETED.md#b-internal-upscaling) item 15).
   `RECOMP_GPU_UPSCALE_MIP_BIAS=auto` adds log2(render height / output
   height) to the guest's bias on samplers that already use mips; a number
   from -4 to 0 sets a fixed bias. The sampler fixtures pass on both
   backends, and nothing changes when the picture is not enlarged.
   One retail run captured it on and off: textures are visibly sharper, and
   shimmer is not settled ([FINDINGS](FINDINGS.md#2026-12-30-upscaling-mip-bias-on-and-off-retail-captures)).
   Since 2026-12-31 it is the option **Sharper textures** in both menus, off by
   default. It changes at once, so it can be compared in play.
   *Reviewed 2026-12-31:* at Quality on a 1440p screen the user saw no obvious difference, so it
   stays off by default. A look at Performance, where the bias is stronger, is optional. FSR 3.1 and FSR 4 ask for a further -1.
4. **U4: Draw the HUD at output size.** Mark the end of the world scene in
   stream order with the title markers E5 also needs
   ([UPSTREAM](UPSTREAM.md#performance-and-gpu-back-end-candidates) item 40),
   not by guessing from raster state. Upscale there into a picture-sized
   presentation target, and draw the HUD into both that target and the guest
   surface. Do it with FSR 1 first: it has no history, so a wrong boundary is
   easy to see. *Gate:* with markers off or missing, output is identical to
   today; guest readback is identical in every mode; the user reviews the
   HUD, menus, fades and movies.
5. **U5: Smaller options, each judged on captures.** An FXAA pass before EASU
   (Blood Wake is prior art), kept off the HUD once U4 exists; RCAS alone at
   1:1; and presenting CPU-written movie frames on D3D11 from the guest's own
   pixels, as Vulkan does, instead of through the bilinear seed.

**Temporal foundation, on Vulkan.**

6. **U6: Draw-matching census, a go/no-go step.** *Tool done 2026-12-31; two
   runs of the tutorial, no missions* ([COMPLETED](COMPLETED.md#b-internal-upscaling) item 26,
   [USER_GUIDE](USER_GUIDE.md#counting-draws-that-can-be-matched)). The hash matched 99.3%
   and 98.7% of the solid world's pixels at 0.22 and 0.32 ms a frame, so it looks strong
   and fast enough without a framework change. Blended draws covered the screen 3.3 and
   7.4 times, with 61% and 36% of their pixels matched
   ([FINDINGS](FINDINGS.md#2026-12-31-zooming-stopped-the-game-on-vulkan-and-the-first-draw-census)).
   Combat in a mission and the user's decision are still open. Count how many world draws,
   and how much of the screen, can be matched to the same draw one frame
   earlier. Start with a hash of the program, indices and object-space
   inputs, which needs no framework change. Record which world batches are
   blended or transformed on the CPU, and confirm the camera's near, far and
   field of view from the existing camera trace. *Gate:* measured coverage
   when stationary, moving and in combat, and the user's decision to
   continue. Add a framework draw identity
   ([UPSTREAM](UPSTREAM.md#performance-and-gpu-back-end-candidates) item 67)
   only if the hash is too weak or too slow.
7. **U7: Produce the inputs.** One jitter value per frame on world batches;
   motion vectors from running the vertex program again with the previous
   constants and inputs, with camera reprojection for unmatched pixels; a
   depth copy; a reactive mask from blended draws; camera values, frame time
   and a reset on cuts. *Gate:* a quad moved by a known distance gives exactly
   that vector; a still scene gives zero vectors whatever the jitter; output
   is identical when off; NVIDIA and AMD fixtures are validation-clean; and
   the title's visibility counts are compared with jitter on and off.

**Upscalers, on Vulkan.**

8. **U8: FSR 3.1.** Build AMD's MIT source from a pinned commit, compiled to
   SPIR-V by the pinned DXC at build time as the FSR 1 passes are, with its
   licence and notices. Both local GPUs should be able to run it, so it can
   be validated here. *Gate:* fixtures for resize, a missing device feature
   and injected failures; GPU time and memory recorded; and a user review
   against FSR 1 and native rendering, covering ghosting behind characters,
   particles, thin geometry, the HUD and camera cuts.
9. **U9: FSR 4.1.2, including the lightweight model, for testing.** The
   tester supplies AMD's signed DLL (decision 1 below); nothing in the
   repository, setup or a release provides it. *The standalone probe is done
   (2026-12-31;* [COMPLETED](COMPLETED.md#b-internal-upscaling) *item 25).* On both
   GPUs of this PC the DLL offers FSR 3.1.6 and 2.3.4, not 4.1.2
   ([FINDINGS](FINDINGS.md#2026-12-31-what-amds-fsr-library-offers-on-this-pc)).
   *Next:* the tester runs it on the ROG Ally, whose Ryzen Z1 Extreme AMD does not
   list, so expect 3.1.6
   ([USER_GUIDE](USER_GUIDE.md#testing-amds-fsr-library-on-another-pc)). Only if
   it reports 4.1.2 there can the lightweight model be tested in the game.
   Then load the DLL from a folder the tester names, accept only the pinned
   hash, enable the device features it needs only when it is selected, and
   log the active provider and version. *Gate:* a missing or unknown DLL and
   an unsupported GPU each stop with a readable reason (testable on the RTX
   5070); a tester confirms the version, picture and GPU time on a
   lightweight device, and on a full-model GPU if one is available. Claim
   support only for models somebody has run.
10. **U10: Launchers and guide.** Extend the Upscaling choice with FSR 3.1,
    disable it for D3D11 with the reason shown, and document hardware and
    costs. FSR 4 stays an environment-only test option until the user decides
    otherwise. The default changes only by user decision.

**Frame rate, on both renderers.**

11. **U11: Lock the frame rate to the display (asked for by the user, 2026-12-31).** An option, off by
    default, in the launcher and the in-game menu, mainly for handhelds: the game draws no more frames than
    the display shows, which saves power and heat. VSync does not do this. It only keeps the window from tearing,
    while both renderers go on drawing frames that nobody sees.
    *Built 2026-12-31 (synthetic):* **Frame rate limit** in both launchers and the menu, `RECOMP_GPU_FRAME_LIMIT=refresh`, for
    both GPU renderers. The renderer waits at the end of a flip, outside any lock and outside the graphics queue, and only
    adds time: PFB, semaphore and flip holds are as they were. In a window on a 144 Hz screen usually at least 96% of the refreshes showed one new frame, and
    frames longer than a refresh kept their speed
    ([FINDINGS](FINDINGS.md#2026-12-31-a-frame-rate-limit-at-the-screens-refresh-rate)).
    *In the game 2026-12-31:* one Direct3D 11 session switched it off, on, off and on. It held 144 Hz and saved about 7 W on the graphics card, but
    little on the processor, where the game keeps about two cores busy while the renderer waits.
    *Found 2026-12-31:* a large part of that is the game's polling for the PFB flush. In a model of the two threads, sleeping instead
    (`RECOMP_PFB_FLUSH_WAIT=1`, built in November, off by default) saves 6 to 9 W at the same speed while the GPU thread is the slower one, as in the profile
    ([FINDINGS](FINDINGS.md#2026-12-31-what-the-processor-does-while-the-renderer-waits)). The wait now also survives a computer that sleeps (patch 0072).
    *Measured in the game 2026-12-31:* one Direct3D 11 session that took turns between the two waits. Sleeping took 4 to 5 W off the processor and the game thread from
    0.84 to 0.17 cores. Where the limit held, the flips were the same; where the renderer could not reach it, about 3% fewer. The user noticed no issues
    with the option.
    *Decided 2026-12-31 (user):* the sleeping wait goes with the limit, and follows it in the menu. Without the limit the game polls as before. Built with
    framework patch 0074. One Direct3D 11 session changed the limit in the menu while playing: the wait followed within about a second each time
    (main thread 0.2 cores with it, 0.84 without).
    *Open:* a handheld; a computer that really sleeps and wakes up with the limit on; the same with Vulkan in the game. Possible later, only if asked for: a limit of half the refresh rate, for handhelds that
    do not reach the full one.
    *Gate:* a test shows that flips follow the refresh rate, with
    steady spacing, and that a frame longer than a refresh is not slowed down further by the limit (done); the user tries it in the game (done, no issues).

**Order.** U1 to U5 run beside F-V (decision 4). U4 shares its markers with
E5, so build them once, here, for both. U6 needs no presentation work and can
follow U1. U7 to U9 wait
for F-V2 (native Vulkan presentation as Vulkan's default) and F-V5 (matched
parity), because a temporal upscaler would hide or amplify errors in the
frames it accumulates.

**Decisions (user, 2026-12-30; the fifth 2026-12-31):**

1. **AMD's closed DLL may be used for testing when it is available, but it is
   not part of this repository.** Do not commit it, package it in a release
   or download it during setup. FSR 3.1 is built from AMD's MIT source, so
   nothing else depends on the DLL. Offering FSR 4 to players in general is
   not covered by this decision. It would first need an answer to the GPL
   question: the executable links the GPL-2.0-or-later DSP, and FSR 4 has no
   public source.
2. **FSR 3.1 and FSR 4 are Vulkan-only.** D3D11 keeps FSR 1.
3. **One of the project's users will test on a ROG Ally with a Ryzen Z1
   Extreme (user, 2026-12-31).** That chip is not on AMD's list for the lightweight
   model. The ROG Xbox Ally (Ryzen Z2 A) and ROG Xbox Ally X (Ryzen AI Z2 Extreme) are
   ([FINDINGS](FINDINGS.md#2026-12-30-fsr-1-fsr-31-and-fsr-412-feasibility-source-review)).
   U9's probe on the tester's device will show what the DLL offers there. If that
   is not 4.1.2, the lightweight model needs another tester, and this device
   tests FSR 3.1 (U8) instead.
4. **The FSR 1 work (U1 to U5) runs beside the Vulkan work (F-V).** U6 onward
   keeps the order above.
5. **U6 onward goes ahead (user, 2026-12-31).** The user asked for more FSR
   options, FSR 4.1.2 with its lightweight model on the ROG Ally included, and for
   Vulkan to leave its experimental state. That answers U1's question. U6's own
   gate, a decision on the measured coverage, still applies.

*Done when:* U1 to U5 meet their gates or are closed with a reason; FSR 3.1
passes U8 on NVIDIA and AMD; FSR 4.1.2 passes U9 on the tester's hardware or
is closed with a reason; and with every option off the output is unchanged.

## C. Resolve game-audio quality

**Implemented and verified:** audio is default-on, with Simple stereo
fold-down as the default and Accurate (the vendored xemu DSP) as an
experimental option. Lifecycle, licensing, channel-routing and
host-continuity evidence is in [COMPLETED](COMPLETED.md#c-game-audio). The
v0.18 default Simple path passed bounded CPU and D3D11 Basic Controls smokes
without an underrun or starvation diagnostic; Accurate, listening and
long-session acceptance remain open. The user's gameplay listening pass found
the fixed Simple path improved but not fully correct; the remaining symptom
was not characterized before the user deferred further audio work.

**Sound does not return after the audio device is lost (found 2026-12-31).** Fixed in framework patch
0067 and tested outside the game ([FINDINGS](FINDINGS.md#2026-12-31-the-sound-comes-back-after-windows-loses-the-audio-device),
[UPSTREAM](UPSTREAM.md) item 72). A session with the fix had normal sound, but no device was lost in it. *Gate:* in one game session, change or restart the audio device; the
sound returns, and the log names the loss and the return.

**Remaining validation**

1. **Deferred:** resume with a focused listening report for the fixed Simple
   build (dialogue, gunfire, panning strength/direction, crackling, missing
   cues, balance, and ambience) and isolate the remaining symptom.
2. If Accurate is pursued further, isolate its independent narrow/crackly
   output in GP mixbins, EP processing, or FIFO routing; compare matched
   captures rather than host counters alone.
3. Record distortion, missing or duplicated cues, dialogue/music balance,
   stereo reversal, spatial/reverb behavior, and cutscene synchronization.
4. Repeat host-continuity probes only if the listening route reaches a
   materially different audio-heavy scene or exposes a symptom.
5. The mono-HRTF correction merged as
   [sp00nznet/xboxrecomp#298](https://github.com/sp00nznet/xboxrecomp/pull/298)
   and local patch 0035 was removed; do not bundle follow-up changes with the
   external-DSP series. The remaining 0030-0034 changes still require their
   generic pieces and policy changes to be split before upstream review.
   Compare #341 pacing without the retired 0033 policy against a controlled
   priority/MMCSS alternative before considering its restoration.
6. Do not import Blood Wake v0.3.0's native DSP, WASAPI path, or bit-exact hot
   loops while audio is deferred. If work resumes, first assess its
   off-thread device-rebuild and MMCSS policy against the existing XAudio2
   reference, then consider native DSP only with interpreter lockstep and the
   existing GPL obligations.
7. Do not cherry-pick draft sp00nznet/xboxrecomp#344. Brute Force explicitly
   selects eight buffers, so its proposed six-buffer Windows default would not
   alter this title's path. Repeat host-continuity and listening checks on
   v0.18's merged #341 before changing queue or worker policy.

*Done when:* after audio work resumes, a human listener signs off the fixed
Simple scene list above, the Accurate defect is either fixed or remains
explicitly experimental, and at least one additional audio-heavy gameplay
scene stays free of host underruns if it differs materially from the validated
Quick Campaign route.

Automated captures establish valid transport and bounded signal properties;
they cannot establish that dialogue, effects, music, or reverb sound correct.
Stereo remains the acceptance target.

## D. Remaining pipeline and compatibility work

From the 2026-12-26 review of the open issues:

- **Reinforcement crash (#7, #11).** The missing function is seeded
  ([COMPLETED](COMPLETED.md#d-pipeline-and-compatibility)). Remaining: play
  the first mission past the reinforcements, locally or through a player.
- **Untouched disc images (#6).** Both executable forms are accepted.
  Remaining: confirm the untouched SHA-256 with a player's own image.
- **Tutorial load stall (seen locally 2026-12-11 and 2026-12-30).** A file
  read fails with an unknown Windows error and the game stops drawing
  ([FINDINGS](FINDINGS.md#2026-12-30-the-tutorial-load-stall-again-at-12-raster-threads)).
  Patch 0063 now logs the Windows error, handle and file in the launch's
  `xbox_kernel.log`. Next: read that log when it happens again, in a benchmark
  or in play.
- **Tutorial freeze (#11).** Flips stop while interrupts and kernel calls
  continue ([FINDINGS](FINDINGS.md#2026-12-26-crash-when-mission-1s-reinforcements-arrive)).
  A local launch stopped in the same way on 2026-12-30. The likely cause, a lost
  wake-up in the pushbuffer walk, is fixed by patch 0065 but not proven
  ([FINDINGS](FINDINGS.md#2026-12-30-a-lockup-in-play-the-pushbuffer-walk-could-lose-a-wake-up)).
  Next: a diagnostic that logs the fence's time, the GPU's semaphore, `DMA_PUT`,
  `DMA_GET` and each guest thread's state when flips stop for several seconds. Then
  a release with the fix, and a new log if it still happens.
- **Segment queue.** `RECOMP_NV2A_SEGMENTS=1` (optional, off) still writes
  `DMA_GET` late and can lose the same wake-up. Fix it before using it again.
- **Black screen with asynchronous visibility (#8).** Synchronous fixed it
  for the player. Next: ask for a log and the GPU model.
- **Depth-of-field blur (#9).** Likely cause found and fixed 2026-12-31: by default the GPU renderers read old
  memory instead of depth ([FINDINGS](FINDINGS.md#2026-12-31-the-zooms-blur-now-goes-by-the-real-distance)). A second fault, which
  blurred the upper-left quarter when the depth was read correctly, is fixed too
  ([FINDINGS](FINDINGS.md#2026-12-31-the-blurred-quarter-of-the-zoomed-picture)). Zooming in the
  tutorial uses the same effect, and the user found the picture good there on both renderers. *Next:* the player
  tries it after the next release. They also ask for a way to turn the effect off.
- **Character waist-deep in a hillside (#10).** Needs the level and place, to
  tell a port defect from the original game's behaviour.

Open after PR #13 (European executable, Visual Studio 2026 and geometry-shader
clipping; [FINDINGS](FINDINGS.md#european-pal-executable)):

- Regenerate from the European executable with the current seeds, check
  `0x1D8F0` and `0x2E490` in it, and play its campaign.
- Build the `ltcg` compiler profile with Visual Studio 2026. The workaround
  for its compiler stall is set per source file, which link-time code
  generation may ignore.
- Measure the geometry shader's cost in an A/B/A run with
  `RECOMP_GPU_VSH_GS_CLIP`.

Checks from the 2026-12-15 review of an independent loader for the same
executable ([FINDINGS](FINDINGS.md#other-findings-from-the-review)); each
is their observation until checked here:

- **Mission E01 heap.** The game sizes its big-block heap from
  `MmQueryStatistics`; with 12,000 available pages E01's object data did not
  load and the mission crashed later. The heap is sized once per boot. On
  2026-12-15 patch 0007 reported 13,444 pages at `0x68020`, a
  36,384,768-byte heap. Their working value was about 13,623 pages
  ([FINDINGS](FINDINGS.md#2026-12-15-big-block-heap-size-at-boot)).
  Remaining: load E01 and confirm that `objects-e01.ipn` loads and the
  mission runs. E01 is the third campaign level, after m01; it needs the
  campaign level route below. This also gives
  [UPSTREAM](UPSTREAM.md) item 6a a second load point.
- **M01_b with the packed stencil alias.** One run (2026-12-16) removed the
  overbright lighting but dropped every character and ran at about 7 fps
  (flips); about 60–120 textures per flip overlapped tracked depth in an
  unsupported way and their draws were skipped
  ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records)).
  Diagnostic and profiled runs (2026-12-16) found both causes. The dropped
  texture is the 512x512 `0x2E` shadow map, which needs
  `RECOMP_GPU_DEPTH_TEXTURE=1` alongside the alias. The slowdown is
  `begin()` re-probing the whole guest depth surface (`VirtualQuery`, copy,
  compare) on every draw while either depth-view option is on
  ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records)).
  With both options on, characters drew and the lighting was not blown out.
  *Done 2026-12-16, synthetic:* the probe now runs once per depth surface
  per NV2A pass (`RECOMP_GPU_DEPTH_PROBE=draw` keeps the old behaviour);
  the D3D11 suite passes. *Done 2026-12-16, synthetic:* the alias now
  turns on `0x2E` depth sampling unless `RECOMP_GPU_DEPTH_TEXTURE=0`. Next,
  with approval: one M01_b run with the alias alone to measure the rate
  with the per-pass probe. With the launcher settings (4.5x, aliases off)
  the lighting was normal at about 54 fps; which setting removes the native
  overbright lighting (HUD-safe near-zero clipping, asynchronous
  visibility, scale, mipmaps) is open. *Hypothesis (review, 2026-12-16):*
  stale stencil in the bright pass causes it, and HUD-safe clipping hides
  it by dropping the additive glow
  ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records),
  *Narrowing the overbright candidates*). Two runs, with approval: native,
  aliases off, HUD-safe on; then 4.5x with `RECOMP_PROGRAM_NEAR_ZERO=0`.
  For the vignette, one CPU-renderer run at that shot would show whether
  the defect is D3D11-specific; keep the renderer output this time. Open
  with every setting: in the vignette after Brutus is freed no characters
  appear and the heat-vision effect shows nothing; with the aliases on, the
  vision-mode demonstration also had missing square blocks. The aliases
  stay default-off. On 2026-12-31 a dark soldier in the tutorial was traced to a shadow map that was never
  cleared, and fixed; the user confirmed it in the game ([FINDINGS](FINDINGS.md#2026-12-31-the-dark-soldier-his-shadow-map-was-never-cleared)). Missing polygon offset, found on the way, is fixed
  too ([FINDINGS](FINDINGS.md#2026-12-31-the-gpu-renderers-ignored-polygon-offset)), but did not cure him.
  With the default settings the shadow map is now read without the aliases
  ([FINDINGS](FINDINGS.md#2026-12-31-characters-cast-no-shadows-on-the-gpu-renderers)). *Next:* repeat the M01_b
  run with the aliases on, and one with them off: its shadow map has the same address, so its missing characters may have the same cause.
- **Rescue Brutus depth of field.** Check whether the "and Brutus" cutscene
  shot goes dark on D3D11: it reads the depth buffer as colour format `0x12`,
  which the stencil alias does not cover. Static check done 2026-12-15: the
  CPU path already reads host depth for `0x12`, while D3D11 reads stale guest
  bytes or rejects the texture ([FINDINGS](FINDINGS.md#other-findings-from-the-review)).
  The packed alias (`RECOMP_GPU_STENCIL_ALIAS=1`, still default-off) now
  covers `0x12` and `0x1E`. Its synthetic fixture matches the CPU path
  ([FINDINGS](FINDINGS.md#2026-12-15-depth-read-as-linear-colour-synthetic)).
  Since 2026-12-31 D3D11 and Vulkan read the drawn depth without any option
  ([FINDINGS](FINDINGS.md#2026-12-31-the-zooms-blur-now-goes-by-the-real-distance)).
  Remaining: run the shot on CPU and on D3D11 with the alias off and on, and
  compare. This needs the campaign level route below, into m01.
- **Campaign level route.** Every
  campaign level should be testable without playing through the ones before
  it. The campaign has 18 levels and 39 zone bundles
  (`campaign_save.py levels`). Steps:
  1. *Done 2026-12-15, static:* the per-level records in `campaign.xmb`,
     their completion bits, and the Mission Select status logic
     ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records)).
  2. *Done 2026-12-15, synthetic:* a BXML encoder (all 759 descriptors and
     the local saves round-trip to the same tree) and `tools\campaign_save.py`,
     which seeds a save root with the levels before a chosen level completed.
  3. *Partly done 2026-12-16:* the seeded save now loads. The word at
     `0x0C` is a CRC of the file, which the boot-time slot loader
     `sub_0007AB60` checks, and `campaign_save.py seed` now writes it. With
     tutorial and m01 completed, loading the slot still played the campaign
     intro and started the tutorial; the game kept the seeded records
     ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records)).
     All three runs allowed for this campaign are used. *Done 2026-12-16,
     static:* a loaded campaign continues in the zone whose name hash is in
     `campaign/#fa24c672`. Every save holds `tutorial` there
     ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records),
     *Start zone*). *Done 2026-12-16, tool only:* `campaign_save.py seed`
     writes the target level's first-zone hash there (or `--start-zone`),
     and the level's order number to `#f8ea029f`; checked on all 39 zones
     of the local data. *Done 2026-12-16, one retail run:* a slot seeded
     with `--next e01` loads to a mission list holding the tutorial, m01 and
     e01; choosing e01 opened `E01.tgz` and the mission started
     ([FINDINGS](FINDINGS.md#2026-12-15-campaign-saves-and-level-records)).
     *Done 2026-12-16, one retail run:* `--start-zone M01_b` opened
     `M01_b.tgz` (not `m01_a.tgz`) and started m01 partway through. Open:
     which fields fill the mission list, and the overbright lighting seen at
     some angles in M01_b, not yet attributed to a render option.
  4. A bench option that seeds the save, scripts the menu route to a level,
     and detects the world. It records load errors and holds for a fixed
     time under scripted input. Zones after a level's first (`_b`, `_x`,
     ...) can be selected by the save's start zone (shown for `M01_b`).

  A sweep of every level needs a run per level and renderer, so each sweep
  needs approval beyond the three-run limit.
- **Aim assist under mouse aim.** Decide with the user whether mouse aim
  should switch off lock-on and stick friction/magnetism (addresses in
  FINDINGS) before changing anything.
- **Game clock.** Confirm how the generated code handles the `rdtsc` in XAPI
  `QueryPerformanceCounter` (`0x2F2986`) and Bink's timer (`0x377780`).

The directly implementable texture, P8, checked-copy, diagnostic and
display-awake candidates below are synthetic-tested; their external
correctness and measurement gates remain open. The complete D3D11 matrix
passed 423 cases (2026-12-15) with WARP and the RTX 5070 hardware adapter; the framework
memory, decoder, PFB and display-awake fixtures passed 17 cases, and the
separate synchronization, presenter, pushbuffer and toolkit suite passed 61.
These are synthetic results, not a title comparison.

- RecompLauncher support has shipped since release `v0.1.0`; the latest
  release is `v0.1.7` (tagged 2026-12-27), on xboxrecomp v0.19.0. The release
  history is in [COMPLETED](COMPLETED.md#d-pipeline-and-compatibility).
  The game is in RecompLauncher's catalog, and the README leads with that
  path (2026-12-26). Remaining: install the latest release through the
  catalog and confirm setup, the settings page and Play. The catalog page
  says only the North American release is supported; update it once a release
  supports the European one. Add Redump sizes and CRC32s to the manifest's
  `dumps` only after verifying them against Redump. Larger gaps against the
  Recomp Standards: accept an extracted game folder besides disc images, and
  start through a native executable so the launcher's ReShade looks can be
  enabled. The executable started directly still uses the framework's save
  defaults rather than the [data folder](USER_GUIDE.md#data-folder).
- **Options menu in the game (branch `uirefactor`).** Implemented and
  synthetic-tested on 2026-12-31, and used in two D3D11 runs
  ([COMPLETED](COMPLETED.md#d-pipeline-and-compatibility)). The presets changed
  the resolution and upscaling in play on D3D11. Open:
  - use the rest of it in the game: the mouse wheel, a real controller, changing
    VSync in play, changing the resolution in play on Vulkan, and restarting from
    the menu under each launcher. Check that the picture and the controls are
    right afterwards;
  - look at it on a real handheld, and try touch;
  - decide on the controller combination. RB is the game's White button, so
    holding RB first may use a special ability. Back + Start and both stick
    clicks are offered instead;
  - decide whether opening the menu should pause the game. Holding flips would
    break the synchronization rules; pressing the game's own Start for the
    player is possible, but not every screen has a pause menu;
  - decide whether the launcher window should stay a full editor of the options
    now that the game and RecompLauncher both have them.
- Mouse aim (off by default) turns by the mouse's movement through patch
  0058's direct look and the title hook `sub_0011E570_enter`. It is
  implemented, retail-checked with injected movement and shipped in `v0.1.5`
  ([COMPLETED](COMPLETED.md#framework-base-generations-and-campaigns)).
  **Settled 2026-12-12 (user decision):** speed 8 (0.2° per count) is the
  launchers' default, and with mouse aim on the left button fires and the
  right button zooms. Open:
  - check in a retail run that the clicks fire and zoom (the right button zooms:
    2026-12-31, user report and camera log; firing is not confirmed);
  - decide whether a zoomed weapon should slow the mouse as it slows the
    stick (the hook adds after the game's zoom scaling at `0x00133F47`), and
    whether mouse aim should default on;
  - watch for the reported HUD and glow loss with mouse movement in the live
    window;
  - decide with the user how patches 0056-0058 ([UPSTREAM](UPSTREAM.md)
    items 58, 59 and 61) go upstream.
- Retain readback: the completed guest surface-read diagnostic
  ([COMPLETED](COMPLETED.md#d-pipeline-and-compatibility)) requires it,
  without proving a live title surface read. Do not repeat that diagnostic
  unless its live lifetime/access model changes.
- Extend the opt-in shared GPU presenter only after establishing guest
  surface lifetimes, intercepting arbitrary guest accesses and defining a safe
  on-demand-readback contract. The bounded
  renderer queue and clean-surface-only copy elision are synthetic-tested;
  neither makes dirty surfaces generally GPU-authoritative. Retain readback
  for unproven readers and diagnostic consumers. Do not release fences before
  their inputs are consumed or skip a flush or flip hold.
- Inspect the slow combined candidate's high sampled GPU-wait share, the
  frequent busy shared slot and remaining packed-depth conversions. The
  current state-aware guard is conservative for potentially writing draws;
  prove fragment-level changes before attempting to reuse those conversions.
- Checked texture and colour-shadow reads replace their repeated
  page-query-then-dereference validation; colour-clear mirrors and readbacks
  use checked, exception-guarded writes. Guard, reprotection, tracked
  allocation reuse, logical registration, mapping reset and observed
  colour-shadow races have synthetic coverage. GPU-owned short-pitch colour
  aliases and freed tracked surfaces are rejected; a layout replacement with
  uncertain ownership or a failed/partial write cannot be sampled until a
  successful full clear or readback. A failed tracked readback stops the process
  before the flip completes.
  Concurrent reprotection can still consume a newly installed guard or cause a
  partial write after the preflight.
  `guest_word` and
  depth-seed validation still use their existing mechanisms. Rebenchmark the
  current implementation on one generation with matched scene/input and
  alternating A/B/A runs; retain an uninstrumented baseline because detailed
  counters add overhead.
- The supported compiler profile remains the ordinary Release build. Separate
  `ltcg` and `avx2` Release profiles now build in isolated directories, apply
  only to title-executable sources, cannot be combined, and carry exact
  metadata. The multi-binary benchmark alternates default/candidate
  executables and rejects runtime-switch changes or unstable hashes. Both
  candidates compile, but neither has been started or matched against retail,
  CPU/D3D11 output or performance. The texture-index and index-word
  campaigns that came first are closed. Run default/LTCG and default/AVX2 as
  separate reviewed campaigns; keep AVX2 optional because it narrows
  compatibility.
- The fixed segment-only and all-three bring-up smokes reached reviewed
  movement once each without retry. The 24-run isolation/combined campaign is
  deferred; do not schedule the three poll/event pairs or the idle, segment
  and all-three pairs as current work. Retain the documented caller-profile,
  reviewed-world and matched-control requirements if the campaign is resumed.
  Keep all three mechanisms default-off because G2, G3 and correctness gates
  remain unmet.
- Validate the checked cache, explicit logical-bound registrations, alias and
  layout-replacement behavior and framework P8 decoder on the title and
  additional drivers;
  determine NV2A out-of-range palette behavior and an ordered guest-write
  contract. Unknown suballocations cannot be inferred, and snapshots alone
  do not serialize concurrent writers. Compare cache cost with an A/B/A
  campaign before upstreaming. Implement and test device/resource recreation
  for both devices without
  violating pending flush, semaphore, report or flip ordering. The synthetic
  fail-stop paths are not recovery or real-driver fault coverage. Mipmaps are
  now wanted for 4K (B10); LOD-transition enhancements beyond that remain
  deferred.
- Exercise `RECOMP_GPU_VSH_VERIFY=50` on matched title scenes. WARP and
  hardware synthetic fixtures now cover raw and gathered SHORT3/4, UBYTE3/4
  and packed-normal inputs, relative constants, and culling modes and strip
  winding against the CPU interpreter and renderer. A fully culled GPU batch
  now invalidates the previous verification result and logs its skipped
  readback. An unreviewed title diagnostic sampled every hundredth batch
  without reported vertex differences through its last report; neither that
  probe nor the synthetic fixtures establish title-scene or NV2A culling
  fidelity.
- Investigate the small differences between content-matched cold/warm
  stationary captures and measure gameplay compile stutter. Synthetic and
  title cold/warm timing is recorded in FINDINGS; Blood Wake's `bw_pscache.c`
  is prior art. Vertex and other shaders are not cached. Blood Wake v0.3.1
  now observes every vertex program through a title-specific creation wrapper
  and precompiles raw, gathered, point, and fixed-function variants during
  loading. Reuse the cache/preparation concept only through Brute Force's own
  routes and identities; do not copy its wrapper addresses or shader groups.
- Retain the bounded PFB-wait, shader-preparation and verification-skip
  diagnostics for any new loading hang (the Phase 4 hang they found is fixed;
  [COMPLETED](COMPLETED.md#d-pipeline-and-compatibility)). They provide
  evidence without satisfying a wait or changing shader-worker ordering.
- The independent `RECOMP_DISPLAY_AWAKE=1` candidate requests a display hold
  only for a visible foreground, non-minimized host and releases on background,
  minimize or close. Synthetic API-substitution covers failures and window
  transitions; hosted/standalone real-window validation and launcher policy
  remain open. Recheck upstream overlap and coordinate before preparing any
  contribution; do not file or comment without approval.

## E. True Hor+ widescreen (camera diagnostic implemented; mode pending)

**Static evidence.** The complete source review is in
[FINDINGS](FINDINGS.md#blood-wake-feature-review-and-true-widescreen-investigation)
and the proposed ownership boundary is in
[RENDERING](RENDERING.md#proposed-true-widescreen-boundary). Blood Wake
uses coordinated Hor+ projection, culling, world visibility, projected-marker
correction, ordered 2D/movie markers, selective wide targets, centred guest
readback and wide presentation. Brute Force has a conventional perspective
builder and camera aspect/tangent state that appear suitable, but their
runtime roles and all culling paths are not yet classified.

**Safety gate:** no Hor+ mode is enabled or exposed. The existing trace does
not identify a gameplay-only caller or a safe full-screen view. It also does
not classify split screen; split-screen widening is explicitly deferred, so
an initial mode must remain off or use the existing 4:3 path whenever it
cannot establish one supported full-screen view. A matrix-only change cannot
provide the requested 4:3 fallbacks or preserve title culling. The presenter
reports only a fitted 4:3 size, and its shared frame can subsequently be
rejected in favour of CPU pixels.
Implementing a wide mode requires a coherent per-frame picture/resize epoch
and fallback contract as well as operator-classified title evidence; do not
treat a requested aspect or a candidate viewport as proof of the displayed
picture. The new synthetic fixtures cover trace state preservation for
perspective-shaped and unchanged matrices and demonstrate the presenter's
4:3 size collision; they do not implement or validate Hor+ or a fail-closed
single-view eligibility guard.

1. **Implemented; retail coverage pending: diagnostic-only camera trace.**
   `BRUTEFORCE_CAMERA_TRACE=1` wraps the central perspective builder and
   records bounded JSON lines containing its caller, entry arguments,
   input/output matrix, and explicitly labelled candidate aspect, tangent,
   viewport and camera-owner fields. The wrapper always calls the generated
   body and leaves its resulting guest state unchanged. Limits and sampling
   are validated, and synthetic direct/indirect dispatch and
   state-equivalence cases pass. The current supported generation contains
   this manual-source state; regenerate after any future trace change because
   the manual-source fingerprint participates in generation provenance.
   One fresh-generation scripted run sampled 774 records through call 7,731.
   It observed only caller `0x0006BE90`, four parent return classes and six
   candidate camera states; all matrices were readable and changed across the
   generated call. Caller `0x0006D240` did not appear. Runtime coverage still
   needs operator-classified gameplay, menus, movies and in-engine cutscenes.
   Split-screen caller and layout classification are deferred and are not an
   E1 gate. The trace does not alter the matrix or establish ownership by
   itself.
2. **Establish title ownership before choosing hooks.** Confirm where each
   gameplay camera's aspect and horizontal/vertical tangent are finalized,
   which routine rebuilds dependent frustum planes, and whether another
   camera class bypasses that path. Identify object, static-world/grid and
   effect culling that can reject newly visible side geometry. A projection
   patch is not complete without this. The 2026-12-15 review supplies
   candidates to confirm: the projection object's extents `+0x24`/`+0x28`
   and aspect `+0x2C`, the projection builder `0x6AB30`, the frustum-plane
   builders `0x6AD00`/`0x6AD90`, the 4:3 enforcement at `0x6BA87` and
   `0x172CC1`, and the per-frame `+0x28` rewrite
   ([FINDINGS](FINDINGS.md#other-findings-from-the-review)). Their wide
   mode, which widened only these, pulled the view back after each sprint
   and did not examine world-cell culling.
3. **Add one aspect authority.** Plan an opt-in `RECOMP_*` control for 4:3,
   16:9, 64:27/21:9 and display matching, with 4:3 the default and invalid
   input rejected. Keep `K` independent of `RECOMP_GPU_SCALE`; CPU rendering
   remains 4:3. Bind it to the picture and resize epoch actually eligible
   for presentation, and define how a later shared-frame rejection remains
   consistent with projection and the 4:3 fallback. Decide an ultrawide cap
   only after side-region validation.
4. **Implement title Hor+.** Preserve vertical FOV, widen horizontal
   projection and matching culling by `K`, and correct world-to-screen
   markers. Keep addresses and structure knowledge in `src/`, not a framework
   patch. Validate every camera class found by E1.
5. **Classify 2D in stream order.** Locate verified HUD/text flush and movie
   submission functions. Emit title-tagged inert methods around only those
   draws. Add a generic executor/backend marker callback with a synthetic
   order fixture; reset backend classification at every flip. Explicitly
   classify full-view fades, flashes and scene-copy backdrops.
6. **Widen only proven screen targets.** Census the title's colour and depth
   surfaces across the same scenes. Apply `K` only to device-sized targets
   whose role is established; leave glow/downsample, shadow, reflection and
   other off-screen targets on the existing `S` rule unless evidence says
   otherwise. Use a per-view x remap to pillarbox protected 2D.
7. **Preserve guest and presenter semantics.** Resolve the centred 4:3 region
   into guest memory and existing CPU-facing captures. Publish the full wide
   source through shared presentation. Generalize the framework's current
   4:3 output-size query without changing its default and retain the
   CPU/PVIDEO/pinned fallbacks.
8. **Validate in gates, not by appearance alone.** First run 4:3 A/B/A and
   require unchanged output and behavior. Then run at least three alternating
   16:9 and 21:9 runs on the same generation, scene and scripted input.
   Compare the 4:3 centre against the reference and inspect the added side
   regions for missing objects, pop-in, effects, shadows and invalid
   geometry. Exercise menus, all movie paths, fades, HUD, projected markers,
   and cutscenes. Split-screen is outside the current acceptance matrix; do
   not claim support, and keep the wide mode off or on the existing 4:3 path
   for unsupported multi-view scenes. Report distinct world frames separately
   from flips and do not weaken flush, semaphore, report or flip ordering.
9. **Defer HUD-edge relocation.** A centred 4:3 HUD is the first correctness
   target. Moving selected panels to outer corners is optional title layout
   work after the base mode passes.

*Done when:* for the supported single-view scenes, 4:3 remains unchanged, the
16:9 and 21:9 centre matches the reference within the existing renderer's
listed differences, newly visible side geometry survives matching title
culling, HUD and movies retain their shape, and guest readback remains 4:3.
Split-screen support is a deferred follow-up, not part of this gate.

## F. Vulkan-default renderer migration (presentation provider seam implemented)

The 2026-11-20 design in
[RENDERING](RENDERING.md#vulkan-first-backend-architecture-and-bring-up-status) replaces
the earlier Vulkan/D3D12 deferral. The explicit Vulkan 1.3 base, precise visibility,
CPU-transformed full-pixel-pipeline and gathered-input GPU-VSH milestones are
implemented. The backend reaches and
near-matches the retail Basic Controls state through mandatory readback and
CPU upload. This is not a default change or broad retail parity result.
D3D11 remains the current launcher and graphical `build.py` default, and the
CPU renderer remains the correctness reference. Complete native Vulkan
presentation parity, direct raw-stream vertex fetch, matched wider-scene/
stability validation, D3D12 and production `auto` remain open.

The upstream shape follows
[sp00nznet/xboxrecomp#306](https://github.com/sp00nznet/xboxrecomp/issues/306):
grow official `Nv2aBackend` incrementally, keep full renderers downstream for
now, forbid per-draw GPU round trips, document callback threading, and keep
presentation as a host service rather than backend window ownership. Merged
[sp00nznet/xboxrecomp#319](https://github.com/sp00nznet/xboxrecomp/pull/319)
already supplies the reusable fake-backend contract fixture. Vulkan is the
downstream exemplar used to prove each generic extension and presentation
requirement. The long-term goal is an optional, default-off upstream Vulkan
backend PR after the contract is accepted, parity passes, maintainers agree
to take a full renderer, and the user explicitly approves opening it.

The target fresh graphical policy is `auto`: complete Vulkan initialization
before guest execution, then try D3D12 only when Vulkan is unavailable or
fails startup initialization. Explicit `vulkan`, `d3d12`, and `d3d11`
selections fail closed without falling through. If both automatic candidates
fail, stop rather than silently changing to D3D11, CPU, or `null`. Device
loss after guest work begins is fatal; reconstructing GPU-authoritative state
for live backend switching is outside this workstream.

1. **Complete: adopt the upstream contract baseline.** See
   [COMPLETED](COMPLETED.md#f-vulkan-default-renderer-migration). Production `auto` remains gated on F8-F9.
2. **Shape extensions for official `Nv2aBackend` (pending; order proposed in
   [#306](https://github.com/sp00nznet/xboxrecomp/issues/306#issuecomment-7368063429)
   on 2026-12-02: shared version/size/capability header once Q1 is answered,
   then durable failure, then stages 1-3 and combiners; close #306 after
   Q1/Q2, #380 and the first two PRs).** The header and the stage/combiner
   piece are prepared as local branches on v0.19.0, not filed
   ([UPSTREAM](UPSTREAM.md) item 66). Durable failure is not started. Q1 was
   asked again on [#306](https://github.com/sp00nznet/xboxrecomp/issues/306#issuecomment-7976451831)
   on 2026-12-22; wait for the answer before filing either piece. Do not upstream local
   patch 0016 as one wholesale seam. Separate version/capabilities, durable
   failure, texture stages and combiners, vertex programs, visibility and
   other required state into optional, synthetic-test changes. Keep a narrow
   adapter for the current D3D11 implementation and rebase it as accepted
   pieces land.
3. **Extract only proven renderer-neutral code (in progress).** Move immutable texture and
   surface layouts, checked snapshots, cache keys, scale calculations, frame
   identities, and shader inputs out of D3D11-specific ownership one piece at
   a time. Existing D3D11 fixtures must remain unchanged after each move.
   Devices, resources, descriptors, pipelines, commands, queries and render
   fences stay backend-specific; window and swap-chain ownership stays in
   the host presentation service. Checked surface layouts, immutable texture
   storage/span calculations and allocation-stable guest snapshots are now
   shared by D3D11/Vulkan. The default stage-zero-times-diffuse combiner
   constructor is also shared, and the render-scale configuration and size
   authority is now separated from the D3D11 resolve passes and consumed by
   both backends. Focused texture-layout coverage and the
   unchanged D3D11 regression suite guard the extractions. Cache resources
   and synchronization remain backend-specific.
4. **Complete for the current Vulkan shaders: pin shared shader and API
   dependencies.** See [COMPLETED](COMPLETED.md#f-vulkan-default-renderer-migration). Cross-backend generated-shader cache
   identity (backend, compiler, target, flags and binding ABI) remains F7/F8
   work.
5. **Bring up Vulkan explicitly downstream (base, visibility, transformed pixel pipeline, gathered GPU-VSH and opt-in mips complete).** The
   loader/device/queue, validation diagnostics, BGRA8 surfaces, clears, base
   draws, exactly snapshot-checked 2D/cube texture cache, depth/stencil,
   RGB565 conversion, compatible full/self/subregion color-target aliases,
   eight bounded command slots and mandatory guest readback are implemented
   behind `RECOMP_GPU=vulkan`. CPU-transformed extended batches add four
   2D/cube texture stages, up to eight general combiners, the final combiner,
   alpha test and precise visibility reports. Eligible `draw_vsh` batches
   run on the GPU from gathered inputs, each program in its own shader; compute readback
   verifies its executor-format outputs. `RECOMP_GPU_MIPS=1` additionally
   exposes supplied swizzled, P8 and BC 2D/cube chains with programmed
   filtering, clamps and bias; aliases remain level zero. NVIDIA and AMD
   synthetic validation passes. Validation-enabled NVIDIA retail runs reach
   Basic Controls and capture a near-matched frame without validation or
   renderer errors. Clean CPU/PVIDEO surface writes now survive readback, and
   reviewed movement captures retain the same tutorial scene and scripted
   camera route on D3D11 and Vulkan. Fixed numeric `RECOMP_GPU_SCALE`
   now renders physical color/depth images with box-resolved guest readback
   and bilinear guest seeding. `native` follows the presentation provider's
   fitted output through a scale epoch that resamples color surfaces on the
   GPU and recreates depth/stencil cleared (synthetic, both vendors). Both
   modes now have validation-clean retail runs, including live window
   resizes. Direct
   raw-stream fetch, complete native-presentation parity and wider parity
   remain F7 scope.
6. **Host-owned Vulkan presentation (retail bring-up in progress).** Patch
   0048's default-inactive `RecompPresentProvider` seam and the default-off
   Brute Force Vulkan WSI consumer are implemented and pass the
   validation-enabled NVIDIA and AMD fixtures, including borderless-fullscreen
   enter/restore, fail-stop surface loss and test-only final-image readback.
   A native retail run reached visible Basic Controls. See
   [COMPLETED](COMPLETED.md#f-vulkan-default-renderer-migration). Open:
   - physical compositor scanout and real device loss. The user reviewed the movies with
     sound on, and fullscreen, on 2026-12-31 (F-V2);
   - do not require D3D11 keyed-mutex interop, and do not start the deferred
     M5 comparison campaign;
   - coordinate any upstream proposal with the unanswered presentation part
     of [sp00nznet/xboxrecomp#312](https://github.com/sp00nznet/xboxrecomp/issues/312).
7. **Reach Vulkan parity and PR readiness (in progress).** The stationary
   Basic Controls comparison (134 pixels over 8/255), the gathered GPU-VSH
   interpreter and verifier, the first reviewed movement pair, the reduced
   no-capture diagnostic, the Vulkan counter run, deferred visibility polls,
   fixed numeric render scaling, synthetic native-mode scaling and the first
   fixed and native scaled retail runs are complete; see
   [COMPLETED](COMPLETED.md#f-vulkan-default-renderer-migration). Open:
   - Investigate the remaining `0x80000000` staged-memory conflict through
     the generic color-DMA/lifetime gap; do not change the conservative
     GPU-wins policy. In the 2026-11-23 native runs it grows by about one
     per flip once movement starts, with or without resizes.
   - *Attributed 2026-12-31:* the movement-phase rise in WSI CPU presentations with no
     exact native source. It is gone since repeated refreshes keep their picture, and the
     single frames that were left had lost their picture to a later one, which is fixed
     and confirmed in the game
     ([FINDINGS](FINDINGS.md#2026-12-31-single-640x480-frames-while-playing-on-vulkan)).
   - *Confirmed 2026-12-31:* native mode follows physical pixels on scaled displays.
     At 150% the window and Vulkan's swap chain both had 960x720 pixels
     ([FINDINGS](FINDINGS.md#2026-12-31-single-640x480-frames-while-playing-on-vulkan)).
   - Compare a scaled Vulkan capture with a same-scale D3D11 capture at a
     reviewed matched state. The scale-2 run has a reviewed hold capture but
     no D3D11 scale-2 counterpart.
   - Close the remaining automatable renderer-state gaps next; reserve a
     multi-run A/B/A campaign for M5, and only when its acceptance evidence is
     actionable. Do not reuse the invalidated first no-capture set or schedule
     six manual runs for the renderer diagnostic.
   - Continue covering menus, movies, fades, PVIDEO and CPU fallback without
     weakening synchronization.
   - Repeat the mip retail comparison only with reviewed target-scene
     readiness; the first legacy attempt entered Join Deathmatch.
   - Exact texture-snapshot elision is deferred until an exact
     write/invalidation mechanism exists. Defer direct raw-stream fetch unless
     the unattributed framework gather cost is independently shown to justify
     it; the measured backend vertex-copy share is 0.56%.
   - Extract only approved contract, helper, fixture and documentation pieces
     into small upstream candidates. When the contract and host presentation
     boundary are accepted, request explicit approval to propose the optional
     Vulkan backend itself. Until then the renderer remains an
     upstream-quality downstream exemplar.
8. **Implement D3D12 against the same contract (pending).** Reach the same state,
   readback, ordering, scaling and presentation coverage, with WARP fixtures
   where applicable. D3D12 remains explicit until its parity gate passes.
9. **Promote `auto`, not an incomplete backend (pending).** Compare matched CPU,
   D3D11, Vulkan and D3D12 frames for the opening, tutorial stationary and
   movement states, menus, movies, HUD, fades, render-to-texture, PVIDEO and
   CPU fallback. Exercise available NVIDIA, AMD and Intel Vulkan drivers,
   force every startup-fallback branch, migrate launcher settings without
   overwriting saved explicit choices, and log the selected backend and any
   rejected candidate. Only then make `auto` the fresh graphical default.
10. **Retain D3D11 through both parity gates (active constraint).** Keep it selectable for
   regressions and field comparison after the default switches. Retirement
   requires a later explicit decision and is not part of F9.

*Done when:* Vulkan and D3D12 both meet the shared synthetic, matched-frame,
native-presentation, synchronization and failure gates; automatic startup
fallback is deterministic and tested; current saved choices survive
migration; the CPU reference and D3D11 comparison path still work; and any
performance result follows the same-generation A/B/A protocol with distinct
world frames reported separately from flips.

### F-V. Vulkan as a first-class renderer choice (planned 2026-12-14)

F9 ties every user-facing Vulkan change to D3D12 and `auto`. This milestone
splits off a nearer goal: make Vulkan a supported renderer that players can
pick in both launchers, on equal terms with D3D11, without changing the
fresh default. It reuses F6-F7's open items rather than duplicating them,
and it does not start F8, F9 or the deferred M5 campaign.

"First-class" means all of the following:

- both launchers offer Vulkan as a renderer, and saved choices survive the
  settings migration;
- selecting Vulkan uses native Vulkan presentation by default; the
  CPU-presented route stays as an explicit diagnostic;
- every launcher Graphics and Display option either works on Vulkan or is
  disabled for it with a stated reason, and no option is silently ignored;
- a Vulkan startup failure reaches the player as a readable stage and
  reason, and never falls back to another renderer;
- matched-frame parity with D3D11 and the CPU reference over the scene set
  in F-V5, on NVIDIA and AMD;
- a same-generation A/B/A comparison against D3D11 that reports distinct
  world frames and meets the threshold decided in F-V6; and
- the user guide, status and launcher help describe Vulkan as supported,
  not as bring-up.

Out of scope: the fresh default (still F9), D3D12, `auto`, runtime device-loss
recovery (device loss stays a fatal stop, as on D3D11), retiring D3D11, and
true widescreen (still D3D11-only by Decision 7, though E's design should
not assume D3D11-specific resources).

The runtime-confirmed option matrix (F-V1) is in
[RENDERING](RENDERING.md#vulkan-option-support): what works, what falls
back with a log line, what fails closed, and what is ignored.

Steps, in order:

1. **F-V1: Confirm the option matrix (done 2026-12-14).** The texture
   decode, anisotropy and alias options fail closed. The shader cache and
   shared presentation options are ignored with a log line. A clean
   validated run on NVIDIA and AMD followed with implicit layers redirected
   past the stale loader entry. See
   [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice).
2. **F-V2: Make native presentation the Vulkan default.** *Done 2026-12-31:*
   `RECOMP_VULKAN_PRESENT` is on unless set to `0`, and the
   cross-vendor fixtures pass with validation
   ([COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice) item 5).
   The run reviewed by the operator was started on 2026-12-31 and ended early.
   Movies, menus and the start of the tutorial looked right with sound on, then
   zooming closed the game. That stop is fixed and tested
   ([COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice) item 6).
   A second run the same day lasted five minutes with no errors and covered zooming,
   fullscreen and a restart from the menu; the user saw no visual issues. A third
   ran for 221 seconds without errors, with FSR 1 enlarging 1280x960 to 1920x1440 and the
   window resized by dragging, at 150% display scaling; the user found the picture, the sound and
   the resizing fine. It also led to the fix of single 640x480 frames
   ([COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice) item 7).
   A fourth session confirmed that fix, and the user prefers Smooth (Catmull-Rom), the
   default, to FSR 1. That meets the gate, over four sessions instead of one. It also raised the
   blurry zoom (F-V3 step 6). Mandatory readback, PFB, semaphore and flip
   ordering are unchanged. *Gate:* cross-vendor WSI fixtures pass with
   validation; one audio-on retail run, reviewed by the operator, covers
   movies, menus, Basic Controls, fullscreen and a resize on a 150% display.
   The same run reviews the presenter's filters from F-V3 step 1: FSR 1 at
   a fixed scale below the window, and the default Catmull-Rom.
3. **F-V3: Close the user-facing feature gaps.** In this order:
   1. *Done 2026-12-14 (synthetic).* FSR 1, Catmull-Rom and box in the
      Vulkan presenter, matching D3D11 within 2/255 on NVIDIA and AMD,
      plus two fixed presenter synchronization defects. See
      [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice).
      The user reviewed box (4.5x, larger than the window) and FSR 1 (Quality) in
      the game on 2026-12-31 and found both fine, and prefers Catmull-Rom to FSR 1.
   2. *Done 2026-12-14 (synthetic).* Anisotropic filtering behind
      `RECOMP_GPU_ANISO`, with `samplerAnisotropy` required at startup
      only when the option is active. See
      [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice).
      The sessions of 2026-12-31 used 8x, and the user saw no visual issues.
   3. *Closed 2026-12-31 as not needed.* The driver already keeps the pipelines
      on disk, so a persistent `VkPipelineCache` would not shorten the first
      launch, the only slow one. See
      [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice)
      item 4.
   4. GPU texture decode only if F-V6 attributes the gap to the 17.59%
      texture-snapshot cost or to CPU decode. Until then, the launchers
      disable the option for Vulkan.
   5. Depth-texture and packed-stencil aliases stay unsupported on Vulkan
      while they are experimental on D3D11. The launchers disable them for
      Vulkan, and explicit variables fail closed. Steps 6 and 7 are not these
      options: they are always on, and cover only depth read as plain color and
      the shadow map.
   6. *Done 2026-12-31.* Depth read as color, for the blur of the zoom, by default and
      at any resolution on Vulkan and D3D11. Confirmed by the user in the game. See
      [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice) item 8.
   7. *Done 2026-12-31.* Shadow maps, likewise. See
      [COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice) item 9.
4. **F-V4: Launcher integration (exposed as experimental first; code and
   tests done 2026-12-14, manual launches open).** Both launchers offer
   **Vulkan (experimental)**, labelled so until F-V7. Each setting now lists
   the renderers it applies to, replacing `gpu_only`: resolution, vertex
   programs, visibility and texture filtering apply to D3D11 and Vulkan;
   texture decode, the shader cache, shared presentation and both aliases
   are D3D11-only, are disabled for Vulkan with the reason shown, and are
   sent as `0` so they never reach F-V1's fails-closed or ignored classes.
   Saved D3D11 choices are kept. The launcher sets
   `RECOMP_VULKAN_PRESENT=1` for Vulkan. RecompLauncher's `when` takes exact
   values only, with no "or", so settings version 7 adds a derived
   `hardware_renderer` key that the launcher always recomputes from the
   renderer and writes back once on upgrade; no saved choice changes. The
   manifest declares Vulkan 1.3 under `system.windows.graphics` and
   validates against the published schema. A failed Vulkan start is read
   from the game's `[GPU] explicit Vulkan startup ...` line: the window
   shows the stage and reason, and `--play` prints them and returns 122,
   which the manifest explains. Launcher tests cover the mapping, the
   migration, the disabled options and their reasons, the manifest
   conditions and the failure report (65 passed).
   *Gate, still open:* one manual launch per launcher reaches the title on
   Vulkan. `"Brute Force.cmd" --play`, the command RecompLauncher uses, did on
   2026-12-31. Starting from the launcher's own window and from RecompLauncher
   is still to be done, and can share F-V2's operator-reviewed run.
5. **F-V5: Matched-frame parity.** Compare matched CPU, D3D11 and Vulkan
   frames for the opening movies, menus, stationary Basic Controls,
   scripted movement, fades, HUD, render-to-texture, PVIDEO and CPU
   fallback. Use scale 1, the 4.5 launcher default and native, including
   F7's same-scale D3D11 comparison. Run on NVIDIA and AMD, and on Intel
   where available. Keep the `0x80000000` GPU-wins policy and mandatory
   readback; list any remaining difference with its reviewed cause.
   *Method (2026-12-31):* frames recorded in one game session and replayed on every
   renderer, so that all of them get exactly the same input
   ([how](DEVELOPMENT.md#comparing-recorded-frames)). A replay stops at the finished picture: what the presenters add
   after it (scaling, PVIDEO, FSR 1) has its own synthetic comparison.
   *Done 2026-12-31:* 21 frames of one session compared at scale 1 and 4.5 on the RTX 5070 and the integrated Radeon
   ([FINDINGS](FINDINGS.md#2026-12-31-recorded-frames-compared-on-all-three-renderers)). Two faults came out of it and are fixed: D3D11
   had no border address mode, and the CPU renderer drew pixels on a triangle's edge twice. The differences that remain
   are listed there with their causes.
   The user accepted them on 2026-12-31. The recorded frames have no main menu, fade or PVIDEO picture, and
   native scale and Intel were not tried.
   *Gate:* no unreviewed difference over 8/255 outside animated content,
   and every listed difference is accepted by the user.
6. **F-V6: Performance acceptance.** First attribute the movement gap
   (the reduced diagnostic showed 17.469 against 48.193 movement flips/s, a
   single unreviewed pair) using the existing bounded counters, and fix what
   they attribute without skipping synchronization. *Done 2026-12-31 (synthetic):* with VSync
   on, the renderer waited for the display
   ([COMPLETED](COMPLETED.md#f-v-vulkan-as-a-first-class-renderer-choice) item 10).
   The readback times of 2026-12-02 were measured with that fault, so do not
   attribute the gap by them. Then run one
   same-generation A/B/A campaign of D3D11, Vulkan and D3D11 with matched
   scripted input. Report distinct world frames, the generation, thread
   count, options and run count. At three game runs this fits the campaign
   limit; any repeat needs approval.
   *Done 2026-12-31:* three runs without retries at the launcher's defaults on the RTX 5070. Vulkan had 4.8% more flips than D3D11 moving, each with a new picture, and 9.7% more
   in the still view. A stricter count, by the vertex constants, puts it between 3% ahead and 4% behind
   ([FINDINGS](FINDINGS.md#2026-12-31-vulkans-speed-against-direct3d-11)). The gate is met on this computer; pictures were not reviewed, and no AMD card was compared. *Gate:* Vulkan's distinct world frames are
   within 10% of D3D11's, moving and stationary (user decision, 2026-12-31).
7. **F-V7: Promote the label and the documentation.** The label is still there.
   Of the gates before it only F-V4 is open, a start from each launcher's own window. Then drop the Experimental
   label, rewrite the user guide's Vulkan section as a supported renderer
   with requirements (Vulkan 1.3 driver, the listed features) and
   troubleshooting (`RECOMP_VULKAN_DEVICE`, validation), and update STATUS,
   the README, the launcher help and the release notes. The default stays
   D3D11 until F9.
8. **F-V8: Upstream records only.** Record in [UPSTREAM](UPSTREAM.md) any
   framework gap the work exposes, such as FSR 1 for a registered presenter
   provider and patch 0048's interaction with patch 0060. File nothing
   without approval.

*Done when:* steps F-V1 to F-V7 meet their gates on the same generation, the
CPU reference and D3D11 paths are unchanged, and STATUS lists Vulkan as a
supported, non-default renderer.

Decisions needed before the gated steps:

- whether F-V4 may expose Vulkan as Experimental before F-V5 passes (the
  plan assumes yes, to gain field reports); and
- whether F-V takes priority over A2, E and B in the order below (the plan
  places it immediately after the current F work).

## G. Asset formats and Blender importer (descriptor formats decoded)

Goal: a Blender importer for characters, props and levels from the
user's own disc. The evidence, open questions and milestones M0-M5 are in
[ASSETFORMATS.md](ASSETFORMATS.md#importer-architecture-and-milestones).

- G1 (done 2026-11-23): BXML and BXSD decoding; see
  [COMPLETED](COMPLETED.md#g-asset-formats).
- G2 (partly done): the stdlib-only `bundle`, `names`, `bxsd` and `bxml`
  layers in `tools/bfassets`, a JSON `dump`, and a local candidate
  name-map builder exist, with synthetic malformed-input fixtures in
  `tests/test_assets.py`. Remaining: curate the candidate names (858 of
  2,286 hashes have uncurated candidates) into a reviewed local map.
- G3 (next): textures (M1). The descriptor fields are located, and every
  texture's size matches a mip chain in an Xbox `D3DFORMAT`. Decode P8 and
  DXT pixels, including swizzle and palettes, and compare them with the
  runtime's guest texture data in two bundles.
- G4-G7: static meshes, multi-part props, levels and characters in the
  ASSETFORMATS milestone order, each validated against runtime or
  reference captures that stay local.
- An independent project has published layouts for `.tex`, `.ivd`, `.chnl`,
  skeletons, terrain and effects
  ([FINDINGS](FINDINGS.md#other-findings-from-the-review)). Use them as
  hypotheses for G3-G7 and verify each with our own decoder; it has no
  licence, so copy no code.

This work is independent of the renderer and audio workstreams and does not
change the runtime. Commit no decoded game content or name dictionaries
derived from the disc.

## Decisions (settled 2026-10-30; updated 2026-11-20)

1. **Rendering reference:** xemu, run on the same disc at matched states (A2).
2. **DSP direction:** the xemu v0.8.139 DSP is implemented. Project-owned
   code is MIT; the linked combined executable is GPL-2.0-or-later, with the
   component exceptions and notices recorded in the repository (C).
3. **Mipmaps:** wanted at 4K; the earlier deferral is lifted for scaled
   modes (B10). On 2026-12-11 the user made mipmaps (without anisotropy) the
   launcher default; the executable and benchmarks stay off.
4. **Audio:** keep stereo and audio default-on. Simple is the recommended
   default after Accurate failed the dialogue/effects listening gate; retain
   explicit Off and experimental Accurate modes. Simple listening remains a
   quality gate (C).
5. **4K target:** use the RTX 5070 for 3840×2160 output and captures, with
   a 2880×2160 4:3 picture (4.5× 640×480). The active display is 3440×1440,
   so this does not establish native 4K-display validation (B9).
6. **Scale failures:** reject unsupported scales and allocation failures
   explicitly; fixed preset changes require restarting, while Native follows
   output-size changes through the scale epoch (B7).
7. **Widescreen:** pursue genuine Hor+ with matching culling and protected
   2D, not stretched output. Keep it default-off, D3D11-only and separate
   from internal resolution until E's gates pass.
8. **Split screen:** defer native references, camera/layout classification,
   Hor+ behavior and performance validation. It is not an active A2, E or
   performance completion gate, and no split-screen support is claimed.
9. **Phase 4 campaign:** defer the 24-run flush/idle/segment/all-three A/B/A
   matrix. The two fixed-tree smokes remain bring-up evidence only; all
   switches stay default-off and no performance gate is waived.
10. **Renderer API direction (updated 2026-11-20):** target Vulkan as the
    fresh graphical default with D3D12 as an automatic startup-only backup.
    The title still submits NV2A pushbuffers, so both implementations sit
    behind official `Nv2aBackend` and separately tested optional extensions,
    following the incremental contract chosen in sp00nznet/xboxrecomp#306
    rather than upstreaming the local extended seam wholesale. Presentation
    remains a host service: the backend produces and reads back surfaces but
    does not own the window or swap chain. Vulkan is the downstream exemplar
    and eventual optional upstream-backend PR target after maintainer and
    user approval. Both backends must reproduce current surface ownership,
    mandatory guest readback, render scaling, native and CPU-fallback
    presentation, submitted-work bound, visibility, flip, PFB and semaphore
    ordering. Explicit selections never fall through; runtime device-loss
    switching is excluded. Keep D3D11 selectable through both parity gates
    and keep CPU as the correctness reference. No graphics-API performance
    gain is assumed; the dominant measured PFB flush wait is API-independent.
11. **Texture-index campaign:** retain the first six-attempt collection and
    the caller-corrected three-run partial collection as inconclusive
    evidence. Together they prove descriptor-scan removal and confirm the
    missing caller mappings on retail execution, not repeatable
    world-cadence improvement. The operator declined another full restart;
    no repeat is scheduled. Keep independent index-word or compiler
    campaigns separate and do not weaken the input, native, CPU-reference or
    scaling gates to reuse the partial result.

12. **Upscaling (2026-12-30):** improve FSR 1 beside the Vulkan work, then
    add FSR 3.1 and FSR 4.1.2 on Vulkan only. AMD's closed FSR 4 DLL is for
    testing with a copy the tester supplies; it is never part of the
    repository. On 2026-12-31 the user chose to go on past the FSR 1 work.
    Details are in
    [B-U](#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30).

Still open: access to a native 4K display. Optional 5.1 output is deferred.

## Order

1. Treat completed F1/F4 and the initial F3 extraction/F5 base backend as the
   renderer foundation. Continue shaping incremental official extensions and
   extracting only helpers proved by a second backend. Do not change the
   fresh default.
2. Continue Vulkan parity and native presentation through F5-F7. The
   completed parity, presentation and diagnostic steps are in
   [COMPLETED](COMPLETED.md#f-vulkan-default-renderer-migration). Preserve the unresolved color-DMA conflict policy,
   continue synthetic renderer-state parity, the Vulkan DPI check under
   patch 0060 and a matched scaled comparison without scheduling the
   deferred M5 campaign, and do not prioritize direct
   raw-stream fetch from the measured 0.56% backend vertex-copy cost alone.
   Fold those open F6-F7 items into F-V1 to F-V7 to make Vulkan a
   first-class, non-default launcher choice before D3D12.
   Submit no upstream work without approval. Implement D3D12 in F8, promote
   `auto` only after F9, and retain D3D11 and CPU as F10 requires.
3. Complete A1 and the single-view E1-E2 scope, then A2-A4 as the reference
   and gamma-ramp question allow. The widescreen trace is diagnostic and must
   not change output.
4. Implement the single-view E3-E8 scope behind one default-off mode, with a
   4:3 regression gate before wide output. Keep HUD relocation and split
   screen deferred.
5. Continue B1-B10 behind switches with default scale-1 behavior unchanged.
   B-U1 to U5 (the FSR 1 work) run beside F-V, and B-U4 builds the markers
   E5 reuses; B-U7 to U9 (FSR 3.1 and FSR 4.1.2) wait for F-V2 and F-V5.
6. Run C's human listening pass against the stable scene from A; repeat
   automated audio probes only for a new symptom or materially different
   audio-heavy scene.
7. Continue D's compatibility work without weakening audio or GPU ordering.
8. Advance G's asset-format milestones independently of the runtime work,
   starting with G3's texture decode.

Update FINDINGS, UPSTREAM, PERFPLAN, ARCHITECTURE, ASSETFORMATS, COMPLETED and
the README in the same change as each milestone, as AGENTS requires.
