# Brute Force rendering architecture

This is a reference for the rendering path in this recompilation, not a
specification of the original Brute Force engine or Xbox hardware. It combines
observations from the supported North American retail executable with the
current host implementation. Guest addresses and layouts are revision
specific; the executable fingerprint is in
[retail.json](../fingerprints/retail.json).

For the disc and asset investigation, see [ARCHITECTURE.md](./ARCHITECTURE.md)
and [ASSETFORMATS.md](./ASSETFORMATS.md).
[FINDINGS.md](./FINDINGS.md) records observations, experiments and their
evidence; [PERFPLAN.md](./PERFPLAN.md) defines performance and correctness
gates. The framework version and ordered patches are pinned by
[toolkit.py](../tools/toolkit.py).

## Overview

The recompiled title still submits Xbox NV2A graphics commands. The
xboxrecomp runtime walks and executes those commands, using either its
software rasterizer or a registered rendering backend. The Direct3D 11
backend, the launchers' default, translates the relevant state and draws
into host GPU resources; it does not replace the game engine with a native
PC renderer. The Vulkan backend does the same work and can be chosen instead.

```text
  Statically recompiled guest game
    | Xbox graphics state, pushbuffer commands, textures and surfaces
    v
  xboxrecomp PFIFO/PGRAPH and NV2A executor
    |-- CPU reference rasterizer -------> guest colour memory --------+
    |-- D3D11 backend --> GPU colour --flip sync/readback--> guest memory --> window
    |                    GPU depth/stencil                           |    presenter
    |                       |-- optional shared colour snapshot -----+
    |-- Vulkan backend -> GPU colour --mandatory readback------------+
    |                    |-- optional completed-image queue --> Vulkan presenter
    |                    GPU depth/stencil
    `-- null probe: no rasterization; visibility reported as visible

  Guest CPU <---- semaphore, interrupt, visibility report and flip coordination
```

The normal framebuffer handoff produces a CPU-side snapshot, optionally
composes video, and sends it to the window presenter. The Vulkan provider
(on by default with Vulkan; `RECOMP_VULKAN_PRESENT=0` leaves it out) can consume an exact-frame completed image, but CPU-required routes
still use that snapshot. The shared GPU path is an optional scale-1
presentation optimization and the required high-resolution handoff for
scaled D3D11 modes; it is not a replacement for guest readback.
The CPU renderer is a useful comparison path, not proof of original-hardware
correctness. The null backend is a measurement probe and does not render a
correct image.

The accepted 2026-11-20 direction is to make Vulkan the fresh graphical
default, with Direct3D 12 as an automatic startup fallback. An explicit
Vulkan 1.3 backend now implements the base contract, CPU-transformed extended
batches, four texture stages, register combiners, cube maps, precise
visibility, render scaling and mandatory guest readback. Both launchers have offered
it since 2026-12-14, and since 2026-12-31 as a supported renderer without the
"experimental" label. Direct3D 11 is still their default.
Eligible untransformed vertex-program batches also run on the GPU from gathered
float inputs, with a compute readback verifier. Since 2026-12-30 each vertex
program and each combiner state gets its own shader; before, one shader
interpreted them for every vertex and pixel.
The mip switch, which the launchers turn on, also exposes supplied 2D/cube
chains. Its captured Basic Controls frame is near the matched D3D11 output,
and reviewed movement guest-surface captures now retain the same tutorial
scene and camera route.
CPU/PVIDEO writes made before GPU ownership are preserved. The
native presenter now reaches operator-confirmed visible Basic Controls
through a validation-enabled FIFO swap chain. The opening Bink movies were
not observed in that audio-off run or its audio-off retry. A later bounded
audio-on trace opened both movie files and produced changing CPU-owned
publications through the native route, so source ownership is not the cause;
physical movie review remains open. Vulkan is still not the default, and
broader parity/stability gates remain open. D3D12 and production `auto`
selection remain unimplemented, and D3D11 remains the launcher and graphical
`build.py` default until the migration gates below pass.

## What has been observed in the title

A CPU-path tutorial census covering 3,219 flips observed vertex-program draws,
stencil state, render-to-texture and mainly DXT textures. Colour surfaces of
640x480, 320x240 and 160x120 and a 512x512 depth pass were observed in that
run; these dimensions are not an inventory of every scene or asset.

One traced tutorial frame submitted scene batches to a back buffer, a
512x512 depth-only pass, more scene batches, 320x240 and 160x120 downsample
passes, then glow composite and HUD batches before the flip. A separate trace
and synthetic replay investigated a bright pass that samples a packed
depth/stencil alias. A matched Basic Controls comparison establishes stale
packed stencil as the large brightness difference in that state; sun-facing
gameplay and the opening fade remain unmatched. These are observations of
particular runs, not an asserted
render-graph specification for the original game. See the
[feature census and frame trace](./FINDINGS.md#performance-plan-phase-0-and-the-first-gpu-path-results)
and [packed-alias investigation](./FINDINGS.md#packed-depthstencil-aliases-and-shared-presentation).

## Code and ownership map

| Area | Source of truth |
| --- | --- |
| Renderer selection and tutorial startup | [main.c](../src/main.c), [build.py](../tools/build.py), [launcher.py](../tools/launcher.py) |
| Staged pushbuffer walking and PGRAPH handling | [patch 0008](../patches/xboxrecomp/0008-experimental-pgraph-and-staged-walker.patch), [recomp_manual.c](../src/recomp_manual.c) |
| Bounded PFB acknowledgement, idle waiting and guarded PUT segments | [patch 0045](../patches/xboxrecomp/0045-bounded-nv2a-segments-and-waits.patch), [recomp_manual.c](../src/recomp_manual.c) |
| Method runs (upstream #365; local patch 0046 retired) | [patch 0008](../patches/xboxrecomp/0008-experimental-pgraph-and-staged-walker.patch), [patch 0025](../patches/xboxrecomp/0025-gpu-audit.patch) |
| Default-off zero-delay guest-poll backoff | [patch 0047](../patches/xboxrecomp/0047-zero-delay-sleep.patch), [main.c](../src/main.c), [build.py](../tools/build.py) |
| Default-off null-handle skip in wait-any waits | [patch 0061](../patches/xboxrecomp/0061-wait-any-skip-null.patch), [main.c](../src/main.c), [build.py](../tools/build.py) |
| Event-driven PFB flush wait | [patch 0036](../patches/xboxrecomp/0036-event-driven-pfb-flush-wait.patch), [patch 0072](../patches/xboxrecomp/0072-flush-wait-limit-ignores-sleep.patch) |
| Near-plane modes, including HUD-safe | [patch 0011](../patches/xboxrecomp/0011-experimental-program-near-plane.patch), [patch 0029](../patches/xboxrecomp/0029-hud-safe-near-plane.patch) |
| CPU clear rectangle | [patch 0053](../patches/xboxrecomp/0053-cpu-clear-rect.patch) |
| Host-owned framebuffer presentation provider | [patch 0048](../patches/xboxrecomp/0048-present-provider.patch) |
| Vulkan presentation provider: surface, swap chain, source queue and final filters | [vulkan_present.c](../src/gpu/vulkan_present.c), [vulkan_present.hlsl](../src/gpu/vulkan_present.hlsl) |
| Extended backend interface and vertex-program batches | [patch 0016](../patches/xboxrecomp/0016-extended-render-backend.patch), [patch 0017](../patches/xboxrecomp/0017-gpu-vertex-programs.patch) |
| D3D11 device, surfaces, state, draws, queries and readback | [d3d11_backend.c](../src/gpu/d3d11_backend.c) |
| Vulkan loader, device, surfaces, base/extended/VSH draws, combiners, queries and readback | [vulkan_backend.c](../src/gpu/vulkan_backend.c), [vulkan_base.hlsl](../src/gpu/vulkan_base.hlsl) |
| Transactional renderer startup and checked surface layout | [renderer_startup.c](../src/gpu/renderer_startup.c), [surface_layout.c](../src/gpu/surface_layout.c) |
| Renderer-neutral render-scale authority | [render_scale.c](../src/gpu/render_scale.c), [render_scale.h](../src/gpu/render_scale.h) |
| D3D11 seed/readback/final resolves | [render_scale_d3d11.c](../src/gpu/render_scale_d3d11.c), [render_scale_d3d11.h](../src/gpu/render_scale_d3d11.h) |
| Vulkan scaled surfaces and seed/readback resolves | [vulkan_backend.c](../src/gpu/vulkan_backend.c), [vulkan_base.hlsl](../src/gpu/vulkan_base.hlsl) |
| Build-time SPIR-V | [compile_vulkan_shaders.py](../tools/compile_vulkan_shaders.py) |
| Vulkan vertex-program translation to SPIR-V | [vsh_spirv.c](../src/gpu/vsh_spirv.c), [vsh_spirv.h](../src/gpu/vsh_spirv.h) |
| FSR 1 source, its embedding and the D3D11 filter diagnostics | [fidelityfx_fsr](../src/fidelityfx_fsr/NOTICE.md), [embed_fsr1.py](../tools/embed_fsr1.py), [upscale_diag_d3d11.c](../src/gpu/upscale_diag_d3d11.c) |
| GPU time, both GPU renderers | [gpu_frame_time.c](../src/gpu/gpu_frame_time.c) |
| Texture layout, decode and sampling | [texture_layout.c](../src/gpu/texture_layout.c), [texture_filter.c](../src/gpu/texture_filter.c), [texture_decode.c](../src/gpu/texture_decode.c), [texture_sampler.c](../src/gpu/texture_sampler.c), [guest_snapshot.c](../src/gpu/guest_snapshot.c), [d3d11_backend.c](../src/gpu/d3d11_backend.c), [vulkan_backend.c](../src/gpu/vulkan_backend.c) |
| Generated vertex and combiner shaders | [vsh_hlsl.c](../src/gpu/vsh_hlsl.c), [rc_hlsl.c](../src/gpu/rc_hlsl.c), [combiner_state.c](../src/gpu/combiner_state.c), [shader_cache.c](../src/gpu/shader_cache.c) |
| Null renderer and surface-read probe | [null_backend.c](../src/gpu/null_backend.c) |
| Frame handoff and optional shared presentation | [upstream snapshot synchronization](https://github.com/sp00nznet/xboxrecomp/pull/300), [patch 0024](../patches/xboxrecomp/0024-gpu-shared-presentation.patch), [patch 0028](../patches/xboxrecomp/0028-scaled-gpu-presentation.patch), [patch 0062](../patches/xboxrecomp/0062-repeat-shared-frame.patch) |
| Framework presenter: device loss, FSR 1 stretch, DPI awareness | [patch 0038](../patches/xboxrecomp/0038-presenter-device-loss.patch), [patch 0059](../patches/xboxrecomp/0059-present-fsr1.patch), [patch 0060](../patches/xboxrecomp/0060-dpi-aware-window.patch) |
| Options menu: its table, behaviour, drawing and live changes | [options.json](../src/menu/options.json), [menu.c](../src/menu/menu.c), [menu_model.c](../src/menu/menu_model.c), [menu_view.c](../src/menu/menu_view.c), [menu_apply.c](../src/menu/menu_apply.c), [patch 0066](../patches/xboxrecomp/0066-window-overlay.patch) |
| Measurements and capture | [bench.py](../tools/bench.py), [patch 0014](../patches/xboxrecomp/0014-frame-statistics.patch), [patch 0026](../patches/xboxrecomp/0026-flip-id-frame-captures.patch), [patch 0027](../patches/xboxrecomp/0027-presenter-source-captures.patch) |

The setup-created `.deps\xboxrecomp` checkout contains the patched
`nv2a_pb_exec.c`, `nv2a_backend.h`, `nv2a_backend_ext.h` and framebuffer
presenter. Those files are useful when tracing execution locally, but the
tracked patches and the toolkit pin are the reproducible references.

## Command execution and backend contract

The experimental tutorial configuration enables the staged pushbuffer
walker, software-method traps (the framework's `RECOMP_PGRAPH_TRAP=1` since
the v0.19 rebase), vblank, USB, the pushbuffer executor and a framebuffer
window. The walker handles the submitted method stream and its
JUMP and CALL/RETURN control flow; the executor maintains NV2A state and
dispatches clear, draw, report and flip operations.

The staged walker writes its position to `DMA_GET` before every command
(framework patch 0065). The game depends on this. When it waits for a fence, it
may still change two commands behind it so that the GPU wakes it, and it reads
`DMA_GET` to decide whether there is time. A `DMA_GET` that lags lets the game
sleep on a wake-up that never comes
([FINDINGS](FINDINGS.md#2026-12-30-a-lockup-in-play-the-pushbuffer-walk-could-lose-a-wake-up)).
The optional segment queue still advances `DMA_GET` only after each segment.

Since the v0.19 rebase the framework's method runs (upstream #365) replace
the local `RECOMP_PB_INDEX_RUNS` option. The runs are always on, a host
dispatch optimization rather than a synchronization mode. Each walker
offers up to 128 words of a non-incrementing, subchannel-zero packet,
within the current PUT or segment and the segment walker's word limit. The
executor takes `ARRAY_ELEMENT16/32` and `INLINE_ARRAY` words, leaves its
initialization word to the dispatcher, and keeps the final method register
and buffer capacity behavior of repeated scalar calls. While
`RECOMP_GPU_AUDIT=1` is set, runs are declined so per-word values and counts
remain exact. Runs never advance GET past a pending boundary or acknowledge
PGRAPH/PFB work, release a semaphore or alter flip holds.

The base backend interface supplies clears, screen-space draws and flips.
The extended interface supplies transformed batches, four texture stages
and combiner state, optional untransformed GPU vertex-program batches,
readback, and visibility reporting. The D3D11 backend registers both. Calls
to the rendering backend and its single-threaded D3D11 immediate context
are serialized on the NV2A thread. A separate worker compiles vertex-shader
bytecode; it does not own the rendering context.

The Vulkan backend registers the official base interface and the
existing local transformed-draw, untransformed vertex-program, readback and
visibility callbacks. Eligible vertex programs execute in Vulkan from
framework-gathered float inputs. `vsh_raw_ok` remains unset, so raw guest
streams still pass through `fetch_attr`; programs that write constants keep
the exact CPU interpreter fallback.
Its Vulkan queue, command slots, surfaces, textures, pipelines, queries and
fences are backend-owned; the executor and the framework presenter receive
no Vulkan objects. Only the project's own Vulkan presentation provider shares
the device and queue.

The guest graphics hooks in [recomp_manual.c](../src/recomp_manual.c)
validate and register the title's semaphore target and, when enabled, its
graphics interrupt event. PGRAPH software-method traps and the staged walker
have their own ordering rules. A changed semaphore target stops execution
because pending releases cannot safely be assigned to a new target.

**Important boundary:** the executor writes semaphore releases to guest
memory after processing the corresponding command, but that is not by
itself proof that all prior asynchronous D3D11 work has completed.
Per-flip readback and synchronous visibility queries can wait for GPU work;
they do not establish a general completion guarantee at every guest fence,
trap or surface read. Correct GPU completion ordering and loss races around
guest-visible releases remain open. Do not equate command submission,
`Present`, a fence release and finished GPU work.

## Vulkan-first backend architecture and bring-up status

This section records the design accepted on 2026-11-20 and the implemented
base, visibility, CPU-transformed full-pixel-pipeline and gathered GPU-VSH
milestones. Pinned
dependencies, transactional startup, exact texture caching, compatible
color-target aliases, register combiners, cube maps, precise visibility and
an explicit Vulkan draw/flip/readback path now exist, but user-facing
defaults are unchanged. The existing D3D11 path remains the validated retail
implementation while Vulkan is developed and compared against the CPU
reference.

### Selection and failure policy

The current selector adds explicit `RECOMP_GPU=vulkan` while retaining
`d3d11`, `cpu`, and `null`. The future selector also adds `auto` and `d3d12`.

| Selection | Required behavior |
| --- | --- |
| `auto` | Initialize Vulkan completely before guest execution. If Vulkan is unavailable or its startup initialization fails, report the exact reason and initialize D3D12. If D3D12 also fails, stop; do not silently select CPU, D3D11, or `null`. |
| `vulkan` | Implemented for base, CPU-transformed extended and eligible gathered-input GPU-VSH draws. Initialize Vulkan completely or fail closed with a structured stage and reason. An explicit backend request never falls through to another renderer. |
| `d3d12` | Initialize D3D12 or fail closed. |
| `d3d11` | Keep the current renderer available throughout migration and parity validation. It is not part of the future automatic chain. |
| `cpu` / `null` | Preserve the correctness reference and measurement probe as explicit choices. |

Once all default gates pass, fresh launcher settings and graphical
`build.py` runs will select `auto`. Existing saved `d3d11`, `cpu`, or other
explicit choices must survive the settings-version migration. Bare
low-level launches with graphics disabled may continue to leave
`RECOMP_GPU` unset and use the CPU path.

Fallback is limited to startup, before a backend is registered and before
the guest entry point runs. Loader absence, insufficient API or feature
support, no suitable physical device, device/queue creation failure, shader
compiler initialization failure, or host presentation-module initialization
failure are backend startup failures. Invalid common configuration is not an
availability failure and must be reported without trying to disguise it by
selecting another API.

No backend switch occurs after guest GPU work begins. Device loss, command
submission failure, allocation failure after startup, failed readback, or
failed presentation remains fatal and reported. Runtime failover would need
to reconstruct GPU-authoritative colour and depth resources, texture and
pipeline caches, visibility queries, pending reports, presentation epochs,
and exact semaphore/flip ordering. That is a separate recovery design, not
part of the D3D12 backup policy.

Each new backend therefore needs a two-stage lifecycle:

1. Parse and validate common options without committing renderer state.
2. Create the loader/compiler, adapter, device, queues, synchronization
   primitives and a probe pipeline, then establish compatibility with the
   host presentation service. Only a fully initialized candidate may
   register the official base contract and any accepted optional extensions.

Initialization must return a structured stage and reason for diagnostics.
The current boolean D3D11 installer can remain during migration, but the new
selector must not infer availability from a partially registered backend.

The Vulkan implementation follows that lifecycle now: it dynamically loads
`vulkan-1.dll`, validates options, creates the instance, selected physical
device, logical device, graphics queue, eight command slots and fences,
descriptor/pipeline layouts, shader modules, white texture and probe pipeline,
and only then registers callbacks. Failure injection verifies that loader and
probe-pipeline failures leave no partial registration. The generic selector
fixture also covers explicit no-fallback, Vulkan-to-D3D12 startup fallback,
invalid-configuration stop, and both-candidates-fail behavior with fake
candidates. Production `auto` is intentionally not exposed before D3D12 and
the presentation gates exist.

### Ownership and code boundaries

The upstream authority is `Nv2aBackend`, evolved incrementally. In
[sp00nznet/xboxrecomp#306](https://github.com/sp00nznet/xboxrecomp/issues/306)
the maintainer chose a mixed boundary: keep that contract, add capabilities,
failure reporting and renderer-neutral state one synthetic-test PR at a
time, keep full renderers downstream for now, and keep presentation as a
host service. The executor must not take a GPU round trip per draw, and every
callback's thread and borrowed-data lifetime must be documented.
[sp00nznet/xboxrecomp#319](https://github.com/sp00nznet/xboxrecomp/pull/319),
included in v0.18.0, is the first accepted step: a reusable fake backend that
checks callback order, exactly-once delivery, deep copies of borrowed data,
thread ownership, registration, replacement and removal.

Brute Force's broader `Nv2aBackendExt` remains useful implementation evidence,
but it is not the target upstream ABI and must not be proposed wholesale.
The Vulkan exemplar consumes official `Nv2aBackend` plus the existing local
CPU-transformed draw, readback and visibility callbacks. Each capability—
versioning, durable failure, texture stages, combiner state, vertex programs,
visibility or another semantic—still needs an independent game-data-free
fixture and upstream-shaped change before proposal. Local patch 0016 can
continue serving the current D3D11 and Vulkan paths while those pieces
converge; the portable Vulkan core contains no Brute Force addresses and does
not depend on upstream accepting that bundled seam.

The intended layering is:

```text
  NV2A executor and official Nv2aBackend contract
      | optional, versioned renderer-neutral extensions
                  |
                  v
  Brute Force renderer-neutral policy and immutable batch helpers
      | texture/surface layout, snapshots, cache keys, scale math
      | shader source/IR, frame identity, ownership transitions
      +-------------------+-------------------+
      |                   |                   |
      v                   v                   v
  Vulkan backend      D3D12 backend      D3D11 transition backend
      |                   |                   |
      +------ completed image, sync, frame ID and readback ------+
                                                                  |
                                                                  v
              host presentation service and CPU fallback
                 | Vulkan/D3D12/D3D11 presentation modules
                 `-- owns window, surface/swapchain and Present
```

Extraction is incremental, not a big-bang rewrite of
`d3d11_backend.c`. First move only pure, API-independent behavior with
existing D3D11 fixtures proving unchanged results. Suitable shared pieces
include validated texture and surface layouts, immutable guest snapshots,
cache keys, logical/physical scale calculations, frame identities, and
shader-generation inputs. Devices, resources, views/descriptors, pipeline
objects, command recording, queries and render fences stay in each backend.
Platform windows, presentation surfaces, swap chains and final presentation
stay in the host service.

The renderer-neutral layer is project code until a second implementation and
synthetic fixtures prove that a piece is genuinely generic. Guest addresses,
Brute Force structures, and title-observed policy never move into the
framework. Generic contract extensions, helpers, fixtures and backend-authoring
documentation are the first upstream candidates recorded in
[UPSTREAM.md](./UPSTREAM.md). The Vulkan renderer remains a downstream
exemplar until those seams are accepted and maintainers explicitly approve a
full optional backend PR; it is nevertheless organized and tested to make
that PR the end goal rather than a title-specific fork.

The proven extractions now comprise:

- the checked surface-layout helper, whose fixture covers pitched 32-bit and
  16-bit layouts plus rejected formats and dimensions;
- immutable texture storage/span calculations for linear, swizzled, block
  compressed, paletted, mipmapped and cube declarations, with rejected
  overflow and unsupported cases; and
- checked guest snapshots that verify the memory-layout generation, tracked
  heap or contiguous allocation identity, optional known bounds, mapping
  identity and readable pages before and after `ReadProcessMemory`; and
- texture minification, magnification, mip-filter, LOD-clamp and signed-bias
  decoding shared by the D3D11 and Vulkan sampler adapters; and
- the default stage-zero-times-diffuse combiner-state constructor shared by
  D3D11 and Vulkan.

D3D11 retains its performance-counter wrapper around the shared snapshot
helper, and its regression fixtures remain unchanged. No device, resource or
synchronization ownership moved into the neutral layer.

### Vulkan texture identity and render-target aliases

Vulkan's image cache is backend-specific but uses the shared immutable
layout and snapshot contracts. It has 2,048 entries, a 4,096-bucket exact
descriptor index and a 128 MiB retained
source-snapshot budget. A hit requires an exact descriptor, allocation/mapping
identity, 2D/cube identity and source-byte match; P8 textures also require an
exact palette snapshot match. Decoding consumes the immutable snapshots
rather than live guest memory. Six cube faces retain the NV2A 128-byte face
stride and become one cube-compatible image. Hits add no GPU wait.
Replacement and eviction retire images against the command-slot submission
fence that last used them rather than waiting for the whole device. They do
not weaken submission or flip ordering to gain throughput.

Color render targets can feed compatible stage samples without first
publishing the whole surface to guest memory:

- a full alias of a non-bound surface samples its tracked Vulkan image
  directly;
- a full alias of the currently bound color target takes an ordered copy
  before drawing, avoiding a read/write feedback loop; and
- a row-aligned compatible subregion takes an ordered transient copy sized to
  the programmed texture, preserving texture-local wrap and clamp behavior.

The implemented alias formats are the observed 32-bit `0x12`, `0x06` and
`0x2E` cases and 16-bit `0x11`. A surface sampled and then rebound for
rendering is transitioned back to color-attachment ownership. Incompatible
formats, pitches, bounds or overlaps still fail explicitly rather than
sampling stale guest memory. Depth that was drawn here is handled separately,
read as `0x12` or `0x1E` ([Depth read as color](#depth-read-as-color)) or as
`0x2E` ([Shadow maps](#shadow-maps)). Any other `LIN_D24S8` stage samples
white, with a message; the CPU renderer would compare with guest memory. These paths have synthetic full-alias,
self-alias, subregion, cube-face and packed-depth-fallback coverage. Mipmaps
remain level-zero-only for aliases; ordinary swizzled, P8 and BC textures can
expose supplied levels under `RECOMP_GPU_MIPS=1`.

### Vulkan guest-surface ownership

Vulkan tracks a guest-memory shadow, allocation identity and GPU-dirty state
for each color surface. Initial creation snapshots guest pixels and uploads
them. A full color clear mirrors its logical value into guest memory and
leaves both copies coherent. A partial clear or draw marks the GPU copy dirty.
If guest bytes change while the GPU copy is clean, the guest copy is
authoritative: readback preserves it, and the next GPU use uploads it before
recording the partial clear or draw. This retains CPU/PVIDEO and linked Bink
output instead of overwriting it with an earlier Vulkan clear.

If guest bytes change while the GPU copy is dirty, neither side can be merged
safely. The backend reports the surface, flip, changed-byte span and layout,
then preserves and reads back the completed GPU frame. It does not upload the
conflicting guest bytes or pretend that work completed on both owners.
Successful readback refreshes the shadow and clears the dirty state. The
hardware fixture covers clean guest preservation, upload before a partial
clear, GPU-wins conflict behavior, and the required submission wait when a
mirrored full clear makes the guest pixels already coherent.

This policy is conservative, not a complete arbitrary-access protocol. In
retail gameplay a retained 512x512 surface at `0x80000000` conflicts while
the active 640x480 output is at `0x802B0000`; changed bytes advance through
the entire 1 MiB range. Prior guard evidence places staged pushbuffer accesses
in that same range, and the executor still ignores the base named by
`NV097_SET_CONTEXT_DMA_COLOR`. Staged ring reuse is the supported explanation,
but the exact writer was not intercepted. Do not convert that pattern into a
guest-wins rule or skip readback. Generic DMA-object resolution plus live
surface lifetime tracking is the framework-level prerequisite.

### Vulkan surfaces that change layout

The game uses one address with several sizes. Zooming draws into another picture
with the scene's depth buffer. Until 2026-12-31 the Vulkan renderer stopped at any
such change ([FINDINGS](FINDINGS.md#2026-12-31-zooming-stopped-the-game-on-vulkan-and-the-first-draw-census)).
Now:

| Change | Vulkan | D3D11 |
| --- | --- | --- |
| Depth buffer, smaller picture | Uses the corner of the same image | The same |
| Depth buffer, larger picture | Enlarges it and clears it | Enlarges it, contents undefined |
| Depth buffer, 16-bit instead of 24-bit | A second image for that address | One 24-bit texture for both |
| Color buffer, same rows, taller | Enlarges it, keeps the picture at full resolution | With scaling on, stretches the old picture over the new image; at 1x, starts from guest memory |
| Color buffer, other pitch, pixel size or anti-aliasing | Starts from guest memory with the picture's bytes over it, at guest resolution | The same as for a taller one |
| Memory freed and given out again | Drops the picture, starts from guest memory | The same |
| Texture over a drawn picture, in a layout no view can show | Stores the bytes it covers in guest memory and reads them there | Skips the draw |

A layout change never writes guest memory, because of the shared range at
`0x80000000` described above. Storing for a texture writes only the bytes the
texture covers, and only if the CPU has not written them since; if it has, its bytes
are used. When a color buffer becomes smaller in bytes, the part of the picture
outside the new layout is lost, which is not what the console does. The log names
each change, 32 times at most for each kind.

### Vulkan window clipping

The Vulkan backend advertises `NV2A_BACKEND_CAP_WINDOW_CLIP` and consumes the
same opt-in `Nv2aWindowClip` state as D3D11. Each base, CPU-transformed
extended and gathered GPU-VSH draw uploads eight `uint4` rectangles plus a
count/exclusive flag to a fragment-only uniform binding. Logical inclusive
endpoints expand to inclusive physical bounds when either AA axis is doubled.
Incomplete horizontal/vertical state uploads a zero count and leaves the draw
unclipped, matching the CPU helper.

Both Vulkan pixel paths discard a fragment before color or depth output when
it is outside an inclusive union or inside an exclusive union. Clear shaders
do not reference the clip uniform, so color and depth clears remain
unaffected. The validation-enabled NVIDIA and AMD fixture covers multiple
rectangles, inclusive and exclusive masks, incomplete axes, AA scaling,
clear isolation, suppressed depth writes, and base, extended and GPU-VSH
draws. `RECOMP_WINDOW_CLIP` remains default-off because those synthetic
semantics do not establish original-hardware reset state or retail parity.

### Vulkan render scaling

Vulkan consumes the same renderer-neutral
[render_scale.c](../src/gpu/render_scale.c) authority as D3D11, so a fixed
numeric `RECOMP_GPU_SCALE` selects the same physical sizes, including the
folded-out guest AA factor. `RECOMP_GPU_SCALE=native` starts at scale 2 (or
the `RECOMP_GPU_OUTPUT` picture), divided by `RECOMP_GPU_SCALE_RATIO`, and,
unless `RECOMP_VULKAN_PRESENT=0`, follows the presentation provider's output
picture through scale epochs, as described below. Scale 1 keeps every Vulkan
resource at its previous logical size and skips all resolve passes.

At a fixed scale, each tracked color surface keeps its logical layout and a
physical `pw/ph`. The color image and any attached depth/stencil image are
physical. Guest vertices and shader constants stay logical; only the
viewport, render area, surface scissor, clear rectangles and window-clip
rectangles become physical. Those edges use the D3D11 backend's
`scale_edge` rounding, so inclusive window-clip bounds round the exclusive
logical edge before subtracting one. A guest layout or AA change after
creation still stops with the existing layout-change diagnostic; only a
scale epoch migrates a surface.

A per-surface logical image serves both directions of guest exchange. A
clean CPU/PVIDEO guest write is decoded, uploaded at logical size and
bilinear-seeded into the physical target. Mandatory readback box-downsamples
the physical target into the logical image and copies that image to guest
memory, so the guest always receives a 4:3 logical picture. The resolve
shaders are SPIR-V ports of the Blood Wake-derived D3D11 bilinear and box
passes; both directions choose box filtering only when the source is larger.
The physical image remains GPU-authoritative after readback. Full-surface
render-target aliases sample the physical image with unchanged normalized
coordinates. Self-alias snapshots are physical, and subregion aliases copy
the rounded physical rectangle, keeping at least one physical texel.

In native mode the backend asks the registered provider for its output size
at each flip readback, before the readback and source publication. The
provider returns the client area fitted to the aspect of the last presented
guest frame; for Brute Force's 640x480 frame that is the same 4:3 picture
D3D11 uses. `gpu_scale_prepare_output` validates the size and scale. When
the scale changes, every replacement color and depth/stencil image is
allocated first; any allocation failure discards the candidates and keeps
the prior scale, epoch and images, and a later flip retries. After
`gpu_scale_commit_output`, one submission resamples each color surface from
its old physical image (box when shrinking, bilinear when growing), because
color is GPU-authoritative and guest memory can be stale. Resized
depth/stencil images are cleared to depth 1 and stencil 0 and require guest
reinitialization; D3D11 has the same limitation. The submission is waited on
before old images and self-alias snapshots are destroyed. Without a
registered provider, and with a fixed `RECOMP_GPU_OUTPUT`, the scale stays
at its initial value, matching D3D11 without its shared presenter.

Visibility queries record a per-query divisor of the guest AA factor times
the physical-to-logical area ratio, so counts remain guest-screen pixels.
Native presentation receives the physical image unchanged through the
existing completed-image queue. The provider draws the final picture with
the D3D11 resolve's filter choice: box, Catmull-Rom or FSR 1; see
[Vulkan presentation filters](#vulkan-presentation-filters).

The validation-enabled NVIDIA and AMD fixture runs a scale-2 child
process covering clears, exact half-surface coverage, sub-guest-pixel
coverage, CPU-written seeding, window clipping, normalized visibility,
physical depth testing, full and subregion aliases, clear rectangles and the
native presentation routes. It establishes synthetic backend semantics, not
scaled retail parity or performance. Validation-clean retail runs at fixed
scale 2 and in native mode with live window resizes are recorded in
[FINDINGS](FINDINGS.md#vulkan-scaled-and-native-mode-retail-runs-2026-11-23);
neither had a matched D3D11 run at the same scale. Those runs predate patch
0060, so on the scaled display the provider's output size was in logical
pixels. The executable is now DPI aware; the matching Vulkan check on a
scaled display is still open (NEXTSTEPS F-V2).

### Extended combiners, GPU vertex programs, and visibility

The existing `Nv2aBackendExt.draw` seam supplies `Nv2aXVertex` data after the
framework CPU path has run the title's vertex program, clipping and ordinary
CPU-side culling. Its static extended vertex shader converts the screen-space
position to Vulkan clip space and carries diffuse/specular colors, fog and
four coordinate sets.

Eligible `draw_vsh` batches instead upload the NV2A instructions, 192
constants, gathered float inputs and a remapped 32-bit triangle index list.
A shader made for that program implements the same source mux,
swizzle, negation, temporary/output register, MAC/ILU, relative-constant,
mask, `+0` W, AA, near-clip, depth, color, fog and texture-coordinate rules as
the D3D11 generator. A geometry stage drops the whole triangle when any
transformed position or clip distance is non-finite. The path intentionally
does not claim raw stream support; leaving `vsh_raw_ok` unset preserves the
framework's gathered-input and CPU-fallback rules.

When `RECOMP_GPU_VSH_VERIFY=<n>` is active, the backend retains only the last
selected batch, re-runs the same program in a compute shader, waits for
that diagnostic dispatch and maps `Nv2aXVsOut` back to executor coordinates.
Normal draws allocate no verification output and add no verification wait.

The extended pixel shader runs up to eight general register combiner stages
and the final combiner. Which operations it runs is fixed when its pipeline is
made; constants and colours still come from an aligned uniform buffer. It
implements projected/normalized 2D sampling, native cube sampling,
passthrough, clip-plane modes, per-stage constants, mux/dot/output mappings,
final-combiner inputs and alpha test. Four image/sampler pairs, four cube
fallback views and the uniform buffer use a fixed descriptor ABI. Null
combiner state uses the shared texture-zero-times-diffuse constructor.
Synthetic tests cover a two-texture multiply, that default constructor,
positive-X cube selection and alpha-preserving packed-depth fallback.

Vulkan associates one precise occlusion query with each of its eight bounded
command slots. Query reset/begin/end remains in the draw's command order;
results are consumed only after the slot fence completes, accumulated with
saturation, and divided by `aa_sx * aa_sy` to report logical guest pixels.
`CLEAR_REPORT_VALUE` drains older queries before resetting the total. This is
the synchronous correctness policy, not a throughput optimization. The retail
visibility run restored 1,607.6 draws and 132,454.7 vertices per frame, closely
matching D3D11's 1,608.4 and 132,641.7, but its one completed stationary
interval was only 1.261 flips/s and is not A/B/A performance evidence.

### Shader and dependency policy

**As built (since 2026-12-30).** Vulkan makes a shader for each vertex program
and each combiner state, without a shader compiler at run time:

- **Pixels.** The HLSL combiner shader is compiled to SPIR-V when the project is
  built. A second build of it takes the draw's state (combiner operations,
  texture modes, clip planes, alpha test) from 40 specialization constants. The
  driver removes everything that state does not use when the pipeline is made.
- **Vertices.** [vsh_spirv.c](../src/gpu/vsh_spirv.c) writes a SPIR-V module for
  each NV2A program directly. Every sum and product is marked `NoContraction`,
  and the module asks for signed zeros, infinities and NaNs to be kept where the
  device supports that. Without the second, the sign of zero was lost on AMD.
- **When.** Each is made on the NV2A thread at its first draw, which waits for
  it. Drivers keep the result on disk, so a later launch is quick
  ([timings](FINDINGS.md#2026-12-30-why-vulkan-was-slow-two-shader-interpreters)).
- **The interpreters remain.** `RECOMP_VULKAN_FIXED_SHADERS=0` uses the older
  shaders, which read the program and state from buffers for every vertex and
  pixel. They are the reference in the tests. The renderer also goes back to
  them, with one log line, if a driver refuses a specialised shader. The startup
  line ends in `shaders=per-state` or `shaders=interpreted`.

D3D11 generates HLSL per vertex program and combiner state
([vsh_hlsl.c](../src/gpu/vsh_hlsl.c), [rc_hlsl.c](../src/gpu/rc_hlsl.c)) and
compiles it with `D3DCompile`. The two renderers therefore hold separate
implementations of the same NV2A rules, kept in agreement by the shared
fixtures and by `RECOMP_GPU_VSH_VERIFY`.

**Original policy, not implemented.** The 2026-11-20 plan was for Vulkan and
D3D12 to share the D3D11 HLSL generators, with one pinned DXC version
compiling the same generated source to SPIR-V and DXIL. Interpretation did
prove too slow, but Vulkan was fixed without it, because it would mean
shipping DXC with the game. It remains an option for D3D12. D3D11 keeps
`D3DCompile` until a separate, measured migration is justified.

If the project ever caches generated shaders for Vulkan or D3D12 itself, the cache identity
must include at least the backend, DXC version, target
environment/profile, compile flags, descriptor/root-signature ABI, generated
source, and relevant renderer options. D3D11 bytecode is never reusable by
Vulkan or D3D12. Cache incompatibility must miss or reject explicitly rather
than loading bytecode under the wrong API contract.

The build pins Vulkan-Headers `vulkan-sdk-1.4.363.0` at commit
`6802bb4733b63ed5efd3adb308a6c885ef180ea1` and DXC `v1.9.2609`. The DXC
archive SHA-256 is
`ad31b1fc8443175d204f77a611fdb3ef2ec42759bdc2f1167368de24a4a7e7f1`; the
installer also verifies the header tree, required compiler files and archive
extraction paths. Build-time DXC compiles 17 HLSL entry points to 18 Vulkan 1.3
SPIR-V modules: 12 from `vulkan_base.hlsl` (base, partial clear, extended, vertex
program with its geometry stage and verifier, and the scale resolves), of
which the extended pixel shader is compiled twice, and five from `vulkan_present.hlsl` (the full-screen vertex shader, box,
Catmull-Rom, EASU and RCAS). Both `build.py` and direct CMake configuration
compare the required extracted DXC files with the verified archive before
executing the compiler. End users need no Vulkan SDK.

The backend requires a Vulkan 1.3 loader and device, dynamic rendering,
`shaderDemoteToHelperInvocation`, geometry shaders, shader clip distances,
precise occlusion queries, a graphics queue, BGRA8 color
attachment/sampling/transfer support, and compatible depth formats. Runtime adapter
preference is discrete, integrated, virtual, then CPU;
`RECOMP_VULKAN_DEVICE=<decimal-index>` selects one explicitly. The production
future `auto` path will treat a missing loader or insufficient device as the
reported reason to try D3D12. D3D12 continues to come from the supported
Windows SDK.

### Presentation and synchronization

The initial CPU-upload route is implemented for explicit Vulkan bring-up:
mandatory flip readback publishes guest pixels to the existing window. It is
not sufficient for default promotion because it discards any
higher-resolution GPU result and cannot replace current scaled native
presentation.

The hard boundary from sp00nznet/xboxrecomp#306 is that presentation remains
a host service. `Nv2aBackend` produces and reads back surfaces; it does not
create or pump the top-level window, own the presentation surface or swap
chain, or call the platform's final present operation. The framework host
continues to own input, the CPU snapshot, PVIDEO composition, fullscreen
state, VSync policy, frame identity and the presentation thread. Pinned
framebuffers, PVIDEO, captures and diagnostics must still be able to request
the CPU route without creating a competing swap chain.

Local framework patch 0048 now provides the first separate host-service seam
without putting window callbacks or API types into `Nv2aBackend`. A
downstream host registers one copied, versioned `RecompPresentProvider`
before framebuffer-window initialization. Its context remains borrowed until
shutdown. `initialize`, `present` and `shutdown` run on the framebuffer
window thread; `output_size` may run concurrently from a renderer thread.
Registration, replacement and removal are rejected after initialization
begins.

Each `present` callback receives stable CPU pixels and dimensions,
`allow_source`, and the publication frame ID. `allow_source == 0` requires
the CPU input for pinned frames, PVIDEO and presenter-source captures;
otherwise a downstream provider may use its own same-API source. The callback
returns paced, unpaced or fatal. A fatal initialization or presentation
result stops explicitly instead of falling back to GDI or D3D11. Shutdown
first rejects new calls, waits for in-flight callbacks, then invokes the
provider exactly once. With no provider registered, the existing GDI and
D3D11 paths are unchanged.

The downstream Vulkan provider now implements that split. It is on whenever
Vulkan is selected (since 2026-12-31 also without a launcher);
`RECOMP_VULKAN_PRESENT=0` keeps the CPU-presented route as a diagnostic. The host service creates the window while the
provider owns its Win32 Vulkan surface, swap chain, acquisition, resize,
the aspect-fitted final picture and its filter, VSync mode and
presentation. The backend and
provider share the selected instance, device, graphics queue and queue
family; one lock supplies Vulkan's required external queue synchronization.
Because the queue is shared, nothing that waits for the display may be
submitted to it: the window's thread waits for the swap-chain image with a
fence and submits its copy only then (`acquire_image`,
[FINDINGS](FINDINGS.md#2026-12-31-vsync-held-the-vulkan-renderer-back)).
The backend copies the finished color image during flip readback and still
completes mandatory guest readback before framebuffer publication.

Three device-local source images form the bounded handoff. The renderer may
claim FREE or oldest READY storage, but never WRITING or PRESENTING storage;
reusing READY storage records an explicit coalesced source. A source becomes
READY only after the existing submission fence completes. The provider takes
the source with the exact publication-frame ID, and otherwise uploads the stable CPU
pixels, with one exception. The window copies a frame and its ID before it calls the
provider, and by then the renderer can have reused that frame's source for a later
one. The provider then takes the newest READY source whose flip is published, never one
that still waits for its flip. A frame newer than every reused one, such as
a movie's, still gets its CPU pixels
([FINDINGS](FINDINGS.md#2026-12-31-single-640x480-frames-while-playing-on-vulkan)). The window presents on every refresh, so the source on screen keeps its
slot and is shown again, without a new filter pass, until a newer frame ID or a
present that requires the CPU pixels; the renderer never claims that slot
([FINDINGS](FINDINGS.md#2026-12-30-scaled-frames-were-shown-for-one-refresh-only-and-a-radeon-run)).
A clean guest-written surface with a pending GPU upload deliberately
publishes no native source, preventing an older GPU image from replacing the
CPU-owned frame. Pinned frames, PVIDEO and presenter-source capture also
force the CPU route and discard eligible queued sources. Resize or
`VK_ERROR_OUT_OF_DATE_KHR` recreates the swap chain; device/surface failures
remain fatal. D3D12 follows the same ownership split with a future host
D3D12 module.

Every 300 successful WSI presentations, a cumulative diagnostic separates
native frames (with repeats, and those shown for a dropped frame), forced CPU frames,
CPU frames with no exact native source, and
coalesced, forced or stale source drops. The existing 300-flip backend
diagnostic also counts native-source publication suppressed for pending clean
guest uploads. These counters attribute the early movie route without
changing synchronization or requiring continuous capture.

#### Vulkan presentation filters

Implemented 2026-12-14 (NEXTSTEPS F-V3 step 1). On D3D11 two places scale a
frame. The backend's resolve draws a frame rendered at a requested render
scale into a shared frame of the output picture's size. The framework
presenter then stretches every other frame: CPU, pinned and PVIDEO frames,
and GPU frames at scale 1. The Vulkan provider does both jobs in one place,
so it makes the same choice per frame:

| Frame | Picture vs. frame | Filter |
| --- | --- | --- |
| Native, render scale requested | Equal | Exact copy |
| Native, render scale requested | Larger on either axis | Box downsample |
| Native, render scale requested | Smaller on both axes | Catmull-Rom, or FSR 1 with `RECOMP_GPU_UPSCALE=fsr1` (`RECOMP_GPU_FSR_SHARPNESS`) |
| CPU, or native at scale 1 | Any | `RECOMP_PRESENT_FILTER`: `linear` or `point` blit; `fsr1` only where the frame is enlarged and not reduced on either axis (`RECOMP_PRESENT_FSR_SHARPNESS`), otherwise linear |

The box and Catmull-Rom passes are SPIR-V ports of the D3D11 resolve's
passes, in [vulkan_present.hlsl](../src/gpu/vulkan_present.hlsl). EASU and
RCAS include the same unmodified FSR 1 headers through the same 32-bit
callbacks; `compile_vulkan_shaders.py` compiles them with DXC's `-HV 2018`
and refuses modified headers. Each pass draws a full-screen triangle with
dynamic rendering into a picture-sized image: B8G8R8A8 for the output, and
the A2B10G10R10 EASU intermediate that matches D3D11's R10G10B10A2. A 1:1
blit then places the output in the cleared swap-chain image, so the swap
chain keeps transfer-only usage. Before the change the provider drew every
frame with a linear or point blit, so scaled native frames were drawn linear
where D3D11 uses Catmull-Rom or box.

The filter's pipelines, sampler and descriptor sets are made when the
provider initializes; a failure fails initialization. The picture-sized
images are made before a swap-chain image is acquired, and when the
swap chain is recreated. An allocation failure stops presentation as other
presentation allocations do, with nothing acquired. Nothing falls back to
another filter silently. An empty picture skips the frame, as a minimized
window does. Each present still waits for its fence, so the images and
descriptor sets are reused without further synchronization.

Two synchronization defects in the presenter's existing transfer path were
fixed with this work. They predate the filters and affected every Vulkan
presentation:

- The swap-chain image was cleared and then blitted with no barrier between
  the two transfer writes. The AMD Radeon iGPU overlapped them and left
  cleared blocks across the picture; NVIDIA happened to serialize them. The
  earlier flat-colour fixture checked only the centre pixel, which hid it.
- The swap-chain image's first layout transition used `TOP_OF_PIPE` or
  `BOTTOM_OF_PIPE` as its source stage, so it was not ordered after the
  acquire semaphore's `TRANSFER` wait. Synchronization validation reported
  a write-after-read hazard; the source stage is now `TRANSFER`. (Since
  2026-12-31 a fence has replaced that semaphore.)

Both GPUs now pass the fixture with core and synchronization validation.
The comparison with D3D11 and its tolerance are in
[FINDINGS](FINDINGS.md#2026-12-14-vulkan-presentation-filters-against-d3d11).

The provider lifecycle/CPU-fallback seam and its downstream Vulkan
image/synchronization implementation are complete for the synthetic
NVIDIA/AMD fixture, but that API-specific descriptor is not an accepted
upstream interface. Open
[sp00nznet/xboxrecomp#312](https://github.com/sp00nznet/xboxrecomp/issues/312)
asks about adjacent downstream host hooks and has no maintainer answer for
presentation. Keep the API-specific handoff downstream with fake
producer/consumer fixtures and outside the executor contract; upstream only
the smallest renderer-neutral seam that maintainers approve.

Making Vulkan depend on importing into the current D3D11 keyed-mutex
presenter would turn cross-API interop into a default hardware requirement
and is not the target architecture. The current D3D11 shared path remains
intact, and `RECOMP_VULKAN_PRESENT=0` leaves instance and device
presentation requirements disabled.

The API primitives may differ, but their externally visible ordering may
not:

- command buffers/lists may batch work only within the current submitted-work
  bound and must apply backpressure at the same logical checkpoints;
- flip readback must publish guest pixels before snapshots, dumps, hashes,
  and CPU consumers;
- visibility reports must retire in command order and normalize scaled
  samples to guest-pixel counts;
- render-to-texture transitions must not force whole-frame guest readback;
- semaphore releases, PFB acknowledgement, software-method traps, report
  completion, flip holds, and queued PUT segments keep their existing
  ordering;
- resize and native-output changes use one committed presentation/scale epoch
  so projection, physical resources, and the displayed picture cannot
  disagree;
- device removal or loss reports the failed API operation and stops rather
  than claiming queued work completed or switching backend. D3D11 asks for the
  loss once per batch of up to 128 operations, before it writes each visibility
  report, at each readback and flip, and at intervals while it waits; it does not
  ask on every draw.

### Rollout and completion gates

The migration proceeds in independently reviewable stages:

The project has adopted the v0.18/#319 contract baseline, added selector
lifecycle coverage, extracted checked surface/texture layouts and guest
snapshots, pinned the dependencies, and completed stage 4's base,
CPU-transformed pixel-pipeline and gathered-input GPU-VSH subset. Stage 5 is
in progress: the CPU-presented retail path now reaches a near-matched Basic
Controls state with exact 2D/cube/mip texture reuse, register combiners,
compatible color aliases and precise visibility. Its default-inactive host
presentation-provider seam and the downstream Vulkan WSI module are
implemented and synthetic-tested. The WSI fixture uses real NVIDIA and AMD
surfaces and swap chains with validation enabled. One validation-enabled
retail run reached an operator- confirmed visible Basic Controls screen
through its 640x480 FIFO swap chain; opening movies were not observed because
both attempts disabled audio. A bounded audio-on no-script trace subsequently
opened the movie files and produced changing CPU-owned frames through the
native provider. Stages 2-3 continue as full parity reveals proven generic
seams; stages 6-9 remain open.

1. **Adopt the accepted contract baseline.** Reuse the merged
   sp00nznet/xboxrecomp#319 fixture; do not duplicate it. Add project tests
   only for lifecycle, selector and presentation-source behavior outside its
   existing callback-order scope.
2. **Grow the contract one concern at a time.** Prepare version/capability,
   durable failure and required renderer-state extensions as separate
   synthetic changes shaped for official `Nv2aBackend`. Rebase local adapters
   when a piece is accepted rather than reviving the #184 seam wholesale.
3. **Extract neutral helpers.** Move pure renderer behavior with unchanged
   D3D11 tests. Only helpers proven by the Vulkan exemplar become upstream
   candidates.
4. **Explicit downstream Vulkan bring-up (transformed pixel pipeline and gathered GPU-VSH complete).**
   The loader/device/queue, validation diagnostics, base, CPU-transformed
   draws, four 2D/cube texture stages, default-off supplied mip chains,
   gathered-input NV2A vertex programs with verification readback, register
   combiners, precise visibility, depth/stencil, bounded submission, readback
   and CPU presentation route are available behind
   `RECOMP_GPU=vulkan`. The backend remains non-default and contains no title
   addresses or generated game data.
5. **Host-owned Vulkan presentation and parity (in progress).** Exact
   snapshot-checked 2D/cube/mip caching, compatible full/self/subregion color
   aliases, and a near-matched NVIDIA Basic Controls capture are implemented.
   Review places all 134 over-8/255 pixels in exposed animated world content;
   three opaque panel regions have none, while their remaining differences
   stay within six channel levels. The wider-scene profile proved CPU
   vertex-program interpretation was a renderer bottleneck; the gathered
   Vulkan interpreter removes it from the sampled NV2A hot list and materially
   improves unreviewed flip cadence. Patch 0048 now supplies the separate
   provider lifecycle, threading, CPU-fallback, capture and pacing seam with
   no registered-provider behavior change. The default-off WSI provider now
   covers a three-slot completed-image ownership handoff, exact frame IDs,
   forced CPU fallback, aspect-fit scaling, resize and VSync on validation-
   enabled NVIDIA and AMD fixtures. The same fixtures enter and restore the
   host's borderless-fullscreen monitor bounds, recreate the swap chain, and
   require an injected surface loss to return fatal. Fixture-only swap-chain
   readback verifies exact source color at the fitted center and opaque-black
   outer bars for native, forced-CPU, source-allowed CPU and fullscreen
   routes. The integrated retail route reaches
   visible Basic Controls. Bounded no-script evidence now shows that
   audio-off skips the title's movies while audio-on opens both Bink files and
   sends changing CPU-owned frames through the provider. Fold physical movie
   review into a later required validation rather than scheduling a separate
   operator boot; physical fullscreen review remains open. The Vulkan base,
   CPU-transformed extended and gathered GPU-VSH paths now share the opt-in
   window-clip state with cross-vendor synthetic coverage. Fixed numeric
   render scaling now renders physical color/depth images, resolves guest
   readback and hands physical sources to native presentation, with
   cross-vendor scale-2 synthetic coverage; native-mode scale epochs pass
   cross-vendor synthetic migration fixtures.
   The first no-capture D3D11/Vulkan sequence was invalidated by a recurring
   pre-movie guest-worker poll on run 3. A default-off framework zero-delay
   backoff now passes its focused fixture and three no-retry D3D11 startup
   checks. A fresh one-run-per-renderer diagnostic then completed on the same
   executable with input dispatch matched within 78 ms. Vulkan was 12.29%
   below D3D11 in stationary flips and 63.75% below during movement, but the
   frames remain unreviewed and this is not A/B/A evidence. The final
   Vulkan-only counter run is now aligned to ending flips. Three complete
   movement intervals attribute 17.59% of wall time to exact texture snapshots
   inside draw callbacks, 13.54% to mandatory readback and 11.97% to
   asynchronous report polling, versus 0.56% to backend gathered-vertex
   copies. Draw, texture, wait, report-completion and fence-poll counters have
   nested boundaries and are not additive.

   Report polls whose oldest item is both unsubmitted and younger than the
   existing 0.25 ms flush deadline are now deferred; assigned reports,
   backpressure, synchronous drains and guest-visible ordering are unchanged,
   and a forced pre-deadline/aged-report fixture passes on both available GPU
   vendors. Exact snapshot elision is deferred because no exact write/
   invalidation mechanism exists for the aliased file-mapped guest memory;
   approximate hashes, unchecked direct access or stale per-frame reuse would
   weaken guard-page and allocation-lifetime behavior.
   Direct raw-stream fetch remains open because framework gathering is
   unmeasured, but backend copy time does not make it the first target. Defer
   a multi-run acceptance campaign until native presentation makes it
   actionable.
   Compare matched frames with CPU and D3D11 and exercise NVIDIA, AMD and
   Intel where available. The current capture closes one stationary state,
   not broad parity.
6. **Upstream extraction and Vulkan PR readiness.** Submit only approved
   generic contract, helper, fixture and documentation pieces, each with its
   own synthetic evidence. Once the contract and host presentation boundary
   are accepted and the downstream renderer passes parity, request explicit
   approval to open an optional, default-off Vulkan backend PR. No upstream
   interaction is implied by this plan.
7. **D3D12 parity.** Implement the same accepted contract with D3D12, using
   WARP for deterministic no-hardware fixtures where applicable. It remains
   explicit until it meets the same output and ordering gates.
8. **Automatic selection.** Test injected Vulkan startup failures,
   successful D3D12 fallback, both-backends-fail behavior, explicit
   no-fallback selections, settings migration, and unambiguous active-backend
   diagnostics. Only then make `auto` the fresh graphical default.
9. **D3D11 reassessment.** Keep D3D11 selectable through Vulkan and D3D12
   parity and field validation. Retirement is a later explicit decision, not
   an automatic consequence of switching the fresh default.

Every backend must pass the shared synthetic state, texture, clear, shader,
visibility, readback, scale, presentation, failure-injection, and ordering
fixtures. Default promotion additionally requires matched-frame coverage for
the opening, tutorial stationary and movement scenes, menus, movies, HUD,
fades, render-to-texture and PVIDEO/CPU fallback. Performance comparisons
come only after correctness and use the same-generation A/B/A protocol,
reporting distinct world frames separately from flips. A different graphics
API is not assumed to improve the PFB flush wait or any other guest-side
bottleneck.

## D3D11 rendering systems

### Surfaces and clears

The backend tracks colour and depth surfaces by guest address. A new colour
surface can be initialized from guest memory when its layout permits it;
the GPU copy then holds rendering results. A compatible exact colour alias
is sampled after reconciling its checked guest shadow; a currently bound
target uses an ordered GPU copy, with the target restored before drawing.
A linear texture wholly inside one surface, with its pitch, a compatible
pixel size and a pixel-aligned start, is sampled from an ordered copy of that
sub-rectangle's physical pixels, one destination per stage (the title's glow
chain samples its bright pass this way, skipping the letterbox rows).
Partial or ambiguous GPU-dirty overlaps and conflicting guest writes are
rejected rather than sampled from stale backing bytes. Aliased views do not
establish a general guest-reader or guest-writer synchronization contract.
The backend unbinds texture views when binding a surface for drawing.

Depth and stencil use D3D11 depth resources. With the optional depth-view
paths enabled, an eligible new linear Z24S8 surface can be seeded from guest
memory, converting the packed byte order. Checked snapshots include row
padding and allocation/layout identity. Changed guest bytes on a clean owner
trigger transactional recreation and reseeding; changed bytes after a
potential GPU write, unreadable/short spans, or conflicting dirty owners
reject affected work rather than reusing stale data. A stable full-surface
clear of both depth and stencil can rebaseline a live conflicted allocation;
partial or single-plane clears cannot. A changed allocation lifetime can
retire its stale owner, while a freed tracked allocation cannot be reseeded
or cleared. A dirty owner cannot be silently recreated in another layout.
This is conservative snapshot detection, not a guest-write interception or
general synchronization contract.

Full-surface clears use D3D11 clear operations where possible. Rectangular or
channel-masked clears use a scissored draw to preserve other pixels and
channels; those internal draws are excluded from visibility counts. When a
backend owns both draw and clear, the executor skips its redundant software
depth clear. See the
[clear investigation](./FINDINGS.md#rectangular-clears-and-software-depth-ownership).

### Internal resolution and physical resources

[render_scale.c](../src/gpu/render_scale.c) is the single render-scale
authority adapted from Blood Wake's generic resolution system. `S` is
physical pixels per 640x480 guest-screen pixel:

- `RECOMP_GPU_SCALE=native` uses the height of the current 4:3 output picture
  divided by 480 and changes its epoch when the window or fullscreen picture
  changes.
- `RECOMP_GPU_SCALE_RATIO` (`1`, `1.3`, `1.5`, `1.7` or `2`) divides that native
  scale, but never below the console's 480 lines; a picture shorter than 480
  lines is rendered at its own size. It is rejected with any other scale.
  The launchers' Ultra Quality, Quality, Balanced and Performance use the last
  four.
- `RECOMP_GPU_SCALE_STEPS` is a measuring aid for native mode, off by
  default. While the file named by `RECOMP_GPU_SCALE_STEP_GATE` exists, the
  flip moves to the next listed ratio every `RECOMP_GPU_SCALE_STEP_FLIPS`
  flips, and the configured ratio returns when the file goes. A step uses
  the same transaction as a window resize, but the output picture and the
  shared frame stay as they are. Ratios below 1 render more lines than the
  picture has.
- Numeric values select a fixed scale. Launcher presets are 480p = `1`,
  720p = `1.5`, 1080p = `2.25`, 1440p = `3`, and 2160p = `4.5`.
- `RECOMP_GPU_OUTPUT=WxH` supplies a diagnostic output bound only in native
  mode. Its fitted 4:3 picture must produce a scale from 0.5 through 10.
  For example, 3840x2160 yields 2880x2160 at 4.5x; 1080x1920 yields
  1080x810 at 1.6875x. Scale 1 remains the default.

Each tracked colour surface keeps logical `w/h` and physical `pw/ph`.
Physical colour and depth resources follow the selected scale. Guest
anti-aliasing factors are folded out of scaled resource dimensions, following
Blood Wake's model. A scale epoch or AA-layout change recreates resources;
because colour is GPU-authoritative, a resized colour resource is migrated
from the old GPU view instead of being reseeded from stale guest memory.
Render-target aliases sample the physical resource while texture coordinates
remain in guest-logical units.

On the NV2A owner thread, initial scaled-device resources are prepared
before the configuration commits. For a live native resize, the backend
prepares replacement tracked colour and depth targets, shared-output texture,
and existing readback resources as needed, and commits the dimensions and
epoch only after preparation succeeds. The flip-only fallback preflights the
last readback surface, or the current target before the first readback, so
it does not bypass known readback allocations. Output-only changes can
replace the shared texture without changing the epoch. An allocation, view
or migration failure is diagnosed and retains the prior scale and resources
for retry.
A pending shared frame defers the transition until the normal keyed-mutex
handoff permits it. A non-timeout mutex ownership error or device loss stops
execution; neither is automatically recovered.

Changed-size depth/stencil targets are recreated, **not migrated**: their
contents are undefined until the guest clears or regenerates them. Whether
the title does so at each native resize remains a retail validation gate.

Guest vertices and shader constants remain logical. The D3D11 viewport uses
physical dimensions, so rasterization gains resolution without changing
guest geometry. Surface scissors, partial clears and inclusive window-clip
rectangles are rounded into physical pixels explicitly. The backend ends and
restarts an occlusion query at target changes and internal blits, retaining
each segment's starting physical-to-logical pixel-area ratio. Synchronous and
asynchronous reports normalize each segment using that saved ratio before
summing it. Point size, line width and title-wide visual equivalence at
scaled resolutions still need gameplay validation.

GPU full-screen passes seed a new physical target with bilinear scaling,
box-average a completed target back to guest size for readback, and choose an
exact copy, box downsample or Catmull-Rom upscale for the shared output
picture. Invalid values, dimensions beyond D3D11's 16384-pixel limit and
resource-creation failures are reported; the renderer does not silently lower
the selected resolution.

With `RECOMP_GPU_UPSCALE=fsr1` (default off), AMD FidelityFX
Super Resolution 1 replaces Catmull-Rom wherever `publish_shared_present`
would choose it, which is a physical surface smaller than the output picture
on both axes. Exact copy and box downsampling are unchanged. Two full-screen
pixel-shader passes follow AMD's 32-bit path. EASU gathers the surface
through the linear clamp sampler into an output-sized `R10G10B10A2_UNORM`
intermediate. RCAS then loads that intermediate, clamped at its edges, into
the shared frame, using `RECOMP_GPU_FSR_SHARPNESS` stops (default 0.2).
Alpha is written as 1, which the presenter ignores. The EASU and RCAS
constants come from the headers' own C setup functions.

The FSR passes run inside the same producer keyed-mutex hold and flush as
the Catmull-Rom pass, so the handoff, flip and readback ordering is
unchanged. The intermediate texture and its views belong to the shared-frame
candidate. They are created, rolled back on failure, installed and released
with it, so a native resize or an allocation failure follows the existing
transaction rules. The FSR shaders are compiled at runtime, from the
vendored headers embedded in the binary, only when FSR is selected (about 60
ms once, on WARP and on an RTX 5070). They are created with the scaled
resolve resources. If either fails, both are released and the configuration
is not committed. The CPU reference path and guest readback are
unaffected. The Vulkan presenter draws the same passes from SPIR-V; see
[Vulkan presentation filters](#vulkan-presentation-filters).

For review, `upscale_diag_d3d11.c` can bracket the resolve with timestamp
queries (`RECOMP_GPU_UPSCALE_TIMING=1`) and read them in later frames
without waiting. It can also render both filters from the same physical
surface into private targets and write them out
(`RECOMP_GPU_UPSCALE_CAPTURE`). The capture runs inside the producer's
keyed-mutex hold, after the presented resolve and before the flush. It
never writes the shared frame, and a capture failure only stops further
captures. With capture enabled, the FSR shaders are compiled even when
Catmull-Rom is presented. `RECOMP_GPU_UPSCALE_CAPTURE_BIAS` is the exception
to leaving the picture alone: it draws, and so presents, some frames without
the upscaling mip bias, to capture both on consecutive frames.

The framework presenter's own stretch (the CPU renderer, 480p, and pinned or
PVIDEO frames) takes FSR 1 separately. With `RECOMP_PRESENT_FILTER=fsr1`
(toolkit patch 0059), `gpu_present.c` draws a frame it enlarges in two
passes. EASU fills a picture-sized `R10G10B10A2_UNORM` intermediate, and
RCAS draws that into the letterboxed rectangle of the back buffer, using
`RECOMP_PRESENT_FSR_SHARPNESS` stops (default 0.2). The picture's size is
rounded to whole pixels for this, which can differ from the linear path's
fractional rectangle by under one pixel. A frame shown 1:1 or reduced, such
as a shared frame the D3D11 resolve already fitted to the output, is drawn
with the linear sampler as before. The passes run on the presenter's
device, on the presenter's own copy of a shared frame (patch 0062), after the
shared texture has gone back to the renderer. If the shaders,
constants or intermediate cannot be made, the presenter logs it and stays
on the linear filter rather than falling back to GDI. FSR needs feature
level 11_0 there too. The launchers set the presenter and the resolve
options together from one Upscaling choice.

The output size both paths fit to is the window's client area, so it
depends on DPI awareness. Without it, Windows display scaling virtualizes
the process. At 150% on a 3440x1440 panel, the fullscreen client area is
2293x960 logical pixels, the 4:3 picture is 1280x960, and the compositor
stretches the presented frame a further 1.5x with its own filter. Toolkit
patch 0060 makes the process per-monitor (v2) DPI aware before the
framebuffer window opens. The client area, the swap chain and the
resolve's output should then be in panel pixels (a 1920x1440 picture
there), with no second stretch. A synthetic fixture confirms the physical
client area. A retail run on that panel confirmed the 3440x1440 fullscreen
client area and a 960x720 to 1920x1440 resolve
([FINDINGS](FINDINGS.md#2026-12-12-dpi-aware-window-and-true-2x-fsr-1-at-720p-retail)).

### Proposed true-widescreen boundary

True widescreen is not implemented. A default-off title camera trace now
wraps the central perspective builder and records bounded caller,
input/output-matrix and explicitly labelled candidate camera/viewport state
without changing the generated result. Its synthetic state-equivalence and
dispatch coverage passes. One fresh-generation scripted route observed only
one of the two static direct callers and six candidate camera states; the
scenes were not operator-classified, and culling ownership remains unknown.
The static investigation in
[FINDINGS](./FINDINGS.md#blood-wake-feature-review-and-true-widescreen-investigation)
establishes a viable architecture, not validated runtime behavior.
Framebuffer widening alone is explicitly insufficient because it would
stretch 2D content and leave title culling and guest readback undefined.

The proposed model keeps render scale and aspect independent:

```text
S = physical pixels per guest pixel in both axes
K = requested picture aspect / (4/3), K >= 1

eligible screen target:  pw ~= logical_width * S * K
                         ph ~= logical_height * S
ordinary off-screen target: existing S-only rule
```

Only a runtime-proven set of device-sized colour/depth targets may use `K`.
Downsample, glow, shadow, reflection and other render-to-texture surfaces
retain their existing aspect unless title evidence establishes otherwise.
The current CPU renderer stays at 4:3 and scale 1 as the comparison path.

Title code must preserve vertical field of view while expanding horizontal
projection and every corresponding visibility structure. A final-matrix-only
hook is not enough: objects rejected by 4:3 title culling never reach either
renderer. World-to-screen markers also need correction if their consumers
remain in the pillarboxed guest coordinate system.

The renderer needs ordered classification of title-known 2D and movie
batches. The proposed generic framework surface is an application-metadata
callback for tagged, otherwise inert pushbuffer methods; the tag and the
functions that emit it remain title-specific. For a view centred at NDC x
`c`, wide 3D keeps the normal x mapping while protected 2D uses:

```text
x' = x / K + c * (1 - 1 / K)
```

This preserves HUD, text and movie proportions inside full-screen and
split-screen views. Full-view fades, flashes and copies of an already-wide
scene need explicit classification rather than a blanket 2D rule. Marker
state is reset at every flip so a missing end marker is bounded to one
frame. The split-screen form is retained as future design context only;
split-screen implementation and validation are deferred. Current widescreen
work targets proven single full-screen views.

At flip, the shared GPU source keeps the wide dimensions and the presenter
fits that source aspect inside the client area. Guest memory, CPU captures
and guest-facing frame statistics continue to receive a guest-sized centre
crop, downsampled first when `S` is not one. The presenter's current
`gpu_present_output_size` query computes only a 4:3 rectangle, so native
wide sizing requires an aspect-aware framework API even though the shared
presenter already respects submitted source dimensions. It is not possible
to reconstruct a wide output from the returned 4:3 rectangle: the synthetic
presenter fixture shows that 1280x960 and 1600x960 clients both report
1280x960, while their fitted 16:9 pictures would be 1280x720 and 1600x900.
Their 64:27 pictures would likewise be 1280x540 and 1600x675.

The requested aspect alone is not an authority for the displayed frame.
The presenter can reject a shared frame because it is unavailable, stale,
blocked on its keyed mutex, disallowed by CPU/PVIDEO composition or a pinned
framebuffer, or incompatible with capture. It may then use the CPU picture,
or fail the presentation path. A wide projection therefore also requires
an ordered frame/resize-epoch and fallback contract that prevents a stale
or rejected wide picture from being treated as an accepted wide frame.
No such Hor+ contract is implemented.

### Textures and caching

[texture_decode.c](../src/gpu/texture_decode.c) and the backend handle
linear, swizzled, paletted and compressed layouts within their supported
formats. Eligible DXT blocks are uploaded as BC textures, eligible linear
32-bit colour data can be uploaded directly, and common formats use compute
decoding. A CPU decode path remains available as a fallback and for
comparison. Without `RECOMP_GPU_MIPS=1`, which the launchers set and the
bare executable does not, the renderer exposes level 0 only, while retaining
the guest's declared mip padding for cube-face spacing.

Render-target and enabled depth/stencil aliases are checked before the
ordinary texture cache. For ordinary successful textures, a checked copy
snapshots the source and, for P8, the programmed palette. Tracked
heap/contiguous allocation identities and the mapping generation are checked
around each copy and are part of cache validity. Known-short ranges and failed
copies, including guarded or reprotected pages, are rejected; checked reads
do not clear a guard flag. The CPU texture-decoding fallback uses the same
immutable input snapshot rather than rereading guest memory.

On every later use both renderers compare all of those bytes again, where they
lie in guest memory (`gpu_guest_compare` in
[guest_snapshot.c](../src/gpu/guest_snapshot.c)), and copy only if something is
different. Vulkan checks its colour surfaces the same way. The answer is the one
that a copy and a comparison would give:

- Every byte is read, once each. Nothing is sampled, hashed or skipped.
- The allocation identities are looked up again whenever the framework's
  identity epoch has moved (patch
  [0064](../patches/xboxrecomp/0064-memory-identity-epoch.patch)), before and
  after the comparison. While it stands still, no lookup can answer differently.
- Anything else, such as a fault, a freed block or a reused address, falls back
  to the checked copy, which rejects the range as before. A direct read disarms
  a guard page, unlike `ReadProcessMemory`, so the fault handler arms it again.
  Another thread that touches the page in between would miss the guard.

`RECOMP_GPU_COMPARE_IN_PLACE=0` copies first on every use, for comparison. The
approximate D3D11 cache always copies.

The v0.18 framework rebase preserves the upstream heap split/address ordering
and contiguous-page protection rules while tracking those identities. This
has synthetic coverage. Bounded audio-on CPU and D3D11 runs reached the same
Basic Controls state on the regenerated retail target; their stable 640x480
captures differed by more than 8/255 in 677 pixels (0.2204%). That closes the
base-upgrade smoke gate, not movement equivalence, full-game ownership, G4, or
performance.
Retained snapshots have a 128 MiB budget; transient copies, decoded buffers
and GPU resources are outside that budget. Evicted snapshots require another
upload. The approximate cache is opt-in and can miss same-frame or sparse
rewrites, leaving stale textures. Exposed mip chains always use exact
snapshots even when approximate caching is requested; declared and uploaded
level counts participate in their cache identity.

Windows `MEM_WRITE_WATCH` cannot replace these exact checks in the current
framework memory model. Main RAM, its mirrors, contiguous memory and the tiled
aperture are file-mapped alias views; `GetWriteWatch` only accepts regions
reserved by `VirtualAlloc` with write watching enabled. Page protection is
also per virtual view and cannot prove that every alias stayed clean. No
dirty-page shortcut or `RECOMP_*` switch is implemented.

The 2,048-entry cache uses a 4,096-bucket exact descriptor index rather than a
linear scan. Buckets chain collisions and still compare the complete
descriptor key before reuse. Rewrites, failed-upload discards, compacting
entry moves and LRU replacement update the index explicitly; an index
invariant failure stops instead of falling back to an unverified entry.
Indexing only selects a candidate and never replaces the checked source,
palette, allocation-lifetime or exact-byte validation above.
`RECOMP_GPU_TEX_INDEX=0` is a diagnostic measurement reference that restores
the complete linear descriptor scan and disables index maintenance; unset or
`1` uses the index. It does not relax any descriptor, lifetime, snapshot or
byte comparison, and it is not a compatibility fallback.

P8 binds validate sampled indices against the programmed 32-, 64-, 128- or
256-entry palette. Framework texture metadata carries this length into both
backend interfaces and the CPU reference; zero on manually constructed
metadata retains the legacy 256-entry default. The whole-texture CPU decoder
rejects invalid indices before changing its output; per-pixel CPU sampling
uses its existing failed-sample fallback. Snapshot decoders reject
input/output overlap before writing. The policy is deterministic, not a claim
about NV2A hardware.

An untracked suballocation's logical extent cannot be inferred from its host
pages or parent heap block. Framework owners may register non-overlapping
logical ranges and must unregister them before reuse; parent allocation reuse
or mapping reset invalidates their identity, including registrations through
mirrored RAM and tiled contiguous views. Default-off
`RECOMP_GPU_TEXTURE_BOUNDS=1` requires such registrations for texture and
palette inputs, including eligible exact colour aliases, and tracks any
registered colour-surface lifetime so logical-range reuse cannot expose its
previous GPU contents. With it off, unregistered ranges retain legacy
treatment. Checked copies, protection and
allocation rechecks detect the tested changes but cannot make concurrent
guest writes transactional or replace an ordered write-notification contract.

The legacy exact `0x06` swizzled-colour and `0x2E` compatibility aliases are
retained for their supported cases; the latter applies only with the
experimental depth-texture path off. They are backend compatibility behavior,
not proof that those reinterpretations match hardware. Other GPU-dirty
overlaps are rejected conservatively, including recognized physical aliases
through RAM and tiled apertures. A freed tracked surface cannot fall back to
its stale guest bytes, and a GPU-owned surface with a short row pitch is not
treated as an exact alias. A logical colour-layout replacement remains usable
for rendering, but an alias is rejected until a full clear or readback when
its old GPU-owned contents or conflicting writes make ownership uncertain.
Scaled migrations retain GPU ownership and mark observed migration races
uncertain. A clean old surface with changed guest bytes is seeded from the
current guest snapshot.

Full colour-clear mirrors and GPU readback also preflight the guest surface
and recheck its identity. Windows exception-guarded writes respect read-only
protection and leave row padding untouched. An already-guarded surface is
rejected by the checked read without consuming the guard. A failed or partial
mirror leaves GPU ownership unresolved; a failed readback or a detected
post-copy write rejects aliases and stops the process before reporting the
tracked flip as guest-visible. Before a failed flip, a successful full clear
or readback can resolve the ambiguity. These checks are not
atomic: a concurrent reprotection after the preflight can still consume a
newly set guard or leave a partial write.

The Vulkan readback buffer asks for cached host memory. Memory that is only
visible and coherent, which both tested drivers list first, is not cached, and a
readback through it takes six to nine times as long
([measurement](FINDINGS.md#2026-12-30-the-renderer-thread-uncached-readback-and-copied-textures)).

#### Experimental mipmaps and anisotropy

`RECOMP_GPU_MIPS=1` enables the separately validated D3D11/Vulkan mip path;
`0` or unset retains the previous level-zero sampler. It constructs checked
2D or six-face layouts for swizzled, P8 and BC data, with each mip at its
guest offset. Both backends expose no more levels than the natural chain
through 1x1; declared extra 1x1 storage still determines the
128-byte-aligned cube-face stride.
This spacing is a compatibility assumption, not proven for malformed
declarations on NV2A hardware. The checked span includes the complete last
exposed face and level, including face gaps. Dimensions, arithmetic and a
64 MiB source-span limit are checked before copying. The opt-in path checks
readability and the remaining size of tracked allocations on each bind; it
falls back to level zero only if that layout is readable and the cube stride
remains compatible, otherwise it rejects the texture. P8 validates every
exposed index against the programmed, separately checked palette range.
Nonlinear multi-level declarations use exact cache snapshots even if an
incomplete chain falls back to level zero and approximate caching is enabled.
Malformed non-power-of-two swizzles are rejected on the mip path. With mips
off, the legacy CPU decode remains available only when its Morton indices
stay within the old level-zero source span; unsafe declarations are rejected.

Linear and packed-YUV textures and render-target aliases expose only level
zero. Depth/stencil aliases support only single-level declarations and
reject multi-level ones; none has generated mipmaps. On opt-in, packed
YUV bounds include a complete pair even for odd widths. D3D11 GPU-compute,
direct BC and per-level CPU-decoded uploads create all exposed D3D
subresources and the matching 2D/cube SRV. Vulkan decodes each exposed
face/level from the same immutable snapshot, uploads one tightly packed copy
region per subresource and creates one multi-level 2D or cube image. Failure
or approximation paths report bounded `[GPU-MIPS]`, `[GPU-D3D11]` or
`[GPU-Vulkan]` diagnostics.

An axis in the BORDER address mode reads `SET_TEXTURE_BORDER_COLOR` outside the
texture if the format word names the color as the border's source. Otherwise the
border would be texels of the texture's own, which no renderer here reads, and
the axis is clamped. Direct3D 11 takes any color. Vulkan has transparent black, black and
white, and reports another color once per sampler, up to 16 times. Until 2026-12-31 Direct3D 11 always clamped.

The sampler maps minification, magnification and mip filtering separately.
Non-mip minification remains at level zero; unknown filters use point and
convolution filters approximate linear, with diagnostics. For mip filters,
the implementation interprets CONTROL0's 12-bit min/max fields as unsigned
4.8 values, bounds them to exposed levels and collapses inverted ranges to
the maximum. The filter's signed 13-bit bias is divided by 256 and clipped
to the selected API/device limit. This 4.8 interpretation follows NV30 driver
evidence, but differs from xemu v0.8.139's raw-integer clamp handling and is
not yet validated against NV2A hardware. See
[FINDINGS](./FINDINGS.md#experimental-mipmap-sampling-synthetic-evidence-2026-11-11).

`RECOMP_GPU_UPSCALE_MIP_BIAS`, off by default, adds a second bias to the
guest's while the picture is enlarged; see
[The FSR 1 path against AMD's conditions](#the-fsr-1-path-against-amds-conditions).
Only samplers that select mips receive it. When it changes, both backends
release their cached samplers, Vulkan after waiting for submitted work.

`RECOMP_GPU_ANISO=1` is a separate, default-off D3D11/Vulkan 8x enhancement,
active only when mips are enabled and both spatial filters are linear with a
usable mip range. `D3D11_FILTER_ANISOTROPIC` also filters between mips
linearly; the shared filter state makes Vulkan's separate mip mode linear in
that case too, so a nearest-mip title filter becomes linear on both. Vulkan
requires the `samplerAnisotropy` device feature only when the option is
active, and caps the ratio at the device's `maxSamplerAnisotropy`. Both
backends cache samplers. D3D11 keys them on the full effective descriptor,
including LOD clamps and bias; Vulkan keys them on the guest filter and
CONTROL0 words, the exposed level count and the two address modes, holds at
most 512, and stops with a diagnostic if that is exceeded. The CPU reference
still samples level zero, so enabled mips and anisotropy are intentional
image differences, not proof of G4 equivalence.

Deterministically unsupported non-P8 CPU decodes, when no GPU decode was
attempted, receive bounded negative cache entries. Retryable upload failures
release their slots. In particular, avoiding repeated unsupported `0x2E`
decodes does **not** implement depth-texture sampling; a depth buffer that was
drawn is read before that ([Shadow maps](#shadow-maps)). The user-reported
default-D3D11 movement regression remains unresolved; see the
[cache regression evidence](./FINDINGS.md#default-d3d11-movement-regression-2026-10-30).

### Polygon offset

Direct3D 11 and Vulkan move filled triangles in depth while `SET_POLY_OFFSET_FILL_ENABLE` is on, by
`SCALE_FACTOR` times the steeper depth slope per guest pixel plus `BIAS` steps of the guest's depth format, as
the CPU renderer does (`src/gpu/polygon_offset.h`). The bias is subtracted from the vertex shader's depth origin. The
slope is the rasterizer's slope-scaled depth bias, multiplied by the render scale because a drawn pixel is
smaller than a guest pixel. It applies to transformed batches only, again as on the CPU. The game needs it for its
shadow map and for `ZBIAS` ([FINDINGS](FINDINGS.md#2026-12-31-the-gpu-renderers-ignored-polygon-offset)).

### Passes without colour

The game draws its shadow map with colour address 0 and the colour mask off. The renderers get such draws with the
surface that address 0 stands for (`0x80000000`), and its clear with the depth and stencil flags only (patch 0069,
[FINDINGS](FINDINGS.md#2026-12-31-the-dark-soldier-his-shadow-map-was-never-cleared)). Nothing is written to that surface. The
depth surface is tracked by its own address, as always.

### Depth read as color

The game's depth of field, used by the zoom and by cutscenes, reads the depth buffer as a color texture of format
`0x12`. The depth on the graphics card is never written to guest memory, so Direct3D 11 and Vulkan make a color copy for it
(`get_depth_as_color`, `prepare_depth_texture`). This needs no option, and works at every render scale, for `0x12` and `0x1E`
(whose alpha is always 255). A is the high byte of the depth, R the middle one and G the low one. B is the stencil on Direct3D 11,
and 0 on Vulkan and the CPU renderer. The conditions:

- The texture starts at the address of a 24-bit depth buffer, with the same pitch, and is not larger than it. The
  memory has not been given out again since. Otherwise the texture is read from guest memory. A texture
  at such an address with another layout is reported, 32 times at most.
- The depth is newer than any color picture drawn at that address. Every draw that can write, and every clear, gives
  its surface a serial number, and the higher one wins. The CPU renderer always answers with the depth.
- The copy is kept until depth is drawn or cleared again. It holds colors, so filtering works on bytes, as on the CPU.

With `RECOMP_GPU_DEPTH_TEXTURE` or `RECOMP_GPU_STENCIL_ALIAS` on, Direct3D 11 uses the
[rules for the options](#optional-depth-and-stencil-aliases) instead
([FINDINGS](FINDINGS.md#2026-12-31-the-zooms-blur-now-goes-by-the-real-distance)).

### Shadow maps

The game reads the depth buffer that it drew from the light as `LIN_D24S8` (`0x2E`) with PROJECT3D, for the shadows on the
ground and on the characters. Direct3D 11 and Vulkan (`get_shadow_map`, `prepare_shadow_map`) use the color copy described above, under the
same conditions, without an option and at every render scale. `shadow_words` in the pixel shader does what `rc_shadow` does on
the CPU:

- It loads four texels, or one if the magnification filter is nearest, puts each depth together from its three bytes,
  compares it with `r / q` by `SET_SHADOW_COMPARE_FUNC`, and then filters the answers. A sampler cannot do this: it would filter the bytes.
- Wrapping, mirroring and clamping are therefore the shader's own. The border color counts only with BORDER addressing and with
  the border bit of the texture format, and its upper 24 bits are the depth.
- The size of the map as drawn, the border's depth and the packed state (`gpu_shadow_state`) are constants of each stage
  (`shadow[4]`, `x_shadow[4]`). On Direct3D 11 only shaders that need them declare them, so the text of all others, and with it
  a player's shader cache, stays as it was. On Vulkan a bit for each stage in `state_textures` selects this path.

Other uses of `0x2E`, such as PROJECT2D, still read white. With one of the alias options on, Direct3D 11 filters the depth itself
and compares once ([FINDINGS](FINDINGS.md#2026-12-31-characters-cast-no-shadows-on-the-gpu-renderers)).

### Optional depth and stencil aliases

- `RECOMP_GPU_DEPTH_TEXTURE=1` enables experimental `0x2E` linear D24S8
  depth sampling. It requires a tracked, initialized surface with an exact
  address, dimensions, pitch and supported linear layout. Sampling a
  currently bound depth target uses a GPU snapshot. PROJECT2D comparisons
  are supported on base and extended draws; PROJECT3D is limited to extended
  draws. Unsupported depth aliases or stage modes cause the draw to be
  skipped with a diagnostic.
- `RECOMP_GPU_STENCIL_ALIAS=1` enables a packed D24S8 path when
  a `0x41`, `0x12` or `0x1E` texture overlaps a tracked depth surface. It also
  turns on `0x2E` depth sampling unless `RECOMP_GPU_DEPTH_TEXTURE=0` is set
  explicitly: depth tracking rejects other formats read over tracked depth,
  so a shadow map read as `0x2E` would otherwise lose its draws (M01_b,
  2026-12-16). With either option on, a depth surface's guest bytes are
  checked once per NV2A pass, or on every use with
  `RECOMP_GPU_DEPTH_PROBE=draw`. Each
  format gets the channel order its decoder would read from the guest word.
  For `0x12`, A is depth high, R mid, G low and B stencil, matching the CPU
  path's host-depth read. A cached conversion is reused only for the same
  format. Supported exact aliases
  require initialized depth and stencil planes. A compute shader rebuilds
  filterable depth bytes and stencil alpha, reusing the result until a
  depth/stencil-writing clear or potentially writing draw invalidates it.
  A draw with the depth test off writes no depth, whatever `DEPTH_MASK` says
  (patch 0068, [FINDINGS](FINDINGS.md#2026-12-31-the-blurred-quarter-of-the-zoomed-picture)).
  Draw states with no reachable depth/stencil writes do not advance the
  revision. A potentially writing draw can still produce no fragments, so
  this is conservative state-based invalidation, not pixel-level proof.
  Partial and ambiguous overlaps, including recognized RAM/tiled aliases,
  spans crossing aperture boundaries, and unsupported texture formats over
  tracked depth, skip the draw with a diagnostic rather than decode stale
  guest bytes. Ordinary non-alias `0x41` textures keep their normal path.

Both options are off by default. Checked snapshots detect many writes, but
same-value writes, concurrent writes after a check, unregistered
suballocations and guest reads of GPU-owned contents remain unresolved.
Conflicting color/depth owners and partial aliases are rejected; depth cubes
and multi-level depth aliases are unsupported. The CPU reference reads `0x2E`
from its own float depth buffer, samples `0x41` from guest bytes and does not
model stencil. Audit binding rows do not prove that a
texture was sampled or affected visible pixels. With depth aliasing enabled
but packed-stencil aliasing disabled, a `0x41` texture over tracked depth is
rejected instead of reading possibly stale guest bytes; with both switches
off a `0x41` texture reads guest memory, and [Shadow maps](#shadow-maps)
applies to `0x2E`. These implementations
have synthetic coverage but have not established complete gameplay equivalence.
One native 640x480 xemu Basic Controls match now gives
the packed-stencil option direct title evidence: with every other diagnostic
control fixed, enabling it reduced pixels differing from xemu by more than
8/255 from 43.4320% to 3.7119% and mean channel error from 10.5953 to 1.2485.
That establishes the matched bright-pass mechanism, not every depth alias or
scene. Scaled modes reject both alias options. An experimental exact scaled
packed `0x41` path passed a scale-two glare replay and logical/physical-size
fixtures, but a subsequent 4.5x retail check showed the player absent in two
alias-on boots and visible in the otherwise matched alias-off spawn control.
The renderer and launcher therefore fail closed instead of exposing that
path. The internal pass that removed the model is unresolved; the retail
result overrides the narrower synthetic success.

### Vertex processing and pixel combiners

The executor can transform vertices on the CPU or send eligible
vertex-program batches to D3D11 or Vulkan. [vsh_hlsl.c](../src/gpu/vsh_hlsl.c)
translates NV2A programs to HLSL using the framework interpreter as its
semantic reference. Compatible attribute streams can be submitted as guest
bytes; otherwise the executor gathers float inputs. Programs that write
constants remain on the CPU. New GPU programs compile on a worker; batches
fall back to CPU transformation until their shader is ready. Optional
`RECOMP_GPU_VSH_VERIFY=<n>` reads back every nth GPU-program batch for
comparison with the interpreter and is a slow diagnostic.

GPU-program triangles pass through a geometry shader (D3D11 and Vulkan alike)
that drops any triangle with a non-finite vertex and clips the ones crossing
w = 1e-3 or the programmable near plane itself, as the CPU clipper
(`xf_clip_poly`) does: each new corner blends every output of its edge's two
ends in clip space. The hardware clipper is left nothing to do there because
it extrapolates noperspective outputs (diffuse, specular, fog) from the screen
position a corner behind the eye projects to. A ground triangle reaching under
the camera then came out in the fog colour on some frames, on AMD and on WARP
alike, while `RECOMP_GPU_VSH=0` showed nothing. Triangles wholly inside pass
unchanged. `RECOMP_GPU_VSH_GS_CLIP=0` hands clipping back to the hardware on
D3D11, for comparison.

Vulkan uses a different strategy under the same `draw_vsh` contract. It
translates each program directly to SPIR-V when the program is first drawn
([Shader and dependency policy](#shader-and-dependency-policy)). It has no
worker, so that first draw waits, and it does not advertise raw-stream
support. Its compute verifier returns the same `Nv2aXVsOut` layout to the
framework comparison. NVIDIA and AMD fixtures cover a known MOV program, 72
random programs against the CPU interpreter, non-finite primitive rejection,
and readback.

**A known difference from the CPU path (2026-12-30, unchanged).** After a vertex
program, the framework's CPU `transform_vertex` replaces a w of +0 or +infinity
with 1, and starts w at 1 if the program never writes it. Both GPU renderers
replace only +0, and start w at 0, which then becomes 1 as well. So a triangle
with a w of +infinity is drawn by the CPU, while the GPU renderers drop it. The
framework's comment says that such a w comes from already transformed 2D and
movie quads whose reciprocal w is 0, and that xemu draws them. Whether this game
has any is unknown ([NEXTSTEPS](NEXTSTEPS.md#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30)).

Fixed-function batches are still transformed by the executor on the CPU
before D3D11 receives them. The executor also rejects primitive types below
triangles. One partial retail audit recorded 174 line-list requests and no
point requests; the latter does not prove points are absent elsewhere.
Blood Wake v0.3.1 is current prior art for optional raw fixed-function batches
and GPU-expanded point sprites, with CPU fallbacks and readback verification.
It does not handle the observed line-list gap. Any adaptation must extend the
existing backend contract rather than replace Brute Force's ownership model,
keep the CPU path working, and first establish fixed-function cost or visible
point use.

The default-off request audit reports CPU-emitted triangles after clipping
separately from GPU pre-clip submitted triangles; neither count proves pixel
visibility. Dropped requests retain primitive/input counts and at most eight
recent unhandled or mirror-only method events, expired after 256 method events
and cleared at flips. Those associations are temporal clues, not proven causes.
GPU-program frame traces do not display old CPU-transformed vertices; any
CPU-transformed vertices shown are pre-clip. No line/point behavior was added
without independently verified NV2A semantics.

[rc_hlsl.c](../src/gpu/rc_hlsl.c) generates a pixel shader from the texture
stages and register-combiner configuration, including up to eight general
combiner stages and the final combiner. It follows the current CPU
implementation, including known gaps: bump-environment and dot-product
stage modes read zero. Texture sampling is level zero unless the mip path
above exposes more levels to the sampler. Colours and fog
are interpolated affinely while texture coordinates are perspective-correct.
The backend caches shader and D3D11 state objects.

The optional persistent **combiner pixel-shader** cache is separate from the
texture cache. `RECOMP_GPU_PSCACHE=1` stores validated bytecode under the
data folder's `cache\shader-cache` when launched through `build.py` or a
launcher, and under `%LOCALAPPDATA%\BruteForce\shader-cache` when the
executable is started directly, keyed by generated source, compiler binary
and compilation inputs. The launchers turn it on for D3D11; the bare
executable leaves it off. Other shader types are not covered. Cache errors
are logged and compiled shaders can still run. See the [launcher and cache
findings](./FINDINGS.md#launcher-and-pixel-shader-cache). Blood Wake v0.3.1
additionally precompiles vertex variants observed through its title-specific
shader-creation wrapper during loading. That is a discovery and cache-warm-up
pattern, not directly reusable addresses or shader lists for this title.

### Raster state, clipping and known differences

The backend maps blend, depth/stencil, sampler and rasterizer state to D3D11.
It honors stencil state, unlike the CPU rasterizer, and uses D24 depth rather
than the CPU path's float depth buffer. Triangle-edge rules also differ.
Neither renderer establishes original Xbox output on its own.

Window clipping (`RECOMP_WINDOW_CLIP=1`), face culling
(`RECOMP_CULL_FACE=1`) and the programmable screen-zero near plane
(`RECOMP_PROGRAM_NEAR_ZERO=1`) are independent experiments. The first two
wait for the required guest state before applying their rules. The launcher
defaults to `RECOMP_PROGRAM_NEAR_ZERO=hud`: ordinary and alpha-blended
programmable draws use screen zero, while zero-depth additive draws use a
small positive near plane. This keeps the synthetic HUD visible without its
synthetic additive glow and leaves positive-depth additive geometry intact.
Legacy `c[59].z` and full screen-zero behavior remain selectable. HUD-safe
and screen-zero modes cannot be combined with `RECOMP_CLIP_NEAR_Z=0`. The
extended D3D11 path supports these modes; other registered draw backends must
provide the relevant extended interface or capability. Gameplay and
original-hardware validation remain incomplete. Synthetic CPU, WARP and
hardware fixtures cover rectangle unions/exclusions, state changes, AA shifts,
scale-two mapping, vertex paths, clears and depth/stencil discard side effects.
The stencil case is checked on GPU separately because CPU stencil is
unmodeled. The window-clip switch remains off by default.

### Visibility reports

The title uses visibility counts to decide what to draw. D3D11 and Vulkan map
these to occlusion queries; the default synchronous report waits for completed
queries at `GET_REPORT`. `RECOMP_GPU_ZPASS=async` instead queues exact,
ordered reports and polls on the NV2A thread, writing results to guest memory
only when the owning submission is complete. Vulkan uses a 1,024-report ring,
may share a submission across report boundaries, and flushes an unsubmitted
report batch after 0.25 ms. Its completion status is published only after a
memory barrier. Bounded queues can still wait when full; no result is skipped
or fabricated. Async reporting changes timing and is experimental despite
synthetic cross-vendor coverage. The null probe reports geometry visible so
it does not accidentally measure a scene culled by missing results. Scaled
D3D11 queries are normalized back to guest-pixel counts in both synchronous
and asynchronous paths.

## Flip, readback and presentation

At `FLIP_STALL`, the executor identifies the completed colour surface from
the last drawn buffer, which may differ from the next buffer in current
state. At scale 1, the D3D11 readback callback copies that surface to a
staging resource. At another scale, it first resolves the physical surface
into a guest-sized GPU target. It then maps the staging resource and copies
guest-sized rows to memory before the normal framebuffer handoff and flip
statistics. A tracked surface that cannot be made guest-visible now stops
with a fatal diagnostic rather than completing a success-shaped flip.
Failure or cache exhaustion for a required depth-stencil, blend or sampler
state also stops before the draw instead of substituting D3D defaults.

Vulkan performs the same mandatory guest-visible handoff but first reconciles
its per-surface shadow. Clean guest changes are retained and uploaded before
later GPU work; dirty guest/GPU conflicts are reported and the completed GPU
frame wins. Full clears mirror their logical pixels into guest memory so an
early clear cannot later erase CPU/PVIDEO movie output merely because a
tracked image exists. This fixes the observed black manual menu route, but
does not bypass the title's audio dependency: `RECOMP_AUDIO=0` skips the
opening Bink movies. The executor's ignored color-DMA object base remains
unresolved.

The default-off `RECOMP_GPU_SKIP_CLEAN_READBACK=1` elides that copy only for
an unscaled, native-sized 32-bit surface whose guest bytes are already known
to match its clean GPU image. Initial seeds, guest uploads, GPU draws, partial
clears and migration require the ordinary readback before establishing that
proof. Colour shadows retain the guest bytes used for a seed or upload,
expected clear bytes, or GPU staging bytes after readback. An observed
guest-write race is treated as a conflict rather than silently publishing a
stale surface alias. Full-clear mirrors and readbacks validate their snapshots
against those expected bytes, and the guest snapshot is checked again after
the GPU wait.
Statistics, frame-dump and presenter-capture settings force the ordinary
readback. Screenshots and the CPU-composited route still use guest memory. A
tracked surface flip, including an elided copy, waits for prior GPU work; this
does not intercept arbitrary guest readers or prove all concurrent guest-write
timings.

The current consumer inventory is:

| Consumer | Pixel source and evidence | Readback boundary |
|---|---|---|
| Flip publication (`fb_publish`) | The executor calls the back-end readback, then copies the completed guest colour surface into the window's two-slot CPU snapshot on the NV2A thread. This copy still occurs when a shared GPU frame is eligible. | Requires guest-visible colour pixels under the current framework contract. |
| GDI, SDL and D3D11 CPU-upload presentation | Convert or upload the published CPU snapshot. | Requires a CPU pixel snapshot; today that snapshot comes from guest memory. |
| Shared D3D11 presentation | The back end publishes the finished GPU texture before staging readback, and a frame ID prevents stale replacement. | The shared route itself does not need guest pixels, but the executor still performs readback and CPU flip publication. |
| PVIDEO and pinned framebuffers | PVIDEO snapshots a separate guest YUY2 bank and composites it over the CPU base image; pinned frames also follow the CPU path. Both reject shared presentation. | Requires the base colour image to be CPU-visible; PVIDEO's separate source is guest memory too. |
| Flip dumps and frame statistics | `dump_surface_bmp` and `nv2a_frame_hash` read the completed guest colour surface after the flip readback. | Diagnostic settings force ordinary readback. |
| Window BMP dumps and presenter-source capture | Window dumps serialize the converted CPU image. Presenter capture rejects direct shared presentation and binds captured pixels to the frame-statistics identity. | Requires the CPU/readback route and, for presenter capture, valid guest pixels and statistics. |
| Render-to-texture and visibility reports | Colour aliases sample the GPU render target directly; D3D11 visibility reports retire query values into their report records. | Do not require whole-surface guest readback. |
| Title CPU readers | The current-generation 2026-11-11 rerun resolved two reads at `0x80000784` to generated title function `sub_003855B3+0x35C`. The accumulated `0x80000000..0x800FFFFF` colour range also contains staged pushbuffer reads and many writes, so the guard cannot prove that the range still had live render-target ownership. No depth read recurred. Page `0x80001000` remained excluded. | General readback removal remains unsafe without live lifetime tracking and arbitrary guest-access interception. |

The current-generation rerun closes the planned diagnostic collection but
does not prove an absence or presence of live title surface reads. A future
on-demand contract needs a
metadata-only shared flip publication, an explicit CPU snapshot request for
fallback and diagnostics, and a way to synchronize arbitrary guest reads and
writes. It cannot infer safety merely from shared-presentation eligibility.

The default window path snapshots and converts guest pixels and can compose
PVIDEO before presentation. The Windows presenter normally uses a separate
D3D11 swap chain and can fall back to GDI. With
`RECOMP_GPU_DIRECT_PRESENT=1`, an eligible tightly pitched 32-bit surface
can also be resolved into a keyed-mutex shared texture for the D3D11
presenter. Patch 0028 lets that texture have dimensions independent of the
guest framebuffer and exposes the current 4:3 output-picture size to the
renderer. Pinned framebuffers and PVIDEO use the CPU-composited path, and
snapshot IDs prevent an older pending GPU image from replacing a newer frame.
The presenter copies the shared frame, returns the texture before it waits for
vsync, and shows its copy for every further refresh of that frame ID (patch
0062). A flip that finds the texture still taken hands over no picture and is
shown from the CPU copy; the 300-flip statistics count those as `busy`.
The one-slot shared snapshot is separate from the renderer's two-event
submitted-work bound. The latter checkpoints after at most 128 renderer
operations or at a flip and applies backpressure before submitting more;
it also polls ordered visibility reports while waiting. Neither bound
shortens PFB flush, semaphore, report or flip-hold synchronization.

The independent experimental per-PUT queue is upstream of this renderer:
the producer publishes a captured PUT, and the NV2A worker walks that
segment before publishing GET. A pending queue or held flip normally prevents
PFB acknowledgement; a held flip also prevents starting the next segment.
There is one narrower dependency exception: while the executor waits for a
guest PGRAPH software-trap acknowledgement, PFB may acknowledge so the guest
can leave its poll and run the ISR. This does not advance GET, consume the
queued segment, clear PGRAPH interrupt state or release a held flip. Without
that exception, the queue and synchronous trap wait deadlocked during retail
tutorial loading. The read-only guest USER mapping rejects untracked writes,
while framework GET/PUT updates use its writable alias. The 128-entry queue
and five-second wait limit fail explicitly instead of dropping work.
Synthetic marker tests cover this ordering boundary. One fixed-tree
segment-only and one all-three retail smoke reached reviewed movement, but
matched CPU output and presentation parity remain unproven. The 24-run
flush/idle/segment/all-three A/B/A performance campaign is explicitly
deferred; the smokes are not performance evidence and all switches remain
default-off.

Window size and fullscreen determine native mode's output picture. The
point/linear/FSR 1 display filter applies to the CPU route and scale-1
frames; the scaled GPU final pass owns its reconstruction, on D3D11 and on
Vulkan alike. None of these controls
adds widescreen or unlocks the title's frame rate. Presentation VSync,
the frame rate limit and the optional guest flip-pacing mechanism are distinct. See
[SETTINGS.md](./SETTINGS.md) for current controls and
[PERFPLAN.md](./PERFPLAN.md) for unimplemented on-demand readback and pacing
work.

### Options menu and live changes

The [options menu](SETTINGS.md#options-menu-in-the-game) is a picture that the
window thread lays over the finished frame. That thread shows every renderer's
frames and presents on every refresh, so the menu works the same way over all of
them and keeps responding when the game makes no new frames. Through the window
overlay of framework patch 0066, the menu receives the window's messages first
and hands back one BGRA image (premultiplied alpha, the size of the client area)
with a revision number. The image is uploaded again only when that number
changes. Each presenter blends it last, after its own filter, at the window's
resolution:

- the framework's D3D11 presenter, with one more draw;
- GDI, on the CPU, into the picture it is about to show;
- the Vulkan presenter ([vulkan_present.c](../src/gpu/vulkan_present.c)), with
  `present_overlay_ps` at the end of its final pass.

The menu never touches a guest surface, a flip or a fence, and nothing waits for
it: the game runs on behind it and only its input is cut off. Pausing the game by
holding its flips would break the synchronization rules above. Captures of the
game's own picture do not contain the menu.

A choice that can change at once goes through the same environment variables
that the launchers set; the part that owns them then reads them again:

| Change | Taken over by | When |
| --- | --- | --- |
| Resolution, between any choices other than 480p | `render_scale.c`, as a requested scale | At the renderer's next flip, with the same transaction as a window resize |
| Resolution, to or from 480p | - | After a restart: 480p uses the unscaled frame path and shared presentation that are set up at the start |
| Upscaling and FSR 1 sharpness | The scaled resolve or the Vulkan presenter, and the framework's presenter | Next frame |
| VSync | The presenter that owns the swap chain | Next presented frame |
| Frame rate limit | `frame_limit.c`, which both renderers call at the end of a flip. It also selects how the game's main thread waits for a PFB flush: asleep with the limit, polling without it (`xbox_Nv2aPfbFlushWaitSelect`) | Next flip, and next flush |
| Window mode and size | The window | At once |
| Renderer, texture filtering, sound, language and everything under Advanced | - | After a restart |

A new scale that can't be used at a flip, for example because the shared frame is
busy, is tried again at the following flips. After 120 refusals the old scale
stays, with a line in the log. Synthetic tests cover the changes on WARP, an NVIDIA and an AMD
GPU. In the game, two D3D11 runs have used the menu. The first one's log shows
upscaling changing between Catmull-Rom and FSR 1 five times while playing. In the
second, in a 960x720 window, the presets changed the render scale from 4.5 to
1.5, 1.0, 1.5 and back to 4.5, with upscaling changing four times, and the log
has no renderer errors. The pictures were not compared. VSync, the window options and
Vulkan have not been tried there.

## Upscaling

This section covers how a picture rendered below the output size is enlarged.
The first two parts describe the current code. The rest, on temporal
upscaling, is a design proposed on 2026-12-30 and **not implemented**; its
steps and gates are in
[NEXTSTEPS](NEXTSTEPS.md#b-u-better-fsr-1-then-fsr-31-and-fsr-412-planned-2026-12-30),
and the source review behind it is in
[FINDINGS](FINDINGS.md#2026-12-30-fsr-1-fsr-31-and-fsr-412-feasibility-source-review).

### What is implemented

Upscaling is spatial: it sees one finished frame, HUD included, and the
filters change presented pixels only. (The optional mip bias below is not a
filter: it changes the rendered frame.) The filter and the place it runs
depend on the frame:

| Frame | D3D11 | Vulkan with its own presenter |
| --- | --- | --- |
| GPU frame at a requested scale, smaller than the picture | Producer resolve: Catmull-Rom, or FSR 1 | Presenter: Catmull-Rom, or FSR 1 |
| GPU frame at a requested scale, larger than the picture | Box downsample | Box downsample |
| Frame the CPU wrote into a scaled colour surface, such as a Bink movie | Enlarged bilinearly from 640x480 into the physical surface, then resolved as above | Presented from the guest's 640x480 pixels with `RECOMP_PRESENT_FILTER` |
| Scale 1, CPU renderer, pinned or PVIDEO frame | Framework presenter, `RECOMP_PRESENT_FILTER` | Presenter, `RECOMP_PRESENT_FILTER` |

The third row is read from the code (`sync_guest_surface` in the D3D11
backend, and the source suppression for pending guest uploads in the Vulkan
one). It is a difference between the renderers that the shared filter rules do
not cover. In five recorded movie frames at 4.5x (2026-12-31), Vulkan kept the
guest's pixels exactly, and Direct3D 11's readback differed from them by more than
8/255 in 34 to 5,661 of 307,200 pixels
([FINDINGS](FINDINGS.md#2026-12-31-recorded-frames-compared-on-all-three-renderers)).

**Render size.** A fixed preset has a fixed height, so how far it is enlarged
depends on the display. The quality modes fix the enlargement instead, at the
ratios AMD names for FSR 1, and follow the window:

| Launcher choice | `RECOMP_GPU_SCALE_RATIO` | Share of the output height | Rendered lines for 1080 / 1440 / 2160 |
| --- | --- | --- | --- |
| Native | 1 | 100% | 1080 / 1440 / 2160 |
| Ultra Quality | 1.3 | 77% | 831 / 1108 / 1662 |
| Quality | 1.5 | 67% | 720 / 960 / 1440 |
| Balanced | 1.7 | 59% | 635 / 847 / 1271 |
| Performance | 2 | 50% | 540 / 720 / 1080 |

Below a 960-line picture, Performance reaches the 480-line floor and enlarges
by less than 2x. At the launchers' 2160p default FSR 1 does nothing unless
the picture is taller than 2160 lines. Its GPU cost is not a limit: about 115
us at 1920x1440 on an RTX 5070. A lower render size saved no frame time on the two
GPUs measured, because the CPU is the limit there
([FINDINGS](FINDINGS.md#a-sixth-radeon-launch-35-to-63-flips-per-second)).

### The FSR 1 path against AMD's conditions

AMD's header and
[integration guide](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/docs/techniques/super-resolution-spatial.md)
state what FSR 1 expects. Not all of it is met here:

| AMD's condition | Here |
| --- | --- |
| Up to 4x area, which is 2x per axis | Met by the quality modes. A fixed preset can exceed it: 480p on a 1440-line picture is 3x per axis and on a 2160-line picture 4.5x. That is allowed, and `[GPU-SCALE] FSR 1 is enlarging ...` reports it once each time it starts, for the D3D11 resolve and all FSR 1 frames of the Vulkan presenter. The framework presenter, which draws the 480p preset and CPU-renderer frames on D3D11, does not report it. |
| Input already well anti-aliased | The title asks for no anti-aliasing and neither renderer adds any. |
| A negative mip bias while rendering | Available, off by default: `RECOMP_GPU_UPSCALE_MIP_BIAS`, described below. Without it textures are chosen for the lower render size. |
| Run before the user interface is drawn | The HUD, text and menus are enlarged with the scene. |
| Colour in a perceptual space, 0 to 1 | Met: the 8-bit guest frame is display-encoded. |

**Mip bias.** `RECOMP_GPU_UPSCALE_MIP_BIAS=auto` adds
log2(rendered lines / output lines), rounded to 1/256 and at least -4, to the
guest's bias, so an enlarged picture samples the texture levels that a render
at the output size would. A number from -4 to 0 sets a fixed bias. Either
applies to every upscale filter, only while a requested render scale is below
the output, and only with `RECOMP_GPU_MIPS=1`. On Vulkan it is inactive with
`RECOMP_VULKAN_PRESENT=0`, because the output size comes from the presenter;
it then logs that. Because it changes what is sampled,
guest readback at that resolution changes slightly too. Sharper levels can
also shimmer in motion. One retail run captured it on and off
([FINDINGS](FINDINGS.md#2026-12-30-upscaling-mip-bias-on-and-off-retail-captures)),
but shimmer has not been judged. The menus therefore offer it as **Sharper
textures**, off by default. A change there reaches the renderer at the next flip
(`gpu_scale_request_mip_bias`). Synthetic
evidence for both options is in
[FINDINGS](FINDINGS.md#2026-12-30-fsr-1-quality-modes-and-upscaling-mip-bias-synthetic).

### Proposed temporal upscaling: inputs

FSR 3.1 and FSR 4 rebuild detail from several frames. They share one API and
one set of inputs, almost none of which exists yet, so nearly all the work is
a foundation common to both:

| Input | Needed by | Today | Proposed source |
| --- | --- | --- | --- |
| Scene colour at render size, without HUD | Both | Only the finished surface, HUD included | Dispatch at the scene/HUD boundary |
| Depth, one float channel | Both | A depth/stencil attachment. On Vulkan a shader can read 24-bit depth since 2026-12-31 ([depth read as color](#depth-read-as-color)); 16-bit depth cannot be read | A copy pass to `R32_SFLOAT` |
| Motion vectors, two floats | Both | None | The vertex program run again with the same draw's previous constants and inputs; camera reprojection from depth where no previous draw is matched |
| Sub-pixel jitter | Both | None | A clip-space offset added after the vertex program |
| Camera near, far and vertical field of view | Both | Inside the guest's projection builder `0x0006EE30`, which is only traced | A title hook on that builder |
| Frame time, and a reset on cuts | Both | None | Host time between guest flips; a cut test from the camera and unmatched draws |
| Reactive mask | FSR 3.1, strongly recommended; optional for FSR 4 | None | Coverage of blended world draws |

Matching a draw to itself in the previous frame is the uncertain part. The
backend interface passes gathered vertices without the guest stream addresses
or any draw identity
([UPSTREAM](UPSTREAM.md#performance-and-gpu-back-end-candidates) item 67). A
hash of the program, indices and object-space inputs needs no framework
change, so the census ([draw_census.c](../src/gpu/draw_census.c),
`RECOMP_GPU_DRAW_CENSUS`, off by default) tries that first. In two sessions of the tutorial it found
99.3% and 98.7% of the solid world's pixels again, but only 61% and 36% of the blended ones
([FINDINGS](FINDINGS.md#2026-12-31-zooming-stopped-the-game-on-vulkan-and-the-first-draw-census)). Combat and missions
have not been recorded.

### Proposed temporal upscaling: placement

```text
shadow and other off-screen passes    no jitter, no motion vectors
world batches                         render size, jittered;
                                      write colour, depth, motion vectors
glow chain and composite              unchanged
------------ scene/HUD boundary ------------------------------------------
depth copy, then upscaler             writes a picture-sized presentation target
HUD batches                           drawn twice: guest surface, and that target
flip                                  guest readback from the guest surface;
                                      the presenter shows the target
```

- **The guest surface stays the authority.** It keeps receiving every draw,
  and readback, dumps, frame statistics and the CPU fallback keep reading it.
  The picture-sized target is for presentation only, so upscaler output never
  reaches guest memory.
- **Off means unchanged.** Without a temporal upscaler, jitter is zero and no
  extra attachment, device feature or draw exists. With one, guest pixels
  shift by less than one physical pixel a frame, so comparisons with the CPU
  reference need it off.
- **One jitter value per frame.** Every world batch uses it, on the
  GPU-program and CPU-transformed paths alike; mixed offsets would break
  passes that redraw geometry against earlier depth. Moving the viewport
  instead would leave an uncovered edge.
- **Visibility counts need a check.** Jitter can change the coverage of small
  objects, and the title uses these counts to decide what to draw.
- **The backend dispatches it, not the presenter.** The history needs every
  world frame once and in order, while presentation may drop or replace a
  frame. The Vulkan FSR 1 pass, which runs in the presenter, is therefore not
  the place to extend.
- **Frames without a recognised scene** (movies, menus, loading) reset the
  history and use the spatial filter.
- **Synchronization is unchanged.** The dispatch is more work in the current
  submission. It adds no wait and does not touch PFB, semaphore, report or
  flip ordering.

The scene/HUD boundary is the same ordered classification that
[true widescreen](#proposed-true-widescreen-boundary) needs
([UPSTREAM](UPSTREAM.md#performance-and-gpu-back-end-candidates) item 40), and
FSR 1 gains from it too. In the traced tutorial frame the last 102 batches
were the glow composite and the HUD together, so where one ends and the other
begins still has to be found.

### Which renderer, and which FSR

AMD's FSR SDK 2.4.0 supports Direct3D 12 and Vulkan; it has no Direct3D 11
backend. That decides most of the design:

| Upscaler | Vulkan | D3D11 | Runs on |
| --- | --- | --- | --- |
| FSR 1 | Implemented | Implemented | Any supported GPU |
| FSR 3.1 | Proposed | Not planned; would be our own port of AMD's shaders | Any GPU with typed UAV loads and `R16G16B16A16_UNORM`, not only AMD |
| FSR 4.1.2 | Proposed | Not possible with AMD's release | The AMD GPUs listed below |

Passing D3D11 frames to a Vulkan or Direct3D 12 device only to upscale them is
not proposed: Direct3D 12 is deferred, and cross-API sharing is not the target
architecture. D3D11 therefore keeps FSR 1.

FSR 3.1 can come from AMD's MIT-licensed source: the API layer, a Vulkan
backend and the HLSL passes are all published. FSR 4 is available only as
AMD's signed DLL. Both use the same small API, so the intended design has one
call site with two providers: FSR 3.1 built from source, and the DLL, loaded
at run time, for FSR 4.1.2. Only the second provider has been tried, by a
separate program, `bruteforce_fsr_probe`: AMD's library also contains FSR 3.1.6 and
2.3.4, and those are what it offers on the two GPUs here
([FINDINGS](FINDINGS.md#2026-12-31-what-amds-fsr-library-offers-on-this-pc)). By user decision (2026-12-30) the DLL is for testing only,
with a copy the tester supplies: it is not part of the repository, a release
or setup, and FSR 3.1 must work without it.

### FSR 4.1.2 and its lightweight model

What players call FSR 4 "Lite" is AMD's lightweight INT8 model, new in 4.1.2.
**The DLL chooses the model from the GPU, and an application cannot ask for
it.** Supporting FSR 4.1.2 is what supports the lightweight model:

| GPU | Model (AMD's documentation) |
| --- | --- |
| Radeon RX 9000 | Full FP8 |
| Radeon RX 7000 and RX 6000 discrete; Ryzen AI Max 300 and 400 | Full INT8 |
| Ryzen AI 9 300 and 400; Ryzen Z2 Extreme, AI Z2 Extreme and Z2 A | Lightweight INT8 |
| Other GPUs, including NVIDIA and Intel | None; FSR 3.1 is the temporal option |

- AMD's documents disagree on RX 6000 and the integrated GPUs: the 4.1.2
  release notes and timing tables include them, while the "Limitations"
  paragraph still names only RX 7000 and RX 9000. The DLL's own version query
  is the authority at run time.
- AMD gives about 2.4 ms for the lightweight model at 1920x1080 on a Radeon
  890M, and 5.6 ms on the Z2 A. How long this title's frames take on such a
  GPU has not been measured, so whether that is less than the rendering it
  saves is unknown. If it is not, FSR 4 on those devices would be an
  image-quality option, not a speed one. On an RTX 5070 a lower render size
  saves nothing measurable
  ([FINDINGS](./FINDINGS.md#four-render-sizes-in-one-launch-rtx-5070)).
- No development machine here runs the lightweight model. One of the
  project's users has agreed to test it; support cannot be claimed before
  that test.

**Proposed failure policy.** `RECOMP_GPU_UPSCALE` would gain `fsr3`, `fsr4`
and `fsr`. An explicit `fsr3` or `fsr4` that the GPU, driver or DLL cannot
provide stops startup with a readable reason, as other unsupported Vulkan
options do. `fsr` asks for the best available version, FSR 4 where offered
and FSR 3.1 otherwise, and logs which provider and version is active. None of
them falls back silently. Frame generation is out of scope.

## Configuration and defaults

The following describes a fresh launcher configuration with no inherited
overrides to unmanaged settings. Saved launcher choices can differ.
[launcher.py](../tools/launcher.py) is authoritative for the current
setting-to-environment mapping. The options menu in the game has the same
mapping in [menu_values.c](../src/menu/menu_values.c), and a test compares the
two over random settings files.

| Setting | Fresh launcher default | Notes |
| --- | --- | --- |
| Renderer | D3D11 hardware | The launcher and graphical `build.py` runs select D3D11 unless `RECOMP_GPU` explicitly selects `vulkan`, `cpu` or `null`. Vulkan is a supported choice in both launchers and presents its own frames unless `RECOMP_VULKAN_PRESENT=0`; CPU remains the correctness reference, and `null` is a probe. `RECOMP_D3D11_WARP=1` selects the D3D11 software device. |
| Internal resolution | 2160p (`RECOMP_GPU_SCALE=4.5`) | Native, Ultra Quality, Quality, Balanced, Performance, 1440p, 1080p, 720p and 480p guest are available for D3D11 and Vulkan. The first five follow the window and set `RECOMP_GPU_SCALE=native` with a `RECOMP_GPU_SCALE_RATIO`. The CPU renderer remains at guest resolution. The executable without a launcher, and the benchmarks, keep scale 1. |
| Vertex programs / texture decoding | GPU / GPU where supported | CPU fallbacks remain; `RECOMP_GPU_VSH=0` and `RECOMP_GPU_TEX_DECODE=0` are comparison switches. |
| Guest mipmaps / anisotropy | On / off | **Texture filtering** sets `RECOMP_GPU_MIPS=1` (supported supplied chains on D3D11 and Vulkan) and optionally `RECOMP_GPU_ANISO=1` (eligible samplers on D3D11 and Vulkan). The executable without a launcher, and the benchmarks, keep both off. |
| Visibility | Asynchronous | The executable without a launcher stays synchronous; `RECOMP_GPU_ZPASS=sync` is the comparison path. |
| Clean readback elision | Off | `RECOMP_GPU_SKIP_CLEAN_READBACK=1` is an environment-only experiment; dirty and diagnostic frames retain readback. |
| Persistent pixel-shader cache | On | The executable without a launcher leaves it off; `RECOMP_GPU_PSCACHE=0` disables it. |
| Window clip / near plane | Off / HUD-safe | HUD-safe retains non-additive UI and clips zero-depth additive draws. Legacy/inherit and full screen-zero remain comparison modes. Face culling is off unless separately enabled. |
| Depth alias / stencil alias / shared presentation | Off / off / on (automatic at 4K) | Scaled modes reject both alias options and enable shared presentation automatically; at 480p shared presentation is off unless chosen. |
| Window / upscaling / VSync | Windowed / 2x smooth / on | Display size is separate from a fixed internal-resolution preset; native mode follows its 4:3 picture. Upscaling sets the presenter filter and the scaled resolve's upscale together, on both hardware renderers; FSR 1 (sharpness 0.2) is the other choice. See [Upscaling](#upscaling). |

### Vulkan option support

Confirmed 2026-12-14 (F-V1) by startup-only probes in
[vulkan_test.c](../tests/vulkan_test.c), which reach the options check
before the Vulkan loader and so run without a device. Since F-V4
(2026-12-14) both launchers offer Vulkan as a renderer: they
disable the fails-closed and ignored options for it, with the reason shown,
and send them as `0`, so a launcher start never reaches those classes. See
the [settings guide](SETTINGS.md#vulkan-in-the-launchers). Each option the
D3D11 path reads falls into one of four classes:

- **Works:** honoured by the Vulkan backend.
- **Fallback:** accepted and drawn another way, with a log line. Since F-V3
  step 1, only `RECOMP_GPU_UPSCALE=fsr1` without the Vulkan presenter is in
  this class.
- **Fails closed:** `1` stops startup at stage `options` with
  `INVALID_CONFIGURATION`, a readable reason and no fallback; `0` or unset
  is accepted.
- **Ignored:** has no Vulkan meaning; the value is validated, and `1`
  logs one `[GPU-Vulkan] ... is ignored` line.

| Variable | Vulkan class | Behaviour and pinning test |
| --- | --- | --- |
| `RECOMP_GPU_SCALE_STEPS`, `RECOMP_GPU_SCALE_STEP_FLIPS`, `RECOMP_GPU_SCALE_STEP_GATE` | Works; no effect with `RECOMP_VULKAN_PRESENT=0` | Changes the native ratio every few flips while the gate file exists, for measurement. Ratio child fixture; invalid values, and steps without a gate or native scale, fail closed. |
| `RECOMP_GPU_SCALE`, `RECOMP_GPU_OUTPUT`, `RECOMP_GPU_SCALE_RATIO` | Works | Fixed and native scales, and native divided by a ratio; native does not follow the window with `RECOMP_VULKAN_PRESENT=0`. Scaled, native and ratio child fixtures; invalid values fail closed. |
| `RECOMP_GPU_UPSCALE`, `RECOMP_GPU_FSR_SHARPNESS` | Works; Fallback with `RECOMP_VULKAN_PRESENT=0` | The presenter draws scaled native frames with Catmull-Rom or FSR 1, box when reducing (F-V3, 2026-12-14). Without the Vulkan presenter, readback hands guest-sized frames to the framework presenter, and `fsr1` logs that it does not apply. Invalid filters and sharpness fail closed. Filter-choice and WARP comparison fixtures. |
| `RECOMP_PRESENT_FILTER`, `RECOMP_PRESENT_FSR_SHARPNESS` | Works | Vulkan WSI draws `linear`, `point` and `fsr1` (enlarged frames only), as the D3D11 presenter does. An invalid sharpness fails closed here, where the D3D11 presenter logs it and uses 0.2. Pinned by the presenter's production parser and the filter fixtures. |
| `RECOMP_PRESENT_VSYNC` | Works | FIFO, or mailbox/immediate; invalid values fail. |
| `RECOMP_GPU_FRAME_LIMIT` | Works | `refresh` makes the renderer wait at the end of a flip so that the screen shows every frame once, as on D3D11 ([frame_limit.h](../src/gpu/frame_limit.h)). Off by default; invalid values fail closed. `--present-wait` child fixture. |
| `RECOMP_GPU_VSH` | Works | The framework gathers inputs for both backends; constant-writing programs stay on the CPU. Gathered-VSH draw and readback fixtures. |
| `RECOMP_WINDOW_CLIP` | Works | The backend advertises `NV2A_BACKEND_CAP_WINDOW_CLIP`; window-clip fixtures cover base, extended and GPU-VSH draws. |
| `RECOMP_GPU_ZPASS` | Works | `sync` or `async`; any other value fails closed on Vulkan (D3D11 still treats it as `sync`). Async visibility fixture. |
| `RECOMP_GPU_MIPS` | Works | Supplied chains; linear textures and render-target aliases stay at level 0. |
| `RECOMP_GPU_UPSCALE_MIP_BIAS` | Works with `RECOMP_GPU_MIPS=1`; otherwise, and with `RECOMP_VULKAN_PRESENT=0`, inactive | Added to the guest's bias while the picture is enlarged, by the D3D11 rules (2026-12-30). The menus' **Sharper textures** changes it while the game runs. Without either switch, or without a render scale, it logs that it is inactive. Ratio child fixture, including a live window; invalid values fail closed. |
| `RECOMP_GPU_ANISO` | Works with `RECOMP_GPU_MIPS=1`; otherwise inactive | 8x on eligible mipped samplers, with linear mip filtering as on D3D11 (F-V3, 2026-12-14). Startup then requires `samplerAnisotropy`, and a device without it is rejected with that reason. Alone, it logs that it is inactive. Oblique mip-probe fixture; invalid values fail closed. |
| `RECOMP_GPU_TEX_DECODE` | Fails closed | Vulkan decodes textures on the CPU, which unset or `0` describes. |
| `RECOMP_GPU_DEPTH_TEXTURE`, `RECOMP_GPU_STENCIL_ALIAS` | Fails closed | Experimental and D3D11-only. The zoom's blur does not need them ([Depth read as color](#depth-read-as-color)). |
| `RECOMP_VULKAN_PRESENT` | Vulkan only, on by default | `0` hands every frame to the framework's CPU presenter, as a diagnostic. Invalid values fail closed. The fixture presents with the variable unset, and checks that `0` leaves the provider out. |
| `RECOMP_GPU_DRAW_CENSUS` | Vulkan only, off by default | Names a CSV file that records which draws can be found again in the previous frame ([USER_GUIDE](USER_GUIDE.md#counting-draws-that-can-be-matched)). A file that can't be created stops startup. Census child fixture. |
| `RECOMP_VULKAN_FIXED_SHADERS` | Vulkan only, on by default | `0` uses the interpreting shaders, for comparison: pixels then cost 100 times as much or more. Invalid values fail closed. |
| `RECOMP_GPU_PSCACHE` | Ignored | Vulkan compiles no HLSL while the game runs, so there is nothing to cache. There is no `VkPipelineCache` persistence, because the driver keeps its own: 69 pipelines took 7.8 s in the first launch on a Radeon and about 10 ms after that. Each pipeline creation is logged as a `[GPU-Vulkan-PIPELINE]` event with its flip and time (F-V3 step 3). |
| `RECOMP_GPU_DIRECT_PRESENT` | Ignored | `RECOMP_VULKAN_PRESENT` selects Vulkan presentation. |

The successful fixture startup runs with the values a launcher sends for
options that are off or don't apply on Vulkan (`fsr1`, `0` for the
fails-closed options, and `1` for the ignored ones). The startup line now
reports `zpass=`, `texture-decode=cpu` and `anisotropy=` (`off` or `8x`)
alongside the device, mips, presentation and scale.

The launcher starts the tutorial configuration. To compare the renderers
from the command line after building, set `RECOMP_GPU` to `cpu`, `d3d11` or
`vulkan` and run
`python tools\build.py run --experimental-tutorial`; keep all other settings
and the scene controlled. Full setup and options are in the
[user guide](./USER_GUIDE.md#d3d11-vulkan-and-benchmark-diagnostics).

## Diagnostics and validation

- The periodic `[GPU-D3D11]` report includes draws, texture paths and
  unsupported-cache hits, readback time and coherent-copy elisions, visibility
  waits, submitted-work batches/backpressure, alias activity and
  shared-presentation counts. `RECOMP_GPU_TEXLOG=1` logs individual
  texture uploads.
- Vulkan startup reports the selected device, vendor/device IDs, Vulkan and
  driver versions, queue family, DXC pin and validation state. Its periodic
  report counts flips, draws, clears, readbacks, surfaces and pipelines.
  `RECOMP_VULKAN_VALIDATION=1` requires the Khronos validation layer and
  debug-utils extension; any validation error fails the native fixture.
- `RECOMP_GPU_SHADER_DIAG=1` bounds vertex-program preparation reports to 32
  events. `RECOMP_GPU_VSH_VERIFY` caps skip reports at 16; the separate
  `RECOMP_NV2A_WAIT_DIAG=1` reports prolonged event-driven PFB waits at most
  eight times without advancing the handshake. All are off by default.
- `RECOMP_FRAME_STATS` records flip and whole-frame change statistics;
  `RECOMP_GPU_CENSUS` records requested features; `BRUTEFORCE_PROFILE`
  collects samples. [bench.py](../tools/bench.py) can coordinate these with
  scripted tutorial input. Captures and instrumentation can change timing.
- `RECOMP_GPU_FRAME_TIME=<file>` writes, every 100 ms on D3D11 and Vulkan, how
  long the GPU's engines ran for this process, how long its graphics engine
  ran for every other program, how long the renderer waited for it, and the
  render scale the frame was drawn at
  ([gpu_frame_time.h](../src/gpu/gpu_frame_time.h)). It reads Windows'
  per-process counters (`D3DKMTQueryStatistics`), not timestamp queries. The
  renderer submits a frame in pieces, so a pair of timestamps around it also
  spans every gap in which the GPU waited for the CPU. In a probe with such
  gaps, on an RTX 5070, the timestamps spanned 311 ms for 4 ms of work. Under
  continuous load the two agreed to within 5%. The counters add no GPU query
  or wait, cover the presenter's own drawing, and can trail by about a frame.
  The recorded wait is the CPU's at the mandatory readback, queued-work limits
  and visibility reads. It includes waiting behind other programs' work, so
  check that column before using a wait or a frame rate. Reading the counters takes
  about a millisecond on the renderer thread, so a row covers all flips since
  the last one. A new render size always starts a new row.
  `RECOMP_GPU_FRAME_TIME_MS=0` writes one for every flip.
- `RECOMP_GPU_AUDIT=1` records bounded route, primitive, post-clip and
  recent-method diagnostics; format-binding counts are not visibility.
  Movement collection and unexplained black/dark/solid/unchanged intervals
  are inconclusive until separately reviewed; see the
  [benchmark instructions](./USER_GUIDE.md#d3d11-vulkan-and-benchmark-diagnostics).
- Use numbered flip-time captures for image comparisons. Report-time dumps
  can be mid-frame, before HUD and composite. Flips can repeat, and
  whole-frame pixel changes can come from the HUD or fades; neither measure
  automatically establishes distinct visible-world FPS.
- `RECOMP_PRESENTER_CAPTURE` can record and validate Windows GDI or
  CPU-upload D3D11 presenter inputs. It rejects the shared-GPU route and
  does not prove physical scanout or an unobscured window. A guest flip
  capture and a presented frame are different evidence.
- [test_d3d11.py](../tests/test_d3d11.py) covers synthetic renderer parity,
  texture rewrites and failures, P8, clear rectangles, aliases, shaders,
  visibility, scale-two readback, render-to-texture and physical clear/clip
  mapping. It also checks mip layout, sampled filters and clamps, 2D/cube
  rewrites and guarded lower levels on WARP and hardware.
  [test_present.py](../tests/test_present.py) and
  [test_frame_stats.py](../tests/test_frame_stats.py) cover handoff,
  presentation and frame accounting. Fence and pushbuffer fixtures cover
  parts of the guest synchronization contract.

For example, after building and setting the native fixture paths as described
in [development tests](./DEVELOPMENT.md#tests):

```powershell
python -m pytest -q tests\test_d3d11.py tests\test_present.py tests\test_frame_stats.py
```

Without the corresponding `BRUTEFORCE_TEST_*` fixture variables, native
tests are skipped. Set `BRUTEFORCE_TEST_D3D11_HARDWARE=1` for hardware-device
coverage in addition to WARP. Synthetic tests need no game data and do not
replace matched gameplay or original-hardware validation.

## Current limits

- Vulkan now has validation-clean base and CPU-transformed extended draws,
  gathered-input GPU execution of eligible NV2A vertex programs with
  verification readback and non-finite triangle rejection,
  exact 2D/cube texture cache/rewrite tracking, four texture stages, register
  combiners, compatible color render-target aliases, precise visibility and
  supplied mip chains behind `RECOMP_GPU_MIPS=1`, and an integrated retail
  draw/flip/readback capture through the existing CPU presenter. Its native
  path now has a real Win32 Vulkan surface and
  swap chain, bounded source ownership,
  fitted scaling, resize, borderless-fullscreen enter/restore, VSync, CPU
  fallback, fatal surface loss and final composed-image pixels in synthetic
  cross-vendor tests. One retail native run reached visible Basic Controls.
  Two audio-off
  observations skipped the opening movies; a bounded audio-on trace opened
  both Bink files and produced changing CPU-owned native-route frames. It
  still lacks direct raw guest-stream vertex
  fetch. Fixed numeric and native-mode render scaling pass synthetic
  fixtures on both vendors and one validation-clean retail run each, without
  a matched D3D11 comparison at the same scale at that time; recorded frames have been compared
  since ([FINDINGS](FINDINGS.md#2026-12-31-recorded-frames-compared-on-all-three-renderers)). Surfaces may change
  their layout ([rules](#vulkan-surfaces-that-change-layout)). In one matched Basic Controls capture, 134 of
  307,200 pixels
  (0.0436%) exceed 8/255 versus D3D11; mean channel error is 0.374562 and the
  maximum is 29. That closes the first stationary full-pixel-pipeline
  comparison. Component review places all 134 over-8 pixels in exposed
  animated world content around the opaque tutorial panel; three opaque panel
  regions have none and differ by at most six channel levels. The exact cause
  of those subthreshold cross-API numeric differences remains unisolated.
  This is not movement/movie/fade parity, native presentation, stability, or
  a performance gate.
- The previous uninstrumented Vulkan diagnostics isolated gameplay intervals
  around 8.960-11.240 flips/s. A later single legacy-route GPU-VSH diagnostic
  reported 26.391 stationary and 38.862 movement flips/s, and a caller-profiled
  repeat reported 26.683 and 38.503. These observations show that CPU vertex
  interpretation was the immediate Vulkan throughput blocker, but the route
  and frames remain unreviewed and the runs are not alternating A/B/A or
  distinct-world-frame evidence.
- A later Vulkan-only counter run reported 32.558 movement flips/s, rebounding
  from 17.469 in the reduced renderer pair and confirming that neither
  single-run rate is stable performance evidence. Line-order alignment selects
  the 300-flip intervals ending at 8,400, 8,700 and 9,000 as wholly inside
  movement. Their inclusive CPU timings place exact texture snapshots at
  17.59% of wall time, mandatory readback at 13.54%, asynchronous report
  polling at 11.97%, and backend gathered-vertex copies at 0.56%. Report
  completion and fence polling are nested within report paths; submission
  waits can be nested in multiple callers. Detailed timing itself adds
  overhead. The resulting actionability guard now defers only an unsubmitted
  report before its existing flush deadline. Cross-vendor fixtures verify
  that the early poll does not submit or publish and that the aged report
  later completes with its exact ordered value. This is not skipped
  completion or a retail performance claim. Exact texture snapshot elision
  was reviewed and deferred: current checked copies preserve guard-page,
  mapping and allocation-lifetime behavior, while Windows write-watch cannot
  track the aliased file mappings. The default-inactive framework provider
  seam passes lifecycle/concurrency and presenter-capture fixtures. Its
  downstream WSI consumer passes exact-frame native routing, READY-source
  coalescing, forced CPU fallback, resize and explicit shutdown with Vulkan
  validation enabled on NVIDIA and AMD. Integrated retail presentation reaches
  Basic Controls; synthetic fullscreen enter/restore, final composed-image
  readback and fail-stop surface loss also pass on both vendors. Physical
  fullscreen/movie review and real device-loss behavior remain open.
- One native xemu Basic Controls scene is matched: the packed-stencil option
  reduces the large whole-frame brightness difference, while its unsupported
  ownership cases and title-wide behavior keep G4 open. Sun-facing, fade and
  movement equivalence remain open. The attempted scaled extension is
  disabled because it removed the player model in the matched retail spawn
  check despite passing the narrower synthetic fixture. Split-screen
  equivalence is explicitly
  deferred and is not a current G4 gate. The CPU reference has its own known
  stencil gap.
- True widescreen remains an unimplemented, default-off workstream. It needs
  coordinated title projection/culling, ordered 2D classification, selective
  target widening, centred guest readback and aspect-aware presentation;
  changing the framebuffer dimensions alone is not an acceptable mode. The
  current scope is single-view; split-screen widening remains unsupported and
  deferred.
- Guest reads and writes of GPU-owned surfaces, concurrent texture changes,
  generalized fence completion, and general on-demand readback need further
  investigation. A clean surface-guard diagnostic alone is insufficient to
  elide readback for a GPU-dirty surface.
- Device removal is reported and the renderer stops rather than claiming
  outstanding GPU work completed. The separate Windows presenter likewise
  stops on device loss or unrecoverable runtime resize, present or shared
  ownership errors. Initial setup and ordinary shared-open failures retain
  their safe fallback paths. Full device/resource recovery and real-driver
  loss races are not established. Blood Wake's newer recovery worker is prior art, but it does
  not by itself define how Brute Force should settle pending PFB flush,
  semaphore, report, flip, shared-present, and guest-readback work.
- Fixed and native resolution controls and mip sampling have synthetic
  coverage plus one integrated 4.5x movement bring-up. Representative
  gameplay frames were valid, but the run was neither matched nor
  continuously reviewed. A later census found that 45-82% of the world's
  texture bindings declare and request lower mip levels
  ([FINDINGS](FINDINGS.md#mip-census)); whether the levels chosen match the
  console is not established. Performance, VRAM headroom, broader title
  mip/LOD behavior and native 4K display output remain unvalidated. The
  launchers default to 4K by user decision (2026-12-11); the executable and
  benchmarks keep scale 1.
- Neither the title nor any renderer here anti-aliases the picture, except by
  rendering above the output and averaging down. Upscaling is spatial only
  and covers the HUD as well as the scene. FSR 3.1 and FSR 4.1.2 are planned,
  not implemented, and need inputs the renderer does not produce yet; see
  [Upscaling](#upscaling).
- A later Vulkan mip probe took the legacy script's wrong Join Deathmatch
  route and was stopped. It uploaded one supplied six-level format-`0x0E` BC
  chain without a Vulkan validation error, proving integrated title data
  reached the path but not scene correctness, movie playback, image parity or
  performance. The script deliberately sent A presses through the intro
  movies; their absence on screen in that run is not a renderer conclusion.

Keep disc content, generated game code, screenshots, runtime captures and
logs local. Use synthetic fixtures for shareable reproduction. Current
priorities are in [NEXTSTEPS.md](./NEXTSTEPS.md).
