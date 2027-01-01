# Game and asset architecture

This is an evidence-led map of the locally supplied disc, not a complete game
engine or file-format specification. The executable revision is identified in
[retail.json](../fingerprints/retail.json); its hash does not authenticate the
other disc files. Counts and sample sizes below are observations from that
disc, and may differ on other releases. The disc, archives, payloads, and
runtime captures remain local.

For the guest-to-host graphics pipeline, renderer systems and their validation
limits, see [RENDERING.md](./RENDERING.md). This document focuses on the disc,
resources and their organization rather than inferring an original engine
design from the current renderer. Decoded asset-format details, the name
hash, and the Blender-importer plan are in [ASSETFORMATS.md](./ASSETFORMATS.md).

## Disc layout and ownership

The extracted disc has 685 files. The relevant top-level distribution is
`data` (496), `fx` (153), `Mech` (11), `videos` (7), six root files,
`cdxmedia` (6), `media` (4), `Images` (1), and `music` (1).

```text
game\disc\
  default.xbe                    supported Brute Force executable
  data\
    common.tgz, e*.tgz, m*.tgz  shared and named resource bundles
    ml-sounds\<language>\*.tgz  language-named bundles
    sounds\*.xwb
    movies\*.bik, movies-pal\*.bik
  fx\fx.xbe                     Tao Feng Demo v0018
  Mech\Mech.xbe                 MechAssault Demo
  demos.xbe, downloader.xbe, dashupdate.xbe, update.xbe
  cdxmedia\, media\, videos\, Images\, music\
```

The layout and the auxiliary XBE titles are observed. File names suggest
shared, episode/mission-like, language, and movie groupings, but names alone
do not prove level boundaries or runtime ownership. In particular, `.jwad`,
`.dds`, `.xmv`, and most direct `.xpr` samples are under `fx`, while `.mgf`
and `.d1Bank` are under `Mech`; do not treat them as Brute Force's model
formats merely because they are on the same disc. Ownership of every other
top-level resource has not been established.

## Executable and runtime boundaries

The main XBE contains a large `.text` section and separately named `D3D`,
`XPP`, `DSOUND`, `XONLINE`, `XNET`, and `BINK` sections. These show linked
graphics, input, audio, networking, and video-related code, not a complete
map of the game's own classes or proof that those subsystems work in the port.
The recorded static classification contains 26,887 candidate functions,
including 13,771 marked unknown; its labels are heuristic. The game's class
hierarchy, physics, AI, scene graph, and relationships between gameplay
systems have not yet been established.

At a high level, the current host validates and maps `default.xbe`, initializes
the framework's kernel and guest paths, and enters the statically recompiled
guest. The guest opens disc bundles and cached resources; with graphics
enabled, the launcher and `build.py` default to the D3D11 GPU backend. The
CPU rasterizer remains available as the reference path. Explicit
`RECOMP_GPU=vulkan`, or **Renderer** in the launchers and the menu, selects the supported, non-default Vulkan 1.3 backend; it renders to
backend-owned images, reads logical guest pixels back, and shows its own
frames. It consumes CPU-transformed extended batches,
four texture stages, register-combiner state, cube maps and precise visibility
through the existing local extended seam. The same default-off mip switch used
by D3D11 exposes supplied 2D/cube chains through Vulkan. Its exact image cache
and compatible full/self/subregion color-target aliases reach a near-matched
retail Basic Controls capture. Eligible untransformed vertex-program batches
now run as SPIR-V made for each program, with gathered float inputs and an opt-in
compute readback verifier; direct raw guest-stream fetch
and broader state/scene parity remain open. Vulkan color surfaces also retain
a guest shadow: clean CPU/PVIDEO changes survive readback and are uploaded
before later GPU work, while dirty conflicts are reported and preserve the
GPU frame. This restores the visible manual menu route. Two audio-off native
runs did not show the opening Bink movies; a bounded audio-on retry opened the
movie files and produced changing CPU-owned frames, locating that observation
in title/audio bring-up rather than native-source ownership. A retained
`0x80000000` surface still overlaps staged pushbuffer traffic because the
executor does not resolve the color-DMA object base; exact lifetime ownership
remains open. The window can otherwise use D3D11
presentation, including an experimental shared-GPU path that retains guest
readback. USB support is optional. This describes the present recompilation
environment, not the original Xbox's complete engine design. See
[FINDINGS.md](./FINDINGS.md) for observed guest entry points and limitations.

The accepted 2026-11-20 host-renderer direction is Vulkan first with D3D12
as a startup-only fallback. The first explicit Vulkan base milestone is now
implemented, but this remains a planned default architecture rather than an
observation about the game: there is no D3D12 backend or production `auto`
selector, and D3D11 remains the current graphical default. Vulkan consumes
the official base callbacks plus the existing local transformed-batch,
untransformed vertex-program, readback and visibility extensions. The
framework still gathers Vulkan inputs with `fetch_attr`; programs that write
constants retain the CPU interpreter fallback. Future backends will consume the same decoded NV2A
contract, while title addresses and guest structures remain outside generic
framework changes. The CPU rasterizer remains the reference and D3D11 stays
selectable until both replacements pass parity. See the
[renderer migration design](./RENDERING.md#vulkan-first-backend-architecture-and-bring-up-status).

Audio is enabled by default unless `--no-audio` or `RECOMP_AUDIO=0` is
selected. The host initializes xboxrecomp's MCPX APU, installs a full-shutdown
exit hook, and exposes 48 kHz stereo PCM through XAudio2. The framework's VP
frame processing remains responsible for voices and mixbins. In the default
`RECOMP_APU_DSP=fold` mode, the framework uses its stereo all-mixbin
fold-down. The experimental `RECOMP_APU_DSP=xemu` mode instead copies each
frame through GP and EP windows backed by xemu v0.8.139 DSP56300
interpreters; EP FIFO 0 feeds the stereo monitor.

The VP has eight routes per voice. Simple sums even-numbered mixbins to left
and odd-numbered mixbins to right; this preserves paired bins but is not an
emulation of the Xbox EP program. In corrected retail gameplay traces,
Brute Force uses hardware 3D-list voices 25-31 and HRTF submix bins 6-10;
menu effects instead use equal-gain 2D routes in bins 0/1. HRTF turns a
duplicated mono source into two output channels. Upstream #298, which replaced
the former local patch 0035, records that post-filter width so the bin router
selects both HRTF channels rather than copying the left filter result into
every route.

The accurate stage uses a dedicated worker and bounded ring. Persistent
window shadows preserve DSP memory that is outside each changed span. With
the v0.18 framework, heap physical names use RAM-mirror aliases and the DSP
passes those names to the APU resolver without masking them. Low image and
stack names remain unaliased, so cached translation intent chooses RAM versus
the separate contiguous window for those names and for every low name when
`RECOMP_PHYS_RAM_ALIAS=0`; overlapping names remain ambiguous before the DSP
observes an entry. Repeated
real-time overload can switch explicitly to fold-down unless
`RECOMP_APU_DSP_FALLBACK=0` is set; allocation failures use the same reported
fallback rather than silently returning success.
The bounded v0.18 retail acceptance runs used the default fold-down, so the
new external-DSP mirror and image/stack contracts remain synthetic-only.

Shutdown order is part of the architecture: firmware-return and normal window
exits run the additional project hook; the framework stops its frame worker;
the external finalizer wakes and joins the DSP worker; interpreter, shadows,
queues, and cached translations are released; then the WAV monitor and
XAudio2 close. This ordering prevents worker use-after-free and lets bounded
diagnostic WAVs receive a correct RIFF header even though Windows
`ExitProcess` does not run C `atexit` handlers. The default eight
512-sample host buffers and three-quarter refill threshold are a project
policy, not a guest-visible APU change. They retain an 85.3 ms maximum queue
while refilling at 64.0 ms.

The optional [launcher](../tools/launcher.py) stores host-side display and
renderer choices separately from game data, then uses the existing validated
experimental-tutorial launch path. Presentation scaling does not change guest
logical render-target dimensions; scaled D3D11 modes allocate separate
physical dimensions. GPU colour surfaces also retain a packed shadow of their
logical guest pixels. Full GPU colour clears are mirrored into the guest
surface. If title code, including the linked Bink decoder, later changes that
surface, the backend uploads the logical image before the first GPU draw or
at flip, scaling it into the physical target before shared presentation.
Vulkan now applies the same clean-owner rule without scaling; dirty
guest/GPU conflicts preserve and publish the GPU result rather than merging
unknown owners. This is distinct from PVIDEO overlay composition. The opt-in D3D11
combiner-shader cache stores derived bytecode locally, not game resources;
per-flip readback remains mandatory.

The backend-neutral split is limited to proven host policy. Checked surface layouts, immutable texture storage/span calculations,
allocation-stable guest snapshots, texture filter/LOD decoding and the
default-combiner state constructor are now shared by D3D11 and Vulkan; future
candidates include scale math, cross-backend cache identity, more shader
inputs and frame ownership.
Vulkan uses the shared snapshots for its own exact image cache, but Vulkan,
D3D12 and D3D11 rendering devices, resources, cache entries, descriptors,
pipelines, queries and render synchronization remain backend-specific.
Following the upstream contract, the host service continues to own the
window, platform presentation surface, swap chain, final present, input, CPU
snapshots, PVIDEO and frame identity. The backend supplies a
completed same-API image, synchronization and required
guest readback through a separately tested handoff. Vulkan is developed as a
downstream exemplar for incremental `Nv2aBackend` extensions and a possible
later optional upstream backend; no title addresses, asset knowledge or
generated game code enter that implementation. This design does not change
the disc, archive, asset or generated-game-code boundaries described below.

## Packaging and runtime paths

The `data` tree contains 361 `.tgz` files: 56 directly under `data` and 305
under `data\ml-sounds`. The latter are divided evenly among `de`, `en`, `es`,
`fr`, and `it` (61 each). It also has 55 direct `.xwb` files under
`data\sounds` and 80 `.bik` files split evenly between `movies` and
`movies-pal`.

**Verified samples:** `common.tgz`, `e01.tgz`, `m01_a.tgz`,
`splash_screen.tgz`, and representative English and German language bundles
open as gzip-compressed tar archives. This does not prove every `.tgz` on
every disc has the same structure. `common.tgz` has 50 regular files;
`e01.tgz` has 21. The sampled language bundles each contain one `.xwb` member
with a `WBND` prefix. Tar member names include their resource directory, for
example `common/objects-common.xmb` and `e01/objects-e01.ipn`.

A local runtime trace opens `D:\data\common.tgz`, creates matching members
under `Z:\common\...` on `\Device\Harddisk0\Partition5`, and later opens
`schemas`, `objects`, and `textures` members there. This is evidence of a
disc-bundle-to-cache workflow for that run, not proof that every resource
follows it or that a file open means successful decoding. `Z:` is a guest
path, not a path an importer should hardcode on the host. Save and cache
isolation is described in
[USER_GUIDE.md](./USER_GUIDE.md#isolated-controller-diagnostic).

## Resource families inside the game bundles

The table distinguishes observed names and signatures from unverified roles.
Examples are tar member paths, not files that this project distributes.
[ASSETFORMATS.md](./ASSETFORMATS.md) has the full 56-bundle inventory and
the decoded structure behind each row.

| Resource | Observation | Remaining uncertainty |
| --- | --- | --- |
| `.xmb` | All 759 nonempty `.xmb` members begin with `BXML`. Names include `objects`, `levels`, `materials`, `textures`, `animations`, and character/game configuration. Names are stored as 32-bit case-insensitive CRC-style hashes. The format, including its LZSS-compressed token stream and schema-typed values, is decoded: all 759 decode exactly against the BXSD schemas. | Many names are still unresolved hashes, and field meanings must be established against their payloads; see [ASSETFORMATS.md](./ASSETFORMATS.md#layer-3-bxml-descriptors-xmb). |
| `.xsb` | The seven `common/schemas/*.xsb` members begin with `BXSD` and use the same name hashes as BXML. In contrast, disc files `cdxmedia\cdx.xsb` and `media\Sound.xsb` begin with `SDBK`. | The extension identifies at least two different content families here. Do not feed the `BXSD` schema-named files to a sound-bank parser solely because of their suffix. The BXSD grammar is decoded and all seven schemas parse exactly; `SDBK` is not decoded. |
| `.ipn`, `.ivd` | `objects-<bundle>.xmb` names both files, and its recovered vocabulary includes `mesh`, `geoset`, `vertex-type`, `vertex-buffer` and `index-buffer`. The start of `objects-tutorial.ivd` reads as triangle-strip-like 16-bit indices. | Which file holds vertices or indices, element types, strides, offsets, topology, and compression are unverified. |
| `.tex`, `.xmb` | `textures-<bundle>.xmb` names its `textures-<bundle>.tex` and has `format`, `width`, `height`, `offset` and `size` names. The `.tex` file has no header signature. | Format codes, dimensions, mipmaps, and any Xbox swizzle or tiling are unknown. Do not assume the `.tex` payload is DDS. |
| `.chnl`, `.xmb` | `animations-<bundle>.xmb` names its `animations-<bundle>.chnl` and has `channel`, `num-frames`, `frame-type`, `compressed`, `offset` and `size` names. | Animation channels, skeleton representation, timing, and transforms are unverified. |
| `.mem`, `.xmb` | `sounds-<bundle>.mem` accompanies `sounds-<bundle>.xmb`. | Their relationship and audio encodings are unverified; names alone are not a decoder specification. |
| `.gscr` | The sampled `e01` and `m01_a` bundles contain script-named files that start with ASCII text. | Full encoding, grammar, and runtime semantics have not been established. |
| `.xbx` | `common/camp-save-image.xbx` begins with `XPR0`; sampled direct `.xpr` files under `fx` and `cdxmedia` share that prefix. | The individual resource layouts and texture encodings have not been decoded. |
| `.xwb`, `.bik` | Sampled direct `.xwb` files and language-bundle members start with `WBND`; sampled `.bik` files start with `BIKi`. The XBE also has `BINK`-named sections. | These signatures are consistent with Xbox wave banks and Bink video, respectively, but their variants and successful host decoding are not verified. |

Empty members are valid evidence too: `splash_screen.tgz` contains empty
`animations-splash_screen.xmb`, `animations-splash_screen.chnl`, and
`objects-splash_screen.xmb`, `.ipn`, and `.ivd` members. Importers must not
assume every named resource has a header or payload.

### Geometry-related sample sizes

These byte counts make it possible to recognize the same sampled members
without copying their contents. They do not establish which member holds
vertices or indices.

| Archive | `objects-*.xmb` | `objects-*.ipn` | `objects-*.ivd` |
| --- | ---: | ---: | ---: |
| `common.tgz` | 67,427 | 144,604 | 1,947,256 |
| `e01.tgz` | 108,767 | 3,758,724 | 5,363,076 |
| `m01_a.tgz` | 152,849 | 1,238,244 | 3,743,668 |

## Reproduce the archive inventory

After extracting an owned disc with the project's
[build workflow](./USER_GUIDE.md#manual-setup), run this
from the project root.
It reads archive metadata without extracting or writing members:

```powershell
@'
from collections import Counter
from pathlib import Path
import tarfile

data = Path(r"game\disc\data")
for name in ("common.tgz", "e01.tgz", "m01_a.tgz", "splash_screen.tgz"):
    with tarfile.open(data / name, "r:gz") as archive:
        files = [member for member in archive if member.isfile()]
        extensions = Counter(Path(member.name).suffix.lower() or "<none>" for member in files)
        print(name, len(files), dict(extensions))
'@ | python -
```

Use the local runtime diagnostic described in the
[user guide](./USER_GUIDE.md#build-and-run) to reproduce the `D:` and `Z:`
observations. Its logs and any read-byte traces can contain game-derived data
and should stay local.

## Future Blender importer

The importer investigation, its evidence, and its milestones are now
maintained in [ASSETFORMATS.md](./ASSETFORMATS.md). As of 2026-11-23, the
bundle layer, the name hash, and the complete BXML and BXSD formats are
verified across the local disc, and `tools\assets.py` decodes every
descriptor to a typed tree. Every geometry, texture and animation payload
layout remains open. No Blender importer or validated mesh, material,
texture, or animation decoder exists in this project yet.
