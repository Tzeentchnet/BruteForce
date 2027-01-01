# Upstream contribution candidates

This is a worklist and status record for both filed and prospective upstream
work. The local framework changes are reproducible through
[toolkit.py](../tools/toolkit.py); they have not all been prepared or
validated as independent upstream contributions. Recheck the current upstream
tree and open work before filing, and use synthetic reproducers rather than
game data or generated game code.

The current guest-to-host graphics pipeline and backend ownership boundaries
are described in [RENDERING.md](./RENDERING.md).

The goal is that the next project built on xboxrecomp does not rediscover
these problems. Every framework change this project makes, and every
framework-level cause found while diagnosing Brute Force, gets an entry here,
even if the local fix is title-specific or not yet written.

## Entry format

Each candidate states:

- **Problem:** what goes wrong in the framework, independent of Brute Force.
- **Evidence:** how it was observed, separating observation from hypothesis.
  Name the generation or run for title evidence, but keep logs local.
- **Change:** the local patch or planned change, and whether it is generic or
  depends on title-specific knowledge.
- **Tests:** synthetic fixtures that would accompany a PR, and what they do
  not cover.
- **Overlap:** open or merged upstream PRs and other projects' prior art, with
  the date checked.
- **Before filing:** remaining work.
- **Status:** one of *planned*, *local patch*, *prepared*, *filed* (with PR
  number), *merged*, or *dropped* (with reason).

Credit prior art. Where a candidate adapts another project's work (for
example, Blood Wake's carried toolkit patches), name the source. Check
whether its authors are already upstreaming it before preparing a separate
PR.

## Current state (2026-12-31)

Checked read-only on 2026-12-31 through pull request #521 and issue #380. The
earlier rechecks are at the [end of this document](#earlier-rechecks).

- **Base:** upstream `main` and the latest release are still v0.19.0
  (`e71693bb38`, 2026-12-07), the current pin. There is nothing to rebase onto.
- **Pull requests:** 502, of which 345 are merged, 124 open and 33 closed
  without a merge. 47 of the open ones are new since the 2026-12-22 recheck
  (#474 to #521; #520 is closed).
- **Issues:** 8 open and 11 closed; see [Issues](#issues).
- **The two pull requests selected then,** #405 and #406, are open and their
  heads are unchanged. #491, #481 and #482 were selected on 2027-01-01
  ([list](#selected-upstream-pull-requests)).
- **This project's open threads:** nobody has answered the comments on
  [#306](https://github.com/sp00nznet/xboxrecomp/issues/306) (2026-12-22) or
  [#411](https://github.com/sp00nznet/xboxrecomp/pull/411) (2026-12-11).
  [#400](https://github.com/sp00nznet/xboxrecomp/pull/400) has no code change
  since the reply of 2026-12-22. None of this project's work is open as a pull
  request.
- Nothing was posted upstream for this recheck.

**Merge probe.** Each open head was merged alone onto the pinned tree
`a577987c4cd7eaf9403b10b5b1bb4fb6ab2197ca` in a scratch clone. 85 of 124 merge
without a conflict, and 83 of those also merge together. The other two are
#407, which conflicts with another audio change in a test, and #488, which
changes the same line as #480. This is a text check only: nothing was built or
run. The 39 with conflicts are #184, #209, #222, #231, #266, #346, #399, #400,
#403, #410-#412, #433, #439, #442, #443, #449, #451-#453, #455, #460, #461,
#463, #469-#474, #477, #484, #489, #492, #512-#515 and #517.

### What the recheck changed in this worklist

| Entry | Finding | Consequence |
| --- | --- | --- |
| J2 | Open #494 corrects both software-interrupt exports, and 36 others. | Do not file; it was second in the queue. |
| Item 23, patch 0019 | Merged #365 fixed the per-draw lookup. Open #488 removes the last two costs of this kind. | Nothing left to file. |
| Item 21 | Open #477 reads the surface back before a report-time dump. | It fixes black or old pictures, but not the unfinished frame that item 21 describes. |
| Item 34 | Open #445 gives the Windows audio frame thread the highest normal priority, as retired patch 0033 did. | Do not file; measure #445 if audio work resumes. |
| Item 41, J5 | Patches 0037 and 0046 are retired; merged #371 and #365 replace them. | Closed. |
| J4 | Merged #341 paces single voice-processor frames. | Closed. |
| Items 44, 51 | Items 72 and 63 hold the patches that came of them. | Closed in favor of those items. |
| Items 33, 53, 62, 71 | The tracking branch #184 now has added exit hooks, a language setting, an FSR 1 window filter and an options menu of its own. None is in a topic pull request. | Coordinate there before filing. |
| MSVC stall | Open #429 finds a stalled chunk during the build and rebuilds it without optimization. | It works around the same stall; the cause is still unreported. |
| Item 60 | Checked for the first time: nothing prints the writer. | Still open to file. |
| Item 65 | Open #209 keeps `GetTickCount()` as the count's start. | It does not cover the item. |

### Pull requests to consider selecting

Selecting any of these is the user's decision. None was built or run here.

| Pull request | Why it could matter to Brute Force | What is not known |
| --- | --- | --- |
| [#488](https://github.com/sp00nznet/xboxrecomp/pull/488) | The executor prints a line every 200 draws, and each one is a separate write on the renderer's thread. In a Direct3D 11 benchmark run of 2026-12-31 that was 42,654 of the log's 47,534 lines. It also stops looking up `RECOMP_APU_TRACE` at every trapped audio access. Merges cleanly. | The cost here. Its author measured 18% of the executor's thread and 4.5% of the title's in another game. #480 reports that it costs next to nothing when the log is an ordinary file. |
| [#461](https://github.com/sp00nznet/xboxrecomp/pull/461) | The stencil test on the CPU renderer, which could give the M01_b stencil hypothesis a reference. | Conflicts in `nv2a_pb_exec.c`. Needs a check of format `0x41`. |
| [#497](https://github.com/sp00nznet/xboxrecomp/pull/497) | `RtlUnwind` skips the cleanup handlers on every thread but the first. The title imports it. Merges cleanly. | No symptom is recorded. |
| [#494](https://github.com/sp00nznet/xboxrecomp/pull/494) | Corrects how many bytes 38 exports take off the stack. The title imports two of them, `IoStartPacket` and `IoStartNextPacket`. Merges cleanly. | Whether the title ever calls them. |

Checked against this title and not needed now:

- **#484** makes freed contiguous memory reusable. The title frees such memory,
  but in the three newest benchmark runs the window stayed near 40.7 of 64 MB
  after start and no request was refused. Long sessions were not checked.
- **#493** reloads a sound program that DirectSound 5849 checks. This title
  links DirectSound 5233, and the value that the check compares with is not in
  its code.
- **#495 and #496** change exports that the title does not import.
- **#500 and #503** translate instructions that are not among the title's 11
  untranslated ones (`aas`, `cli`, `sti`, `salc`).
- **#501, #502, #504 and #521** change the translator or the disassembler. Only
  a regeneration shows whether they change this title's code; that was not done.

### Watch at the next rebase

- **#511** (`RECOMP_RASTER_SPANS=1`) makes the CPU renderer 3 to 12 times faster
  by its author's figures, and merges cleanly. Its separate pixel loop writes
  depth while the depth test is off and has its own edge rule. While it is on,
  it would therefore undo patches 0068 and 0071 (read in the code, not run).
- **#513** (`RECOMP_GPU_REST=1`) lets the idle GPU thread sleep, as item 16
  plans. While that thread sleeps, it answers a PFB flush at the title's store.
  Show that no staged or segmented work can be pending then before using it with
  patches 0008 and 0045.
- **#514** repaints only when the picture changed. It conflicts with patches
  0062 and 0066 in `fb_present.c`, where a changed overlay must count as a new
  picture.
- **#517** and patch 0050 change the same settings code. **#492** overlaps the
  sound hooks of 0030, 0031 and 0067. **#515** and **#484** change the block
  tables that 0041 and 0064 extend.
- **#425** starts the USB model when memory is set up, and `src/main.c` starts
  it again later. Patch 0006 lets a second start succeed; test it.
- **#440** swaps the bumpers, and **#473** makes `RECOMP_USB=0` mean off; both
  need the decisions recorded in the
  [2026-12-22 recheck](#2026-12-22-recheck-no-rebase-target-400-now-covers-the-pfb-flush).
- **#400:** re-cut 0036 on it once it is released, as decided there.

### Issues

| Issue | State | Relevance |
| --- | --- | --- |
| [#306](https://github.com/sp00nznet/xboxrecomp/issues/306) Back-end contract | Open; this project's. The newest comment is this project's of 2026-12-22. | Q1 (a separate table for untransformed batches) decides when item 66 can be filed. Q2 (presentation) bears on items 50, 62 and 71. |
| [#380](https://github.com/sp00nznet/xboxrecomp/issues/380) How often surfaces are read back | Open; no maintainer answer. | Decides items 15, 36 and 76. This project's readback times on #306 probably include waiting for the display; correcting them needs a new measurement and approval ([2026-12-02 recheck](#2026-12-02-recheck-no-rebase-target)). |
| [#312](https://github.com/sp00nznet/xboxrecomp/issues/312) Which host hooks belong upstream | Open; no comments. | The place to ask about items 50 and 71. |
| [#358](https://github.com/sp00nznet/xboxrecomp/issues/358) An SDL_GPU back end | Open; no comments. | The same question as #306 from another title. An answer there would also bear on offering a Vulkan back end (item 50). |
| [#127](https://github.com/sp00nznet/xboxrecomp/issues/127) Black stalls before its first frame | Open; title bring-up. | None. |
| [#240](https://github.com/sp00nznet/xboxrecomp/issues/240) Burnout 3 stops drawing on `main` | Open; the newest comment traces it to an audio address that the title pins. | None; this title pins no such address. |
| [#225](https://github.com/sp00nznet/xboxrecomp/issues/225) Input and audio latency, [#12](https://github.com/sp00nznet/xboxrecomp/issues/12) Half-Life 2 | Open; questions. | None. |
| [#301](https://github.com/sp00nznet/xboxrecomp/issues/301) `XC_VIDEO` layout | Closed 2026-11-06; this project's. | Fixed in v0.17.0 (item 38). |
| [#259](https://github.com/sp00nznet/xboxrecomp/issues/259) Crackling with four buffers | Closed 2026-12-07. A later comment names another cause, which #493 removes. | Items 34 and 35. |
| [#318](https://github.com/sp00nznet/xboxrecomp/issues/318) 32-bit `div` at every width | Closed 2026-12-07 with #348. | In the pinned release. |

## Filing queue and patch disposition

### Bounded acknowledgement, idle waiting and guarded PUT segments

- **Problem:** a PFB event wait lacked a total deadline; an NV2A worker
  busy-polls when idle; sampling only the latest PUT can collapse publication
  boundaries and place a later segment on the wrong side of a flip hold.
  Complete interception is not guaranteed by a small static list of guest
  functions. The initial segment implementation also treated every queued
  segment as a reason to hold PFB busy. That deadlocks when the executor is
  synchronously waiting for a PGRAPH software-trap acknowledgement: the
  guest cannot leave its PFB poll to service the interrupt.
- **Evidence:** earlier Brute Force profiles and the dated PFB smoke are
  recorded in item 17 below; neither establishes a new speedup. In the
  supported `20261111-002138-a9dbc18a` generated code, the device setup writes
  a physical-zero bootstrap JUMP before calling KickOff. The two observed PUT
  stores occur in `sub_00371FA0` and `sub_00372050`; the former also stores
  to a shadow RAM register, not always the USER aperture. This is static
  evidence, not proof that every runtime write is covered. On current
  generation `20261111-084222-7bdb6e56`, one all-three attempt waited on
  PGRAPH trap `0x02FFC283` with PFB still busy and fail-stopped after the
  30-second bounded wait. One segment-only attempt reproduced the cycle as a
  60-second stall after flip 12,611. Neither attempt was retried.
- **Change:** patch 0045 bounds real PFB acknowledgement waits, implements
  independent default-off `RECOMP_NV2A_IDLE_WAIT=1`, and adds default-off
  `RECOMP_NV2A_SEGMENTS=1`. The latter requires the staged executor, IRQs,
  producer integration and a Windows read-only USER view with writable host
  alias. A bounded FIFO preserves PUT order, GET advances only after each
  completed walk, and pending work/flip holds normally defer PFB
  acknowledgement. If a PGRAPH trap is pending, PFB may acknowledge so the
  guest can leave its poll and run the ISR; GET, the queue, segment completion
  and PGRAPH interrupt state remain unchanged. Untracked guest writes, resets,
  invalid PUTs and timeouts abort. A generic function-scoped 32-bit MOV-store
  callback is opt-in at generation time; Brute Force addresses and callbacks
  stay in `src/recomp_manual.c`. Enabled diagnostics report bounded
  caller-attributed counters. The guard intentionally refuses unmodeled USER
  writes rather than claiming support.
- **Tests:** 7 PFB, 6 idle and 9 segmented native fixture cases passed; the
  latter covers guarded aliases, untracked writes/reset, bootstrap JUMP,
  queue backpressure/timeout, split packets, control flow and held-flip
  dispatch using synthetic executor markers. The ordering case proves that
  the trap exception releases PFB without advancing GET or consuming the
  queued segment. Three translator tests, including compiled generated
  stores, and 64 title fence/pushbuffer/interrupt/PGRAPH cases passed,
  including the store-hook and PFB-attribution cases. One no-retry
  segment-only and one no-retry all-three retail smoke then reached reviewed
  tutorial movement with no queue wait, overflow or prolonged PFB wait.
  Those two attempts do not prove presentation parity or performance.
- **Overlap:** the existing #184/open-and-merged comparison was last checked
  2026-11-03 for PFB and 2026-11-10 for the broader snapshot. Blood Wake's
  idle and event concepts are prior art; no code was copied. This task did
  not contact upstream, so overlap must be rechecked before a submission.
- **Before filing:** independently split the generic pieces, test the full
  worker/guard integration and another title, exercise unsupported hosts,
  review native/CPU matching and, if the deferred campaign is resumed,
  alternating title measurements; then check current upstream with approval
  before any upstream interaction.
- **Status:** local patch, default off; fixed-tree retail bring-up passed once
  for segment-only and all-three. The 24-run reviewed A/B/A campaign is
  deferred, so this evidence is not a performance submission basis. No
  upstream submission or contact.

### Submission queue

These are the strongest remaining fixes that no open pull request covers
(checked 2026-12-31 through #521). No upstream action should be taken without
approval. Three former entries are gone: merged #371 and #365 replace patches
0037 and 0019's upstream half, and open #494 corrects the software-interrupt
exports (J2).

| Priority | Candidate | Current evidence | Next action |
| --- | --- | --- | --- |
| 1 | Reject immediate-derived entries that consume incoming arithmetic flags | Current `_pass_imm_ref_targets` can accept a `jcc` immediately after its producer because it calls the callback-body probe without the entry-frame guard. Merged #42 rejects weak immediates inside decoded instructions but does not cover this instruction-boundary case. JSRF-PC's eight-case fixture passed locally; no open PR adds the check (code search, 2026-12-31). | Credit and extend #42 rather than presenting an unrelated discovery. Port the focused cases, add more legal/illegal entry shapes, run all disassembler tests, regenerate Brute Force both ways, and report every function-boundary delta before filing. |
| 2 | Firmware-exit half of [0032](../patches/xboxrecomp/0032-run-hooks-before-firmware-exit.patch) | Current `HalReturnToFirmware` and `HalInitiateShutdown` call `ExitProcess` without running the already-merged primary exit hook. No open topic PR changes them (2026-12-31); #184's branch has added exit hooks of its own. The full local patch passes its registry fixture but also adds an independent multi-hook API. | Extract the two call-site changes from the registry API and add a child-process or mocked-exit test that proves the existing hook runs before process termination. Review the multi-hook registry separately. |
| 3 | [0013: software texture-sampling fast paths](../patches/xboxrecomp/0013-optimize-texture-sampling.patch) | Open #452 makes the same DXT path faster in another way, and #511 replaces the whole pixel loop behind a switch. The Release fixture checks edge and random coordinates plus one million DXT cache-index cases. | Compare it with #452 first; one may replace the other. Then extract it from the local stack, include the fixture and report an isolated software-rasterizer benchmark. |

0007 is no longer in the immediate queue. Its local fixture passes retail,
devkit, extended and retained modes, but it exercises internal heap/contiguous
helpers rather than the exported kernel allocation APIs. Replacing host-memory
statistics remains a valid framework goal; the accounting model must cover or
deliberately exclude every exported allocator before it is proposed.

### Potential upstream issues

No new issue should be filed without approval. The issues were checked again on
2026-12-31: none of the 8 open ones reports these topics, apart from #306 and
#380 where the table says so.

| Readiness | Candidate | Why an issue rather than a PR | Status or next action |
| --- | --- | --- | --- |
| Resolved | Item 38, `XC_VIDEO` layout and policy | v0.17.0 corrects the high-word encoding identified by retail XAPI wrappers and independent EEPROM documentation. The compatibility default and configuration surface were separate policy decisions. | [#301](https://github.com/sp00nznet/xboxrecomp/issues/301) closed on 2026-11-06. Merged #320, included in v0.18, adds exact-value widescreen and 480p opt-ins while preserving the 4:3 480i/60 default. |
| Direction recorded | Renderer backend ownership and contract | Items 12, 15, 24-28, 31, 36, 39 and 40 intersect one versioning, capability, ownership, failure, synchronization and presentation boundary. Separate issues would fragment that decision. | [#306](https://github.com/sp00nznet/xboxrecomp/issues/306) keeps `Nv2aBackend`, grows it in small synthetic-test PRs, keeps full renderers downstream for now, and keeps presentation host-owned. Merged #319, included in v0.18, is the first fake-backend fixture. The 2026-12-02 comment posted readback data, the 0048 provider and the next-PR order; next, after the maintainer answers Q1, is a shared version/size/capability header PR. The 2026-12-07 #346 review leaves Q1 open and asks for stages 1-3 and combiner state to be coordinated with this project; both pieces are prepared as local branches (item 66); see the [2026-12-22 recheck](#2026-12-22-recheck-no-rebase-target-400-now-covers-the-pfb-flush). Add requirements or reproducers there only with approval. |
| Ready with approval | Item 6a, `MmQueryStatistics` uses host free memory | Current `main` caps host `ullAvailPhys` to half of the Xbox's fixed 64 MiB total, so a modern host normally reports 8,192 available pages regardless of guest allocations. The defect is concrete, but the correct accounting must cover image, stack, heap, contiguous, extended and exported allocator paths and devkit memory. No exact issue or PR exists (code search of the open PRs, 2026-12-31); #261/#269/#286 concern physical-page identity rather than this API contract. | File a requirements-first issue with the current-code reproducer and local fixture limitations. Keep patch 0007 out of the issue as a proposed solution until exported allocators and reset/concurrency are covered. |
| Coordinate in #306 | Item 36, CPU writes to GPU-owned colour surfaces | The failure and project workaround are concrete, but a generic ownership/write-notification contract crosses #184's renderer work and #285's readback seam. | Distill the existing CPU-write/GPU-overlay fixture into a backend-neutral reproducer, then add its required ordering cases to #306 with approval. |
| Coordinate in #306 | Item 39, aspect-aware output sizing | #184 carries title-facing aspect and Hor+ heuristics, but not the presenter's requested-picture-size contract. A standalone issue would split the same API discussion. | With approval, ask in #306 whether the backend should request a ratio or validated dimensions; file separately only if maintainers request it. |
| Planned | MSVC 19.50+ SSA-optimizer stall on a generated CRT body | **Problem:** recompiled code for the XDK CRT long-double formatter (`$I10_OUTPUT`, Brute Force `sub_002F2240`, 631 bytes of x86) makes MSVC 19.52 (Visual Studio 2026) run one core for more than 25 minutes at /O2 without finishing; the same chunk built in seconds with 19.44. **Evidence:** generation `20261217-225001-1f714fe4` (European executable): that function alone stalls, the other 249 functions of its chunk compile in under a second each, and `/d2SSAOptimizer-` builds the whole chunk in about 5 seconds. Other titles that link the same CRT probably hit it. **Change:** title-side CMake `BRUTEFORCE_SSA_STALL_FUNCTIONS` turns that optimizer off only for the generated file that defines a listed function, on MSVC 19.50+. A generic fix would let the recompiler mark per-function or per-file compiler options. **Tests:** none synthetic yet; a reproducer must be written without game code. **Overlap:** checked 2026-12-31. Open [#429](https://github.com/sp00nznet/xboxrecomp/pull/429) (`tools.build_watch`) stops a chunk that compiles for too long and rebuilds it without optimization; its author sees such chunks in most titles. That works around the stall without naming a cause, and keeps the chunk slow. | Write a game-free reproducer, check upstream and Microsoft Developer Community reports, then ask for approval before filing. |
| Hold | Item 40, ordered application metadata | Blood Wake supplies useful prior art, but Brute Force has no implementation and the NOP registration/collision contract is unresolved. | Ask the prior authors whether they intend to upstream it, then prove ordering on every walker path before opening a design issue. |

### Complete local-patch disposition

The overlap was refreshed on 2026-12-31 against the changed code of all 124
open pull requests and the #184 branch. "Clean" means that the patch applies
alone to v0.19.0 with `git apply --check`, tested the same day; it does not mean
that it builds or passes its tests there. No upstream changes or communications
were made.

| Patch or range | Applies alone to v0.19.0 | Upstream overlap and disposition |
| --- | --- | --- |
| 0001 | Retired | Merged as #297 and included in v0.17.0. It intentionally does not solve in-range ordinal-shaped data at the lookbehind boundary. |
| 0002 | Clean | Merged #309 treats `WBINVD` as a cache no-op. The local patch deliberately retains a stronger C11 sequentially consistent fence, preserves flags, and now enables C11 atomics in every direct MSVC differential harness. Hold for a documented cross-host memory/device-ordering contract; the fence remains a partial model. |
| 0003 | Clean | Coordinate with #184's executor/backend work. Add a real cross-thread executor test and define reset/release behavior before filing. |
| 0004 | Clean | Non-overlapping small diagnostic candidate, behind the stronger queue above. Correct its comment, port the real-bridge test and coordinate environment documentation with #251. |
| 0005 | Retired | Merged as #300 and included in v0.17.0. Merged #285 is related ordering work, not a duplicate. |
| 0006 | Clean | Merged #252 supplies Linux x86-64 MMIO/OHCI decoding but is not a lifecycle duplicate. The v0.17 rebase preserves that decoder. Split API migration from title-side guards and add cross-platform lifecycle tests. |
| 0007 | Clean | The framework defect is ready for a requirements issue, but the patch is not ready for a PR: merged #158 provides allocation substrate while the fixture and implementation omit exported system/contiguous allocation paths. Replace the accounting model, then reconcile #261/#269/#286 alias ownership. |
| 0008 | Clean; monolithic | Do not submit as one patch. Split staged walking, PGRAPH trap delivery, event shadows and IRQ/timer changes, then coordinate with #209, #222, #231 and #184. On v0.19 the segment walk follows #368/#369 and the trap is exclusive with #377's, which the tutorial now uses by default; retire the local trap if retail runs under #377 hold. |
| 0009-0010 | Stack-dependent | Fold tests and any demonstrated union/strip corrections into #222; #249 is also relevant to strip winding. Do not file competing clipping/culling implementations. |
| 0011 | Stack-dependent | No exact PR found. Keep experimental until original-hardware depth/viewport behavior is established. |
| 0012 | Clean | #258 establishes the upstream SIMD-helper and cross-architecture pattern but does not vectorize this combiner path. Open #451 makes the combiners cheaper and #511 replaces the pixel loop; compare first. Benchmark and add compiler/architecture coverage. |
| 0013 | Stack-dependent | Open #452 speeds up the same DXT path; compare them first. #231 and #253 are complementary. Extract the arithmetic fast paths, include the existing million-case fixture and benchmark them as a focused PR. |
| 0014-0015 | Stack-dependent | Open #453 and #475 add timing and slow-frame counts to the `[GPU]` report, but no distinct-frame count or census. Decide runtime versus tooling ownership, port standalone tests and quantify disabled-path cost before filing. |
| 0016-0018 | Stack-dependent | Backend-seam, vertex-program and visibility work belongs in coordination with #184, #272 and #285. Amend one agreed interface rather than opening a parallel backend series. |
| 0019 | Stack-dependent | Merged #365 caches `RECOMP_PB_EXEC_VERBOSE` in `exec_verbose()`; only the 0008-dependent `RECOMP_PB_TRACE_CALLS` half remains. Open #488 and #480 move the `draw #N` line behind the same switch. Nothing is left to file. |
| 0020-0022 | Stack-dependent | Texture metadata, window-clip state and depth-clear callbacks overlap the #184 interface and #222 state model. Contribute tests or fields to those designs instead of filing the local extension unchanged. |
| 0023 | Clean | Merged #156 partially overlaps capture suppression. Reconcile the capture UX, port the fixture and coordinate documentation with #251 before proposing another switch. |
| 0024 | Clean | Shared presentation is part of the broader #184/#285 ownership contract. Split the generic presenter seam from the project backend before further review. |
| 0025-0027 | Stack-dependent | Audit and capture tooling has no exact duplicate, but it crosses #184 and merged #285 executor/presenter seams. Merged #319 supplies a reusable backend contract fixture; 0027 adds the local trap and tagged-present callbacks to that shared fixture. Extract standalone framework behavior and coordinate before proposing it. |
| 0028 | Stack-dependent | Separate arbitrary source dimensions from Brute Force output policy; coordinate the generic contract with #184 and #285. |
| 0029 | Stack-dependent | Brute Force blend heuristic, not established NV2A behavior. Keep local; do not submit as a generic fix. |
| 0030-0031 | 0030 clean; 0031 stack-dependent | Merged #286 supplies mirror-alias names; the external DSP preserves them and only uses last-translation inference without an alias. Separate generic hook/lifecycle APIs and the ambiguous fallback from GPL project code before filing. Open #492 and #412 change the same mix-down. |
| 0032 | Clean | Split the existing-hook firmware call sites from the independent registry. Prepare and test the small call-site fix first; keep startup registration, concurrency and repeated-exit policy with the registry proposal. #184's branch has its own added hooks. |
| 0033-0034 | 0033 retired; 0034 clean | Merged #341 changes frame pacing and merged #344 changes the Windows default to six buffers. Brute Force selects eight buffers and a three-quarter low-water mark. Measure v0.18 and compare fixed priority with MMCSS before restoring 0033. Open #445 raises the frame thread's priority as 0033 did. |
| 0035 | Retired | Merged as #298 and included in v0.17.0. Coordinate any equivalent xemu correction separately. |
| 0036 | Clean | Event-driven waiting retains the real PFB acknowledgement and does not skip synchronization. Keep the synthetic five-case fixture and build any generic wait on open #400. On v0.19 #377's trap-wait PFB clear also goes through the acknowledgement. |
| 0037 | Retired | Identical to #371, merged in v0.19.0; dropped in the v0.19 rebase. |
| 0038 | Stack-dependent | Presenter device-loss handling belongs with the lifecycle and failure contract in #306; see item 45. |
| 0039 | Stack-dependent | Foreground-only display-awake policy is independent and default off; see item 42 before proposing it. |
| 0040 | Stack-dependent | Bounded P8 palette metadata extends the renderer seam; coordinate with open #411, #184 and item 24. |
| 0041, 0043 | Stack-dependent | Checked snapshots and allocation identities retain merged #268/#330/#337 heap ordering, splitting and reprotection; combined lifetime fixtures cover their interaction. See item 46. Open #515, #483 and #484 change the same block tables. |
| 0042 | Stack-dependent | Bounded verification and stalled-work diagnostics cross executor and wait interfaces. Merged #332's clear/present test and the local diagnostic test are both registered; see item 47. |
| 0044 | Stack-dependent | Extends 0025's default-off audit and fixes stale frame-trace context; coordinate with #184 and extract the generic fixtures before proposing it. See item 28. |
| 0045 | Stack-dependent | Bounded acknowledgement, idle waiting and guarded PUT segments overlap merged #97's GET/segment ordering, closed #219's wrapped reads, merged #247's wait diagnostics and #306's backend contract. The retail PGRAPH/PFB deadlock proves that queued-work acknowledgement and synchronous trap delivery must be designed together. Keep the switches independent and default off; coordinate the executor contract before proposing any part. On v0.19 the PFB release and the segments requirement accept #377's trap as well as 0008's. |
| 0046 | Retired | Merged #365's default-on method runs replace it; the audit decline and word limit moved to 0025 and 0008. |
| 0047 | Clean | The zero-delay backoff; item 49. No open PR covers it. |
| 0048 | Stack-dependent | The registered presentation provider; item 50 and Q2 on #306. |
| 0049 | Clean | Detaches the APU before shutdown; item 52. Open #415 fixes a different exit race. |
| 0050, 0054 | 0050 clean; 0054 stack-dependent | The console language and a comment; items 53 and 56. Conflicts with open #517. #184's branch has its own language setting. |
| 0051 | Clean | Symbolic-link queries; item 54. Open #487 and #495 are adjacent. |
| 0052 | Local only | Adapts v0.19 fixtures to the stack's sources and stubs and carries the former 0046 walk-fixture changes; not an upstream candidate. Since 2026-12-12 it also stubs v0.19's `xbox_Nv2aPgraphRaise`/`WaitAck` (#377) in `tests/presenter_capture/executor_capture_test.c` (patch 0027's fixture), which had not linked since the rebase. Fold the stubs into 0027 if it is prepared for filing. |
| 0053 | Clean | CPU clear rectangle; item 55. Offer the depth half to open #222. |
| 0055 | Stack-dependent | Controller remapping; item 57. Settle open #440's bumper swap first; #439 changes the same file. |
| 0056-0058 | 0056 clean on #406; others stack-dependent | Mouse aim; items 58, 59 and 61. Follow-ups to #406. |
| 0059 | Stack-dependent | The presenter's FSR 1; item 62. #184's branch has another FSR 1 filter. |
| 0060 | Stack-dependent | The DPI-aware window; item 63. No open PR covers it. |
| 0061 | Clean | Null handles in a wait-any; item 64. Conflicts with open #433 in `kernel_sync.c`. |
| 0062 | Stack-dependent | Keeps a scaled frame until the next one; item 15. Fold into 0024, 0028 and 0048. |
| 0063 | Clean | Logs the host error of a failed read or write; item 68. Open #465 and #507 touch neighbouring lines. |
| 0064 | Stack-dependent | The allocation counter; item 69. Belongs with item 46. |
| 0065 | Stack-dependent | `DMA_GET` during the staged walk; item 70. Fold into 0008. |
| 0066 | Stack-dependent | The window overlay and live options; item 71. Ask in #312. |
| 0067 | Clean | Reopens a lost audio device; item 72. No open PR covers it. |
| 0068 | Stack-dependent | No depth writes without the test; item 73. Open #511 would undo it in its own pixel loop. |
| 0069 | Clean | A depth clear without a colour surface; item 75. No open PR covers it. |
| 0070 | Stack-dependent | Records and replays frames; item 77. |
| 0071 | Stack-dependent | The top-left fill rule; item 78. Open #511 would undo it in its own pixel loop. |
| 0072-0074 | Stack-dependent | The flush wait's limit, comparison and selection; item 17. Re-cut with 0036 on #400. |

### Already filed from this project's account

These are existing upstream contributions and must not be duplicated by a new
local proposal.

| PR | Purpose | Status checked 2026-12-31 | Follow-up |
| --- | --- | --- | --- |
| [#283](https://github.com/sp00nznet/xboxrecomp/pull/283) | Build the MMX integer test on ARM64 and report skips. | Merged in v0.17.0 | No local selection remains. |
| [#284](https://github.com/sp00nznet/xboxrecomp/pull/284) | Define scalar `PMADDWD` wraparound. | Merged in v0.17.0 | No local selection remains. |
| [#285](https://github.com/sp00nznet/xboxrecomp/pull/285) | Allow backend readback before frame snapshots. | Merged in v0.17.0 | Coordinate items 12 and 15 with the merged seam rather than opening a competing hook. |
| [#297](https://github.com/sp00nznet/xboxrecomp/pull/297) | Validate extra-thunk lookbehind ordinals before rewriting them. | Merged in v0.17.0 | Local patch 0001 was removed. |
| [#298](https://github.com/sp00nznet/xboxrecomp/pull/298) | Preserve both HRTF output channels for a mono source. | Merged in v0.17.0 | Local patch 0035 was removed; coordinate an equivalent xemu correction separately. |
| [#299](https://github.com/sp00nznet/xboxrecomp/pull/299) | Describe generated `RECOMP_UNIMPL` runtime calls accurately. | Merged in v0.17.0 | No local patch was needed. |
| [#300](https://github.com/sp00nznet/xboxrecomp/pull/300) | Synchronize Windows framebuffer publication and snapshots. | Merged in v0.17.0 | Local patch 0005 was removed. |

## Selected upstream pull requests

[toolkit.py](../tools/toolkit.py) cherry-picks these open pull requests onto
the v0.19.0 base before the local patches. Each is used as filed; this
project has not commented on or amended it. On 2026-12-31 #405 and #406 were
still open with the pinned heads and no review, and both merge cleanly with
`main`. With #491, #481 and #482 the local patches apply unchanged; the tree is
`5598184f1f96fa08afd850168165501c7bc57621`, and it differs from the one
before only in `apu_vp.c`, `apu_state.h` and the `apu_vp` test.

| PR | Purpose | Pinned commit | Status when selected |
| --- | --- | --- | --- |
| [#405](https://github.com/sp00nznet/xboxrecomp/pull/405) (moff3tt) | Keyboard rebinding: `RECOMP_KEY_<CONTROL>`, port layouts, a walk key, round diagonals; the Win32 window ignores `SC_KEYMENU` while the keyboard is a pad. | `1b44320ed6456d0e8229522f8663c38a14a89663` | Open, mergeable, one commit on v0.19.0. Selected 2026-12-12 for the launchers' Controls tab. Its `input_keyboard` checks and the frozen `input_keyboard_map` resolver pass on the combined tree. Patch 0039's `fb_present.c` hunk had its context refreshed to apply after it (same added lines). A retail smoke with `RECOMP_KEY_TRACE=1` printed the launcher's bindings, including a key moved off its default control. |
| [#406](https://github.com/sp00nznet/xboxrecomp/pull/406) (moff3tt) | Mouse-and-keyboard layer (`mkb_input.c`): a held mouse button stays pressed; `RECOMP_MKB_KEYS=0` (aim only, keys left to #405); `RECOMP_MKB_LOOK_HOLD`; `RECOMP_MKB_SMOOTH=<ms>`; `RECOMP_MKB_TRACE`; the `tests/input_mkb` fixture. | `35bf8ba77ab7112f2dfea51ddf48c6100b08c598`, `6e1d8898ce2c79f2e4d9b8ec884b35cf3cccf5ce`, `a0ae84c1c2802587ac1eeaceda4defe18891d7f6` | Open, mergeable, three commits on v0.19.0. Selected 2026-12-12 for the launchers' mouse aim, which first set `RECOMP_MKB=1`, `_KEYS=0`, `_FULL` and `_SMOOTH`, and now sets `RECOMP_MKB=1`, `_KEYS=0`, `_LOOK=direct` (patch 0058), `_SENS` and `_INVERT_Y`. Its `input_mkb` fixture (21 checks; 32 with 0058) passes on the combined tree. Patch 0055's environment-variable table hunk had its context refreshed to #406's `RECOMP_MKB` row (same added line). Why smoothing matters here: the USB pad report, and so the layer's drain, runs on every 4 ms OHCI tick, while the title reads its pad once per world frame, so without a window it sees only the last tick's movement; the retail trace showed about 12 counts drained per poll from 30 counts per 10 ms. A retail run with the launcher's defaults turned the camera steadily right for rightward movement and held it still after ([FINDINGS](FINDINGS.md#2026-12-12-mouse-aim-turns-the-camera)). Patch 0056 (item 58) fixes where it holds the pointer, patch 0057 (item 59) makes the pointer actually hidden, and patch 0058 (item 61) hands the movement to the title's look hook instead of the stick. |
| [#491](https://github.com/sp00nznet/xboxrecomp/pull/491) (BearddOddity) | A 3D voice's first two routes take the left ear and the next two the right one. | `676a1171ae7b7a0e274c5225141a897915e8154f` | Selected 2027-01-01, with the next two. Open, one commit on v0.19.0. The title programs the routes front left, back left, front right, back right, so both front speakers had the left ear ([FINDINGS](FINDINGS.md#2027-01-01-every-positioned-sound-comes-out-in-the-middle)). |
| [#481](https://github.com/sp00nznet/xboxrecomp/pull/481) (dimitris-lagos) | The direction filters' bytes are a sign bit and a magnitude. | `58a15594859f5b3a3f4c5316438c0178dc970f46` | Selected 2027-01-01. Open, one commit on v0.19.0. The title's own filters have this form. #491 needs it. |
| [#482](https://github.com/sp00nznet/xboxrecomp/pull/482) (dimitris-lagos) | The voice's low-pass filter keeps its level below the cutoff. | `cd36004a9560aa857efeff024533a5b05d0b5295` | Selected 2027-01-01. Open, one commit on v0.19.0. Whether the title's sounds use the filter was not checked. |

## Previously selected, now in the base

These are existing upstream pull requests, not new proposals. Their commits
were applied separately on v0.17.0, whose 43-patch tree was
`3e3ae3600802d2bf4446d86fc546322d60849047`. Releases since v0.18.0 contain
them, so they are no longer selected.

| PR | Purpose | Pinned commit(s) | Status checked 2026-11-20 |
| --- | --- | --- | --- |
| [#314](https://github.com/sp00nznet/xboxrecomp/pull/314) | Keep carry live for FCMOV conditions that consume it. | `f4e42bece1bfa7cafabc5112b0d59790634a0f63` | Merged in v0.18.0; no separate cherry-pick. Six FCMOV and three WBINVD lifter cases passed on v0.18. |
| [#319](https://github.com/sp00nznet/xboxrecomp/pull/319) | Add a reusable test-only NV2A backend contract fixture. | `7aba7bcb73b439671848e32829b2ca1953108ed2`, `fc95701c1a1994991e06c41d56fdeb234d708930` | Merged in v0.18.0; no separate cherry-pick. All six backend cases passed, including #332's clear/present case. |
| [#320](https://github.com/sp00nznet/xboxrecomp/pull/320) | Add exact-value widescreen and 480p EEPROM opt-ins. | `cf5a4db8272945d256d472ff46278470552113ae` | Merged in v0.18.0; no separate cherry-pick. All five EEPROM cases passed on v0.18. |

The former selected PRs #262, #264, #277, #278 and #280 merged into v0.17.0
and are no longer cherry-picked separately.

Reviewed changes intentionally not selected:

| PR | Decision |
| --- | --- |
| [#315](https://github.com/sp00nznet/xboxrecomp/pull/315) | Rejected from the pin. The 32-bit MSVC differential run found 2,643 mismatches in 24,192 vectors, concentrated in signed 16-bit `IDIV`. Its merge was reverted before v0.18.0 because the native 16-bit test failed, so the release does not contain it. |
| [#313](https://github.com/sp00nznet/xboxrecomp/pull/313) | Test portability only. It is included in v0.18.0 but is not a reason to cherry-pick onto the current Windows integration. |
| [#316](https://github.com/sp00nznet/xboxrecomp/pull/316), [#317](https://github.com/sp00nznet/xboxrecomp/pull/317) | POSIX and cross-host path corrections are included in v0.18.0. They come with the base upgrade rather than as standalone selections. |
| [#321](https://github.com/sp00nznet/xboxrecomp/pull/321) | Utility-drive cluster sizing is included in v0.18.0. Brute Force has no observed need, but carrying the plain correctness fix with the release is preferable to a speculative standalone cherry-pick. |

These statuses can change. They do not imply that any candidate below has been
filed or accepted.

## Local patches to evaluate

1. **Bound the kernel thunk lookbehind scan.**
   Merged [#297](https://github.com/sp00nznet/xboxrecomp/pull/297) rejects
   zero and out-of-range ordinals rather than rewriting arbitrary high-bit-set
   data. Its synthetic kernel-bridge regression covers valid and invalid
   candidates. The contribution remains intentionally scoped to ordinal
   validation: in-range ordinary data can still look like an import, and this
   change does not claim to solve that separate boundary problem.
   *Status:* merged in v0.17.0; local patch 0001 was removed.

2. **Model `WBINVD` ordering for the lifted guest.**
   [0002-model-wbinvd.patch](../patches/xboxrecomp/0002-model-wbinvd.patch)
   emits a C11 sequentially consistent fence and keeps EFLAGS tracking intact.
   Its lifter tests check emission, a subsequent conditional branch, and that
   `INVD` remains unimplemented. This is a partial model: guest caches are not
   modeled, and a C11 fence alone is not proof of all device, DMA,
   non-temporal-store, or host memory-ordering semantics. Before filing,
   establish the intended contract across supported compilers and hosts and
   cover their build requirements. The patch now enables `/std:c11` and
   `/experimental:c11atomics` in the shared direct-MSVC harness helper; the
   complete tools suite exercises those consumers. Merged #309 added a
   framework `WBINVD` no-op, but that does not provide the ordering retained
   by this stronger local model.

3. **Synchronize publication of the GPU semaphore target.**
   [0003-synchronize-semaphore-target.patch](../patches/xboxrecomp/0003-synchronize-semaphore-target.patch)
   makes the target address atomic on Windows and other supported compiler
   paths. The title-specific hook and its
   [fixture](../tests/test_fence.py) validate registration and reject a changed
   target, but the fixture substitutes the setter and does **not** stress the
   real executor's cross-thread publication. Add an executor-level concurrency
   test and evaluate pending releases and device-reset behavior before
   proposing this as a general fix.

4. **Make successful-read byte tracing opt-in.**
   [0004-gate-read-tracing.patch](../patches/xboxrecomp/0004-gate-read-tracing.patch)
   suppresses successful-read logs unless `RECOMP_READ_TRACE` is set, while
   still logging failed reads. The real-bridge
   [fixture](../tests/test_read_trace.py) checks quiet successes, explicitly
   traced bytes, and default failure diagnostics. Explicit tracing can also
   print guest bytes on failures; update the patch's misleading comment before
   filing and describe the logging/privacy implications.

5. **Protect Windows framebuffer snapshots against reuse.**
   Merged [#300](https://github.com/sp00nznet/xboxrecomp/pull/300) locks both
   publication and copying: two flips can otherwise reuse a buffer while the
   window thread is reading it. The
   [native fixture](../tests/present_test.c) tests format conversion,
   reader/writer exclusion, and concurrent whole-frame snapshots; a later
   local capture also matched a completed flip in the checked text region. The
   local Release fixture passed again on 2026-10-31. The upstream branch's
   Windows CTest covers the initial state, 32-bit and RGB565 conversion,
   pinned/running gates, 2x AA sampling, deterministic exclusion and
   concurrent whole-frame consistency; it passed 1/1 in Release. #285 is a
   separate ordering hook for backend readback before a snapshot; it does not
   protect either of these two CPU presentation buffers.

   A one-thread x64 Release synthetic check on an AMD Ryzen 7 9800X3D ran the
   same 640x480x32 publication and snapshot workload for 300 iterations in
   each of three alternating baseline/locked pairs. Baseline operations took
   0.035446, 0.035630 and 0.037276 ms; locked operations took 0.035480,
   0.035403 and 0.036693 ms. The overlapping ranges show no measurable
   uncontended regression. This is not a contention test, game-generation
   measurement or world-frame rate.

   The change merged in v0.17.0 and local patch 0005 was removed. The limited
   local capture remains supporting evidence rather than proof of general
   rendering correctness.

6. **Give the experimental OHCI controller a safe lifecycle.**
   [0006-harden-usb-lifecycle.patch](../patches/xboxrecomp/0006-harden-usb-lifecycle.patch)
   reports initialization failures, rolls back MMIO protection, retains and
   joins the worker, retires the IRQ callback under the strict gate, and
   reports failed shutdown. [test_usb.py](../tests/test_usb.py) covers
   enumeration, rollback, late startup, and shutdown failure paths using the
   Windows native fixture; the patch also updates the upstream POSIX fixture.
   The API change and the requirement to stop guest threads before unmapping
   need explicit caller migration, cross-platform tests, and lifecycle review.
   Merged [#252](https://github.com/sp00nznet/xboxrecomp/pull/252) supplies
   the Linux x86-64 MMIO/OHCI decoder retained by the v0.17 rebase, but it is
   not a lifecycle duplicate. Do not generalize this project's title-specific
   XPP instruction guard into a USB lifecycle fix.

6a. **Report guest memory pressure rather than host memory pressure.**
    *Problem:* `MmQueryStatistics` derives the available Xbox pages from host
    physical memory, so its result does not reflect the title's 64 MB or
    128 MB guest allocation space. The bridge also translated a null output
    pointer before the kernel implementation could reject it.
    *Evidence:* two retail x87 entries needed the corrected result during
    tutorial-resource bring-up. This establishes title dependence on the
    value, not that the current accounting exactly models every Xbox
    allocator. An independent loader for the same executable reports
    (2026-12-15 review) that the game sizes its big-block heap from this
    value, and that with 12,000 available pages mission E01's object data
    did not load and the mission crashed later; about 13,623 pages worked
    ([FINDINGS](FINDINGS.md#other-findings-from-the-review)). Upstream
    `main`'s 8,192 pages would be below that. Not reproduced here. With
    this patch, one retail boot on 2026-12-15 reported 13,444 available
    pages at the heap-sizing call, a 36,384,768-byte heap
    ([FINDINGS](FINDINGS.md#2026-12-15-big-block-heap-size-at-boot)).
    E01 itself has not been loaded.
    *Change:*
    [0007-account-guest-memory.patch](../patches/xboxrecomp/0007-account-guest-memory.patch)
    conservatively counts the image, declared initial stack commitment,
    scratch reservation, heap-page union, contiguous allocations and extended
    virtual-memory commitments, then reports the remainder of configured
    guest RAM. It also preserves null-pointer validation.
    *Tests:* the [memory-statistics fixture](../tests/memory_stats_test.c) and
    [Python wrapper](../tests/test_memory_stats.py) cover retail, devkit,
    extended-map and retained-memory configurations; all four Release modes
    passed again on 2026-10-31. The fixture allocates through the internal
    heap, contiguous and extended-VMA helpers. It does not call the exported
    `MmAllocateSystemMemory` or `MmAllocateContiguousMemory[Ex]` APIs, whose
    current host allocation paths are not counted by this patch. It also does
    not establish allocator fragmentation, every alias combination, or
    concurrent reset/reinitialization behavior.
    *Overlap:* checked 2026-10-31. Merged #158 supplies the reclaim and
    extended-VMA allocation substrate but leaves `MmQueryStatistics` tied to
    host RAM. Merged #261 and #286 and closed #269 address
    physical-page naming and alias ownership but do not implement guest
    memory statistics.
    *Before filing:* first replace the incomplete accounting model so every
    exported allocator is covered or explicitly out of scope. Then port the
    fixture upstream, reconcile the result with those alias changes, add
    reset/concurrency cases and validate a second title without treating the
    conservative estimate as hardware proof.
    *Status:* local patch; applies independently to current `main`; not
    prepared or filed.

6b. **Split staged pushbuffer walking from PGRAPH software-trap delivery.**
    *Problem:* the default walker does not preserve all JUMP/CALL/RETURN
    control flow needed by the observed stream, while a nonzero subchannel-0
    NOP can require an ordered PGRAPH software-method interrupt and guest
    acknowledgement. Advancing GET or clearing the flush early would violate
    the guest-visible protocol.
    *Evidence:* the staged path uses PFIFO
    `CACHE1_DMA_SUBROUTINE` as authoritative call state, stops invalid streams
    with diagnostics, and holds the GPU until the registered guest handler
    acknowledges a trap. The observed retail vector, miniport and event
    relationship is title evidence; the framework mechanism is generic.
    *Change:*
    [0008-experimental-pgraph-and-staged-walker.patch](../patches/xboxrecomp/0008-experimental-pgraph-and-staged-walker.patch)
    currently bundles an opt-in staged walker, PGRAPH trap delivery,
    event-shadow lifecycle and supporting IRQ/timer changes. The exact event
    registration remains in title code.
    *Tests:* [test_pushbuffer.py](../tests/test_pushbuffer.py) covers
    control flow and invalid streams; [test_pgraph.py](../tests/test_pgraph.py)
    and [test_fence.py](../tests/test_fence.py) cover masking, trap ordering,
    event registration, acknowledgement and failure paths. Cross-platform
    scheduling and broader hardware trap semantics remain unverified.
    *Overlap:* checked 2026-10-31. #209 changes timer/interrupt behavior,
    #222 changes PGRAPH state, #231 pipelines the walker/rasterizer boundary,
    and #184 indexes the pending backend series.
    *Before filing:* do not propose the monolith. Extract independently
    reviewable walker and trap/event changes, preserve the flush, semaphore
    and flip handshakes, then rebase each onto the accepted upstream pieces.
    *Status:* local opt-in framework experiment; applies as a monolith to
    current `main`; not prepared or filed.

7. **Experiment with NV2A window clipping.**
   [0009-experimental-window-clipping.patch](../patches/xboxrecomp/0009-experimental-window-clipping.patch)
   adds opt-in software-rasterizer clipping with eight propagated rectangles,
   inclusive/exclusive modes, and anti-aliasing scaling. The
   [native fixture](../tests/window_clip_test.c) exercises rectangle boundaries,
   mode switching, depth writes, and both software draw paths. Initialization
   before both axes are programmed is an unverified compatibility choice.
   Patch 0009 alone rejects hardware backends; patch 0021 later permits
   backends that explicitly advertise clip support.
   Compare with more hardware tests and real game captures before proposing it
   upstream or enabling it by default. **Overlap:**
   [#222](https://github.com/sp00nznet/xboxrecomp/pull/222) (open, checked
   2026-10-31) records the eight rectangles but folds only slot 0 into a
   scissor and passes multi-rectangle unions unclipped. It also models the
   clear rectangle. Reconcile with #222 rather than filing a competing
   implementation. This patch's union handling and fixture may be the useful
   contribution.

8. **Experiment with software face culling.**
   [0010-experimental-face-culling.patch](../patches/xboxrecomp/0010-experimental-face-culling.patch)
   adds independent opt-in culling and corrects triangle-strip winding while
   culling is active. The [native fixture](../tests/window_clip_test.c) covers
   both raster paths, face modes, winding, strips, fans, quads, near-plane
   clipping, depth ordering, and interaction with window clipping. The
   implementation waits for both face settings because their reset state has
   not been established. The original patch rejected registered draw
   backends; the later extended interface supports D3D11, while draw backends
   without that interface are still rejected.
   Verify winding, reset state, and title output against original hardware
   before proposing it upstream or enabling it by default. **Overlap:**
   [#222](https://github.com/sp00nznet/xboxrecomp/pull/222) also adds face
   culling, from projected winding, with an unwritten front face treated as
   counterclockwise (the GL reset). It differs from this patch's choice to
   wait until both settings are programmed. Compare the two reset assumptions
   and the strip-winding handling, and contribute fixtures or corrections to
   #222 instead of a duplicate. [#249](https://github.com/sp00nznet/xboxrecomp/pull/249)
   (strip winding) is related.

9. **Experiment with programmable screen-zero near clipping.**
   [0011-experimental-program-near-plane.patch](../patches/xboxrecomp/0011-experimental-program-near-plane.patch)
   adds an opt-in screen-space `z = 0` near plane for programmable vertices;
   the legacy `c[59].z` plane remains the default and fixed-function behavior
   is unchanged. The [native fixture](../tests/window_clip_test.c) covers
   depth and eye-plane clipping, triangle strips, depth writes, anti-aliasing,
   window clipping, face culling, and configuration guards. The hypothesis
   is informed by [xemu's programmable output conversion](https://github.com/xemu-project/xemu/blob/dc10b4cea96e403d30c17ed53551fdaf023bc17f/hw/xbox/nv2a/pgraph/glsl/vsh-prog.c):
   with its positive format-dependent zeta maximum, its normalized output clips
   at screen `z = 0`. Its behavior has not been verified against original hardware,
   all depth-range modes, or all shaders. Do not propose it as an established
   hardware fix or enable it by default without those checks.
   A synthetic hardware-D3D11 fixture now checks that zero-depth HUD-like and
   glow-like quads can disappear together under the legacy plane and remain
   visible under the experiment, including positive- and negative-depth
   controls on GPU and CPU-transformed vertex paths. It does not establish
   the cause of the user's live-window observation. Patch 0044 prevents
   stale CPU-transformed vertices in GPU-program traces and labels GPU
   triangle counts as pre-clip submissions with visibility unknown; it does
   not measure GPU post-clip output.
   [0029-hud-safe-near-plane.patch](../patches/xboxrecomp/0029-hud-safe-near-plane.patch)
   adds a project-specific third mode after the user confirmed that the
   HUD-visible 1440p state bloomed: non-additive and conventional
   alpha-blended programmable draws use screen zero, while additive draws
   with destination factor `ONE` use at least a small positive near plane.
   CPU and WARP D3D11 fixtures retain HUD-like geometry, reject zero-depth
   additive glow, and retain positive-depth additive geometry. This heuristic
   is suitable for local title validation, not a generic hardware behavior
   claim; do not fold it into the upstream screen-zero experiment without
   matched original-hardware evidence.

10. **Vectorize software combiner color unpacking.**
    [0012-vectorize-color-unpack.patch](../patches/xboxrecomp/0012-vectorize-color-unpack.patch)
    evaluates the four existing divisions together on SSE2 hosts and retains
    the scalar implementation elsewhere. The
    [native fixture](../tests/color_unpack_test.c) compares against the
    scalar expression, including all channel values, unaligned output, and
    SSE rounding modes. Before proposing upstream, repeat validation on
    additional compilers and supported non-x86 hosts.
    *Overlap (2026-12-31):* open [#451](https://github.com/sp00nznet/xboxrecomp/pull/451) makes the combiners cheaper in
    `nv2a_combiner.c`, and open [#511](https://github.com/sp00nznet/xboxrecomp/pull/511) replaces the pixel loop behind a
    switch. Compare with both first.

11. **Avoid redundant work in software texture sampling.**
    [0013-optimize-texture-sampling.patch](../patches/xboxrecomp/0013-optimize-texture-sampling.patch)
    fast-paths in-range texture coordinates and uses shifts for the current
    8- and 16-byte DXT cache indices while retaining the division fallback
    for other block sizes. The [math fixture](../tests/texture_math_test.c)
    checks wrap, mirror, clamp, edge coordinates, and cache-slot equivalence;
    the [raster fixture](../tests/window_clip_test.c) checks DXT1/3/5 decoding
    and blocks rewritten at the same address. The Release math fixture passed
    again on 2026-10-31.
    *Overlap:* checked 2026-12-31. Open [#452](https://github.com/sp00nznet/xboxrecomp/pull/452) works on the same DXT path
    in `nv2a_pb_exec.c`: it avoids decoding and wrapping again for each tap.
    Open [#511](https://github.com/sp00nznet/xboxrecomp/pull/511) replaces the whole pixel loop behind a switch. #231 pipelines
    raster work and #253 changes texture filtering.
    *Before filing:* compare it with #452, which may make it unnecessary. Then
    extract the patch from the local walker-dependent stack, move the math
    fixture into upstream CTest and report an isolated software rasterizer
    benchmark.
    *Status:* strong preparation candidate; local patch, not yet prepared or
    filed.

## Performance and GPU back-end candidates

These come from the [performance plan](./PERFPLAN.md), the recorded Blood
Wake adaptation baseline at
[`e631edd`](https://github.com/minimalice92/bloodwake-recomp/tree/e631edddfe56d22344e9f696923aeb6d78a9e7ba),
and the v0.3.3 source review at
[`6292340`](https://github.com/minimalice92/bloodwake-recomp/tree/6292340705d9b863351a45ba160174a346a81688).
Both Blood Wake revisions pin the older xboxrecomp v0.16.0 base
(`f0f8a461`), and carry many changes as patched toolkit files under
`src/toolkit_patches/`. Unless an item says otherwise, its status is
*planned*: no local patch exists yet.

The overlap of every item here and above was checked again on 2026-12-31: the
changed code of all 124 open pull requests was searched for each item's
functions, registers and switches, and the matches were read. Items whose
overlap changed say so; the others keep the date of their last focused search.
Merged pull requests and the unrelated parts of open ones were not read line by
line. Adapted Blood Wake code is listed in
[THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md); no code from `6292340`
has been adapted. Before preparing any of these, ask its authors whether they
are upstreaming the same parts.

The common problem is that the framework's GPU path is built around the CPU
rasterizer. Every title that needs playable frame rates currently writes its
own GPU back end, an extended interface for it, and its own pacing fixes.

12. **Extend the back-end interface to the full pixel pipeline.**
    *Problem:* `nv2a_backend.h` passes texture stage 0, the diffuse colour,
    and one coordinate set; its own comment says combiner state and stages
    1–3 are not passed. A hardware back end cannot reproduce what the CPU
    rasterizer draws for any title that uses register combiners. Two further
    gaps surfaced while bringing up the Brute Force back end:
    - **Visibility tests read zero with any registered back end.** The
      executor answers `GET_REPORT` with pixel counts that only the CPU
      rasterizer accumulates. With a back end the count stays 0, and a title
      that culls by D3D's visibility tests draws nothing behind them.
    - **A back end that renders on the GPU has to put the frame into guest
      memory before the presenter, frame dumps and frame statistics read
      it,** which happens before `flip()`.
    *Evidence:* Brute Force's CPU profile includes `nv2a_rc_eval` and
    `nv2a_rc_unpack` (FINDINGS), and the census shows combiners in every
    draw. Blood Wake had to add `bw_backend_ext.h` for the same reason. With
    the first D3D11 back end and no visibility support, the tutorial's world
    frames carried about 8,000 program vertices instead of about 130,000,
    and only the HUD and the clear colour were visible (local run
    `trial-d3d11-1`, generation `20261029-175500-dfadbdd9`). With the counts
    answered from occlusion queries, the world is submitted and drawn.
    *Change:*
    [0016-extended-render-backend.patch](../patches/xboxrecomp/0016-extended-render-backend.patch),
    adapted from Blood Wake's `bw_backend_ext.h` and carried executor, adds
    `nv2a_backend_ext.h`. For transformed batches it passes, per vertex,
    both colours, the fog factor after the fog unit and four coordinate sets.
    Per batch it passes the four stages, the stage program, the combiner
    registers, the fog colour, the clip-plane mode and the near plane. It
    also adds:
    - `readback(color_va)`: called at a flip before the frame is presented,
      dumped or hashed; it returns whether guest memory now holds the frame;
    - `zpass(op)` and `zpass_count()`: bracket visibility counting and answer
      `GET_REPORT`; without them the executor warns once that tests read 0;
    - `nv2a_backend_clear_rect()` and `nv2a_backend_reg()`: the clear
      rectangle and the register mirror.

    With an extended back end registered, the face-culling and
    programmable near-plane experiments no longer abort, because the executor
    applies both before CPU-transformed triangles reach the back end. Window
    clipping was initially software-only; patch 0021 later passes its state
    to capable GPU backends. Generic; no title knowledge.
    *Tests:* the [frame-stats fixture](../tests/frame_stats_test.c) checks
    that a transformed batch reaches the extended draw with surface position,
    1/w, colours, fog, combiners and near clipping, that the readback hook
    gets the presented surface before the frame is hashed, and that both
    experiments are accepted. The [D3D11 fixture](../tests/d3d11_test.c)
    checks a visibility test's count (1,296 pixels for a 36×36 quad) on the
    CPU path and on the GPU path. Later D3D11 fixtures also cover GPU clear
    rectangles and query suspension around internal clear draws. Occlusion
    counts while an anti-aliased surface is bound remain uncovered.
    *Overlap:* [#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
    indexes a D3D11 and Metal pushbuffer back-end series awaiting maintainer
    direction. [#285](https://github.com/sp00nznet/xboxrecomp/pull/285)
    (this project's account, merged in v0.17.0) adds
    `nv2a_backend_register_with_present_sync(backend, void (*)(void))`, a
    pre-snapshot callback without the presented address or a result.
    `readback` here does the same job and additionally tells the frame
    statistics whether the frame is in guest memory. Extend #285's callback
    (pass the address, return a result) rather than proposing a second hook.
    *Before filing:* agree on one interface with #184 and #285; version the
    structure; test the visibility path on the CPU rasterizer and on a
    fake back end without the optional entries.
    *Status:* local patch.

13. **Hand vertex-program batches to the back end untransformed.**
    *Problem:* vertex programs run per vertex in `nv2a_vsh_interp.c` on the
    NV2A thread, which D3D's KickOff and fence waits depend on.
    *Evidence:* in the stationary tutorial profile, `nv2a_vsh_run` was 34% of
    the NV2A thread's samples (28% while moving); the census found every
    tutorial draw on the vertex-program path and no program writing
    constants (FINDINGS). Blood Wake reports that the interpreter was 42% of
    its NV2A thread before this change.
    *Change:*
    [0017-gpu-vertex-programs.patch](../patches/xboxrecomp/0017-gpu-vertex-programs.patch),
    adapted from Blood Wake's carried executor. The interpreter exposes the
    program from its start slot to FINAL, a constant-file generation counter
    and the constant-write switch. The executor offers each program batch to
    an optional `draw_vsh` before transforming it, passing:
    - the program and the constants with their generation;
    - each vertex stream's span over the batch's index range as the title's
      bytes with a conversion descriptor where `fetch_attr` has an exact GPU
      twin, otherwise the gathered floats;
    - a triangle list, with strip triangles in one winding for culling, and
      whether to cull as the CPU path would.

    A back end returns 0 to have the CPU transform the batch, for example
    while its shader compiles. Programs that write constants always stay on
    the CPU. `RECOMP_GPU_VSH=0` disables the hand-off,
    `RECOMP_GPU_VSH_RAW=0` always gathers, and `RECOMP_GPU_VSH_VERIFY=<n>`
    reads back every n-th GPU batch's vertices (through the optional
    `vsh_readback`) and compares them with the interpreter. Generic.
    *Tests:* the [D3D11 fixture](../tests/d3d11_test.c) draws a scene with a
    vertex program (`mov` of a float4 position, a D3DCOLOR diffuse stream
    and a float2 coordinate set) on the CPU and through `draw_vsh`. WARP and
    hardware fixtures also exercise raw and gathered SHORT3/4, UBYTE3/4 and
    packed 11:11:10 normals, fractional and out-of-range relative constant
    indices, and front/back/both culling and triangle-strip winding. They
    compare to the CPU interpreter and renderer, not original NV2A hardware.
    A fully culled D3D11 batch has no GPU vertex output; its readback is
    explicitly skipped instead of comparing a previous batch.
    *Overlap:* [#272](https://github.com/sp00nznet/xboxrecomp/pull/272)
    (merged in v0.18.0, decode programs once) and
    [#273](https://github.com/sp00nznet/xboxrecomp/pull/273) (fast path for
    constant uploads) speed up the CPU path. They complement this change, and
    the CPU fallback still benefits.
    *Before filing:* establish title and hardware-equivalent conversion and
    culling behavior, cover remaining cases, and coordinate the interface
    with item 12 and #184.
    *Status:* local patch.

14. **Provide a reference D3D11 back end in the framework.**
    *Status:* project code, not a framework patch yet. `src/gpu/` holds a
    D3D11 back end adapted from Blood Wake's generic parts
    (`d3d11_backend.c`, `rc_hlsl.c`, `vsh_hlsl.c`). It matches the CPU path
    on synthetic WARP and hardware fixtures within listed differences
    (FINDINGS), but the title-frame comparison still has unexplained
    differences. The optional persistent combiner pixel-shader cache is
    project code and remains off by default.
    *Problem:* the framework's `src/nv2a/nv2a_pgraph_d3d11.c` is a
    title-coupled menu translator built on the D3D8 layer, not a general
    back end. The combiner HLSL in `d3d8_combiners.c` serves the HLE D3D8
    path, not the pushbuffer executor.
    *Change:* a general back end with:
    - GPU-authoritative colour and depth surfaces;
    - render-to-texture without readback;
    - an exact descriptor-indexed, snapshot-validated texture cache, direct BC
      uploads, and GPU compute decoding of common swizzled, linear, and P8
      formats;
    - state-object caches;
    - pixel shaders from combiner state and vertex shaders from vertex
      programs, matching the framework's CPU evaluators rule for rule;
    - an opt-in persistent combiner pixel-shader cache keyed by HLSL,
      compiler binary and compile inputs, with checksummed, atomically
      published entries and a logged compile fallback.

    The generic parts of Blood Wake's `bw_d3d11.c`, `bw_rc_hlsl.c`,
    `bw_vsh_hlsl.c`, and `bw_pscache.c` are prior art. The cache's design
    follows `bw_pscache.c`, but uses SHA-256 for compiler identity, keys and
    entry checksums, and does not eagerly load the whole cache. Its stale-pitch
    normalization and `fast_texture` also motivated avoiding the CPU
    decoder for formats that can be transferred or decoded on the GPU.
    *Tests:* WARP and hardware parity fixtures against the CPU renderer;
    140 exact CPU/GPU texture-decode cases per device cover rectangular
    swizzles, padded linear rows, P8, and cube faces with mip padding.
    The palette-rewrite fixture exercises cache invalidation within a frame.
    Cold/warm pixel-shader cache fixtures on WARP and hardware compare exact
    frames, exercise CPU and GPU vertex paths, and repair corrupt entries.
    Additional tests cover distinct compiler inputs, Unicode directories,
    concurrent writers, blocked publication with identical, differing and
    damaged existing entries, temporary-name collision retry and exhaustion,
    and an unavailable cache. Synthetic timing and an alternating
    stationary-tutorial cold/warm comparison are recorded in FINDINGS; the
    latter's small capture differences remain unexplained.
    A final-generation six-leg title campaign on 2026-11-03 measured 96 cold
    compile/create events at 12.914/25.543/30.623 ms p50/p99/max and 96 warm
    lookup/create events at 0.143/0.517/0.535 ms. Each cold run published 32
    entries, each warm run loaded all 32, and no warning or temporary file
    remained. Movement flip throughput and p99 frame time were effectively
    unchanged. The stationary captures were visually matched but not
    byte-identical or frame-locked, so strict title output identity remains
    open and the cache remains default-off.
    The texture descriptor index has separate synthetic coverage for every
    key field, deliberate hash collisions, rewrite/rekey, compacting discard
    relocation and full 2,048-entry LRU replacement. The complete WARP-capable
    D3D11 Python matrix reported 394 passed with WARP and the available
    hardware adapter enabled. A same-binary diagnostic path retains the exact
    former linear lookup for measurement, and its rewrite output matches the
    indexed WARP fixture byte for byte.
    *Overlap:* #184's D3D11 back end, and
    [#274](https://github.com/sp00nznet/xboxrecomp/pull/274) (compile once
    per HLSL text), which applies the same keying idea to the D3D8 layer;
    overlap checked 2026-10-31.
    Ordinary cache use now compares retained texture and palette snapshots,
    addressing the synthetic same-frame and sparse-hash rewrite cases. The
    descriptor candidate is selected through an exact collision-safe index,
    while the optional approximate mode can still miss byte rewrites. Failed
    uploads now release their slots; deterministic unsupported decodes have
    bounded negative entries, checked after surface aliases. A P8 page-query
    reuse experiment had no hits in the recorded candidate runs and was
    removed. Synthetic index, failure, alias and reprotection fixtures cover
    these paths; untracked allocations, concurrent protection/write races and
    gameplay cost remain unresolved. Coordinate with #184 and Blood Wake's
    authors before preparing anything.

    Blood Wake v0.3.1 adds another relevant but title-coupled layer:
    `bw_vshpre.c` observes every vertex shader created by known boot-time
    title wrappers, generates the same raw, gathered, point and fixed-function
    HLSL variants as first use, and compiles them into the persistent cache
    on workers without touching the D3D device. Brute Force currently caches
    only combiner pixel shaders and falls back to CPU vertex transformation
    while a new vertex shader compiles. A future adaptation needs a
    Brute Force-owned discovery route or generic preseed API, exact compiler
    and source identity, explicit worker failures, and cold/warm output
    checks; Blood Wake's wrapper addresses and shader groups are not generic.

14a. **Upload and sample declared guest mip chains in GPU back ends.**
    *Problem:* a backend exposing only level zero cannot reproduce guest
    minification; independently, the existing texture metadata does not
    carry CONTROL0 LOD clamps as explicit fields. Whole-chain source bounds,
    cube spacing, P8 ranges and cache invalidation need to agree.
    *Evidence:* synthetic D3D11 and Vulkan scenes select distinct 2D/cube
    levels and catch same-frame lower-level rewrites; the off path remains
    level zero. A stopped Vulkan retail probe on the wrong multiplayer route
    uploaded one supplied six-level BC chain without a validation error. This
    does not establish target-scene image parity with xemu/NV2A.
    *Change:* generic project-side layout and filter/LOD decoding use the
    existing raw register mirror. Uploads, image/SRV exposure and resource
    ownership remain backend-specific.
    `RECOMP_GPU_MIPS` and `RECOMP_GPU_ANISO` are independently default-off;
    no framework patch or pinned-tree change was made. Explicit fallbacks
    retain the CPU reference, and no title addresses or content are involved.
    The level-zero path also rejects malformed non-power-of-two swizzles whose
    Morton indices exceed their source span instead of reading out of bounds.
    Blood Wake's mip upload and `VFX_ANISO` are prior art; no code was copied
    from it for this implementation.
    *Tests:* WARP, RTX 5070 and AMD integrated synthetic 2D/cube upload and
    sampled-image fixtures cover swizzled, linear, BC and P8 formats, exposed
    levels, filters, fractional clamps, positive/negative bias,
    declared-count and palette/last-face rewrites, guarded and tracked-short
    chains including fallback rewrites under approximate caching, and a
    final-level invalid P8 index. Vulkan additionally checks invalid option
    rejection, level-zero render-target fallback, forced lower-level
    selection and rewrite invalidation with validation enabled. Render-target,
    depth and stencil alias regressions exercise their level-zero/rejection
    behavior. They do not prove NV2A semantics, reviewed title compatibility,
    race freedom for concurrent guest writes, or performance.
    *Overlap:* checked read-only 2026-11-11: [#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
    tracks GPU backend work; merged [#253](https://github.com/sp00nznet/xboxrecomp/pull/253)
    concerns CPU filtering without this D3D11 mip path; merged
    [#145](https://github.com/sp00nznet/xboxrecomp/pull/145) covers CPU P8
    sampling. [NV30 sampler code](https://github.com/Kenji-NX/mesa/blob/main/src/gallium/drivers/nouveau/nv30/nv30_texture.c)
    supports the 4.8 clamp interpretation used here, while
    [xemu v0.8.139](https://github.com/xemu-project/xemu/blob/aa54c34cae1c09410d74c69a44210a9867fe2d16/hw/xbox/nv2a/pgraph/texture.c)
    uses raw integer clamp values. These are reference observations, not
    proof of NV2A hardware behavior.
    *Before filing:* reconcile clamp units and declared cube stride with
    xemu and hardware evidence; define generic backend metadata and
    ownership/race contracts with #184; verify additional titles, formats,
    aliases and performance. Recheck upstream before any approved filing.
    *Status:* D3D11 and Vulkan project implementations and synthetic fixtures;
    framework contribution candidate, not prepared or filed.

15. **Present from the back end, with readback on demand.**
    *Problem:* the presenter copies or converts the flipped guest frame on
    the CPU, and a GPU back end must read its surface back into guest memory
    every flip to feed it. Blood Wake measured about 4 ms per flip for that
    wait. The framework contract also does not define a transaction for
    changing the producer's scaled resources together with a shared output
    while a prior frame can still be owned by the presenter.
    *Evidence:* source inspection found that the previous local native-scale
    path could commit a new output and epoch before all replacement
    allocations had succeeded. Synthetic failures and a held keyed mutex
    reproduce the relevant failure and busy boundaries; this is not an
    observed retail allocation failure. The completed static consumer
    inventory also confirms that flip publication always copies guest colour
    pixels into a CPU snapshot, including on an eligible shared flip.
    CPU-upload/GDI/SDL presentation, pinned frames, PVIDEO composition,
    dumps, frame statistics and presenter capture consume that path.
    Render-to-texture and visibility reports do not need whole-surface
    readback. A current-generation no-retry null-backend movement report
    resolved two accesses inside an accumulated colour range to generated
    title function `sub_003855B3`, but that same range contains staged
    pushbuffer reads. Ranges are never retired, one page remained excluded
    and no depth read recurred, so the report cannot establish live
    render-target ownership or prove that title readers are absent.
    *Change:* the opt-in project back end publishes a 32-bit D3D11 shared
    texture to the existing window device through
    [0024-gpu-shared-presentation.patch](../patches/xboxrecomp/0024-gpu-shared-presentation.patch).
    A keyed mutex and one pending slot bound snapshots; frame IDs prevent a
    stale GPU image from replacing a newer CPU snapshot. Pinned framebuffers
    and PVIDEO overlays drain the slot and use the CPU frame. The producer
    retains guest readback by default. A separate default-off project option
    elides copies only for already-coherent native 32-bit surfaces; every
    tracked-surface flip still waits. A two-event renderer-work bound now
    provides backpressure without defining general on-demand readback.
    [0028-scaled-gpu-presentation.patch](../patches/xboxrecomp/0028-scaled-gpu-presentation.patch)
    extends that local protocol for the Blood Wake-derived internal-resolution
    milestone: the shared source may have dimensions independent of the guest
    framebuffer, those dimensions are verified against the opened texture,
    and the renderer can query the current 4:3 client picture. The project
    backend still owns the exact/box/Catmull-Rom final resolve; this patch
    does not import Blood Wake's direct swap-chain ownership.
    The project backend now prepares replacements before committing native
    output changes, migrates colour, and retains prior resources on failure.
    It defers a busy handoff rather than skipping the keyed-mutex protocol.
    Changed-size depth/stencil is not migrated. This hardening changes no
    framework patch; a generic lifecycle contract remains to be designed.
    Patch 0038 separately makes unrecoverable Windows presenter/device
    failures explicit; it does not implement recovery.
    *Tests:* WARP and hardware fixtures check exact shared pixels, busy,
    future and stale slots, arbitrary valid source dimensions, dimension
    propagation, pinned and overlay fallback, and snapshot consistency.
    Project fixtures inject failures across scaled initialization, target,
    migration, shared-output and readback allocations; they check rollback,
    retry, an actual hidden-window resize and its flip-only fallback with a
    different target bound. The focused cases passed on
    WARP and the default NVIDIA GeForce RTX 5070 hardware adapter as
    applicable. They do not prove retail resize, depth preservation, device
    recovery or multi-driver behavior.
    *Defect in patches 0024 and 0028, fixed 2026-12-30 by
    [0062-repeat-shared-frame.patch](../patches/xboxrecomp/0062-repeat-shared-frame.patch):*
    the window presents on every refresh, but `take_shared()` clears the
    pending slot on first use, so each further present of the same frame ID
    uploaded the guest-sized CPU copy. The mutex was also held until `Present`
    returned, so a producer that does not wait lost flips. A synthetic probe on
    an RTX 5070 read the shared picture once and the CPU copy for the next four
    presents; the fixtures above present each frame once and missed it. The
    presenter now copies the accepted frame, releases the mutex before
    `Present`, and reuses the copy while the frame ID is unchanged and the CPU
    route is not required. If the copy cannot be made, it logs that and behaves
    as before. It counts what each present showed and logs that every 3,000
    presents. No environment switch: it is a plain bug fix. The provider header
    (0048) now states that a frame ID repeats and that a provider must keep its
    source for the repeats; the project's Vulkan provider does.
    `tests/presenter_capture/repeated_present_test.c` covers repeats, an early
    next frame, a newer CPU frame, a required CPU frame, a size change, capture
    and a failed copy, on hardware D3D11 in a hidden window; it does not cover
    vsync pacing or driver behaviour under load. No upstream PR title mentions
    the defect (checked 2026-12-30). *Before filing:* fold 0062 into 0024, 0028
    and 0048. *Status:* local patch
    ([FINDINGS](FINDINGS.md#2026-12-30-scaled-frames-were-shown-for-one-refresh-only-and-a-radeon-run)).
    *Overlap:* #285 covers ordering the readback against snapshots;
    [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) (merged) added
    the D3D11 presenter, #220 covers PVIDEO work, and #306 discusses the
    backend contract (checked with the #184 tracking index on 2026-11-11).
    *Before filing:* separate the generic arbitrary-source contract from the
    project-specific output-size policy; define transactional resource and
    depth-content behavior across backends; investigate the variable combined
    title performance and frequent busy slots; test real device loss, other
    drivers and window lifecycles; define a metadata-only shared flip plus an
    explicit CPU-snapshot request for known framework consumers; add live
    surface-lifetime tracking and intercept arbitrary title readers before
    eliminating readback; and
    reconcile the presentation interface with #184 and #285.
    *Status:* experimental local framework patch and project back end.

16. **Let the NV2A thread sleep when idle.**
    *Problem:* the ack thread in `xbox_memory_layout.c` ends each pass with
    `Sleep(0)`, holding a host core even between frames.
    *Change:* spin while work is recent, then nap on a high-resolution
    waitable timer or until a KickOff wakes it. Blood Wake's `bw_ack_idle`
    is prior art.
    *Tests:* latency from PUT to walk start, and an idle CPU-time bound.
    *Evidence* (2026-12-31, a model of the two threads): the local form, `RECOMP_NV2A_IDLE_WAIT=1` (patch 0045), saves nothing while the GPU thread has
    enough to do. Where the title's thread is the slower one it saves about 3 W and costs about 3% of the speed.
    *Overlap:* open [#513](https://github.com/sp00nznet/xboxrecomp/pull/513) (`RECOMP_GPU_REST=1`), checked 2026-12-31. It
    conflicts with the local stack, and while the thread sleeps it answers a PFB
    flush at the title's store. The entry under
    [Watch at the next rebase](#watch-at-the-next-rebase) says what to show first.

17. **Signal the PFB flush acknowledgement.**
    *Problem:* XDK KickOff sets bit 16 of `0x100410` and spins until it
    clears. A title hook that replaces the spin can only poll, and each poll
    loses up to a timer period after the ack.
    *Evidence:* the reviewed Brute Force baseline attributed a mean 69.1% of
    game-thread samples to `sub_00372180`. The title sets the real bit and
    `nv2a_ack_busy_bits` clears it; a flip hold deliberately refuses that
    acknowledgement. Blood Wake measured its game thread at 49% in this wait
    before signalling it. The corrected Brute Force candidate completed one
    enabled scripted movement smoke. Its cumulative diagnostics exercised
    both event and timer wakes without a reported spurious wake, but the run
    had no caller profile or reviewed capture and is not performance evidence.
    *Change:*
    [0036-event-driven-pfb-flush-wait.patch](../patches/xboxrecomp/0036-event-driven-pfb-flush-wait.patch)
    adds the generic, default-off `RECOMP_PFB_FLUSH_WAIT=1` event and wait
    helper. It wakes at least every 200 us for IRQ safe points, rechecks the
    bit after every wake, signals only after the real atomic clear, and does
    not acknowledge while a flip is held. The title-specific address,
    structure checks, kickoff write and generated-function wrapper remain in
    `src/recomp_manual.c`.
    [0042-bounded-nv2a-diagnostics.patch](../patches/xboxrecomp/0042-bounded-nv2a-diagnostics.patch)
    adds default-off, at-most-eight prolonged-wait reports without clearing
    the bit or altering the acknowledgement.
    [0072-flush-wait-limit-ignores-sleep.patch](../patches/xboxrecomp/0072-flush-wait-limit-ignores-sleep.patch)
    (2026-12-31) is a plain bug fix of the 30-second limit from 0045. It went by a clock that goes on while the computer sleeps or the process is
    suspended, so a wake-up during the wait ended the program. One pass of the wait now counts for at most 100 ms. The `suspended` fixture
    suspends the waiting thread for longer than the limit; it failed before the fix, and a stuck handshake still stops (`deadline`).
    [0073-compare-flush-waits.patch](../patches/xboxrecomp/0073-compare-flush-waits.patch) adds the default-off diagnostic
    `RECOMP_PFB_FLUSH_COMPARE=<seconds>`, which takes turns between polling and the event wait, so that one session of a title measures both in one scene.
    *Power* (2026-12-31, a model of the two threads, not a title): the polling thread's core draws 8 to 10 W and the waiting one's 1 to 2 W at the same
    speed, while the GPU thread is the slower one ([FINDINGS](FINDINGS.md#2026-12-31-what-the-processor-does-while-the-renderer-waits)).
    One session of this title with turns of 15 seconds: 4 to 5 W less for the whole processor package, the same flips under a frame rate limit that holds, and about 3% fewer
    flips where the GPU thread is the slower one. One session on one desktop computer.
    [0074-title-selects-flush-wait.patch](../patches/xboxrecomp/0074-title-selects-flush-wait.patch) (2026-12-31) adds `xbox_Nv2aPfbFlushWaitSelect`.
    *Problem:* the variable is read once, so a title cannot offer the wait to its players as an option that changes in play. Offered that way, it must also not end the
    program where the title's own loop would go on. *Change:* with the variable unset, a title that calls this before its first flush selects polling or the event for every
    flush. A wait past the limit is logged and goes on, and without a high-resolution timer the title keeps its own loop. `0` and `1` win over the title, and a title that
    never calls it sees no change. *Tests:* `select`, `select-late`, `select-off`, `select-forced`, `select-stalled` and, with a timer that Windows refuses,
    `select-no-timer`. This project ties it to its frame rate limit (`src/gpu/frame_limit.c`).
    *Tests:* five native helper cases and six project wrapper cases cover
    disabled, normal, spurious, lost-event/timer recovery, reuse, flip-held
    and invalid-value behavior. Fence/semaphore, interrupt, PGRAPH trap,
    pushbuffer-ring, flip-hold and D3D11 device-failure selections passed
    before the title smoke. Two title-hook fixture modes now require the
    disabled and enabled paths to consume exactly one guest return. The first
    title build stalled because that title wrapper omitted the generated
    routine's four-byte `ret` effect; this was corrected without changing the
    framework helper. One corrected enabled movement smoke passed. The
    diagnostic fixture exercises off/on, bounded reports and flip-held
    acknowledgement. The reviewed alternating title comparison is part of
    the deferred 24-run Phase 4 campaign.
    *Overlap:* checked open and merged work plus the tracking index
    [sp00nznet/xboxrecomp#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
    on 2026-11-03. No current change implements this handshake.
    [sp00nznet/xboxrecomp#285](https://github.com/sp00nznet/xboxrecomp/pull/285)
    concerns pre-snapshot readback and does not overlap. Rechecked
    2026-12-22: open [#400](https://github.com/sp00nznet/xboxrecomp/pull/400)
    now notifies from this acknowledgement and supersedes 0036's private
    event, but not its 200 us backstop, safe point or diagnostics. Rechecked
    2026-12-31: #400 is unchanged and has no such 30-second limit, so 0072 concerns only this project's wait.
    [#520](https://github.com/sp00nznet/xboxrecomp/pull/520) answered the flush at the register write and let
    the GPU thread sleep; its author closed it on 2026-12-25 in favor of #513 and #400. Completing the flush at the write is the
    shortcut that PERFPLAN rules out here.
    *Before filing:* do not file a competing primitive; build on #400. If the
    campaign is resumed, run and review
    poll/event/poll/event/poll/event, explain the timer/recheck counts and
    retain the CPU reference. Test another title or a framework fixture at
    the integration boundary, and split any unrelated documentation or title
    hook from the generic patch.
    *Status:* local default-off framework patch; applies in the pinned toolkit
    tree; the title comparison is deferred, so it is not prepared or filed.
    Re-cut on #400 once that is released.

18. **Walk one KickOff segment at a time.**
    *Problem:* the walk runs from the last PUT to the register's current PUT
    before moving GET. A KickOff waiting for GET therefore waits for the
    whole batch, and the walker then idles while the title fills the next
    segment.
    *Change:* an API for a KickOff hook to queue each published PUT. The walk
    stops at each, and GET advances after each. This changes when a held
    flip takes effect, so it must be opt-in and tested against flip pacing
    and PGRAPH trap ordering.
    *Overlap:* [#231](https://github.com/sp00nznet/xboxrecomp/pull/231)
    pipelines the CPU rasterizer behind the executor. That addresses a
    related stall on the CPU path, not segment granularity.

19. **Report distinct frames, not only flips.**
    *Problem:* the executor's periodic report and the window title count
    flips. A flip can repeat a frame, so every Brute Force performance
    figure so far needs a caveat that it is not world-frame FPS.
    *Evidence:* in Brute Force's stationary tutorial view, every flip is a
    full re-render (about 1,600 draws) whose picture is byte-identical to
    the previous one (FINDINGS); flips and distinct frames differ by design.
    *Change:*
    [0014-frame-statistics.patch](../patches/xboxrecomp/0014-frame-statistics.patch)
    adds `RECOMP_FRAME_STATS=<file>`: one CSV line per flip with host time,
    draws and program vertices since the previous flip, a hash of the
    presented surface's visible pixels (unknown when a back end owns the
    pixels and did not read them back), whether the picture changed, and a
    hash of the vertex constants uploaded since the previous flip, a
    renderer-independent hint for runs without pictures. The periodic report
    gains a flips/distinct line. Generic.
    *Tests:* the [frame-stats fixture](../tests/frame_stats_test.c) checks
    the hash (padding and pixels outside the rectangle ignored, first and
    last visible bytes counted, shape included), the distinct logic, and
    the executor at real flips (repeat, change, back end, constants).
    *Before filing:* decide whether hashing belongs in the executor or the
    presenter; consider a GPU-side hash for back ends.
    *Status:* local patch.

20. **Per-thread profiling and a GPU feature census.**
    *Problem:* bring-up projects guess where time goes and which NV2A
    features a title uses.
    *Change:*
    [0015-gpu-census-and-ceiling-probe.patch](../patches/xboxrecomp/0015-gpu-census-and-ceiling-probe.patch)
    adds `RECOMP_GPU_CENSUS=<file>`, optionally gated by
    `RECOMP_GPU_CENSUS_GATE=<file>` (count only while it exists). Per draw
    it counts the transform path, primitive, source, surface size, format
    and AA, combiner control and stage count, stage programs and modes,
    texture formats, layouts, sizes, addressing, filters and levels,
    render-to-texture, blend, alpha, depth, stencil, fog, cull, window-clip
    and polygon-offset state, and constant-writing programs. It also counts
    clears, presented surfaces and every unhandled method, in the registers'
    own encodings. The table is rewritten at each report. The same patch adds
    `RECOMP_PROBE_DROP_TRANSFORMED=1`, a measurement aid that drops
    transformed batches before any vertex is transformed. The sampling
    profiler is project tooling for now: [src/profile.c](../src/profile.c),
    adapted from Blood Wake's `bw_profile.c`. It writes its report when its
    time or file gate closes, because a watchdog exit skips `atexit`, and it
    classifies kernel waits.
    *Tests:* the [frame-stats fixture](../tests/frame_stats_test.c) checks
    gated counting, render-to-texture detection, clears and unhandled
    methods, and that the probe drops exactly the transformed batches. The
    profiler and the census were exercised on the title (FINDINGS); the
    profiler has no synthetic fixture.
    *Before filing:* decide whether these belong in the runtime or in
    tooling. Keep output free of title data by default.
    *Status:* local patch (census, probe); project tooling (profiler). Item 28
    complements the census with earlier request and method accounting.

22. **Write visibility reports asynchronously.**
    *Problem:* with item 12's synchronous answer, every `GET_REPORT` waits
    for the GPU. Brute Force reads 200–600 reports per frame; waiting took
    1.5–3.9 s per 10 s of NV2A-thread time on the D3D11 path (FINDINGS).
    *Change:*
    [0018-async-visibility-reports.patch](../patches/xboxrecomp/0018-async-visibility-reports.patch)
    adds optional `zpass_report(report_va, stamp)` and `poll()` entries: a
    back end may take over writing a report once its count is known, as the
    GPU writes it after the preceding draws, and `poll()` runs on every pass
    of the NV2A thread so pending reports complete while the title waits.
    The D3D11 back end implements it behind `RECOMP_GPU_ZPASS=async`, off by
    default. Generic.
    The D3D11 implementation now polls only on its device-owning thread,
    retires discarded in-flight queries instead of reusing them, and puts
    an event query after each report's preceding GPU work. Query failures
    stop explicitly rather than writing fabricated successful results. The
    project backend also snapshots the physical/logical area divisor at each
    query start and splits queries around target changes and internal blits;
    this avoids normalizing earlier samples with a later scale or AA layout.
    *Evidence:* the old fixture let the framework's ack thread poll the
    single-threaded D3D device while the fixture's main thread drew. That is
    an API violation and a plausible contributor to the WARP device loss;
    the separate effects of the fixes have not been isolated. A reviewed
    six-leg title campaign on 2026-11-03 isolated async reports from every
    other option. Mean guest-surface world cadence increased from 27.401 to
    30.606 changes/s (11.7%) and G3 fell from 69.367% to 65.467%. The selected
    async intervals wrote 487,725 reports; no visibility-query or device error
    was logged. All three async attempts completed, while one sync boot
    stalled after flip 12 and passed on retry. The async 1% low was only
    15.697/s and G3 still failed, so this is evidence for the mechanism, not a
    default or correctness claim.
    *Tests:* the [D3D11 fixture](../tests/d3d11_test.c) checks ordered
    reports, active counting, clears, empty intervals, and more than 64
    counting intervals on WARP and hardware. New sync and async synthetic
    cases span failed and successful native resizes and mixed-AA targets.
    CPU and D3D counts differed on the shared triangle edge until patch 0071
    (item 78) and are equal now.
    *Overlap:* #184's GPU series and #306's backend contract discussion; no
    matching visibility-report PR was found in the PR listing checked
    2026-11-11.
    *Before filing:* add broader title-scene and driver coverage, verify
    report lifetime and actual device reset, and obtain matched CPU-reference
    evidence. Keep async default-off while the 1%-low and G3 gates fail.
    *Status:* local patch and opt-in project implementation.

23. **Avoid `getenv` in per-draw and per-CALL code.**
    *Problem:* `draw_primitive` called `getenv("RECOMP_PB_EXEC_VERBOSE")` for
    every draw, and the pushbuffer walker evaluated
    `getenv("RECOMP_PB_TRACE_CALLS")` before a cheap counter test on every
    CALL. `strchr` (from `getenv`) was 4.5% of the NV2A thread on the D3D11
    path.
    *Change:*
    [0019-cache-hot-getenv.patch](../patches/xboxrecomp/0019-cache-hot-getenv.patch)
    reads both once. For an upstream change, use one file-scope helper for
    `RECOMP_PB_EXEC_VERBOSE`, which current `main` already caches in one
    method path but still reads in every draw. Keep the
    `RECOMP_PB_TRACE_CALLS` cache with local staged-walker patch 0008; that
    switch does not exist on upstream `main`. Plain efficiency fix; no
    behaviour change after startup.
    *Tests:* existing pushbuffer and executor fixtures; not yet re-profiled.
    *Overlap:* checked 2026-12-31. Merged [#365](https://github.com/sp00nznet/xboxrecomp/pull/365) caches the per-draw lookup.
    Open [#488](https://github.com/sp00nznet/xboxrecomp/pull/488) removes the last lookup on the trapped audio path and puts
    the `draw #N` line behind `RECOMP_PB_EXEC_VERBOSE`; open [#480](https://github.com/sp00nznet/xboxrecomp/pull/480) changes
    the same line. Closed
    [#128](https://github.com/sp00nznet/xboxrecomp/pull/128) contains the
    shared `env_once`/`pb_verbose` prior art from the original monolithic
    bring-up; it was closed after other pieces were split and must be credited.
    *Before filing:* extract only the current-main
    `RECOMP_PB_EXEC_VERBOSE` change, state that the switch is startup
    configuration, reuse or improve #128's helper rather than duplicating
    caches, and re-profile the isolated patch.
    *Status:* nothing left to file. The local patch keeps only the
    `RECOMP_PB_TRACE_CALLS` half, which depends on 0008.

24. **Expose palette and cube-layout metadata to render back ends.**
    *Problem:* `Nv2aTexture` omitted the P8 palette, and a stale linear
    pitch incorrectly made a swizzled or compressed texture report one mip
    level. A back end could not decode P8 or locate cube faces correctly.
    Before the current change, the palette address was passed but the executor
    discarded its programmed length bits; the CPU P8 sampler therefore could
    not check indices against that range.
    *Evidence:* the Brute Force tutorial census recorded P8 and cube use;
    the CPU decoder already samples P8 through the guest palette. Synthetic
    guarded allocations exercise all four palette lengths in the D3D11 path.
    Synthetic CPU decoder cases now cover short ranges and invalid indices;
    out-of-range hardware behavior is not established.
    *Change:* [0020-texture-metadata.patch](../patches/xboxrecomp/0020-texture-metadata.patch)
    passes the palette through both backend paths and the reference decoder,
    and preserves the programmed level count for format-sized textures.
    The D3D11 back end ignores stale pitches for swizzled and DXT data, as
    Blood Wake's `drop_stale_pitch` does, and includes mip padding in cube
    face offsets. The project renderer separately reads the raw stage
    register, snapshots the programmed palette length, and rejects invalid
    indices and known-short or unreadable ranges.
    [0040-checked-p8-palette.patch](../patches/xboxrecomp/0040-checked-p8-palette.patch)
    carries the programmed length through generic state and both backend
    interfaces, bounds CPU samples and adds a checked snapshot decoder.
    An invalid index fails without modifying whole-decoder output; per-pixel
    software sampling retains its failed-sample fallback. Zero length on
    caller-constructed metadata keeps the former 256-entry default. Follow-up
    [0043](../patches/xboxrecomp/0043-checked-snapshot-lifetimes.patch)
    rejects input/output overlap before validating and decoding snapshots, so
    output cannot change an index after its bounds check.
    *Tests:* CPU/GPU P8 decoding and same-frame palette rewrite, plus cube
    faces with multiple levels on WARP and hardware. Project D3D11 fixtures
    also cover guarded 32/64/128/256-entry palettes, invalid indices and
    known-short allocations. The framework fixture checks all programmed
    lengths, malformed indices, guard/readability, overlapping buffers and
    unchanged output on failure. These do not establish original-hardware
    behavior or serialize concurrent guest writes.
    *Overlap:* [#145](https://github.com/sp00nznet/xboxrecomp/pull/145)
    added CPU P8 sampling; #184 tracks the GPU interface. Checked
    2026-10-31; no new upstream check was made for this work.
    [xemu's texture code](https://github.com/xemu-project/xemu/blob/dc10b4cea96e403d30c17ed53551fdaf023bc17f/hw/xbox/nv2a/pgraph/texture.c)
    derives a 32/64/128/256-entry palette length from the register; its
    OpenGL backend hashes and bounds-checks that selected range. Its
    conversion directly indexes the palette, so it does not establish
    hardware behavior for out-of-range indices.
    *Before filing:* coordinate the backend interface with #184, establish
    hardware behavior for out-of-range indices, and test shorter allocations,
    cube layouts and guest-write synchronization on other titles.
    *Status:* local patches 0020, 0040 and 0043; synthetic-tested, not filed.

25. **Support depth textures and depth-surface aliases.**
    *Problem:* the CPU reference decoder and this project's D3D11 backend
    did not sample `LIN_D24S8` (`0x2E`); GPU depth surfaces were not exposed
    as shader resources. The framework/backend contract also lacks ordered
    guest-write notification and GPU-depth readback/ownership semantics.
    *Evidence:* both variants of the 2026-10-29 movement campaign repeatedly
    logged failed `0x2E` decodes. They are the title's shadow map: without them
    characters cast no shadows
    ([FINDINGS](FINDINGS.md#2026-12-31-characters-cast-no-shadows-on-the-gpu-renderers)). A bright pass also binds
    a tracked GPU depth allocation as a `0x41` texture. A native 640x480 xemu
    Basic Controls match now establishes the visible effect in that state:
    with all other controls fixed, the project frame differs from xemu by
    more than 8/255 in 43.4320% of pixels without packed-stencil
    reconstruction and 3.7119% with it.
    *Change:* the opt-in project renderer can sample an exact matching
    GPU-created linear D24S8 surface through an R24 view. New eligible surfaces
    are initialized from guest memory, converting the Z24S8 field order;
    full-surface GPU depth clears also initialize them. Checked guest spans,
    including padding and allocation identities, detect changes on eligible
    unscaled surfaces. A clean owner is transactionally reseeded; changes
    after potential GPU writes, invalid spans, incompatible dirty owner
    transitions and conflicting color/depth or partial overlaps reject work.
    A stable full depth-and-stencil clear can rebaseline a live conflicted
    allocation. This project-side workaround is not ordered write notification
    or synchronized guest readback. When bound for depth writes, a separate
    snapshot avoids simultaneous DSV/SRV binding. An independent opt-in reconstructs the three packed
    depth bytes and stencil alpha through a GPU compute shader for exact
    `0x41` overlaps, requiring both planes to be initialized. That packed path
    remains limited to scale 1. A trial extension accepted scaled GPU-owned
    depth/stencil surfaces with exact logical and derived physical dimensions,
    but a 4.5x retail spawn check omitted the player in two alias-on boots and
    showed it in the otherwise matched alias-off control. The scaled exception
    was removed; both alias options are again rejected whenever internal
    scaling is active. Ordinary non-overlapping `0x41` textures are unchanged.
    With depth aliasing on but packed-stencil aliasing off, `0x41` over tracked
    depth is rejected rather than falling back to possibly stale guest bytes.
    PROJECT2D and PROJECT3D shadow comparisons follow
    [xemu's shader translation](https://github.com/xemu-project/xemu/blob/dc10b4cea96e403d30c17ed53551fdaf023bc17f/hw/xbox/nv2a/pgraph/glsl/psh.c).
    Same-value and unchecked concurrent writes, guest reads, unknown
    suballocations, partial aliases, scaled depth-texture aliases, scaled
    guest-depth seeding and other formats remain unsupported by these options. The
    CPU samples `0x41` guest bytes with a separate float depth buffer and no
    stencil; it reads `0x2E` from that buffer since merged #373. Without any
    option, both of this project's back ends read a drawn shadow map from a color
    copy of its depth and compare before they filter, at any scale
    ([RENDERING](RENDERING.md#shadow-maps)).
    *Tests:* WARP and hardware fixtures cover every comparison above, below
    and at the reference depth, a bound depth target that is written between
    draws, an unbound target, base draws, and rejected pitch, size, offset,
    mip, cube, format, swizzled layout, recreated depth and stage-mode cases,
    plus guest depth and stencil initialization without a GPU clear. Packed
    alias fixtures cover exact stencil keys, filtering, GPU stencil writes,
    initialization, invalid overlaps and base/vertex-program paths. A
    synthetic replay of the traced bright-pass combiner demonstrates the
    effect of stale versus GPU-cleared stencil on its threshold and an
    additive composite, without replaying gameplay or its blur. New WARP and
    hardware ownership fixtures cover clean/dirty guest changes, clear
    rebaselining, guarded and short ranges, padding, exact/partial color and
    depth overlaps, allocation release/reuse, layout changes, injected
    snapshot races and transactional rollback.     The trial scale-two packed-alias fixtures covered the glare threshold and
    exact logical/physical matching, but did not model the retail geometry
    loss. Current fixtures instead check scaled guest-range accounting and
    explicit rejection for depth-only, stencil-only, combined, downscaled and
    window-derived modes. The current WARP/hardware depth, stencil and glare
    selection reports 42 passed.
    *Overlap:* Blood Wake's optional ambient-occlusion path in
    `bw_d3d11.c` creates an `R24G8_TYPELESS` resource with D24S8 and R24
    views. It is not a guest-depth-alias implementation. The
    [brute-force-2003-reloaded recreation](https://github.com/kduong-dev/brute-force-2003-reloaded)
    describes a stencil-aware glare pipeline but is not an xboxrecomp
    renderer or an original-hardware oracle. A refreshed read-only search on
    2026-11-11 found no exact depth/stencil-alias implementation. Design issue
    #306 and merged backend-contract fixture #319 remain the relevant ownership
    coordination points; no upstream interaction was performed.
    *Before filing:* the darker Basic Controls image is now validated against
    a native xemu reference. Coordinate a generic ownership contract in #306,
    refresh upstream overlap with approval before action, preserve GPU
    contents across surface recreation, define partial aliases and scaled
    depth/guest-write ownership, and validate
    matched movement, sun-facing and fade scenes. Split-screen title
    validation is deferred and is not a filing gate for this generic
    ownership work. The focused same-generation pair is one run per variant
    and is correctness evidence, not a performance result.
    *Status:* experimental project-only implementation at scale 1; scaled
    aliases fail closed after the retail regression.

26. **Pass window clips to capable GPU back ends.**
    *Problem:* GPU backends need the same explicit clip state as CPU draws;
    clear and stencil side effects must not silently escape the clipping rule.
    *Evidence:* the existing project executor forwards opt-in NV2A rectangle
    state; synthetic scenes exercise it, not original-hardware reset behavior.
    *Change:* [0021-gpu-window-clip.patch](../patches/xboxrecomp/0021-gpu-window-clip.patch)
    carries the existing rectangle state and an explicit backend capability.
    Back ends without the capability still reject the opt-in. The D3D11 base,
    transformed and GPU-vertex draws apply the same inclusive/exclusive union
    and AA coordinate shifts as the software helper. The downstream Vulkan
    backend now advertises that capability and applies the same state through
    a fragment-only uniform on base, transformed and gathered GPU-VSH draws;
    patch 0021 does not change clears. The project D3D11 renderer separately
    honors clear rectangles and color masks.
    *Tests:* CPU, WARP and hardware fixtures check all eight rectangles,
    empty and incomplete state, inclusive/exclusive masks, state changes,
    both AA shifts, scale-two mapping, clear behavior, base/transformed/GPU
    vertex paths, and depth/stencil discard side effects. GPU stencil is
    checked separately because the CPU renderer does not model it. Vulkan
    validation fixtures on NVIDIA and AMD additionally cover inclusive and
    exclusive masks, incomplete axes, AA-scaled bounds, unaffected clears,
    suppressed depth writes and all three Vulkan draw paths.
    *Overlap:* all 500 available upstream pull-request records were refreshed
    read-only on 2026-11-21. #222 and the #184 index remain the relevant
    overlap; no competing Vulkan window-clip implementation or upstream
    interaction was found.
    *Before filing:* reconcile #222 state/reset semantics, test other
    backends and obtain matched gameplay/original-hardware evidence.
    *Status:* local patch consumed by project D3D11 and Vulkan backends with
    cross-vendor project fixtures; keep the switch default off.

27. **Honor rectangular GPU clears and avoid redundant software depth clears.**
    *Problem:* treating a partial clear as a whole-target clear can erase
    scene color or depth; clearing a large unused software depth buffer also
    wastes CPU time when a GPU backend owns rendering.
    *Evidence:* a traced Brute Force frame uses two black/zero-depth
    letterbox strips; the old D3D11 backend cleared the entire surface for
    each. Single diagnostics before and after the fix are described in
    [FINDINGS](./FINDINGS.md#rectangular-clears-and-software-depth-ownership).
    *Change:* the project D3D11 backend implements bounded color, depth and
    stencil clears with channel masks and excludes internal clear draws from
    visibility queries. Full clears use native D3D11 operations.
    [0022-gpu-depth-clear-offload.patch](../patches/xboxrecomp/0022-gpu-depth-clear-offload.patch)
    skips the executor's software Z clear only when the registered backend
    has both draw and clear callbacks; incomplete backends keep it.
    *Tests:* WARP and hardware fixtures cover partial clears, masks, depth,
    stencil, AA coordinates and query continuity. The executor fixture checks
    CPU, draw-only, clear-only and complete backend ownership.
    *Overlap:* [#222](https://github.com/sp00nznet/xboxrecomp/pull/222)
    also models clear rectangles (open, checked 2026-10-31).
    *Before filing:* establish hardware reset semantics for unwritten clear
    axes, reconcile CPU rectangle behavior and test other backends, formats
    and titles. Backend registration is assumed to occur before title work.
    *Status:* local patch and project-only D3D11 implementation.

21. **Make report-time frame dumps show finished frames.**
    *Problem:* `RECOMP_FB_DUMP` writes a picture at each periodic report.
    The report runs at an arbitrary point in a frame, so the dump can show a
    back buffer before the title has composited its post-processing or
    drawn its HUD.
    *Evidence:* a traced Brute Force frame draws the scene into the back
    buffer, then a shadow pass, more scene, two downsampled copies, and
    finally the glow composite and HUD into the same back buffer (FINDINGS).
    Report-time dumps alternate between finished frames and dark frames
    without the HUD. The presenter and flip-time hashes read the frame at
    `FLIP_STALL`.
    *Change:* [0023-flip-only-frame-captures.patch](../patches/xboxrecomp/0023-flip-only-frame-captures.patch)
    adds `RECOMP_FB_DUMP_FLIPS_ONLY=1` to suppress report-time and after-draw
    dumps while retaining gated flip captures. This lets census reports run
    without polluting a numbered flip sequence. The default is unchanged.
    Making report-time dumps show the last presented frame remains planned.
    *Tests:* the native frame-statistics fixture checks default report dumps
    and gated flip-only output before, during and after capture.
    *Overlap (2026-12-31):* open [#477](https://github.com/sp00nznet/xboxrecomp/pull/477) makes these dumps right when a host
    GPU back end draws: it reads the surface back first. It does not wait for a
    finished frame, and it conflicts with the local stack.
    *Status:* local mitigation; finished report-time dumps are planned.

28. **Observe GPU requests independently of the rendering backend.**
    *Problem:* the existing feature census observes batches that reach its
    draw path, but not every BEGIN/END request, short or discarded input, or
    early-return method. A backend callback alone cannot distinguish
    submission from rejected, culled, or visible geometry, and registering a
    dummy backend to observe it changes the CPU path.
    *Evidence:* source inspection and synthetic executor fixtures show
    short immediate and inline requests, rejected GPU vertex programs,
    software culls, and semaphore and DMA methods that return before ordinary
    dispatch. This is not a tutorial inventory.
    *Change:* [0025-gpu-audit.patch](../patches/xboxrecomp/0025-gpu-audit.patch)
    adds the generic, default-off `RECOMP_GPU_AUDIT=1` observer without
    registering a backend. It records methods by subchannel, executor
    unhandled and texture-mirror-only methods, semaphore outcomes, clears,
    flip events, requested and buffered input, routes, backend callbacks,
    fallback, rejection and software-cull counters. Non-dropped routes have
    **unknown** visibility; callback invocation is not evidence of pixels.
    [0044-geometry-depth-audit.patch](../patches/xboxrecomp/0044-geometry-depth-audit.patch)
    distinguishes CPU post-clip output from GPU pre-clip submissions,
    reports CPU `0x2E`/`0x41` current-zeta bindings, and attributes dropped
    primitive/input counts to at most eight recent unhandled/mirror-only
    method events, expired after 256 method events and reset at flips. These
    correlations and bindings do not prove causation, sampling or visibility.
    It also fixes frame traces that could reuse stale CPU vertices for GPU
    submissions and labels CPU-transformed trace vertices pre-clip.
    Tables are bounded, counters saturate and overflow is reported. The
    existing PFB flush, semaphore and flip-hold behavior is unchanged.
    *Tests:* the patch includes a standalone audit on/off collector fixture.
    The project's [executor fixture](../tests/gpu_audit_test.c) and
    [tests](../tests/test_gpu_audit.py) cover CPU/no-backend, fake-backend,
    WARP and D3D11 hardware-mode paths, off/on output and callback ordering,
    early returns, short batches, caps, overflow, concurrent report
    snapshots, rejection and culling. On Windows/MSVC, 65 focused Python
    cases passed, including frame-statistics, window-clip and CPU/GPU parity
    regressions; three toolkit-metadata and four standalone framework CTest
    cases also passed. Hardware mode did not log its adapter identity.
    Additional standalone and real-executor cases cover the history bound,
    expiry/flip reset, clipping scopes, depth-binding diagnostics, and
    audit-off/on guest bytes and callback ordering on CPU, WARP and available
    hardware. Coverage and limitations are in
    [FINDINGS](./FINDINGS.md#gpu-audit-instrumentation).
    *Overlap:* public PR-title and tracking-index metadata checked 2026-10-31:
    merged [#152](https://github.com/sp00nznet/xboxrecomp/pull/152) and
    [#162](https://github.com/sp00nznet/xboxrecomp/pull/162) touch related
    executor/backend work; open tracking index
    [#184](https://github.com/sp00nznet/xboxrecomp/pull/184) holds a GPU
    series. No matching audit/census PR was found by title; this was not an
    exhaustive content review. Generic accounting draws on Blood Wake's
    `src/gpu/bw_gpu_audit.{c,h}` at `e631edddfe56d22344e9f696923aeb6d78a9e7ba`;
    the MIT notice is retained and credited in
    [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).
    A refreshed read-only search on 2026-11-11 found no exact audit duplicate.
    Open #231 changes raster scheduling and merged #319 provides a reusable
    backend-contract fixture; both are coordination points rather than
    substitutes. No upstream contact was performed.
    *Before filing:* recheck upstream and coordinate with prior authors; move
    the executor integration cases into a standalone framework test, test
    Linux/pthread and other backends, assess disabled-path overhead and
    snapshot durability, and review the bounded-table loss semantics. No
    title-specific data or captured game content belongs in a contribution.
    *Status:* local patches 0025 and 0044; synthetic-tested, not prepared or filed.

29. **Associate flip dumps with frame-statistics records.**
    *Problem:* sequential framebuffer-dump names do not identify their
    `RECOMP_FRAME_STATS` flip when capture gates open or close, so a numbered
    image cannot safely be assigned a timestamp by its sequence alone.
    *Evidence:* the executor writes a gated guest-surface BMP immediately before
    recording the flip statistics; report-time dumps and skipped or failed
    captures make the two counters independent.
    *Change:* [0026-flip-id-frame-captures.patch](../patches/xboxrecomp/0026-flip-id-frame-captures.patch)
    adds default-off `RECOMP_FB_DUMP_FLIP_ID=1`. Gated flip dumps use the
    corresponding ten-digit statistics flip ID in their names. The mode
    requires frame statistics and available guest pixels, suppresses non-flip
    dumps, rejects invalid spans and oversized images, and fails explicitly
    on invalid settings, existing output files or write errors. Legacy names
    and dump behavior are unchanged when it is off.
    *Tests:* synthetic executor cases cover matching IDs and pixels, a
    reopened gate, unavailable statistics or readback, invalid input and
    existing-file protection. Benchmark fixtures check that a tagged image
    cannot be attributed to a different reviewed flip, while legacy
    reviewer-validated captures remain usable.
    *Overlap:* checked 2026-10-31. Merged
    [#156](https://github.com/sp00nznet/xboxrecomp/pull/156) introduced gated
    flip dumps; merged
    [#285](https://github.com/sp00nznet/xboxrecomp/pull/285) addresses
    readback before snapshots and coordinates with the separate
    [#184](https://github.com/sp00nznet/xboxrecomp/pull/184) GPU series. A
    title-keyword search did not find an equivalent flip-ID mapping; this was
    not an exhaustive content review.
    *Before filing:* test additional hosts and real titles, assess diagnostic
    capture cost, and establish how guest snapshots relate to asynchronous
    presentation, PVIDEO overlays and direct GPU presentation. Patch 0027
    separately records supported presenter inputs, but does not prove a guest
    BMP matches those inputs or physical scanout.
    *Status:* local patch; not prepared or filed.

30. **Investigate DAC palette writes from statically linked D3D code.**
    *Problem:* the guest NV2A register aperture is ordinary RAM and the
    `PRMDIO` register handler is a stub, so sequential DAC palette writes
    through that aperture do not build a scanout ramp.
    *Evidence:* a static scan found a conditional caller and a D3D-section
    writer using the DAC palette offsets. One unmatched retail diagnostic
    logged one writer entry at the NV2A base with an identity RGB ramp, before
    the first recorded flip; it does not prove completed writes or establish
    the ramp at the opening fade or its visible impact. The native xemu Basic
    Controls difference is reproduced by packed-stencil reconstruction
    without a gamma adjustment, so the DAC hypothesis is not its cause. See
    [FINDINGS](./FINDINGS.md#static-gamma-ramp-investigation).
    *Change:* no framework patch. A default-off title-side entry probe captures
    the candidate base and planar ramp before the writer, without changing
    presentation; it does not prove completed DAC writes. Evaluate a generic
    DAC model and opt-in presentation handling only if runtime evidence
    supports them.
    *Tests:* synthetic probe tests cover disabled behavior, RGB byte order,
    guest-state preservation, bad or guarded spans and concurrent records.
    One unreviewed actual-game entry trace exists; no synthetic DAC-model
    tests yet. A model needs index, channel ordering, partial updates,
    concurrent snapshots, unchanged guest memory, and presentation-path
    coverage.
    *Overlap:* checked 2026-10-31. Merged
    [#46](https://github.com/sp00nznet/xboxrecomp/pull/46) handles gamma
    through the D3D8 wrapper, not demonstrated guest DAC writes; merged
    [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) concerns the
    framebuffer presenter. Blood Wake's `bw_gamma.c` and xemu's `prmdio.c`
    are prior art. Keyword searches for DAC and RAMDAC found no equivalent
    upstream PR, but were not exhaustive.
    *Before filing:* verify the actual write sequence and matched ramp
    changes, establish title and hardware behavior, coordinate with #184 and
    the presentation paths, and test other hosts and titles without using
    game data.
    *Status:* planned investigation; deprioritized by the matched
    packed-stencil result; no patch or pull request.

31. **Record the actual CPU presenter input and its flip provenance.**
    *Problem:* a flip-tagged guest dump can differ from an asynchronous
    presenter's selected frame, converted pixels or PVIDEO composition.
    *Evidence:* a presenter can repeat or skip published flips, pin a guest
    surface, select a shared GPU image, or fail or occlude a submission.
    *Change:* [0027-presenter-source-captures.patch](../patches/xboxrecomp/0027-presenter-source-captures.patch)
    adds default-off Windows capture and a verifier for GDI and D3D11
    CPU-upload inputs. It records submission status and tags, refuses shared
    GPU and SDL capture, protects existing outputs and rejects incomplete or
    inconsistent captures. It does not claim visibility, scanout or pixel
    identity with a guest dump.
    *Tests:* The stale fixture call to `take_shared` was corrected to pass
    its width and height outputs. The original 17 synthetic capture cases
    passed on MSVC, including WARP and
    hardware shared rejection, CPU-upload readback, concurrent snapshots,
    repeat/skip alignment, overlays and error paths. Capture-off project
    presentation fixtures, four framework CTests and 174 integrated project
    GPU/statistics/audit/clip/presentation cases passed. Two bounded,
    unclassified retail probes verified one flip link each for GDI and D3D11
    CPU-upload; other submissions were no-client or occluded. The successful
    submissions may predate minimization. Matched scenes, physical visibility,
    shared-GPU capture and SDL validation remain open.
    *Overlap:* checked 2026-10-31. Merged
    [#156](https://github.com/sp00nznet/xboxrecomp/pull/156) covers flip
    dumps, [#220](https://github.com/sp00nznet/xboxrecomp/pull/220) PVIDEO,
    and [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) the Windows
    presenter. Merged [#285](https://github.com/sp00nznet/xboxrecomp/pull/285)
    covers backend readback and [#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
    tracks the GPU series.
    *Before filing:* review lifecycle, portability, disk usage and statistics
    durability; validate real titles and host devices, and decide how to
    support shared-GPU and SDL sources without mislabeling them.
    *Status:* experimental local framework patch; not prepared or filed.

32. **Support an optional accurate external APU DSP.**
    *Problem:* the framework fold-down cannot execute the GP/EP programs that
    implement title effects, and one physical page number can identify either
    heap RAM or the contiguous window.
    *Evidence:* Brute Force bootstraps and runs both DSP programs. Incorrect
    copy selection previously put scratch/FIFO traffic in unrelated storage.
    The final integration produced nonzero stereo PCM through menus,
    cinematics, tutorial loading, and scripted gameplay. The user later
    reported crackly, mono-sounding dialogue and gunfire while music remained
    acceptable; matched captures show substantially higher left/right
    correlation than the framework fold-down despite healthy host delivery.
    *Change:* [0030-accurate-apu-dsp-hooks.patch](../patches/xboxrecomp/0030-accurate-apu-dsp-hooks.patch)
    adds compile-time optional DSP hooks and a last-translation record for
    unaliased low names. The project DSP passes #286 heap mirror names to the
    framework resolver without synthetic address tags, while caching the
    inferred RAM/window choice for low image/stack names and alias-disabled
    fallback names. Bounds checks reject wrapped or region-crossing SGE
    entries.
    [0031-external-apu-dsp-lifecycle.patch](../patches/xboxrecomp/0031-external-apu-dsp-lifecycle.patch)
    calls the external finalizer after the frame worker joins. Builds without
    `RECOMP_EXTERNAL_APU_DSP` retain the existing fold-down and symbols.
    *Tests:* v0.18 `apu_phys` passed both mirror and alias-disabled naming
    tests, and the kernel physical-address bridge fixture passed. The project
    SGE fixture passed six 64/128 MB alias/fallback and
    window-override modes, including heap, image and stack collisions, high
    RAM, cached fallback, the actual SGE-register write hook,
    unaligned/cross-entry transfers and invalid bounds. The 128 MB host mapped the first mirror needed for the
    alias test but reported error 487 for mirror 15. Six accurate-DSP
    init/shutdown cycles check thread handles.
    Bounded v0.18 CPU and D3D11 retail smokes used the default fold-down,
    initialized XAudio2 at 48 kHz stereo with the new pacing window and
    emitted no underrun or starvation diagnostic. They did not exercise the
    external DSP or include a listening pass.
    *Overlap:* refreshed 2026-11-20. Merged #286 supplies mirror naming
    across APU, NV2A and OHCI; merged #264 handles the SSL restart gap,
    #261 and closed #269 concern allocation, while open #266 and closed
    #270 concern sequencer-off frames.
    *Before filing:* remove or design a less ambiguous no-mirror fallback,
    separate the generic hooks and lifecycle API from the GPL project DSP,
    add non-Windows concurrency coverage, and isolate the accurate-mix
    defect. Repeat retail audio validation on v0.18.
    *Status:* local framework patches; Accurate is experimental and no longer
    the project default; not prepared or filed.

33. **Run independent cleanup hooks before firmware exits.**
    *Problem:* `HalReturnToFirmware` and `HalInitiateShutdown` use
    `ExitProcess`, which skips C `atexit` handlers. Audio WAV headers and
    external workers therefore remained unfinalized.
    *Evidence:* a retail firmware-return capture previously had bytes beyond
    its RIFF size. With the hook, full APU shutdown ran and the 33.73-second
    file length exactly matched its RIFF header.
    *Change:* [0032-run-hooks-before-firmware-exit.patch](../patches/xboxrecomp/0032-run-hooks-before-firmware-exit.patch)
    currently bundles two separable changes: it runs the already-merged
    primary hook before firmware and shutdown exits, and it adds bounded
    independent hook registration while preserving that replaceable primary
    report hook. The call-site fix does not require the registry API.
    *Tests:* a native fixture covers registration, deduplication, primary
    replacement, ordering scope, and reason propagation; the retail exit path
    finalized and shut down cleanly. The Release fixture passed again on
    2026-10-31, but it calls `recomp_exit_hook_run` directly and does not
    exercise either `Hal*` exit function before `ExitProcess`.
    *Overlap:* checked 2026-10-31. Merged #161 and #215 provide the primary
    exit-hook/window foundations but do not add independent hooks or run them
    before firmware exits. On 2026-12-31 no open topic PR did either; the #184
    branch has a registry of its own (`recomp_exit_hook_add`, up to 16 hooks),
    so settle the interface there.
    *Before filing:* prepare the two existing-hook call sites first, with a
    child-process or mocked-exit fixture proving the hook runs before
    termination. Review the independent registry separately: document
    registration as startup-only, define concurrent/repeated-run behavior,
    and decide whether bugcheck paths need an additional-only runner without
    duplicating the missing summary.
    *Status:* split candidate. The existing-hook firmware call sites are the
    stronger first PR; the independent registry remains a local framework
    patch, not yet prepared or filed.

34. **Prioritize the Windows APU frame worker.**
    *Problem:* the accurate DSP stayed below one quarter of a host core, but
    a normal-priority APU worker could miss the device queue during
    logging/render stalls.
    *Evidence:* a six-buffer gameplay capture saw one device dry spell beside
    a 44.9 ms submit gap. After raising the worker and using the project's
    eight-buffer default, 115- and 260-second probes reported no underruns,
    starvation events, or refused submissions.
    *Change:* the former patch 0033 requested `THREAD_PRIORITY_HIGHEST`
    inside the Windows frame worker. It is retired from the v0.18 stack;
    the separate optional external DSP worker's priority is unchanged.
    *Tests:* the quoted Release and retail probes are v0.17 evidence.
    Synthetic v0.18 frame-pacing and lifecycle fixtures do not establish
    scheduling quality or host underrun rates.
    *Overlap:* refreshed 2026-11-20. Merged #341 now paces one 32-sample
    frame at a time and changes the worker body where this patch applies.
    Merged #344 (v0.19.0) increases the Windows default queue from four to six
    buffers but does not change worker priority. Open #445 (checked 2026-12-31)
    gives the worker the highest normal priority, as 0033 did, and a 1 ms timer. Blood Wake v0.3.0 remains direct
    MMCSS prior art. None proves that a fixed highest-priority worker is
    still needed with v0.18 pacing and Brute Force's explicit eight-buffer
    policy.
    *Before filing:* measure other titles, battery/CPU scheduling effects, and
    whether MMCSS is preferable to a fixed Win32 priority. Compare v0.18
    without 0033 against controlled alternatives rather than stacking
    scheduling policies blindly.
    *Status:* dropped from the selected stack pending measurements; do not file
    while #445 is open.

35. **Retain more queued audio before refilling.**
    *Problem:* the queue pacer waited until half of the configured maximum
    remained. Even with eight 512-sample buffers, that left only 42.7 ms at
    the low-water mark and could not cover an observed 44.9 ms host pause.
    *Evidence:* a fresh default build reproduced dry detections around a
    heavy diagnostic burst. A traced comparison saw the queue fall from
    2,048 to 1,024 samples during a 33.6 ms submit gap.
    *Change:* [0034-raise-apu-queue-low-water.patch](../patches/xboxrecomp/0034-raise-apu-queue-low-water.patch)
    changes the common XAudio2/SDL pacing low-water mark from one half to
    three quarters. With Brute Force's eight-buffer policy, pacing becomes
    3,072-4,096 samples (64.0-85.3 ms) without increasing the maximum.
    *Tests:* the framework XAudio2 fixture covers default and non-period-sized
    buffers with the new marks. The final 164.47-second rebuilt-default retail
    probe reached the tutorial-world signature and scripted input while
    reporting zero underruns, starvation events, and refused submissions; its
    WAV header finalized exactly. The complete patch stack also applied and
    verified from a fresh checkout.
    *Overlap:* refreshed 2026-12-31. Issue #259 was closed on 2026-12-07.
    Merged #341 changes intra-period frame pacing; merged #344 changes only the
    Windows default count to six. Patch 0034 applies to v0.19.0 and remains distinct:
    Brute Force explicitly selects eight buffers and raises the low-water mark
    from 2,048 to 3,072 samples without increasing its 4,096-sample maximum.
    #344 does not change that title policy.
    *Before filing:* measure multiple titles and SDL devices, and consider
    making the ratio a validated setting rather than changing the framework
    default. First repeat the host-continuity and listening gates with #341.
    *Status:* local framework patch; not prepared or filed.

36. **Define CPU writes to GPU-owned colour surfaces.**
    *Problem:* the backend readback contract assumes a GPU backend owns the
    completed colour surface. A title can instead clear through NV2A, decode a
    movie directly into the same guest allocation on the CPU, and then flip.
    Unconditional GPU readback erases that CPU image; scaled shared
    presentation publishes the stale GPU clear as well.
    *Evidence:* Brute Force opened its Microsoft, Digital Anvil and intro Bink
    files while hardware D3D11 reports showed hundreds of clears and zero GPU
    draws. No PVIDEO bank was submitted. Before the workaround, 4.5x captures
    were black. After synchronizing guest changes, bounded 4.5x captures show
    all three movie stages. One report recorded 386 guest uploads in 392 flips,
    zero conflicts and 156 accepted shared submissions.
    *Change:* no framework patch yet. The project D3D11 backend retains a
    logical guest shadow, mirrors full colour clears, and uploads a changed
    logical surface before the first GPU draw or at flip. Scaled modes filter
    that upload into the physical target before shared submission. A detected
    guest/GPU ordering conflict is reported and preserves the GPU frame.
    Checked snapshots now reconcile exact texture aliases as well; currently
    bound targets use an ordered GPU copy, and ambiguous or conflicting
    GPU-dirty overlaps reject the draw. This remains a project-side policy,
    not a generic write-notification or synchronization contract.
    *Tests:* CPU-written colour frames survive scale 1 and scale 2, both alone
    and with a later GPU overlay. The complete D3D11 matrix passes 190 cases
    on hardware and 123 with 67 hardware cases skipped under WARP. Bounded
    scale-1 and 4.5x retail opening probes retained visible movie content.
    Additional synthetic WARP/hardware cases cover exact aliases, guest
    changes, partial overlap rejection and sampling a bound target. The later
    4.5x packed-stencil check also traversed this colour path, but it was a
    stencil-correctness comparison rather than a colour-ownership validation.
    *Overlap:* checked 2026-12-31. Merged
    [#285](https://github.com/sp00nznet/xboxrecomp/pull/285) establishes
    backend readback before snapshots but does not define guest writes after a
    GPU clear. Tracking index
    [#184](https://github.com/sp00nznet/xboxrecomp/pull/184) covers the GPU
    series. Its
    [`d08e117`](https://github.com/sp00nznet/xboxrecomp/commit/d08e117289352b4544bf1c8d607d1de51373e62d)
    head commit centralizes when a GPU render target may be sampled as a
    texture; it does not detect or order CPU writes into guest backing memory.
    Merged
    [#220](https://github.com/sp00nznet/xboxrecomp/pull/220) covers PVIDEO,
    which this Bink path did not use.
    *Before filing:* design a generic ownership/write-notification contract
    instead of requiring a backend to poll guest bytes. Cover partial CPU
    writes, writes between multiple GPU batches, clear masks and rectangles,
    render-target aliases, races, non-Windows backends and page-protection
    interactions. Preserve the CPU reference path.
    *Status:* framework gap with a tested project-side workaround; not
    prepared or filed.

37. **Preserve both HRTF output channels for a mono source.**
    *Problem:* the VP records a voice's source width before filtering. HRTF
    accepts a duplicated mono input and produces distinct left and right
    samples, but the following bin mixer still selected with
    `bin_index % source_channels`. For a one-channel source that always chose
    HRTF output zero and copied its left result into every route.
    *Evidence:* a synthetic mono multipass voice with HRTF coefficients that
    emit `+1` left and `-1` right routed `+1/+1` before the fix. Corrected
    Brute Force retail generation `20261030-142754-81f8c6e6` reached a
    rendered Quick Campaign world and used 3D-list voices 25-31 with HRTF
    routes in bins 6-10. In a clean scripted firing interval, matched
    fixed/baseline/fixed captures had left/right correlation
    `0.415/0.542/0.422` and side-to-mid RMS ratios
    `0.641/0.544/0.636`. The two fixed legs and baseline reported no
    starvation, refused submissions, underruns, clipping, or bounded 32/256
    frame holes. These are signal measurements, not a listening verdict.
    *Change:* merged
    [#298](https://github.com/sp00nznet/xboxrecomp/pull/298) tracks the
    post-filter output width and uses two channels after HRTF succeeds. It is
    a generic bug fix with no title addresses or opt-in switch.
    *Tests:* the standalone `apu_vp` fixture now requires the synthetic
    `+1/-1` result; the unpatched negative control fails as `+1/+1`.
    On 2026-10-31 the isolated patch applied to current upstream `main` and
    its Release `apu_vp` CTest passed on MSVC; the same test-only change on
    unmodified `main` failed with the expected `+1/+1` diagnostic. The
    project fixture also passed after a final Release rebuild. The corrected
    retail A/B/A above exercises the real 3D/HRTF route. Focused
    audio/build/launcher tests passed 144 cases; the user's gameplay listening
    pass found the fixed Simple path improved but not fully correct, and the
    residual issue was not isolated before audio work was deferred. The v0.17
    integration verifies framework tree
    `131abd8d1f4559bb36dba4391e4c644925cff5df`; these results do not replace
    cross-title testing.
    *Overlap:* checked 2026-11-10. Merged
    [#67](https://github.com/sp00nznet/xboxrecomp/pull/67) supplies the
    all-mixbin fallback, and merged
    [#217](https://github.com/sp00nznet/xboxrecomp/pull/217) enables HRTF and
    other voice fixes; neither updates the channel count after HRTF.
    The same source-channel selection remains in current xemu and xemu
    v0.8.139. No matching HRTF correction was found in current open PR
    metadata or affected code; tracking index
    [#184](https://github.com/sp00nznet/xboxrecomp/pull/184) still selects
    bins with the pre-HRTF source width.
    *Follow-up:* coordinate a separate xemu correction so the shared defect is
    not fixed incompatibly. Additional HRTF titles and stereo-source coverage
    remain desirable follow-up, not a reason to bundle unrelated audio
    changes.
    *Correction (2027-01-01):* the retail comparison above does not show a left
    and a right. Its side signal stayed the same and only the middle became
    quieter. The fixture numbered the four routes 6, 7, 8, 9, while DirectSound
    programs 6, 8, 7, 9, so the merged change still gives both front speakers
    the left ear. Open [#491](https://github.com/sp00nznet/xboxrecomp/pull/491) corrects that, and open [#481](https://github.com/sp00nznet/xboxrecomp/pull/481) the sign of
    the filter's bytes; this title needs both, and both are selected since that
    day ([FINDINGS](FINDINGS.md#2027-01-01-every-positioned-sound-comes-out-in-the-middle)).
    *Status:* merged in v0.17.0; local patch 0035 was removed.

38. **Correct and configure the `XC_VIDEO` EEPROM setting layout.**
    *Problem:* the framework defines `XC_VIDEO` flags as low-bit values and
    returns them directly. Xbox title wrappers commonly read the video-user
    settings from the high word; a framework comment currently describes the
    value as widescreen and HDTV enabled even though such a wrapper observes
    neither.
    *Evidence:* Brute Force retail generation
    `20261030-142754-81f8c6e6` queries setting index 8 at guest
    `0x002F2AF6`, shifts the result right by 16 and masks it with `0x5F`.
    The selected framework returns `0x00000003`, so the wrapper reads zero.
    Its checked direct readers do not use the widescreen bit, so this defect
    does not itself explain or enable Brute Force widescreen. Independent
    [EEPROM documentation at
    `426736c`](https://github.com/feudalnate/Original-Xbox-Data-Structures/blob/426736c0fd957ba509eb98a7106a0ee16e338fad/EEPROM/README.md#video-flags)
    places widescreen, 720p, 1080i, 480p, letterbox and 60 Hz at raw bits
    `0x00010000`, `0x00020000`, `0x00040000`, `0x00080000`,
    `0x00100000` and `0x00400000`. The
    [DirectXbox analysis at
    `530e8d1`](https://github.com/bechapm/DirectXbox-Recomp-D3D9/blob/530e8d1f2f2d7108e3744323a073935fadfb392d/docs/technical/widescreen-and-resolution.md)
    independently records the same `>> 16 & 0x5F` wrapper in Burnout 2 and
    recommends a 4:3 compatibility default.
    *Change:* v0.17.0 corrects the EEPROM/user-preference flags to their raw
    high-word positions. Merged
    [#320](https://github.com/sp00nznet/xboxrecomp/pull/320) adds exact-value
    `RECOMP_VIDEO_WIDESCREEN=1` and `RECOMP_VIDEO_480P=1` opt-ins rather than
    silently forcing every title into widescreen or progressive scan. The
    default remains NTSC 4:3 480i/60. Brute Force camera hooks remain
    title-specific.
    *Tests:* the Release EEPROM fixture passed its default, widescreen, 480p,
    combined and zero-is-off cases. It queries `XC_VIDEO` through the real
    kernel path and preserves unrelated setting behavior.
    *Overlap:* checked 2026-11-10. Merged
    [#216](https://github.com/sp00nznet/xboxrecomp/pull/216) adds other EEPROM
    settings but does not correct or configure this `XC_VIDEO` layout. No
    open issue or PR implementing that correction was found.
    [#137](https://github.com/sp00nznet/xboxrecomp/pull/137) is a closed
    launcher option to hide a widescreen setting, not an EEPROM-layout fix.
    The two external documents above are evidence, not code copied into this
    project.
    *Follow-up:* validate both opt-ins through a retail wrapper before making
    either a launcher default. Keep host presentation size, guest camera
    behavior and EEPROM preferences as separate controls.
    *Status:*
    [#301](https://github.com/sp00nznet/xboxrecomp/issues/301) closed on
    2026-11-06 after the encoding fix entered v0.17.0. #320 is merged in
    v0.18.0 and is no longer cherry-picked separately.

39. **Make GPU output-picture sizing aspect-aware.**
    *Problem:* the shared D3D11 presenter can fit an independently sized
    source by its own dimensions, but `gpu_present_output_size()` always
    reports the largest 4:3 rectangle. Native render sizing therefore has no
    generic way to request the physical dimensions for a 16:9 or ultrawide
    picture.
    *Evidence:* patch 0028 added independent shared-source dimensions and the
    4:3 query for Brute Force internal scaling. The proposed widescreen path
    can submit a wide source, but using that query to size it would retain
    the 4:3 bound. Blood Wake computes one requested picture aspect and uses
    it consistently for target sizing and presentation. The local fixed
    diagnostic-output path also previously treated the whole client as the
    4:3 picture, producing an incorrect native scale for letterboxed output.
    A local fixture now confirms that 1280x960 and 1600x960 clients both
    produce the same 1280x960 query result, although their fitted 16:9 and
    64:27 pictures differ. A later shared-frame rejection can also choose the
    CPU picture after projection, so sizing alone is not a frame/epoch and
    fallback contract.
    *Change:* the project backend now fits fixed diagnostic dimensions to
    4:3, matching the existing live 4:3 query; no framework patch changed.
    For widescreen, add an aspect-aware output-size query or
    presenter contract, keeping 4:3 as the default. The backend supplies its
    requested picture aspect; window fitting, resize and dimension limits are
    framework-owned. Guest readback dimensions remain a separate backend
    contract.
    *Tests:* synthetic client rectangles at 4:3, 16:9, 64:27, portrait and
    zero/minimized sizes; resize transitions; invalid aspects; submitted
    source dimensions; exact regression coverage for the existing 4:3
    output and CPU fallback. Local synthetic tests now cover 3840x2160 and
    portrait fixed bounds, a hidden 600x800 live presenter resize, the 4:3
    size collision, and shared-frame fallback on WARP and the default
    hardware adapter; they do not implement or validate widescreen.
    *Overlap:* checked 2026-11-11.
    [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) supplies the
    merged scalable D3D11 presenter, while tracking
    [#184](https://github.com/sp00nznet/xboxrecomp/pull/184) now includes
    title-facing aspect heuristics such as
    [`7b38f1c`](https://github.com/sp00nznet/xboxrecomp/commit/7b38f1c4250fa50eb7997d5f4ce78673de7ce086)
    and
    [`d45e030`](https://github.com/sp00nznet/xboxrecomp/commit/d45e030d31137cff10c5bb9db4c7b4d720ace48b),
    plus D3D11/Metal backend seams. Those classify and stretch selected
    draws inside padded targets; they do not provide a general
    requested-picture aspect to the presenter. Closed
    [sp00nznet/xboxrecomp#137](https://github.com/sp00nznet/xboxrecomp/pull/137)
    is not a presentation implementation.
    *Before filing:* design this with #184's multi-backend ownership, define
    whether the API uses a ratio or validated dimensions, and retain GDI,
    PVIDEO and pinned-framebuffer fallbacks.
    *Status:* planned framework extension; not patched or filed.

40. **Deliver ordered application metadata through the pushbuffer executor.**
    *Problem:* a backend cannot reliably infer title-defined 2D, movie and
    special-copy boundaries from raster state alone. The executor has no
    generic opt-in path for inert, title-generated metadata that stays
    ordered with surrounding draws.
    *Evidence:* Blood Wake wraps its verified overlay flush and movie quad
    with tagged `NV097_NO_OPERATION` parameters. Its carried executor sends
    those values to a singleton callback, allowing the backend to pillarbox
    only protected 2D while transparent 3D in the same high-level layer stays
    wide. Brute Force currently has no equivalent path.
    *Change:* no patch yet. Generalize the idea into a namespaced,
    registered metadata/filter hook or an optional backend entry. The
    framework owns ordering and dispatch; each title owns its tag, emission
    sites and meaning. With no registration, ordinary behavior remains
    unchanged. The backend bounds a lost end marker by resetting state at
    flip.
    *Tests:* synthetic streams with metadata before, between and after draws;
    JUMP, CALL/RETURN and ring-wrap order; absent and rejected registrations;
    ordinary NOP values; multiple frames and reset behavior. The fixture
    must not contain game addresses or data.
    *Overlap:* checked 2026-10-31. #222 records NOP state but does not expose
    an ordered title-metadata callback, and #184's backend seam does not
    document one. Closed
    [#219](https://github.com/sp00nznet/xboxrecomp/pull/219) is related
    pushbuffer scan/wrap work, not the classification protocol. No public PR
    implementing Blood Wake's exact Hor+ chain was found.
    *Before filing:* choose a collision-resistant registration contract,
    confirm how the walker treats NOPs on every path, coordinate with #184,
    and keep the Blood Wake-specific `0xB1D3` tag out of the framework.
    *Status:* planned framework extension; not patched or filed.

41. **Report serial raster batches as one worker.**
    *Problem:* on Windows, `xf_rows_parallel` returns through its serial
    below-threshold path without updating `s_raster_last_workers`. A small
    batch after a parallel batch is rendered serially but reports the stale
    parallel worker count. The POSIX branch already records one worker.
    *Evidence:* on the v0.17.0 integration, the existing Release
    `nv2a_raster_batch` fixture rendered 2,944 covered pixels with zero wrong
    pixels, then failed because the below-threshold batch reported four
    workers instead of one.
    *Change:*
    `0037-report-serial-raster-worker.patch` (retired in the v0.19 rebase)
    sets the diagnostic to one immediately before the Windows serial loop.
    This is a generic reporting bug fix and does not change raster output,
    scheduling thresholds, or synchronization.
    *Tests:* the existing fixture first exercises and reuses the four-worker
    pool, then draws two 40x40 quads below
    `NV_RASTER_MT_MIN_PIXELS`; it now passes its pixel and worker-count checks
    in Release. The integrated framework's complete Python tool suite and the
    other focused native fixtures also pass.
    *Overlap:* checked 2026-11-10 through #321. No exact PR or issue was
    found. Open #231 changes raster scheduling more broadly and is not a
    substitute for correct telemetry on the current serial path.
    *Before filing:* extract the one-line fix from the local series, rerun the
    existing fixture on Windows and POSIX, and request approval before opening
    a PR.
    *Status:* closed. [#371](https://github.com/sp00nznet/xboxrecomp/pull/371) merged in v0.19.0 with the same change; local
    patch 0037 was dropped.

42. **Keep the display awake only while a game window is active.**
    *Problem:* controller input does not reset Windows' keyboard/mouse display
    idle timer. A long controller-only session can therefore let the monitor
    power down even though the game is active; a process-wide unconditional
    hold would instead keep the display awake while the game is minimized or
    in the background.
    *Evidence:* source inspection of Blood Wake v0.3.3 at `6292340` shows its
    framebuffer-window thread holding
    `ES_CONTINUOUS | ES_DISPLAY_REQUIRED` only while the top-level play window
    is foreground and not minimized, then releasing to `ES_CONTINUOUS` on
    background, minimize, and close. This is prior-art evidence of a host
    policy, not a Brute Force runtime report.
    *Change:* [0039-foreground-display-awake.patch](../patches/xboxrecomp/0039-foreground-display-awake.patch)
    independently implements generic Windows behavior behind exact-value,
    default-off `RECOMP_DISPLAY_AWAKE=1`. It resolves child and foreground
    windows to top-level hosts, updates only on state changes, releases on
    close, and reports and retries failed API calls. Non-Windows behavior is
    unchanged. The idea is credited to Blood Wake; no code or title-specific
    `BW_*` policy was copied.
    *Tests:* a Windows fixture with substituted window and execution-state
    calls covers disabled, invalid, foreground, background, minimized,
    restored, repeated-tick, child/host, close and API-failure cases, including
    failed acquire/release retry and shutdown.
    *Overlap:* exact PR/issue searches for `SetThreadExecutionState`,
    `ES_DISPLAY_REQUIRED`, display-awake, and screensaver behavior found no
    xboxrecomp equivalent through 2026-11-10. The full PR-title and #184 index
    refresh on 2026-11-11 still found no equivalent. Blood Wake's
    implementation is the identified prior art; no upstream interaction was
    made for this work.
    *Before filing:* ask Blood Wake's authors whether they intend to upstream
    it, test the framework's hosted and standalone Windows topologies, decide
    whether SDL owns a separate cross-platform policy, and request approval
    before filing.
    *Status:* local default-off framework patch; synthetic-tested, not filed.

43. **Offer fixed-function and point batches to capable GPU back ends.**
    *Problem:* the extended interface can hand vertex-program batches to a
    backend before CPU transformation, but fixed-function batches still run
    their transform and lighting on the NV2A thread. Primitive types below
    triangles are rejected before a backend can handle them.
    *Evidence:* Brute Force's interface and D3D11 backend have no optional
    fixed-function or point-batch entries. A partial retail audit recorded
    174 line-list requests with 696 vertices and no point requests; it did
    not measure fixed-function cost and does not prove points are absent in
    other scenes. Blood Wake v0.3.1 extends its corresponding interface with
    matrices, lighting, material and fog state for fixed-function batches,
    plus point size, sprite coordinates, winding, optional acceptance, and
    verification readback for point sprites.
    *Change:* no local patch. If evidence justifies it, adapt only the generic
    optional interface and executor semantics behind separate default-off
    `RECOMP_*` controls. Keep the CPU transform and CPU point expansion as
    fallbacks and correctness references. Brute Force's backend would
    implement the D3D11 shaders within its existing surface, readback,
    scaling, and synchronization ownership. Line primitives are a separate
    gap; Blood Wake's point path does not solve the observed line requests.
    *Tests:* compare CPU and fake-backend fixed-function outputs across
    matrices, lighting classes, material colors, fog modes, raw/gathered
    attributes, rejection, and constant state. Point fixtures need fixed and
    shader-written sizes, clamping, behind-eye rejection, winding/culling,
    stage-3 sprite coordinates, anti-alias scaling, readback, and disabled or
    unsupported fallback. D3D11 WARP and hardware frames must match the CPU
    reference within documented precision.
    *Overlap:* #184 remains the coordination point for GPU-backend interface
    work. Current Blood Wake is direct prior art; the broad upstream snapshot
    through #321 did not establish that its newer contract has been proposed
    independently.
    *Before filing:* census fixed-function batches and cost on the fresh
    v0.17 retail generation, establish whether point or line pixels are
    visible, coordinate the versioned structure with items 12-14 and #184,
    ask Blood Wake's authors about upstream plans, and retain every CPU
    reference route.
    *Status:* planned investigation; no patch or upstream action.

44. **Recover a lost or changed Windows audio output off the frame worker.**
    *Problem:* the framework XAudio2 output has no general device-rebuild
    worker. Reopening a lost/default-changed endpoint synchronously on the
    real-time APU path can stall generation, while silently accepting a dead
    device produces success-shaped audio loss.
    *Evidence:* source inspection finds no Brute Force rebuild lifecycle.
    Blood Wake v0.2.5 moves stalled-device reconstruction to a normal-priority
    COM worker, and v0.3.0 adds MMCSS sound-thread policy and a shared-mode
    WASAPI output. Brute Force has not reproduced a host-device-loss failure;
    its unresolved narrow/crackly listening result is not evidence of one.
    *Change:* deferred. Preserve XAudio2 as a reference while defining an
    explicit output state machine, one off-thread rebuild job, cancellation
    and join behavior, and surfaced failure. Treat WASAPI as a separately
    selectable backend rather than coupling recovery to a latency change.
    *Tests:* substitute endpoint discovery and output APIs to cover default
    changes, removal, rebuild failure/success, repeated notifications,
    concurrent submission, shutdown during rebuild, COM lifetime, bounded
    queue behavior, and unchanged PCM ordering. Hardware tests should record
    endpoint format, latency, discontinuities, underruns, and recovery time;
    they cannot replace the human listening gate.
    *Overlap:* audio PRs #266 and #270 concern sequencer-active behavior, not
    host output recovery. Blood Wake is the identified implementation prior
    art; its patched APU and DSP components carry LGPL/GPL obligations that
    must be reviewed per file.
    *Before filing:* leave deferred until audio work resumes, recheck current
    upstream then, ask Blood Wake's authors about contribution plans, split
    generic recovery from title/DSP policy, and validate on multiple Windows
    versions and endpoint types.
    *Status:* superseded by item 72 (patch 0067), which opens the output again
    after the device is lost. Nothing is left open here.

45. **Stop safely when the Windows presenter loses its device or resources.**
    *Problem:* the separate presenter device could encounter removal/reset or
    fail a resize, present, or keyed-mutex ownership transition without a
    deterministic boundary for outstanding GPU work and shared frames.
    *Evidence:* source review identified those independent producer and
    presenter boundaries. Fault-injected synthetic Windows tests exercise
    them; no retail device-loss incident or automatic recovery is claimed.
    *Change:* [0038-presenter-device-loss.patch](../patches/xboxrecomp/0038-presenter-device-loss.patch)
    is a generic, default-on correctness fix: it reports the operation,
    HRESULT and device-removed reason and fails closed on device loss or
    unrecoverable runtime presenter/ownership errors. Non-device initial
    setup and shared-open errors retain GDI/CPU fallback. Fault injection is
    compiled into the fixture only. Project-side producer checks and its
    bounded work queue remain in `src/`; neither patch skips synchronization.
    *Tests:* 19 presenter-capture fixture cases passed with WARP and the
    available hardware adapter, including injected initialization, shared
    open/acquire/release, resize, back-buffer, render-target and Present
    failures. Pending/completed markers verify fatal paths do not resume.
    Existing capture-off presentation paths also run. These simulations do
    not test driver removal races, other adapters or device recreation.
    *Overlap:* the refreshed read-only check on 2026-11-11 identified
    merged #215's Windows presenter, #220's PVIDEO work, #285's snapshot
    ordering and #306's backend contract under tracking index #184.
    No new upstream contact was made for this work.
    *Before filing:* recheck current upstream and prior art, split and review
    fail-stop policy from any future recovery design, and test actual loss,
    resizing, shutdown and pending guest-visible work on multiple drivers.
    Request approval before filing or commenting.
    *Status:* local framework patch; synthetic-tested, not prepared or filed.

46. **Expose allocation lifetimes and checked texture snapshots.**
    *Problem:* a backend caching a guest texture cannot distinguish a reused
    tracked allocation from its previous occupant, infer a guest-managed
    suballocation from parent pages, or safely rely on a page query followed
    by an unchecked copy. Colour-surface output writes also need a checked
    failure path. A CPU decoder that rereads guest memory can consume bytes
    different from those validated by the backend.
    *Evidence:* source inspection and synthetic guard, reprotection,
    allocator-reuse, reset, byte-rewrite and colour-alias cases demonstrate
    these boundaries. They are not a retail write trace or evidence that
    concurrent snapshots are atomic. A 2026-11-13 Windows write-watch
    feasibility probe found that a 64 KiB write-watched `VirtualAlloc`
    reported one dirty 4 KiB page, while an ordinary allocation and a
    pagefile-backed mapped view both failed `GetWriteWatch` with error 87.
    The framework uses mapped views for main RAM plus its mirrors and for the
    contiguous/tiled alias pair, so `MEM_WRITE_WATCH` cannot observe the
    current backing stores. Per-view protection cannot provide a physical-page
    dirty signal across those aliases.
    *Change:* [0041-texture-snapshots-and-bounds.patch](../patches/xboxrecomp/0041-texture-snapshots-and-bounds.patch)
    adds a checked non-P8 immutable-buffer CPU decoder, tracked heap and
    contiguous allocation identities with remaining extents, mapping
    generations and an explicit logical-range registry. Follow-up
    [0043](../patches/xboxrecomp/0043-checked-snapshot-lifetimes.patch)
    rechecks parent identity and generation during registration, recognizes
    mirrored RAM and tiled contiguous parents, and rejects decoder
    input/output overlap. These generic APIs are inert until used; checked
    decoder behavior is a safety fix. The project D3D11 backend uses checked
    snapshots and compares exact bytes by default, while
    `RECOMP_GPU_TEXTURE_BOUNDS=1` separately opts
    into requiring registered logical extents. Owners must unregister a
    logical suballocation before reuse. Exact colour aliases reconcile guest
    changes or use a bound-target GPU copy; unsafe GPU-dirty overlaps reject.
    The Windows project backend preflights colour output and uses
    exception-guarded writes rather than the debugger-oriented
    `WriteProcessMemory`, which can override executable read-only protection.
    Failed or partial output invalidates the alias; failure or an observed
    post-copy race stops a tracked flip. Concurrent reprotection remains
    non-atomic and may consume a newly set guard or leave a partial write.
    *Tests:* the v0.18 Release `memory_regressions` fixture passed all six
    configurations, combining split and whole reuse, merged-slot lookup,
    protected-page reuse and changed allocation identities with logical-range
    invalidation. Earlier v0.17 framework decoder and project WARP/hardware
    fixtures cover tracked and mirrored/tiled parents, unknown parents,
    logical-range replacement, reset, decoder overlap, checked source and
    palette spans, guards, reprotection, rewrites, freed and short-pitch aliases,
    raced colour-shadow boundaries, read-only/guarded and partial colour
    writes with retry, padded rows, and CPU/GPU decoding. They do not prove
    race-free guest-write ordering,
    register every title allocation, cover other platforms/drivers or measure
    title throughput.
    *Overlap:* the last recorded checks in this worklist cover #184 and
    #306's backend contract on 2026-11-11 and #261/#269/#286's related
    physical-page identity on 2026-11-10. The 2026-11-20 v0.18 review also
    found merged #268/#330/#337 in the heap-split, address-order and reused
    page-protection paths; the rebase preserves those semantics. A read-only
    2026-11-13 scan of the
    500-PR upstream listing found no title/body match for write watching,
    dirty pages, guest writes, allocation lifetimes or texture snapshots. No
    upstream contact was made. Checked 2026-12-31: three open PRs change the block
    lookups and tables that 0041 and 0064 extend: [#483](https://github.com/sp00nznet/xboxrecomp/pull/483) (a lookup steps over
    blocks above the address), [#484](https://github.com/sp00nznet/xboxrecomp/pull/484) (freed contiguous memory is reused) and
    [#515](https://github.com/sp00nznet/xboxrecomp/pull/515) (the reclaim table no longer fills up). None adds lifetimes or
    snapshots, but #484 and #515 conflict with the local stack. Settle 0041 and
    0064 on them before proposing anything.
    *Before filing:* recheck current upstream, agree on cross-backend
    ownership/write-notification and explicit suballocation lifetime, test
    reset and concurrent writes on other platforms and titles, and run a
    same-generation A/B/A cost and matched-image campaign. Request approval
    before coordination or filing.
    *Status:* local framework patches plus project-side use; synthetic-tested,
    not prepared or filed. The Windows write-watch shortcut is closed as
    incompatible with the current aliasing memory layout; no patch or switch
    was added.

47. **Bound verification and stalled-work diagnostics.**
    *Problem:* GPU vertex verification can silently skip unavailable or
    failed readback, and a long event-driven flush wait gives little evidence
    about its last hold state. Shader preparation may also remain pending
    without identifying whether work was queued, compiled or failed.
    *Evidence:* synthetic missing/failed-readback and held-flush cases
    exercise the diagnostic paths; they do not establish the root cause of
    any particular title loading hang.
    *Change:* [0042-bounded-nv2a-diagnostics.patch](../patches/xboxrecomp/0042-bounded-nv2a-diagnostics.patch)
    reports at most 16 verification skips when verification is enabled, and
    offers default-off `RECOMP_NV2A_WAIT_DIAG=1` with at most eight
    prolonged PFB wait reports. The project backend independently offers
    default-off `RECOMP_GPU_SHADER_DIAG=1` with at most 32 vertex-preparation
    events. None completes a wait, acknowledges a flush, or forces shader
    synchronization.
    *Tests:* on v0.18 the six backend tests include #332's clear/present case
    and force 23 verification skips to verify the 16-report cap; the seven
    event-wait tests check off/on reporting, cap, flip hold and real
    acknowledgement. Earlier v0.17 project fixtures check off, invalid,
    queued, compiled, ready and injected event-creation failure diagnostics.
    No title hang, actual device removal or prolonged real shader compile was
    reproduced.
    *Overlap:* the read-only search through #345 and tracking index #184 was
    refreshed on 2026-11-20. Merged #247 supplies generic long-wait logging,
    #319 supplies a backend-contract fixture, and #332 adds the adjacent
    clear/present test retained by the rebase; none duplicates
    the bounded verification, PFB-hold or shader-preparation diagnostics.
    Open [#444](https://github.com/sp00nznet/xboxrecomp/pull/444) (checked 2026-12-31) lets the watchdog list every live guest
    thread's stack, which is adjacent. No upstream contact was made for this
    work.
    *Before filing:* refresh the overlap search, separate verification,
    wait and project-backend diagnostics into independently reviewable
    changes, validate prolonged cases and log volume on real workloads, and
    request approval for upstream interaction.
    *Status:* local framework patch and project diagnostics; synthetic-tested,
    not filed.

48. **Preserve host timing for live controller commands.**
    *Problem:* `RECOMP_PAD_LIVE` lines carry only a button and optional hold.
    The runtime reads and schedules a line at the current pad clock only when
    the title next polls the controller. A command appended on time by a host
    controller can therefore be queued seconds late if the guest temporarily
    stops polling, so live input cannot preserve a reviewed host timeline.
    *Evidence:* the retained `desktop3` texture-index campaign on generation
    `20261111-084222-7bdb6e56` kept controller dispatch drift below 93 ms, but
    its final two commands acquired about 1.8-3.7 seconds of runtime queue
    drift. Source inspection confirms `pad_script_apply` calls
    `pad_live_poll`, which assigns the current runtime pad time after reading
    an untimed line. The later `desktop4` title-side route ended commands
    earlier and kept all runtime pair drift below 140 ms. This observes the
    scheduling boundary; it does not prove that every title has long
    controller-poll gaps. The caller-corrected `desktop9` repeat dispatched
    the final 45-second command within 78 ms across its only completed pair,
    but runtime acknowledgement differed by 1,656 ms. The earlier-ending
    route therefore reduces but does not eliminate the generic timing loss.
    *Change:* no framework patch exists. The title benchmark currently omits
    its late reversals and leaves a stationary-camera measured tail. A generic
    candidate would add an explicitly timed or armed live batch while keeping
    existing untimed lines backward-compatible. Any behavior-changing mode
    should use a default-off `RECOMP_*` interface rather than title names.
    *Tests:* add a synthetic input fixture that appends timed commands while
    guest polling is paused, resumes polling, and verifies original schedule,
    order and acknowledgement. Cover existing untimed syntax, partial lines,
    invalid/retrograde times, multiple commands, shutdown and pad-clock
    reset. Such a fixture would not establish title scene matching or host
    input latency.
    *Overlap:* every pull request and
    [sp00nznet/xboxrecomp#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
    were checked on 2026-11-13. No timed-live-input candidate was found.
    Merged
    [sp00nznet/xboxrecomp#144](https://github.com/sp00nznet/xboxrecomp/pull/144)
    introduced the current live path and is the implementation to extend.
    *Before filing:* define a portable timestamp/arming contract, preserve
    old files and interactive use, build the synthetic fixture, validate a
    second title, refresh overlap, and request approval before any upstream
    issue, PR or comment.
    *Status:* planned generic framework enhancement; no patch prepared or
    filed. The current workaround is title-side only.

49. **Preserve single-CPU scheduling assumptions for guest worker queues.**
    *Problem:* guest title threads normally run as independent host threads.
    Brute Force queues loader work to a guest worker and polls its completion
    byte through zero-delay `KeDelayExecutionThread`. On the console that
    yield and the worker share one CPU; on an unpinned multicore host the
    poll can execute hundreds of millions of times and intermittently never
    reaches the first movie. Pinning both threads to one host core reduces but
    does not eliminate the failure because `SwitchToThread` can immediately
    resume the poller when the worker is not ready at that instant.
    *Evidence:* retained failures stopped at 12-14 zero-draw flips while
    vblank and host/device threads continued. The strongest earlier failure
    logged 545,629,948 ordinal-99 calls out of 551,340,537 total. A bounded
    title hook identified return `0x00265B87`, duration zero and
    non-alertable mode. Generated-code inspection resolves it to
    `sub_00265AD0`: it queues `sub_00265900` to the worker loop
    `sub_00264620`, then polls byte `+5` until the worker clears it. A
    successful unpinned boot still reached 14,211,264 ordinal-99 calls in its
    last pre-movie periodic summary. With `RECOMP_GUEST_CPUS=one`, ordinal 99
    fell below the six reported ranks and four bounded boots reached movie
    draws. That evidence was not sufficient: on 2026-11-20 the third attempt
    of a no-capture renderer campaign again stopped at two flips and zero
    draws while ordinal 99 dominated roughly one billion calls. The
    interrupted renderer campaign is invalid.
    *Change:* local patch 0047 adds default-off
    `RECOMP_ZERO_DELAY_SLEEP=1`. Zero-interval `KeDelayExecutionThread` calls
    use a 1 ms `Sleep`/`SleepEx` backoff; unset, empty or `0` retains
    `SwitchToThread`, and invalid values abort. Brute Force selects the option
    together with `RECOMP_GUEST_CPUS=one` in direct startup and `build.py`,
    while explicit values remain overrides. The patch contains no title
    address or guest layout. A prior immediate-handoff experiment did not
    remove the retail poll and remains discarded.
    *Tests:* new `tests/kernel_zero_delay` pins a higher-priority poller and
    lower-priority queued worker to one core. It verifies a measurable
    configured backoff and worker completion; disabling the option
    deliberately fails the backoff assertion. Project tests cover both title
    defaults, explicit overrides and benchmark recording. Rebuilt executable
    `f717c74980d81e506272f71f7c3135ebd68017d90753cb783d0e64060d9ffc7a`
    reached first movie draws at 6.787, 7.329 and 7.232 seconds in three
    no-retry D3D11 checks; the first continued through operator-confirmed Basic
    Controls. These short runs reopen the renderer diagnostic but do not prove
    long-session reliability or performance.
    *Overlap:* refreshed on 2026-11-20 across all 500 available pull requests,
    listed issues and tracking index
    [sp00nznet/xboxrecomp#184](https://github.com/sp00nznet/xboxrecomp/pull/184).
    Merged
    [sp00nznet/xboxrecomp#192](https://github.com/sp00nznet/xboxrecomp/pull/192)
    already provides `RECOMP_GUEST_CPUS=one`, the optional guest scheduler and
    their synthetic fixtures. Closed
    [sp00nznet/xboxrecomp#208](https://github.com/sp00nznet/xboxrecomp/pull/208)
    overlaps that scheduler. Merged
    [sp00nznet/xboxrecomp#226](https://github.com/sp00nznet/xboxrecomp/pull/226)
    changes alertable file-I/O APC delivery, not this non-alertable
    zero-duration path. Open [#485](https://github.com/sp00nznet/xboxrecomp/pull/485) and [#486](https://github.com/sp00nznet/xboxrecomp/pull/486) (checked 2026-12-31)
    change `RECOMP_GUEST_LOCK` in the same file: a new thread queues behind its
    creator, and a short call at DISPATCH keeps the guest CPU. Neither changes
    the zero-duration delay. No upstream interaction was performed.
    *Before filing:* validate another title with the producer/worker pattern,
    test POSIX timing tolerance, compare the option with the merged guest
    scheduler, refresh overlap and coordinate with that scheduler's owner.
    Request explicit user approval before any issue, pull request or comment.
    *Status:* default-off local framework candidate selected by this title;
    synthetic validation and three bounded retail startup checks pass. Not
    filed.
    *Update 2026-12-15:* the worker this item's poller waits on exits when
    its wait-any meets a counted but unfilled handle slot, which would
    leave the poller spinning exactly as observed; item 64 (patch 0061)
    addresses that cause. Revisit whether this backoff is still needed
    once item 64 has retail evidence.

50. **Use a Vulkan exemplar to evolve the official backend and host
    presentation contracts.**
    *Problem:* official `Nv2aBackend` intentionally lacks register-combiner
    state, texture stages 1-3, durable failure and several lifecycle and
    capability details needed by a complete GPU renderer. The local extended
    seam proves those needs but bundles them too broadly for the accepted
    upstream direction. Separately, the Windows presenter accepts a D3D11
    keyed-mutex source; a Vulkan backend can use CPU readback for bring-up but
    cannot preserve scaled native output through that D3D11-specific route.
    *Evidence:* the pinned v0.18 base includes merged
    [#319](https://github.com/sp00nznet/xboxrecomp/pull/319), whose reusable
    fake backend checks callback order, exactly-once delivery, borrowed-data
    copies, thread ownership, registration, replacement and removal without
    changing the production API. In
    [#306](https://github.com/sp00nznet/xboxrecomp/issues/306), the maintainer
    chose to retain and grow `Nv2aBackend` one synthetic-test PR at a time,
    keep full D3D11/Metal renderers downstream for now, forbid a GPU round
    trip per draw, document callback threading, and keep presentation as a
    host service. Before this milestone the project source had only D3D11 and
    null backends; scaling, GPU texture decode, queries, generated shaders and
    shared presentation remain D3D11-specific. The downstream Vulkan 1.3
    backend now proves transactional startup, official base callbacks,
    bounded submission, exact 2D/cube texture reuse, compatible color-target
    aliases, CPU-transformed four-stage register combiners, precise visibility
    and mandatory readback without putting Vulkan objects in the executor or
    presenter. Checked surface/texture layouts, allocation-stable guest
    snapshots, texture filter/LOD decoding and the default combiner constructor
    are proven D3D11/Vulkan extractions. The render-scale configuration and
    physical-size authority is now separated from its D3D11 resolve passes
    and shared by both backends. Downstream fixed-scale Vulkan rendering hands
    physical completed images to the unchanged patch-0048 provider, whose
    fitted blit presents them; this is synthetic evidence that the host seam,
    not a D3D11 keyed-mutex source, can carry scaled native output.
    Downstream native-mode scaling (2026-11-23) needed no new seam: the
    renderer polls the provider's existing `output_size` callback at flip
    readback and owns the epoch and migration itself. That callback fits the
    client area to the last presented frame's aspect, whereas the D3D11
    shared path uses a fixed 4:3 picture; the two agree for 640x480 frames,
    and any upstream render-scale proposal should state which rule it
    adopts. The first scaled retail runs (2026-11-23) exercised fixed scale 2
    and five native epochs, four of them from live window resizes, without
    validation errors; they also exposed the missing DPI awareness recorded
    as item 51.
    A wider-scene profile then attributed
    58.7% of NV2A-thread samples to CPU vertex-program interpretation. The
    existing optional `draw_vsh` contract was sufficient for a Vulkan static
    interpreter over gathered float inputs: post-change profiling removes the
    interpreter from the NV2A hot list and lowers NV2A busy time from 84.55%
    to 45.34%. A separate manual-route failure exposed a generic ownership
    gap: a stale tracked Vulkan clear overwrote later CPU/PVIDEO movie writes
    during mandatory readback. The downstream backend now preserves clean
    guest changes, uploads them before later GPU work, and reports dirty
    conflicts. One retained 512x512 surface at `0x80000000` still conflicts
    while its full 1 MiB guest range is progressively rewritten. Earlier
    guard evidence places staged pushbuffer accesses in the same range, and
    the executor documents but does not implement
    `NV097_SET_CONTEXT_DMA_COLOR` base resolution. Direct raw-stream fetch,
    resolved color-DMA/lifetime ownership, wider matched parity and complete
    retail host-native presentation remain unproved.
    *Change:* develop Vulkan downstream as the conformance exemplar while
    shaping every generic dependency for upstream independently:
    version/capabilities, durable failure, texture stages and combiners,
    vertex-program or visibility semantics, helpers, fixtures and
    backend-authoring documentation. Do not propose local patch 0016
    wholesale. Keep a narrow project adapter until official extensions land.
    The current Vulkan adapter registers official `Nv2aBackend` and uses the
    existing local transformed-draw, untransformed vertex-program, readback
    and visibility callbacks. Eligible programs run on the GPU from
    framework-gathered inputs. Until 2026-12-30 one static SPIR-V shader
    interpreted them; on a slow GPU that cost 0.1 to 2 microseconds per
    vertex, so [vsh_spirv.c](../src/gpu/vsh_spirv.c) now translates each
    program to SPIR-V. It holds no title addresses, needs no runtime compiler
    and is a candidate of its own; `vsh_raw_ok` stays unset and
    constant-writing programs keep CPU fallback. This is evidence for
    independently shaped optional state/visibility extensions, not a proposal
    to upstream the bundled seam. Presentation remains outside `Nv2aBackend`:
    the host owns the window, platform surface, swap chain, resize, VSync,
    CPU/PVIDEO fallback and final present; the Vulkan backend produces a
    completed image, synchronization, frame identity and mandatory guest
    readback.
    [Patch 0048](../patches/xboxrecomp/0048-present-provider.patch) now adds
    the first generic host seam. One copied, versioned
    `RecompPresentProvider` may be registered before framebuffer-window
    initialization. Initialization, presentation and shutdown run on the
    framebuffer thread; output-size queries may run concurrently.
    Registration freezes once initialization begins, and shutdown rejects new
    calls, waits for in-flight callbacks and executes exactly once. Each
    presentation receives stable CPU pixels/dimensions, a CPU-required/source-
    allowed flag and publication frame ID, then reports paced, unpaced or
    fatal. Pinned frames, PVIDEO and presenter-source capture require the CPU
    route. Provider errors fail closed rather than silently selecting GDI or
    D3D11; no registered provider leaves existing behavior unchanged. The
    window copies the published frame and its ID before it calls the provider, so a
    provider with a bounded queue may by then have reused that frame's image for a
    later one (2026-12-31, seen as single CPU frames in two retail runs). The project's
    provider shows the newest published image instead, using the ID of the next flip.
    The contract should say that a provider may do this. The
    actual Vulkan image/synchronization descriptor stays downstream and out
    of the executor contract.
    Vulkan's eight fence-backed command slots, 128-operation batches,
    1,024-entry ordered asynchronous report ring, publication barrier and
    fence-retired texture destruction are backend implementation patterns,
    not new framework callbacks. The poll callback now also defers an oldest
    report that is unsubmitted and younger than the existing 0.25 ms batch
    deadline; assigned reports and every blocking path retain their ordering.
    Preserve these as future optional-backend candidate details; propose a
    framework abstraction only if another backend proves the same ownership
    boundary.
    Treat color-DMA resolution and guest-write notification as generic
    framework prerequisites rather than encoding Brute Force addresses in the
    Vulkan backend. The current GPU-wins dirty-conflict rule is deliberately
    conservative; do not turn staged-ring overlap into a general guest-wins
    policy without live object and surface lifetimes.
    *Tests:* #319 remains the callback-contract authority. Project fixtures
    now cover explicit no-fallback selection, fake Vulkan-to-D3D12 startup
    fallback, invalid-configuration stop, both-candidates-fail behavior,
    injected loader/pre-probe/actual-pipeline failures without partial
    registration, callback-thread-safe teardown, checked surface layouts
    including short-pitch rejection, and immutable linear/swizzled/BC/P8/mip/
    cube texture layouts. The Vulkan hardware fixture covers clear,
    depth-compatible partial clear, base and CPU-transformed extended draws,
    two-stage/default register combiners, positive-X cube selection, explicit
    packed-depth fallback, exact unchanged/source-rewrite/palette-rewrite
    texture behavior, forced 2D/cube lower-mip selection, lower-level rewrite
    invalidation, level-zero render-target fallback, depth rejection, RGB565
    conversion, full external/self/subregion color aliases, a gathered-input
    NV2A vertex program, exact compute verification readback, non-finite
    whole-primitive rejection, precise
    base/extended visibility with AA normalization, and readback with zero
    validation errors on NVIDIA GeForce RTX 5070 and AMD Radeon integrated
    adapters. The unchanged D3D11 selection reports 244 passed and 150 skipped.
    NVIDIA retail visibility
    restored D3D11-like draw/vertex volume; the transformed combiner path then
    reduced the matched Basic Controls difference to 134 pixels over 8/255
    (0.0436%). Four-connected component review places all 134 in exposed
    animated world content around the opaque panel; three reviewed opaque
    regions have zero pixels over 8/255 and maximum channel differences of
    four to six. This remains one stationary state, does not isolate the
    subthreshold cross-API numeric drift, and keeps broader parity open. A
    sparse unreviewed retail verifier reported no mismatch through 1,745,525
    accepted gathered batches. One unreviewed route improved from earlier
    8.960-11.240 gameplay intervals to 26.391 stationary and 38.862 movement
    flips/s; these are not distinct world frames or A/B/A evidence.
    The ownership fixture additionally covers clean CPU-written tracked
    surfaces, upload before a later partial clear, and reported GPU-wins
    behavior for a dirty guest/GPU conflict. A guest-coherent full clear still
    submits and waits before readback returns. Validation-enabled NVIDIA and
    AMD runs pass. One same-build movement capture per renderer has complete
    contact-sheet and strict-manifest review with zero unknown frames, but
    remains guest-surface correctness evidence because continuous capture
    perturbs timing and does not prove physical presentation.
    The patch-0048 fixture additionally covers invalid version/incomplete
    callbacks, copied registration state, framebuffer-thread ownership,
    post-start registration rejection, stable pixels and frame identity,
    paced/unpaced results, invalid output dimensions, wrong-thread
    presentation, concurrent output-size queries, shutdown waiting for an
    active callback, exactly-once shutdown and failed-initialization cleanup.
    Its standalone CTest passes from the clean replay. The Windows presenter-
    capture suite reports 20/20 passed with hardware enabled; a separate WARP-
    only run passed 16 and skipped the four hardware-only cases. Both validate
    provider CPU capture records as well as the unchanged paths. Existing
    project presentation, shared-WARP and size fixtures pass. All 44
    patches replay with whitespace errors fatal to tree
    `23a92b43c0042297160e985b31d61308e0d15da6`, verify in place and reverse
    exactly to base tree `d93bc9f25a901650ce0390493893da3454cca3f1`.
    The downstream Vulkan consumer now creates a real Win32 surface and swap
    chain, shares the renderer queue under external synchronization, and
    transfers exact-frame completed images through a three-slot
    FREE/WRITING/READY/PRESENTING queue while retaining mandatory guest
    readback. Its hardware fixture covers READY coalescing, native routing,
    forced CPU input, resize, fitted output, VSync pacing, final composed-image
    readback and explicit provider-before-device shutdown with zero validation
    errors on NVIDIA RTX 5070 and AMD Radeon integrated adapters. The test-only
    readback checks exact center colours for native, forced-CPU,
    source-allowed CPU and fullscreen routes plus opaque-black fitted bars; it
    proves the composed Vulkan image rather than physical compositor scanout.
    Add independent
    semantic fixtures for each optional state extension. The provider fixture
    covers callback threads, frame identity, CPU-required routing and
    shutdown; the real downstream Vulkan pair covers image lifetime, resize,
    native versus forced-CPU selection and VSync result. PVIDEO/capture
    integration and device loss remain open. The optional
    Vulkan backend ultimately needs game-data-free clear, state, texture,
    shader, visibility, readback and presentation tests across software and
    hardware devices where available.
    The ordered-visibility fixture now forces a pre-deadline report poll,
    verifies that it neither submits nor publishes, then ages the report and
    verifies exact ordered completion. The validation-enabled fixture passes
    this case on both available hardware vendors. A scale-2 child process
    additionally covers physical rendering, box-resolved readback, bilinear
    guest seeding, physical clip/clear rounding, guest-pixel visibility,
    physical depth, render-target aliases and physical provider sources on
    both vendors with zero validation errors. No framework patch changed;
    the 2026-11-21 upstream refresh above was not repeated for this
    downstream-only work.
    *Overlap:* refreshed read-only on 2026-11-21 across all 500 available
    upstream pull-request records, tracking index
    [#184](https://github.com/sp00nznet/xboxrecomp/pull/184), #306, merged
    #319 and open host-hook discussion
    [#312](https://github.com/sp00nznet/xboxrecomp/issues/312). #184's D3D11
    and Metal seam remains prior art, not an ABI to revive wholesale. #306
    supplies the accepted incremental/backend-downstream/host-presentation
    direction. #312 explicitly asks whether presentation hooks fit that
    direction but has no maintainer response. Merged #285 supplies the
    pre-snapshot synchronization callback; extend it rather than create a
    competing readback boundary. No official Vulkan or D3D12 backend PR was
    found. No PR or listed issue implements color-DMA surface-base resolution
    or live color-surface ownership. One #184 comment mentions report and
    semaphore DMA bases for another title; it is adjacent evidence, not a
    color-surface implementation. No upstream interaction was performed.
    *Before filing:* validate the downstream provider's PVIDEO/capture,
    physical-scanout and real device-loss cases. The cross-vendor fixture
    covers final composed-image readback, the host borderless-fullscreen
    transition and fail-stop surface loss. One integrated native retail route
    reaches visible Basic Controls, and matched bounded traces attribute movie
    skipping to the audio-off title path, but those remaining cases are not
    complete.
    Validate the generic provider seam with another downstream consumer or
    otherwise narrow its proven scope; refresh overlap; and request explicit
    approval before every
    upstream issue, PR or comment. After the contract and host presentation
    handoff are accepted and Vulkan passes parity, ask maintainers whether
    they will take an optional, default-off Vulkan backend. Open that backend
    PR only with both maintainer direction and the user's explicit approval.
    *Status:* downstream base, visibility and CPU-transformed pixel-pipeline
    exemplar implemented and validation-clean on the two available hardware
    vendors. Exact 2D/cube/mip texture identity, compatible color aliases,
    synchronous/ordered-asynchronous visibility, register-combiner and
    gathered GPU-VSH semantics are proven locally for the covered fixtures
    and sampled retail batches. Unactionable pre-deadline asynchronous report
    polls are now deferred with NVIDIA and AMD fixture coverage; no retail
    performance result is claimed. One wrong-route
    retail probe confirms a supplied six-level BC chain reaches Vulkan but is
    not parity evidence. The formerly black manual menu route now reaches
    visible Basic Controls. Two direct audio-off observations skipped movies;
    a bounded audio-on native trace opened both Bink files and produced
    changing CPU-owned frames. One movement pair has complete guest-surface
    review.
    The default-inactive patch-0048 provider lifecycle,
    CPU-fallback, pacing, capture and shutdown seam is implemented and
    synthetic-tested. Its downstream Vulkan surface, swap chain and bounded
    completed-image consumer are validation-clean on both available vendors,
    including exact test-only final-image checks, borderless-fullscreen
    enter/restore and fail-stop surface loss. Physical compositor scanout is
    not claimed.
    Direct raw-stream vertex fetch, generic color-DMA/lifetime resolution,
    wider matched parity, complete retail native presentation and the upstream
    contribution series remain pending. The
    first contract fixture is merged as #319. The neutral
    layout/snapshot/filter/default-combiner helpers have not been proposed
    upstream. No Vulkan backend PR exists, and no upstream interaction was
    performed.

51. **Declare DPI awareness for the framebuffer window.**
    *Problem:* neither the framework's `XboxRecompFramebuffer` window nor the
    executables built on it declare DPI awareness. On a display scaled above
    100%, Windows virtualizes the process: client rectangles and swap chains
    are reported in logical pixels and the compositor bitmap-stretches the
    result. Any presenter or native render scale that follows the client size
    therefore renders below the display's physical resolution and is then
    blurred upward, whatever the backend.
    *Evidence:* observed 2026-11-23 in three native-mode Vulkan retail runs on
    a 150% display (generation `20261121-005939-bc768cc6`). An external
    DPI-aware probe measured a 1276x942 physical client while the Vulkan
    provider created an 851x628 swap chain and committed scale 1.308 rather
    than about 1.96. No DPI-awareness call or manifest entry exists in this
    project, its patches or the framework sources. D3D11 native mode reads the
    same client rectangle, so it is expected to share the gap; that was
    inferred from the code, not measured.
    *Change:* none yet. A plain fix is a per-monitor-v2 awareness manifest or
    `SetProcessDpiAwarenessContext` before window creation, plus
    `WM_DPICHANGED` handling so the initial 640x480 window keeps its
    on-screen size. Changing the default window size on scaled displays is a
    behaviour change and belongs behind a `RECOMP_*` switch until agreed.
    *Tests:* a synthetic window fixture that sets a per-monitor-v2 context and
    checks the physical client size reported to the presenter's output-size
    query, plus a `WM_DPICHANGED` resize; existing presenter fixtures at 100%
    must stay unchanged. CI displays are normally at 100%, so the scaled case
    needs a forced-DPI or manual check.
    *Overlap:* checked 2026-11-23. No open or merged PR among the 337 listed
    and no issue mentions DPI. Merged
    [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) owns the scalable
    framebuffer window and is the code this would touch; item 39's
    output-size contract would consume the physical size.
    *Before filing:* decide whether awareness belongs in the framework window
    or each title's manifest, measure D3D11 on a scaled display, and get
    approval.
    *Status:* superseded by item 63 (patch 0060).

52. **Detach the APU from its trapped registers before shutting it down.**
    *Problem:* a host that ends a run while guest threads still execute must
    tear the APU model down underneath them. Closing the framebuffer window
    does this from the window thread: Brute Force's exit hook cleared
    `g_apu_state` and called `mcpx_apu_shutdown` while the title's
    DirectSound thread kept polling APU registers. The next trapped access
    found no model, `xbox_VehMmioFault` declined it, and the process died of
    an access violation at exit. An access already inside the handler could
    instead read the instance while it was freed. The framework had no way to
    take the model away safely: the trap's only state was the global pointer.
    *Evidence:* a player's report (2026-11-29, RTX 3080, D3D11, North
    American retail) ended `[FBWIN] window closed: exiting`, `[APU] Shutting
    down MCPX APU...`, then `[CRASH] exception 0xC0000005 at ...
    (image+0x1E9B5DD)` reading `0xFE81200C`. That is guest APU offset `0x200C`
    with this run's +0x10000 guest mapping, and the last guest registers had
    `ebx=FED00000`. On generation `20261121-005939-bc768cc6`, closing the
    window after about 60 seconds with the previous exit code crashed in four
    of six runs. Three matched the player's instruction and read address; the
    fourth was a write to `0xFE8302FC` (guest APU offset `0x202FC`). The crash
    races the window thread's `TerminateProcess`, so the exit code stayed 0
    in every case.
    *Change:* [0049-apu-detach-before-shutdown.patch](../patches/xboxrecomp/0049-apu-detach-before-shutdown.patch)
    adds `apu_hook_detach(timeout_ms, &instance)`. Each trapped access counts
    itself in, under a two-phase lock-free count, before it reads
    `g_apu_state`. Detach marks the registers detached, takes the instance,
    switches the phase and waits for the previous phase's count to drain, so
    no access is left using the instance when it returns true. From then on,
    accesses complete against no model: reads are zero and writes are dropped.
    Accesses with no instance and no detach are still declined, as before. A
    timeout reports the accesses still in progress and returns false, so the
    caller leaves the instance allocated. `apu_hook_accesses_in_progress()`
    reports how many accesses are inside the handler, for diagnostics and the
    fixture. Detach is not reentrant: the caller must make sure only one
    thread calls it. The Windows and POSIX handlers share
    the mechanism. `xbox_VehMmioFault` and `xbox_PosixMmioFault` now always
    reach the APU handler instead of testing `g_apu_state` themselves. This
    is a plain bug fix with no switch; behaviour before a detach is unchanged.
    Brute Force calls the detach in both of its APU shutdown paths in
    `src/main.c`, guarded by a once-flag because closing the window can run
    the exit hooks on the window and game threads at once. After the guest
    has started, or after a timed-out detach, its cleanup exits the process
    without removing the MMIO handler or unmapping guest memory, because a
    detached access still needs both while guest threads run.
    *Tests:* new Windows fixture `tests/apu_mmio_detach` drives
    `apu_hook_handle_mmio` with a real `CONTEXT` and `mov` instruction. It
    covers: declining with no instance before a detach; attached loads and
    stores; a detach that times out while an access is held inside the handler
    (the fixture waits on `apu_hook_accesses_in_progress()` until the access
    is counted in, not on a fixed sleep; the access then completes against
    the instance); and a detach while four threads access the registers
    without pause, followed by `mcpx_apu_shutdown`, with no access declined.
    The register is preset to a non-zero value, and only loads that began
    after the detach returned must read zero. It ends with detached
    loads and stores, and a detach with nothing attached. A first single-count
    version never drained under continuous accesses and timed out in that
    concurrent case, which is why the count is phased. The revised fixture
    passed 80 consecutive runs, and 60 more with every CPU core busy. On retail, eight window closes with the fix (seven
    at about 60 s during the opening movies and one at 150 s at the title
    screen) exited 0 with `[APU] Shutdown complete` and no crash. The POSIX
    handler compiles the same logic but has no fixture here.
    *Overlap:* checked 2026-11-29 across all 361 listed pull requests, the
    tracking index
    [sp00nznet/xboxrecomp#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
    and issues. None covers APU teardown while guest threads run. Merged
    [#252](https://github.com/sp00nznet/xboxrecomp/pull/252) and
    [#191](https://github.com/sp00nznet/xboxrecomp/pull/191) own the POSIX
    trapped-MMIO paths this touches. Merged
    [#161](https://github.com/sp00nznet/xboxrecomp/pull/161) and
    [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) own the exit hook
    and window close that trigger it. Item 33's hook registry is how Brute
    Force reaches the shutdown. Checked 2026-12-31: still nothing covers the
    detach; open [#488](https://github.com/sp00nznet/xboxrecomp/pull/488) changes `apu_mmio_hook.c`, which 0049 also touches,
    but the two merge. No upstream interaction was performed.
    *Before filing:* add a POSIX fixture over the signal-handler path,
    consider making detach idempotent in the framework instead of relying on
    the caller, decide
    whether the framework's own window-close path should detach (it currently
    leaves that to the title's exit hook), and consider giving OHCI the same
    treatment. Request explicit user approval before any issue, pull request
    or comment.
    *Status:* local framework patch; synthetic and retail validation pass.
    Not filed.

53. **Let the host choose the console language (`XC_LANGUAGE`).**
    *Problem:* `xbox_ExQueryNonVolatileSetting` always reports English (1),
    both for `XC_LANGUAGE` and at offset `0x30` of the `XC_MAX_OS` block.
    Multi-language titles choose their text, speech and menus from this value
    through XAPI's `XGetLanguage`, so every other language a disc ships is
    unreachable. Item 38 made the video preference configurable; the language
    had no equivalent.
    *Evidence:* Brute Force (North American multi-language disc), generation
    `20261121-005939-bc768cc6`: `sub_002F2A93` queries index 7 through the
    `ExQueryNonVolatileSetting` thunk and returns the value unchanged when it
    is at most 9. A table at guest `0x4071D8` maps 1/3/4/5/6 to
    `en`/`de`/`fr`/`es`/`it`, falling back to `en`, and the code feeds the
    string-table, game-options and `ml-sounds\<code>\` paths. See
    [FINDINGS](./FINDINGS.md#2026-12-11-console-language-selection).
    *Change:* [0050-eeprom-language.patch](../patches/xboxrecomp/0050-eeprom-language.patch)
    adds `RECOMP_LANGUAGE`, a two-letter code (`en ja de fr es it ko zh pt`,
    any case) or the EEPROM value `1`-`9`. Unset or empty is English, as
    before; any other value is English with one warning. Both the single
    query and the `XC_MAX_OS` block use it. It also names the nine values
    as `XC_LANGUAGE_*` in `kernel.h` and documents the variable. Generic; no
    title knowledge. Default behaviour is unchanged.
    *Tests:* `tests/kernel_eeprom_settings` takes an optional expected
    language and passes 19 CTests: the five existing video cases, which now
    also require English, and `es`, `ES`, `5`, `de`, `fr`, `it`, `ja`, `pt`,
    `en`, empty, `0`, `10`, `esp` and `xx`. The existing check that the block
    matches the single queries covers offset `0x30`. Running the test with
    `RECOMP_LANGUAGE=es` and an expected 1 fails, so the fixture tells the two
    apart. Not covered: a title that reads the language from another source.
    Retail: with this patch alone, Spanish text and menus loaded but the
    title stalled in its opening movies, because its voice banks follow a
    cache record that item 54's bug left at language 0. With 54 as well, a
    Spanish run loaded Spanish text, options and voice banks and reached the
    tutorial ([FINDINGS](./FINDINGS.md#2026-12-11-console-language-selection)).
    A host that changes the language should therefore also fix item 54.
    *Overlap:* checked 2026-12-11 and 2026-12-31. No topic PR or issue sets the
    language, but the #184 branch has `xbox_SetLanguage` and a launcher setting
    (`23d76e4f`, 2026-11-03), and open [#517](https://github.com/sp00nznet/xboxrecomp/pull/517) changes the same settings code
    for the video flags; 0050 conflicts with it. Searches for "language" and "EEPROM" found merged
    [#216](https://github.com/sp00nznet/xboxrecomp/pull/216) (time zone and
    the `XC_MAX_OS` block, which this extends) and
    [#320](https://github.com/sp00nznet/xboxrecomp/pull/320) (video opt-ins,
    the pattern followed here). No upstream interaction was performed.
    *Before filing:* decide whether upstream prefers codes, numbers or both,
    and whether a launcher-facing default other than English is ever wanted.
    Request explicit user approval before any issue, pull request or comment.
    *Status:* local framework patch; synthetic validation passes. Not filed.

54. **Answer symbolic-link queries with the recorded target.**
    *Problem:* `xbox_NtOpenSymbolicLinkObject` returns a dummy handle for
    any name, and `xbox_NtQuerySymbolicLinkObject` always answers
    `\Device\CdRom0`, although `xbox_IoCreateSymbolicLink` records every
    link a title creates and `xbox_LookupSymbolicLink` can return its target.
    XAPI's utility-drive format resolves `\??\Z:` this way, so it is handed
    the DVD device instead of the cache partition, and the format fails.
    *Evidence:* Brute Force, generation `20261121-005939-bc768cc6`, tree
    `d343b25f48255f2e0dfb47585cd779945f5a435d`, two bench runs with fresh
    isolated saves (2026-12-11). `sub_002F45AF` (structure of XAPI's
    `XFormatUtilityDrive`) opens the link named by the `ANSI_STRING` at
    `0x3876A4` (`\??\Z:`) through ordinals 203 and 215, closes it (187) and
    passes the target to `sub_002F870D`. With `z:\cacheinfo.bin` missing,
    the log shows `\Device\CdRom0 -> synthetic DVD device handle` and two DVD
    geometry IOCTLs. The format then returns failure; this is inferred from
    the next step, because the branch that runs only on success did not. The cache constructor
    `sub_001E48E0` therefore never stores the language at offset 4 of the
    0x34-byte cache record: `cacheinfo.bin` held 0 there after both an
    English and a Spanish run. Language 0 makes the voice-bank lookup fall
    back to `ml-sounds\en`, so speech stays English whatever `XC_LANGUAGE`
    says (item 53). The record also never matches the current language, so
    the title attempts the format on every boot.
    *Change:* [0051-symlink-query-target.patch](../patches/xboxrecomp/0051-symlink-query-target.patch).
    `NtOpenSymbolicLinkObject` looks the name up among the links
    `IoCreateSymbolicLink` recorded and, for one it finds, returns the
    synthetic handle `0xDEAD0100 | index`. `NtQuerySymbolicLinkObject`
    answers that link's target and logs it. Any other name keeps the old
    `0xDEAD0001` handle and the `\Device\CdRom0` answer, so titles that open
    a link they never created see no change. `NtClose` skips the new handles
    as it skips `0xDEAD0001`. The bridge (the path recompiled titles run) and
    the `kernel_file.c` implementations both change; `kernel_io.c` gains
    `xbox_SymbolicLinkIndex` and `xbox_SymbolicLinkTargetAt`. A plain bug fix
    with no switch. It does change what a title's cache logic sees: a format
    that used to fail now succeeds, and a valid cache can now be kept between
    boots.
    *Tests:* new Windows fixture `tests/kernel_symlink_query` drives ordinals
    67, 203, 215 and 187 through the bridge: a created link answers its
    recorded target and length; an unregistered name still answers
    `\Device\CdRom0` with the old handle; a short buffer reports
    `STATUS_BUFFER_TOO_SMALL` with the length and is left untouched; `NtClose`
    accepts the link handle; each call pops its stdcall arguments. The
    recorded-target check fails against the old query. `kernel_bridge`,
    `kernel_directory` and `kernel_eeprom_settings` still pass on the new tree.
    Not covered synthetically: the utility-drive format itself.
    *Retail:* on the same generation, the log now shows
    `NtQuerySymbolicLinkObject: -> \Device\Harddisk0\Partition5` for the
    format and `-> \Device\CdRom0` for a registered `D:` link. The cache record
    now carries marker `0x83` and the language (1 in English, 5 in Spanish)
    where it held 0. English reached the tutorial world at 87.9 s, the same
    as without the patch, and Spanish at 89.5 s with Spanish voice banks
    ([FINDINGS](./FINDINGS.md#2026-12-11-console-language-selection)). One
    run per language, not an A/B/A performance comparison. On the final tree
    `a4ff697fa73b7b17347f6dc277a8d58bec6afc96`, four boots on one data
    folder (en, en, es, es) formatted only on the first boot and on the
    change to Spanish; the record persisted between starts. The title still
    writes its 52 extracted files on every boot, format or not.
    *Overlap:* checked 2026-12-31. No PR or issue answers symbolic-link
    queries or mentions `XFormatUtilityDrive`. Open [#487](https://github.com/sp00nznet/xboxrecomp/pull/487) makes a partition
    path name its root folder, and open [#495](https://github.com/sp00nznet/xboxrecomp/pull/495) gives the link object type an
    address. Merged
    [#321](https://github.com/sp00nznet/xboxrecomp/pull/321) sets the utility
    drive's cluster size and [#190](https://github.com/sp00nznet/xboxrecomp/pull/190)
    the partition images; both are adjacent. No upstream interaction was
    performed.
    *Before filing:* add a POSIX run of the fixture, and decide whether an
    unregistered name should keep answering `\Device\CdRom0` or fail with
    `STATUS_OBJECT_NAME_NOT_FOUND` as a real kernel would (kept here for
    compatibility with titles tested against the old answer). Request
    explicit user approval before any issue, pull request or comment.
    *Status:* local framework patch; synthetic and retail validation pass.
    Not filed.

55. **Clear only `CLEAR_RECT` on the CPU path, for colour and depth.**
    *Problem:* the executor's CPU path honours `SET_CLEAR_RECT_HORIZONTAL`
    and `_VERTICAL` only for swizzled colour surfaces (#212). For a linear
    colour surface `clear_surface` fills the whole clip region, and
    `zbuf_clear` fills the whole host depth buffer whatever the rectangle
    or clip. A title that clears letterbox bars with colour 0 and depth 0
    therefore blanks the whole frame and makes every later `LEQUAL` fragment
    fail. Visibility tests then count no pixels, so a culling title also
    submits less geometry. The D3D11 back end already clears only the
    rectangle (`surface_clear_rect`).
    *Evidence:* Brute Force, generation `20261211-182357-1ba3179b`, CPU
    renderer, 2026-12-11
    ([FINDINGS](./FINDINGS.md#2026-12-11-cpu-black-mission-briefing-clear-rectangle)).
    Observed: each briefing frame clears the full screen to depth
    `0xFFFFFF`, then rows 0–68 and 410–479 to colour 0 and depth 0; every
    depth-tested batch then wrote 0 pixels, with stored depth 0 under
    fragments at z ≈ 16,776,300. A temporary edit limiting both clears to the
    rectangle (scaled by the anti-aliasing factor, as D3D11 does) removed all
    known-black briefing flips in one run. With patch 0053 (tree
    `85ee9c13ddcf51b14453e795ad62e3e18a988505`), the CPU briefing had 2
    known-black flips among 241 (D3D11 also 2) and 231 distinct pictures. Of
    119 frames paired with D3D11 by vertex-constant hash, 91 are within 10% in
    brightness. 26 opening fly-over frames were 2.5–3 times brighter on CPU;
    that was a separate difference, not caused by the clear: the project's
    D3D11 back end dropped a glow pass there, since fixed (below). Not
    observed: other titles or partial stencil clears.
    *Change:* [0053-cpu-clear-rect.patch](../patches/xboxrecomp/0053-cpu-clear-rect.patch).
    A helper, `clear_rect_bounds`, gives the rectangle in real pixels: the
    logical rectangle with inclusive maxima, scaled by the anti-aliasing
    factor as the clip is, and clamped to the clip. The linear colour clear
    and `zbuf_clear` use it. When the title has not sent both halves, both
    behave as before (the whole clip, the whole depth buffer). The swizzled
    path (#212) is unchanged. A plain bug fix, generic, with no switch.
    The CPU depth buffer now keeps the scene's depth outside the bars, so a
    later pass that samples it as a texture sees real depth there. The
    brightness difference first recorded in
    [FINDINGS](./FINDINGS.md#2026-12-11-cpu-black-mission-briefing-clear-rectangle)
    was not caused by that depth: it was a pass the project's D3D11 back end
    (not the framework) rejected, now fixed
    ([FINDINGS](./FINDINGS.md#2026-12-11-d3d11-dropped-a-glow-pass-mip-census)).
    *Tests:* new fixture `tests/nv2a_clear_rect` drives the CPU path with no
    back end: a clear with no rectangle still covers the whole clip;
    letterbox bars cleared to colour 0 and depth 0 change only the bars, and
    a full-surface `LEQUAL` draw lands everywhere else (1×1 and 2×2
    anti-aliasing); a column rectangle leaves its neighbours untouched; a
    rectangle wider than an offset clip stops at the clip. Five checks fail
    against the unpatched executor, including both depth checks, which a
    colour-only fix would also fail. `nv2a_zclamp`, `nv2a_ffp_backend`,
    `nv2a_shadow_map`, `nv2a_poly_offset`, `nv2a_raster_batch`,
    `nv2a_combiner` and `nv2a_near_clip` still pass. Not covered: stencil,
    and a POSIX run.
    *Overlap:* checked 2026-12-11. Open
    [#222](https://github.com/sp00nznet/xboxrecomp/pull/222) (LeandroSSB,
    currently conflicting) already limits the linear colour clear to the
    rectangle, clamped to the clip, citing letterboxed frames. It does not
    change `zbuf_clear` or scale by the AA factor. Merged
    [#212](https://github.com/sp00nznet/xboxrecomp/pull/212) covers swizzled
    surfaces only. Open
    [#410](https://github.com/sp00nznet/xboxrecomp/pull/410) changes the
    same clear code (16-bit clear values) without the rectangle. No upstream
    interaction was performed.
    *Before filing:* prefer contributing the depth half, the AA scaling and
    the fixture to #222 over a competing PR. 0053 clamps to the clip, as #222
    does; the D3D11 back end clamps to the surface, and which matches
    hardware is not established. Run the fixture on POSIX. Request explicit
    user approval before any issue, pull request or comment.
    *Status:* local framework patch; synthetic and retail validation pass.
    Not filed.

56. **Correct the EEPROM defaults comment.**
    *Problem:* the comment above `ExQueryNonVolatileSetting` in
    `kernel_xbox.c` lists the defaults the kernel reports. It still says
    "Video: NTSC, widescreen+HDTV enabled" and "Audio: Stereo, Dolby
    Digital". Since item 38 (v0.17.0, #320) the video default is NTSC 4:3,
    480i at 60 Hz, with `RECOMP_VIDEO_WIDESCREEN` and `RECOMP_VIDEO_480P` as
    opt-ins. `XC_AUDIO` returns `0`: stereo, with no AC3 or DTS bit. A
    reader of the comment, here a user asking what aspect ratio the title is
    given, is misled about both.
    *Evidence:* the `XC_VIDEO` case's own comment, `video_flags()`, the
    `XC_AUDIO` case's comment ("advertising AC3 requires an encoded-output
    path") and the `kernel_eeprom_settings` default case (`0x00400000`)
    all contradict the summary. Upstream main at
    `e71693bb389e604cefd2f39dc35cc18b1a8ff5c2` (v0.19.0) still has both lines.
    *Change:*
    [0054-eeprom-defaults-comment.patch](../patches/xboxrecomp/0054-eeprom-defaults-comment.patch)
    rewrites the two lines; comment only, no behaviour change. Tree
    `84405d8b4ed6ad46c633ba8d1c12283b1d7cf929`.
    *Tests:* no new fixture, since nothing executes differently. The existing
    `kernel_eeprom_settings` fixture asserts the video default the comment
    now states; its 19 CTests pass on the new tree (Release, Windows). A clean
    replay of all 48 patches on the base gives the expected tree, and
    `python tools/toolkit.py --verify` passes.
    *Overlap:* checked 2026-12-12. Searches of open and merged PRs for
    "EEPROM", "XC_VIDEO", "widescreen" and "NonVolatile" found merged
    [#320](https://github.com/sp00nznet/xboxrecomp/pull/320) and
    [#216](https://github.com/sp00nznet/xboxrecomp/pull/216), closed
    [#137](https://github.com/sp00nznet/xboxrecomp/pull/137) and tracking
    index #184; none changes this comment. No upstream interaction was
    performed.
    *Before filing:* small enough to fold into another EEPROM change, such as
    item 53's language patch, which already edits the same comment's language
    line. Request explicit user approval before any issue, pull request or
    comment.
    *Status:* local framework patch; fixture passes. Not filed.

57. **Remap a host controller's buttons (`RECOMP_PAD_MAP_*`).**
    *Problem:* merged #203 added pad-remapping rules to `input_map.c`
    (`xbox_InputMap_PadMap`), but no backend uses them: XInput and SDL turn a
    pad into the Xbox pad it is shaped like, with no way for a player or
    launcher to move a button. #405 (selected above) makes the keyboard
    rebindable; a controller has no equivalent.
    *Evidence:* `xinput_device.c` on v0.19.0 copies XInput's and SDL's
    controls straight into `XBOX_GAMEPAD`; `PadMap` and `PadMapDefaults` have
    no caller outside `tests/input_map`. Requested by the user for both
    launchers' Controls tabs (2026-12-12).
    *Change:* [0055-pad-remap.patch](../patches/xboxrecomp/0055-pad-remap.patch)
    adds `src/input/pad_remap.c`. `RECOMP_PAD_MAP_<CONTROL>=<source>` for the
    sixteen pad controls takes `input_map`'s positional source names
    (`south`, `east`, `left_shoulder`, `left_trigger`, `left_stick_up` ... or
    `none`); `RECOMP_PAD_MAP_LEFT_STICK` and `_RIGHT_STICK` take `left`,
    `right` or `none`. Both backends apply it to every port's pad after their
    identity translation and before the port-0 keyboard merge. It runs
    `PadMap` for buttons and triggers with no deadzone and no trigger
    threshold, but copies the sticks as read: `ApplyStick` rescales radially
    even at a 0% deadzone, which moves the corners of a square stick range.
    Unset, it is not called. An unknown name is reported once on stderr and
    leaves its control alone. Generic, opt-in, no title knowledge; documented
    in `src/input/README.md` and the environment-variable table.
    *Tests:* new `tests/input_pad_remap` (Windows MSVC, also clean at `/W4
    /WX`): with nothing set the remap is inactive, and the identity mapping
    returns every `wButtons` byte, both face-button values, all 256 values of
    each trigger and an 81-point stick grid including -32768 unchanged; A/B
    swap with blanks and case; a trigger and a stick direction as buttons at
    half travel; a button as a trigger; stick swap and `none`; rejected
    values. Replacing the stick passthrough with `PadMap`'s rescale fails the
    grid. `input_keyboard`, `input_keyboard_map` and `input_map` still pass;
    `xbox_input` builds without warnings. Not covered: SDL (POSIX) and a real
    controller. The retail smoke had no controller attached, so no
    `[PAD] remapped` line was produced.
    *Overlap:* checked 2026-12-12. Open and merged PRs mentioning input,
    bindings, remapping, keyboard, mouse or controllers: #405 (keyboard only,
    selected), #406 (MKB fixes), #203 (the mapping rules this uses), #305 and
    #191 (SDL backends). None wires `PadMap` into a backend. Checked
    2026-12-31: open [#440](https://github.com/sp00nznet/xboxrecomp/pull/440) swaps the two bumpers in the default map, and
    open [#439](https://github.com/sp00nznet/xboxrecomp/pull/439) adds raw HID pads in the same `xinput_device.c`. No upstream
    interaction was performed.
    *Before filing:* decide whether upstream wants per-port maps and whether
    `PadMap` should gain a no-rescale stick mode instead of the passthrough;
    run the fixture on POSIX and check a real controller. Request explicit
    user approval before any issue, pull request or comment.
    *Status:* local framework patch; synthetic validation passes. Not filed.

58. **Hold the hidden pointer in the client area while the mouse aims.**
    *Problem:* while the mouse-and-keyboard layer captures the mouse it hides
    the pointer and confines it with `ClipCursor` to `GetWindowRect` of the
    foreground window. Windows keeps moving the hidden pointer under raw-input
    aim, so it soon rests at an edge of that rectangle. In a framed window
    the top edge is the title bar or the resize border, where a click belongs
    to the window (a drag, a double-click maximising it) and never reaches the
    game as the `WM_LBUTTONDOWN` a `RECOMP_KEY_*` mouse binding needs.
    Borderless fullscreen is unaffected, as there the two rectangles are the
    same.
    *Evidence:* `mkb_manage_cursor` on v0.19.0 and in #406 (both use
    `GetWindowRect`). The new fixture's negative control, which returns the
    window rectangle, fails 7 of its 14 checks: on a 640x480
    `WS_OVERLAPPEDWINDOW` at (100,120) the window rectangle starts at y 120,
    the client area at 151. In a retail run with the patch (2026-12-12),
    2 s of injected upward movement left the hidden pointer on the client
    area's top row, below a 31-unit title bar, and `WM_NCHITTEST` there gave
    `HTCLIENT` ([FINDINGS](FINDINGS.md#2026-12-12-mouse-aim-turns-the-camera)).
    A DPI-aware check showed `ClipCursor` keeps the pointer inside right and
    bottom edges (x 899 for a right edge of 900).
    *Change:* [0056-mkb-client-clip.patch](../patches/xboxrecomp/0056-mkb-client-clip.patch)
    adds `mkb_capture_rect(hwnd, &rect)`, the client area in screen
    coordinates, and clips to it. Applied after #406. A plain bug fix with no
    switch; no new variable; no title knowledge.
    *Tests:* new `tests/input_mkb_capture` (Windows MSVC, clean at `/W4`):
    on a framed window the rectangle equals the client area, excludes the
    title bar, contains no non-client point above it, and its corner hit-tests
    as client; it follows a moved window; a borderless popup gives its window
    rectangle; a null window, an empty client area and a null output give
    none. The window-rectangle negative control fails it. `input_mkb` still
    passes. Not covered: a window that changes between framed and borderless
    while captured (the clip is renewed every 500 ms).
    *Overlap:* checked 2026-12-12. Open and merged PRs mentioning MKB, cursor
    or ClipCursor: #406 (selected; keeps `GetWindowRect`) and merged #205
    (the layer's origin). None changes the clip rectangle. No upstream
    interaction was performed.
    *Before filing:* it applies on #406; file it as a follow-up to #406 or
    offer it to #406's author, rather than against v0.19.0. Request explicit
    user approval before any issue, pull request or comment.
    *Status:* local framework patch; synthetic and retail validation pass.
    Not filed.

59. **Hide the pointer from the window's own thread while the mouse aims.**
    *Problem:* while capturing, the mouse-and-keyboard layer hides the
    pointer with `ShowCursor(FALSE)` in `mkb_manage_cursor`, called from
    `mkb_merge` on the title's pad-poll thread. `ShowCursor`'s display count
    belongs to the calling thread's input state. The poll thread owns no
    window, so the call does nothing visible, and the presenter window
    shows its class arrow over the game throughout mouse aim.
    *Evidence:* user report with a real mouse (2026-12-12): the pointer
    stayed visible over the game window. v0.19.0 (from merged #205) and
    selected #406 both call `ShowCursor` there. The new fixture check:
    a worker thread's `ShowCursor(FALSE)` leaves the main thread's count
    unchanged. A retail run with the patch read no cursor through
    `GetCursorInfo` while captured, the arrow after F9 released, and no
    cursor after F9 captured again, each without moving the pointer
    ([FINDINGS](FINDINGS.md#2026-12-12-the-pointer-is-hidden-and-real-mouse-aim-is-slow)).
    *Change:* [0057-mkb-hide-cursor.patch](../patches/xboxrecomp/0057-mkb-hide-cursor.patch).
    The capture step sets a flag (`mkb_cursor_hidden()`) instead of calling
    `ShowCursor`. A window that shows the game calls
    `mkb_window_setcursor(hwnd, wParam, lParam)` on `WM_SETCURSOR`, which
    sets no cursor over its client area while the flag is set. Its loop
    calls `mkb_window_cursor_refresh(hwnd)` when the flag changes, so the
    change shows before the pointer moves. `fb_present.c`'s window does
    both. `mkb_capture_cursor_for(target, capture)` exposes the capture step
    with its window given, for tests. Applied after 0056. A plain bug fix
    with no switch; no new variable; no title knowledge.
    *Tests:* `tests/input_mkb_capture` grows from 14 to 29 checks (Windows
    MSVC). They show that `ShowCursor` counts per thread. They also show
    that a capture made on another thread is seen by the window's thread.
    While captured, `WM_SETCURSOR` over the client area is taken and leaves
    the thread with no cursor. Over the caption, or for another window's
    message, the cursor is left alone. After release the message goes to
    the window. `input_mkb` still passes. Not covered: the refresh with the
    pointer actually over the window (checked in the retail run only); the
    FMV window in `video_pump.c` and the SDL/GL presenters, which do not
    call the new functions. Added 2026-12-12: the presenter-capture
    fixtures that include `fb_present.c` (`presenter_capture_test.c`,
    `real_presenter_test.c`, `legacy_stubs.c`) did not link without stubs
    for the three new functions. The stubs are now part of this patch, and
    a PR must carry them.
    *Overlap:* checked 2026-12-12. Open and merged PRs mentioning cursor,
    `ShowCursor`, `WM_SETCURSOR` or MKB: #406 (selected; keeps
    `ShowCursor` on the poll thread) and merged #205 (the layer's origin).
    None hides the pointer from the window thread. No upstream interaction
    was performed.
    *Before filing:* it applies on #406 and 0056; file it with 0056 as a
    follow-up to #406, or offer both to #406's author. Consider the FMV
    window and the SDL presenter. Request explicit user approval before any
    issue, pull request or comment.
    *Status:* local framework patch; synthetic and retail validation pass.
    Not filed.

60. **Name the writer in a `RECOMP_WATCH` report on Windows.**
    *Problem:* on Windows, a `RECOMP_WATCH` report gives the old and new
    value and guest `esp`. It then lists stack slots whose values fall in the
    code range. It does not say which function made the write. The list
    includes stale values that only look like code, so the innermost entries
    can name functions that are not on the call path at all.
    *Evidence:* Brute Force camera investigation, 2026-12-12
    ([FINDINGS](FINDINGS.md#2026-12-12-right-stick-turn-speed-and-the-camera-path)).
    Watching the forward vector at `0x004038C0` gave chains whose first
    entries were an interface-name lookup and a render-state routine, and
    neither writes the vector. A local, uncommitted change printed
    `ContextRecord->Rip` from the single-step and the module base. Resolved
    against the PDB, all 937 writes to `0x01C03860` came from one function,
    and the return addresses that followed it were then readable as a real
    chain. An external debugger with hardware write breakpoints, the obvious
    alternative, left the interrupt-gate holder stuck at "no safe point" and
    hung the game.
    *Change:* none kept. A patch would print the host instruction pointer and
    module base in the Windows `watch_report`, from the single-step
    exception, and could also be made to accept read watches
    (`ExceptionInformation[0] == 0`) behind a switch. It needs no new
    behaviour switch for the pointer itself, as it only adds output.
    *Tests:* none yet. A fixture would arm a watch on a page in a test
    process, write it from a known function, and check that the reported
    pointer falls inside that function.
    *Overlap:* checked 2026-12-31. No open PR prints the writer, and `main` has
    the same report.
    *Before filing:* write the patch and fixture, check open PRs touching
    `xbox_memory_layout.c`'s watch code, and request explicit user approval
    before any issue, pull request or comment.
    *Status:* framework gap recorded; no local patch.

61. **Hand mouse movement to the title's look code (`RECOMP_MKB_LOOK=direct`).**
    *Problem:* the mouse-and-keyboard layer can only aim by pushing an
    emulated stick. A title's stick code has a top turn speed, and often a
    ramp or a curve meant for a thumb. A mouse that pushes it inherits both,
    so no setting gives a turn proportional to mouse travel above the
    stick's top speed. The layer has no way to hand the movement itself to a
    title-side hook.
    *Evidence:* Brute Force with a real mouse turned too slowly at the
    fastest speed setting (user report, 2026-12-12). The game's look code
    saturates the stick at 0.85 and speeds up only while the stick stays at
    full speed: ×1 to ×2.5 over 1 s, reset by one slower frame. A mouse
    therefore tops out at the base 90°/s
    ([FINDINGS](FINDINGS.md#2026-12-12-the-players-look-code-and-its-turn-ramp)).
    *Change:* [0058-mkb-direct-look.patch](../patches/xboxrecomp/0058-mkb-direct-look.patch).
    `RECOMP_MKB_LOOK=direct` (ini `look=direct`; default `stick`, unchanged).
    In that mode the poll leaves the stick alone and adds the aim movement it
    drains to a second accumulator. `mkb_take_look(&dx, &dy)` takes it, in
    counts × `RECOMP_MKB_SENS`, right and up positive, with
    `RECOMP_MKB_INVERT_Y`. `mkb_look_direct()` says whether the mode is on.
    Capture rules are the stick's: F9, the foreground check and look-hold
    gate the movement. A take more than 250 ms after the previous one drops
    what accumulated, so movement made in a menu does not arrive afterwards.
    One plain bug fix rides along: while F9 has released capture, the poll
    now discards the movement it is not using. Before, it kept it and
    delivered it all on the next capture. `_FULL`, `_DZ`, `_ACC` and
    `_SMOOTH` do not apply in direct mode. No title knowledge.
    *Tests:* `tests/input_mkb` grows from 21 to 32 checks (Windows MSVC):
    stick mode takes nothing; direct mode pushes no stick and hands over the
    polled counts exactly; unpolled movement waits; sens and invert apply; a
    take after a 1 s gap drops what accumulated and the next frame works;
    switching back to stick pushes the stick again. `input_mkb_capture`
    still passes (29). Brute Force's title hook has its own test
    (`bruteforce_mouse_look_test`). Not covered: the F9 discard (it is in
    `mkb_merge`, which needs the window and the raw-input thread).
    *Overlap:* checked 2026-12-12. Of 397 open and merged PRs, only #406
    (selected) and merged #205 touch the layer; neither has a direct mode or
    a way to read the movement. No upstream interaction was performed.
    *Before filing:* it applies on #406, 0056 and 0057. File it with them as
    a follow-up to #406, or offer it to #406's author. Consider whether the
    F9 discard should go separately as a fix. Request explicit user approval
    before any issue, pull request or comment.
    *Status:* local framework patch; synthetic validation passes. A retail
    Brute Force run with injected movement turned exactly the expected angle
    per count at every speed, in both axes, and ignored movement while F9
    had released the mouse
    ([FINDINGS](FINDINGS.md#2026-12-12-direct-mouse-look-turns-one-to-one)).
    Not filed.

62. **Upscale presented frames with FSR 1 (`RECOMP_PRESENT_FILTER=fsr1`).**
    *Problem:* the D3D11 presenter can enlarge a frame only with a linear or
    point sampler. A title shown at its native 640x480 in a 1440p or 4K
    window, or any frame from the CPU renderer, is stretched 3-4.5x by a
    bilinear tap. That looks soft, and the framework offers no better
    reconstruction.
    *Evidence:* Brute Force renders above 480p on the D3D11 path, where its
    own resolve now offers FSR 1 (NEXTSTEPS milestone 11, steps 1 and 2).
    At 480p and with the CPU renderer, the frame reaches the presenter at
    guest size and is stretched there. This is a design gap observed in the
    code, not a defect.
    *Change:* [0059-present-fsr1.patch](../patches/xboxrecomp/0059-present-fsr1.patch).
    `RECOMP_PRESENT_FILTER=fsr1` (default unchanged: `linear`; `p...` is
    still point). EASU writes a picture-sized `R10G10B10A2_UNORM`
    intermediate. RCAS draws it into the letterboxed rectangle of the back
    buffer, with `RECOMP_PRESENT_FSR_SHARPNESS` (0 to 2 stops, default
    0.2). This happens only when the frame is enlarged; 1:1 and reduced
    frames keep the sampler. It runs on CPU-uploaded and shared frames
    alike, inside the existing keyed-mutex hold. Failures to compile, to
    create the shaders, the constant buffer or the intermediate, or a
    feature level below 11_0, log once and leave the presenter on linear,
    rather than falling back to GDI. An unrecognized filter or sharpness
    value is now reported, not silently linear. The patch vendors AMD's
    FidelityFX-FSR v1.0.2 `ffx_a.h` and `ffx_fsr1.h` unmodified in
    `src/video/fidelityfx_fsr` (MIT), with `LICENSES/MIT-FidelityFX-FSR.txt`
    and a NOTICE entry. `cmake/EmbedFsr1.cmake` embeds them at configure
    time as byte arrays for an `ID3DInclude`, so the build needs no Python.
    CMake publishes the generated directory as
    `XBOXRECOMP_FSR1_INCLUDE_DIR` for projects whose fixtures compile
    `gpu_present.c` themselves. Brute Force's `gpu_shared_present_test`
    uses it. No title knowledge. Adapted from this project's own D3D11
    resolve (`src/gpu/render_scale_d3d11.c`), with an offset for the
    letterbox.
    *Tests:* `tests/presenter_capture/fsr_presenter_test.c`, run by
    `run_windows.ps1` (which now also needs `cmake.exe` for the embed).
    Option parsing runs without a device. On hardware, it covers: flat
    colour, black and white within 2/255 with black bars; a hard edge
    keeping its far sides and crossing 50% at the picture's centre, which
    fails if RCAS's letterbox offset is removed; a 1:1 frame left to the
    sampler, exact; the default staying linear; and injected failures at
    `fsr-easu`, `fsr-rcas`, `fsr-buffer` and `fsr-intermediate` keeping
    linear. The whole suite passes (23 tests) on an RTX 5070. Not covered:
    WARP (the presenter always asks for hardware), picture quality, GPU
    time, a window resize between FSR frames (the intermediate is remade by
    size, but no fixture resizes) and a real feature-level-10 device.
    *Overlap:* checked 2026-12-12. No open or merged PR among 397, and no
    issue, mentions FSR, FidelityFX, upscaling or sharpening. #215 (merged)
    added the presenter and its point/linear filter, and #253 (merged) is
    texture filtering in the CPU rasterizer. Neither overlaps. Blood Wake
    has CAS sharpening and FXAA in its own post pass, but no FSR and nothing
    in the framework. Checked 2026-12-31: still no topic PR, but the #184 branch
    now has an FSR 1 window filter of its own, as a slang shader chosen with
    `RECOMP_PRESENT_SHADER` (`assets/shaders/edge-smoothing/fsr`). Ask there
    which form is wanted before filing. No upstream interaction was performed.
    *Before filing:* the patch applies on the local presenter stack (0024,
    0027, 0028 and 0038 change `gpu_present.c`). Rebase it onto
    upstream's presenter alone, where the test hooks
    (`present_test_result`, the capture copy) need 0027's or 0038's harness,
    or a smaller one of its own. Decide with maintainers whether vendoring
    240 KB of AMD headers is acceptable, or whether they would rather
    fetch them at configure time. Request explicit user approval before any
    issue, pull request or comment.
    *Vulkan equivalent (2026-12-14, downstream only):* the project's Vulkan
    presenter provider (item 50, `src/gpu/vulkan_present.c`) now applies
    the same filters. The FSR 1 HLSL, built with the pinned DXC at
    `-HV 2018` because HLSL 2021 rejects the headers' vector ternaries,
    runs EASU and RCAS as SPIR-V. A WARP D3D11 reference matches within
    2/255 per channel on NVIDIA and AMD
    ([FINDINGS](FINDINGS.md#2026-12-14-vulkan-presentation-filters-against-d3d11)).
    This exposes a framework gap: the patch-0048 provider seam gives a
    provider no filter setting, so each provider must parse
    `RECOMP_PRESENT_FILTER` and `RECOMP_PRESENT_FSR_SHARPNESS` itself and
    repeat the "enlarged frames only" rule. A future proposal could pass the
    parsed filter and sharpness with the provider's initialization. A
    related trap affects any C caller of `FsrRcasCon`: without `<math.h>`,
    C treats `exp2f` as an implicitly declared int function, and the
    sharpness constant becomes 0, which turns RCAS sharpening off. The project's test
    target hid the warning at `/W1`. Patch 0059 includes `<math.h>` and is
    not affected. No framework patch changed.
    *Status:* local framework patch; synthetic validation passes. The
    launchers set it with the D3D11 resolve's `RECOMP_GPU_UPSCALE` from one
    Upscaling choice. Not reviewed in retail play. Not filed.

63. **Make the Win32 framebuffer window DPI-aware.**
    *Problem:* neither the Win32 framebuffer window nor any part of the
    framework declares DPI awareness, and Brute Force has no manifest that
    does. Under Windows display scaling the process is DPI-virtualized. It
    sees the display, and its own fullscreen client area, in logical
    pixels. Its back buffer is sized to that, and the desktop compositor
    stretches the result to the panel with its own bitmap filter. Every
    renderer resolution is first reduced or enlarged to the logical size,
    then stretched again.
    *Evidence:* observed 2026-12-12 on a 3440x1440 panel at 150% scaling.
    The primary screen reports 2293x960 to a DPI-unaware process, and
    3440x1440 after `SetProcessDPIAware`. A retail run with
    `RECOMP_FULLSCREEN=1` at render scale 1.5 (960x720) published a
    1280x960 picture, the 4:3 fit of 2293x960, not the 1920x1440 the panel
    has room for
    ([FINDINGS](FINDINGS.md#2026-12-12-fsr-1-retail-timing-and-matched-captures-at-720p)).
    The framework's SDL presenter already asks for
    `SDL_WINDOW_ALLOW_HIGHDPI`; the Win32 window does not.
    *Change:* [0060-dpi-aware-window.patch](../patches/xboxrecomp/0060-dpi-aware-window.patch),
    generic, in `src/video/fb_present.c`. Before the window is created,
    the window thread sets per-monitor (v2) awareness for the whole
    process with `SetProcessDpiAwarenessContext`. It is process-wide, not
    per-thread, so the mouse layer's `ClientToScreen` and `ClipCursor`
    calls on the pad-poll thread stay in the window's pixel space. The
    process is not virtualized, so the window, borderless fullscreen and
    the presenters' swap chains all use the panel's pixels.
    `RECOMP_WINDOW_SCALE` now gives a client area of frame x scale x
    DPI/96, measured with `AdjustWindowRectExForDpi`. At 150%, scale 2 is
    1920x1440, the apparent size of 1280x960 at 100%. It still steps down
    until the window fits the work area. If the new window's DPI differs
    from the system DPI it was sized for, it is sized again.
    `WM_DPICHANGED` takes the suggested rectangle when windowed and covers
    the new monitor when fullscreen. The functions are looked up at run
    time; systems before Windows 10 1703 get `SetProcessDPIAware` (system
    awareness). It is on by default as a bug fix. `RECOMP_DPI_AWARE=0`
    leaves the process unaware, which gives the old sizes exactly.
    Awareness already set by a manifest or an earlier call is kept. A
    startup line reports the awareness, the window's DPI, client size and
    scale. Documented in `docs/runtime/environment-variables.md`.
    *Tests:* the new `fb_present_dpi` fixture (Windows; makes a window but
    never shows it; 21 checks). The process starts unaware. Opting out
    leaves it unaware and told 96 dpi. By default it becomes per-monitor
    v2, and a second call keeps that. The window rectangle is checked at
    96, 120 and 144 dpi on 4K, 3440x1392 and offset work areas: client
    sizes, centring, the step down to scale 1, and a frame measured at the
    window's DPI. A real hidden window from `fb_create_window` has the
    client area asked for at its own DPI. `WM_DPICHANGED` through
    `fb_wndproc` is checked windowed and fullscreen. On the development
    machine's 150% display the fixture saw 144 dpi and a physical 960x720
    client area (scale 2 does not fit 1392 rows). The fixture does not
    cover moving between monitors with different scales, the compositor
    stretch, or the mouse layer under scaling. `fb_present` and
    `input_mkb_capture` still pass, and a clean replay reproduces the
    toolkit tree.
    *Overlap:* checked 2026-12-12. No open or merged xboxrecomp PR or issue
    mentions DPI (title search of the latest 500 PRs, and PR and issue
    searches for "DPI"). #215 added the scalable window and fullscreen
    without DPI handling.
    *Retail (2026-12-12, 150% display, two runs):* the game logged
    per-monitor v2 at 144 dpi. Fullscreen covered the whole 3440x1440
    panel, and the D3D11 resolve output 1920x1440 instead of 1280x960.
    Windowed, the client area was 960x720 physical pixels, the old
    apparent size, centred on the work area. While captured, the mouse
    layer's cursor clip equalled that client area exactly, excluding the
    title bar
    ([FINDINGS](FINDINGS.md#2026-12-12-dpi-aware-window-and-true-2x-fsr-1-at-720p-retail)).
    Aim with real mouse movement was not exercised.
    *Before filing:* check the windowed size and mouse capture at 100%, and
    if possible across two monitors with different scales. Request
    explicit user approval before any issue, pull request or comment.
    *Status:* local framework patch; synthetic validation passes; retail
    check at 150% passes. Not filed.

64. **Let a wait-any leave out null handles (`RECOMP_WAIT_ANY_SKIP_NULL`).**
    *Problem:* `NtWaitForMultipleObjectsEx` passes the resolved handle array
    straight to `WaitForMultipleObjectsEx`. A zero (or unknown) token
    resolves to a null host handle, and the whole wait fails with
    `STATUS_UNSUCCESSFUL`. The Xbox kernel rejects a null handle too, but a
    title can publish a larger handle count before it stores the new
    handle, relying on its higher-priority waiter not running in between on
    the console's single CPU. On a multi-core host the waiter can read the
    new count first. A worker that treats a failed wait as fatal then exits
    and everything queued to it waits forever.
    *Evidence:* static, not yet observed in a retail run. Brute Force's I/O
    worker `sub_00264620` waits wait-any on `[0x4433B0] + 3` handles,
    rebuilds its array from a list without a lock, and exits on a failed
    wait; registration raises the count and only then signals the worker's
    wake slot
    ([FINDINGS](FINDINGS.md#the-io-worker-exits-on-a-null-handle)). The
    mechanism was first reported by an independent loader for the same
    executable,
    [zackattackly/brute-force-recomp](https://github.com/zackattackly/brute-force-recomp)
    Milestone 76, which fixed it in its own kernel the same way. That
    repository has no licence; only the finding is used. It matches this
    project's unexplained pre-movie stalls (item 49, patch 0047). The
    bridge logs only the first 20 multiple-object waits, and no
    retained log shows a zero token in one.
    *Change:*
    [0061-wait-any-skip-null.patch](../patches/xboxrecomp/0061-wait-any-skip-null.patch),
    generic, in `src/kernel/kernel_sync.c`. With
    `RECOMP_WAIT_ANY_SKIP_NULL=1`, a wait-any with at least one live handle
    waits on the live handles only and maps `WAIT_OBJECT_0 + k` and
    `WAIT_ABANDONED_0 + k` back to the caller's index. Wait-all and an
    all-null array keep failing. In both modes the first 16 null-handle
    multiple-object waits print one line naming the count, the first null
    index, the wait type and whether the handle was left out. Off by default
    because it departs from the kernel's behaviour; `0`, empty or unset
    keeps the old path and other values abort. Documented in
    `docs/runtime/environment-variables.md`. Brute Force enables it in
    `src/main.c` and `tools/build.py` unless set explicitly.
    *Tests:* new `kernel_wait_null` fixture, run twice by CTest
    (`RECOMP_WAIT_ANY_SKIP_NULL=0` and `=1`). It covers waits without nulls,
    a null between live handles, leading and inner nulls, a timeout with a
    null, an all-null wait-any and a wait-all with a null. A modelled worker
    waits on a counted but unfilled slot, is woken through its wake slot
    after the slot is filled, and must then see the job: with the option off
    it fails and exits, with it on it survives. Both pass; the existing
    `kernel_events` fixture still passes, and a clean replay reproduces the
    toolkit tree. The fixture does not cover `KeWaitForMultipleObjects`, a
    stale closed handle left in a slot, or alertable waits.
    *Overlap:* checked 2026-12-15. No open or merged PR or issue handles
    null handles in multiple-object waits (searches for "null handle",
    "NtWaitForMultipleObjectsEx", "WaitAny", "multiple objects" and "wait
    handle", and the #184 index). Merged #181 resolves guest events in
    `KeWaitForMultipleObjects`; merged #226 runs file I/O APCs at alertable
    waits; merged #247 adds `RECOMP_WAIT_LOG` for single waits. None
    overlaps.
    *Before filing:* see the race in a retail log (the new line), and decide
    whether the same treatment belongs in `KeWaitForMultipleObjects`.
    Request explicit user approval before any issue, pull request or
    comment.
    *Retail (2026-12-15, eight bounded D3D11 boots):* four with the title's
    mitigations on and four with patch 0047 and one-core pinning off all
    passed the old stall point; none logged a null handle, so the race was
    not observed and the change had nothing to act on
    ([FINDINGS](FINDINGS.md#the-io-worker-exits-on-a-null-handle)). Upstream
    would need a title where the race is seen, or this one's race observed.
    *Status:* local framework patch; synthetic validation passes; retail
    boots unaffected, race not yet observed. Not filed.

65. **Start `KeTickCount` near zero, as the console does.**
    *Problem:* the framework sets `KeTickCount` from `GetTickCount()`, the
    host's uptime, in `kernel_bridge.c` and the vblank loop in
    `xbox_memory_layout.c`. A console's count starts near zero at boot.
    After 24.8 days of host uptime the value passes 2^31, so title code
    that compares ticks as signed values, or against a deadline of zero,
    behaves differently from the console; after 49.7 days it wraps.
    *Evidence:* hypothesis for this title. The independent loader above
    (v0.124) lost all input on a PC with 41 days of uptime, but the faulty
    comparisons were in its own code, not the game's. No Brute Force code
    is known to depend on it.
    *Change:* none yet. A fix would report ticks relative to process start,
    on by default as a bug fix.
    *Overlap:* checked 2026-12-15. Open
    [#209](https://github.com/sp00nznet/xboxrecomp/pull/209) ("KeTickCount
    at 1 ms from one tick thread; periodic timers on their grid") changes
    how the count advances. Read on 2026-12-31: it still starts at the host's
    `GetTickCount()`, so it does not cover this item. Open [#495](https://github.com/sp00nznet/xboxrecomp/pull/495) runs
    `KeSystemTime` from the same thread. Build on #209.
    *Status:* planned; not prepared.

66. **Version the back-end contract and pass combiners and stages 1-3.**
    *Problem:* `Nv2aBackend` cannot tell what a back end was built against,
    so nothing optional can be added safely, and `Nv2aBatch` carries only
    stage 0 and the diffuse colour. A back end cannot draw anything that
    needs a second stage or a combiner program.
    *Evidence:* the header and `pushbuffer-executor.md` in v0.19.0 state the
    second gap. Local patch 0016 had to add its own table for it. The
    maintainer asked for both pieces on #306 (2026-11-06) and for the second
    again in the #346 review (2026-12-07).
    *Change:* two stacked, generic commits on v0.19.0, held as local branches
    in `.deps/xboxrecomp-upstream` (ignored by git, push disabled). They are
    not in the numbered patch stack and the title does not use them.
    - `pr/nv2a-backend-table` (`56e88352`): `nv2a_backend_table.h`, a
      version/size/capability header and one reader. Older tables read as
      zero past their end, newer ones pass while their extra fields are
      unused, and a wrong version or unknown capability is refused.
      `nv2a_backend_register_info` applies it to `Nv2aBackend`; the two
      existing registration calls go through it unchanged.
    - `pr/nv2a-pixel-state` (`91e5ad4c`): with
      `NV2A_BACKEND_CAP_PIXEL_STATE`, `Nv2aBatch.pixel` carries the combiner
      registers, four stages (mode, coordinate units, cube-face stride,
      border), clip-plane and shadow-compare modes and the fog colour, and
      `pixel_vertices` carries both colours, the fog factor and four
      coordinate sets. Off unless a back end asks. Pre-transformed batches do
      not get it, because the CPU rasterizer runs no combiners on them.

    *Tests:* on the #319 fixture, checked 2026-12-22 with MSVC on Windows.
    `nv2a-backend-table` covers the reader, refusal and replacement.
    `nv2a-backend-pixel` shades six scenes from the batch alone and compares
    every pixel with the CPU rasterizer's: no difference in any channel. 18
    deliberate faults in the new executor code each fail it. All eight CTests
    in `tests/nv2a_ffp_backend`, the ten other fixture groups that cover the
    executor or combiners, and the full toolkit build pass, with no new
    warnings in the executor or back-end headers. The table, pixel and
    contract tests also pass built with MinGW gcc. Not covered: linear
    filtering, mip levels, P8, DXT and swizzled depth stages, stage modes
    above 5, Linux and macOS, the cost of filling the extra vertices, and any
    title or real GPU back end.
    *Overlap:* checked 2026-12-22. #346 carries similar structures
    (`Nv2aStage`, `Nv2aPixelState`) inside its renderer PR; these were
    written against the CPU path after reading it. rtaranu's downstream
    `Nv2aBatchTexture` holds nearly the same per-stage data. #411 conflicts
    in one hunk and a CMake list; resolved in a scratch merge, all nine
    CTests passed. #410 conflicts only in the CMake list. #400, #403, #442,
    #451, #452, #456-#461, #463, #464, #468 and #470 merge cleanly. #184,
    #222 and #231 already conflict with v0.19.0 itself. Checked again
    2026-12-31 with the newer PRs that touch the same files: #472, #474, #477,
    #480, #488 and #511-#513 merge cleanly, and #346, #410 and #411 still
    conflict.
    *Before filing:* the maintainer's answer to Q1 on #306, agreement with
    #346's author on who sends the second commit, crediting #346 if its
    structure names stay, a rebase on #411 if it merges first, and a Linux
    run. Durable failure reporting, the other item promised on #306, is not
    started. Request explicit user approval before any issue, pull request or
    comment.
    *Status:* prepared as local branches; described in a
    [#306 comment](https://github.com/sp00nznet/xboxrecomp/issues/306#issuecomment-7976451831)
    on 2026-12-22, awaiting replies; no PR filed.

67. **Give each vertex-program batch an identity a back end can match.**
    *Problem:* temporal effects (anti-aliasing, FSR 3.1 or FSR 4 upscaling,
    motion blur, frame interpolation) need to know where each vertex was in
    the previous frame, so a back end must recognise the same draw one frame
    later. `Nv2aXVsBatch` carries the program, constants, inputs and indices.
    When the executor gathers the inputs as floats there are no guest stream
    addresses, and no field says which draw this is.
    *Evidence:* read from `nv2a_backend_ext.h` (patches 0016 and 0017) on
    2026-12-30 while planning FSR for the Vulkan back end, which uses only
    gathered inputs
    ([FINDINGS](FINDINGS.md#2026-12-30-fsr-1-fsr-31-and-fsr-412-feasibility-source-review)).
    It is a gap in the interface, not a defect. Hashing the program, indices and inputs found
    99.3% and 98.7% of the solid world's pixels again in two sessions of Brute Force's tutorial, without this
    change (2026-12-31,
    [FINDINGS](FINDINGS.md#2026-12-31-zooming-stopped-the-game-on-vulkan-and-the-first-draw-census)).
    Combat is not measured, so whether the change is needed is open.
    *Change:* none yet. A generic form would add optional fields filled by the
    executor: the guest address, stride and format of each vertex stream, the
    source and range of the indices, the program's start slot, and the draw's
    ordinal in the frame. The back end does the matching. Offer the fields
    only to a back end that asks, through item 66's capability table if that
    is accepted. No title knowledge.
    *Tests:* synthetic streams checking that identical draws in two frames
    give equal identities, that a changed stream, range or program does not,
    that repeated draws differ only by ordinal, and that nothing changes for
    a back end that does not ask.
    *Overlap:* checked 2026-12-30. No pull request title among the 501
    returned (through #520), no issue title, and no search for "motion
    vector", "FidelityFX", "upscaling", "temporal" or "draw identity" found
    related work. Item 40's ordered metadata is a separate need: it marks
    where the world scene ends. RT64, the N64 renderer, matches draws between
    frames for the same purpose; its code was not read.
    *Before filing:* measure the hash approach first (NEXTSTEPS B-U6). The
    title-side census for it exists since 2026-12-31
    (`RECOMP_GPU_DRAW_CENSUS`). Its first runs, 37 and 232 seconds of the tutorial,
    matched 99.3% and 98.7% of the solid world's pixels at 0.22 and 0.32 ms a frame. If the
    hash is good enough in a mission too, drop this item. Otherwise prepare the patch and fixture,
    and request explicit user approval before any issue, pull request or
    comment.
    *Status:* planned; not patched or filed.

68. **Say in the log why the host refused a file read or write.**
    *Problem:* `xbox_NtReadFile` and `xbox_NtWriteFile` turn every host error
    except the end of a file into `STATUS_UNSUCCESSFUL`. The error itself went
    only to `XBOX_TRACE`, which is compiled out by default. A closed handle, a
    refused buffer and a failing disk therefore look the same, in the title and
    in the log. A failed open already logs its error as a warning.
    *Evidence:* Brute Force sometimes stops drawing while a level loads, right
    after such a read. Three logs of it, from 2026-12-11 and 2026-12-30, do not
    say what the error was
    ([FINDINGS](FINDINGS.md#2026-12-30-the-tutorial-load-stall-again-at-12-raster-threads)).
    *Change:*
    [0063-log-failed-file-io.patch](../patches/xboxrecomp/0063-log-failed-file-io.patch),
    generic, in `src/kernel/kernel_file.c`. A failed read or write logs one
    warning with the host error, handle, length, position and size, and on
    Windows the path the handle names now. The status the title gets, the last
    error and reads at the end of a file are unchanged. It has no switch: it
    only adds a line where something already failed, as a failed open does.
    *Tests:* new `tests/kernel_file_io_log`: a read and a write refused by the
    handle's access, a read from a closed handle, and reads at the end of a
    file, which must log nothing. Its eight log checks fail without the change.
    Eight neighbouring file fixtures still pass. Windows only so far: the POSIX
    half has not been compiled.
    *Overlap:* checked 2026-12-30. No title among the 502 pull requests returned
    (through #521) and no search for "NtReadFile", "STATUS_UNSUCCESSFUL" or
    "dirty disc" logs this error. Open #465 changes what a failed read
    completes and open #507 changes the POSIX read and write calls; both touch
    neighbouring lines.
    *Before filing:* build and run the fixture on Linux, and rebase on #507 if
    it merges first. Request explicit user approval before any issue, pull
    request or comment.
    *Status:* local framework patch; synthetic validation passes. Not filed.

69. **Tell a caller when an allocation lookup could answer differently.**
    *Problem:* `xbox_ContiguousBlockIdentity`, `xbox_HeapBlockIdentity` and
    `xbox_GuestBoundsIdentity` (item 46) search a table on every call: back page
    by page to the block's first page, along the heap's blocks, or through 1,024
    bounds entries. A renderer that checks a cached texture asks several times
    per draw, although the answer changes only when memory is allocated or freed.
    *Evidence:* in Brute Force these lookups took 9.4% of the renderer thread's
    samples in scripted play. Its textures lie inside contiguous blocks that it
    allocates at startup, 16 blocks with 40 MB in all, so the search for the
    first page is long. The whole launch made 26 logged heap allocations.
    *Change:*
    [0064-memory-identity-epoch.patch](../patches/xboxrecomp/0064-memory-identity-epoch.patch),
    generic, in `src/kernel/xbox_memory_layout.c/.h`. `xbox_MemoryIdentityEpoch`
    returns a counter that moves with every allocation, claim, free, bounds
    registration or removal, and mapping reset. Each change bumps it under the
    lock its lookup takes, so a caller that reads the epoch first cannot pair an
    old answer with a new epoch. It adds a function and changes no behaviour, so
    it has no switch.
    *Tests:* `tests/memory_regressions`, all six modes, on Windows: each kind of
    change moves the epoch, and lookups, rejected registrations, a repeated free
    and a free that releases nothing do not. The project's own
    `bruteforce_guest_snapshot_test` uses it while another thread allocates.
    Not compiled on Linux.
    *Overlap:* checked 2026-12-30. None of the 502 pull requests returned
    (through #521) mentions these lookups, an epoch or a texture cache check in
    its title or text; open #472 is about the CPU renderer's texture cache per
    thread. The tracking index #184 was read for the same words.
    *Before filing:* it depends on item 46 and belongs in the same proposal.
    Build and run the fixture on Linux. Request explicit user approval before any
    issue, pull request or comment.
    *Status:* local framework patch; synthetic validation passes. Not filed.

70. **Publish `DMA_GET` while the pushbuffer is walked, not after it.**
    *Problem:* the local staged walk (patch 0008, `RECOMP_PB_WALK=staged`) wrote
    `DMA_GET` once, when a whole submission had run. Until then a title reads an
    old position. XDK D3D uses that distance to decide whether it can still
    change commands ahead of the GPU: its fence wait turns two spare commands
    behind the fence into "wait for idle" and "raise an interrupt", checks the
    distance again, and sleeps on the interrupt's event. If the walker has
    already passed those commands but `DMA_GET` still says it is far behind, the
    interrupt never comes and the title's thread sleeps for good.
    *Evidence:* one Brute Force launch stopped in exactly this state as seen from
    outside, but its fence state was not recorded, so the cause of that stop is
    likely and not proven
    ([FINDINGS](FINDINGS.md#2026-12-30-a-lockup-in-play-the-pushbuffer-walk-could-lose-a-wake-up)).
    A test program with the real walker and a transcription of the game's wait
    loses wake-ups with the old walk and none with the new one.
    *Change:*
    [0065-staged-walk-publishes-get.patch](../patches/xboxrecomp/0065-staged-walk-publishes-get.patch),
    generic, in `src/kernel/nv2a_pb_scan.c` and `xbox_memory_layout.c`. The
    staged walk of the ring now writes `DMA_GET` before every command, as the
    `dma` walk has done since #162. It has no switch, because it corrects a
    register that was wrong.
    *Still open:* two other walks write `DMA_GET` only at the end. One is the
    optional segment queue (`RECOMP_NV2A_SEGMENTS=1`, local). The other is
    upstream's default segment scan, found by reading v0.19.0; neither has been
    reproduced with this wait. #97 moved the default scan's write from before the
    walk to after it, which is right for reusing the ring but leaves this case.
    *Tests:* `tests/nv2a_pb_walk` has a `staged` mode that runs every check of
    the `dma` walk on the staged one; ten of them fail without the change. The
    project's `bruteforce_pushbuffer_test` changes the commands behind a fence
    during a walk. The segment, trap and PFB flush fixtures still pass. Windows
    only so far.
    *Overlap:* checked 2026-12-31 in the titles and texts of the 502 pull
    requests returned (through #521) and in the index #184. #162 (merged) made
    the `dma` walk publish per command and #97 (merged) is described above. Open
    #231 calls its synchronization before `DMA_GET` is published, and must do so
    before each write if it is combined with this. None covers this wait.
    *Before filing:* fold it into 0008 for the staged walk. For the default scan,
    reproduce the loss first; that part could be filed on its own. Build and run
    the fixture on Linux. Request explicit user approval before any issue, pull
    request or comment.
    *Status:* local framework patch; synthetic validation passes. Not filed.

71. **Let a title draw a menu over its picture and change options while it runs.**
    *Problem:* a title that wants an options menu in its own window has no way
    to add one. The window thread owns the window, the messages and the swap
    chain, and offers no hook for any of them. The presenter, the window, the
    controller mapping and the mouse layer read their `RECOMP_*` options once
    at the start. Nothing can keep the game from acting on the presses that
    are meant for the menu.
    *Evidence:* found by reading v0.19.0 while adding Brute Force's options menu
    ([RENDERING](RENDERING.md#options-menu-and-live-changes)). It is a missing
    feature, not a defect.
    *Change:* [0066-window-overlay.patch](../patches/xboxrecomp/0066-window-overlay.patch),
    generic. A title without an overlay behaves as before; there is no new
    environment variable.
    - `present_provider.h`: `xbox_FramebufferWindowSetOverlay()` registers two
      callbacks on the window thread. `message` sees each window message first
      and says whether it took it. `frame` gives a premultiplied BGRA picture of
      the client area with a revision, or nothing. The D3D11 presenter and GDI
      blend it last, at the window's resolution. A presentation provider can do
      the same with the helpers in that header.
    - `video_player.h`: fullscreen and window scale can be read and changed.
      `gpu_present_set_options()` changes VSync, the filter and FSR 1 sharpness.
    - `xinput_xbox.h`: `xbox_InputSetSuspended()` shows the game connected
      controllers at rest. `xbox_InputHostPads()` gives the menu all controllers
      as one. `xbox_InputReserveChord()` hides the button that opens the menu
      while another is held. `xbox_InputPadRemapReload()` reads the controller
      mapping again, and `mkb_set_enabled()` and `mkb_set_suspended()` control
      the mouse layer.
    *Tests:* the new `tests/window_overlay` fixture (Windows, three programs with
    hidden windows): message order, blended pixels with GDI and D3D11, option
    changes while presenting, and input suspension, the merged controllers, the
    hidden button and the mapping reload. The project's `bruteforce_menu_test`
    and Vulkan fixture use the same interface.
    *Limits:* Windows only. The SDL presenter does not draw an overlay, and the
    POSIX side has not been compiled with this patch.
    *Overlap:* checked 2026-12-31 in the titles of the newest 500 pull requests
    (through #521). None adds a menu or an overlay; the #184 branch has an
    options menu of its own under `src/enhance`, in no topic PR. Open #514 repaints the window
    only when the picture changed, in the same `fb_present.c`; an overlay's
    revision would have to count as a change. Open #440 changes the bumpers'
    mapping in the same `xinput_device.c`. The patch builds on the selected #405
    and #406. The provider seam it extends is local (0048), and the open
    discussion #312 asks which host hooks belong upstream.
    *Before filing:* ask in #312 whether the overlay belongs upstream. Split it:
    the overlay, the window and presenter options, and the input part. The
    last depends on 0055 and #405/#406, the first on 0048. Add the SDL side and
    build on Linux. Request explicit user approval before any issue, pull
    request or comment.
    *Status:* local framework patch; synthetic validation passes, and one D3D11
    run of the game used the overlay with a keyboard and mouse. Not filed.

72. **Open the audio output again after the device is lost.**
    *Problem:* upstream's Windows XAudio2 backend (`src/apu/apu_xaudio2.c`) opens the default
    device once in `xa2_init`. It passes no `IXAudio2EngineCallback`, so it never learns of
    `OnCriticalError`, after which XAudio2 needs a new engine. The queue then stays full.
    `pace_watch_stall` in `apu_core.c` notices, logs it once and drops every later
    period. Nothing opens the device again.
    *Evidence:* two Brute Force sessions on 2026-12-31 went silent within a second of an audio
    device change in Windows' log, and stayed silent until the game was closed
    ([FINDINGS](FINDINGS.md#2026-12-31-a-fourth-vulkan-session-the-filters-a-blurry-zoom-and-sound-that-stops)).
    The missing callback and the missing retry are from the source; the error code was not logged.
    *Change:* [0067-reopen-lost-audio-device.patch](../patches/xboxrecomp/0067-reopen-lost-audio-device.patch),
    in the backend only. It registers the callback. `xa2_queued_samples`, which the frame thread
    already calls for pacing, also checks that queued sound plays; after a critical error or one second
    without progress the output is lost. A helper thread closes it and tries to open a new one once a
    second, because those calls can block and the frame thread holds the APU lock. Meanwhile the queue
    reads as full, so the existing stall rule lets the host clock pace the APU. `xa2_samples_played`
    goes on counting over the outputs. `xa2_shutdown` waits up to two seconds for the helper. The loss
    and the return are logged. As a plain bug fix it has no switch.
    *Tests:* `tests/xaudio2` has new cases for a critical error, failing tries, a stall without an error,
    what is not a stall, a slow device, and shutdown at each stage. Each of 16 deliberately broken versions
    of the change fails them or hangs. The unchanged `apu_monitor`, `apu_lifecycle` and `apu_mmio_detach` fixtures pass. A
    local probe with the real XAudio2, playing silence, came back after an injected error and after a
    stopped engine ([FINDINGS](FINDINGS.md#2026-12-31-the-sound-comes-back-after-windows-loses-the-audio-device)).
    *Overlap:* checked 2026-12-31 in the titles of the newest 500 pull requests and issues. None
    covers a device lost while running. Merged
    [#31](https://github.com/sp00nznet/xboxrecomp/pull/31) handles startup failures and
    rejected buffers. The SDL2 backend (`apu_sdl2.c`) also opens its device once and does not
    handle a removed device; whether SDL2 recovers by itself was not checked.
    *Before filing:* confirm it in the game with a real device change, search upstream again, and request
    explicit user approval before any issue, pull request or comment.
    *Status:* local framework patch; tested outside the game only. Not filed.

73. **Write no depth while the depth test is off.**
    *Problem:* the CPU rasterizer in `nv2a_pb_exec.c` writes depth whenever `DEPTH_MASK` is on, even
    with `DEPTH_TEST_ENABLE` at 0, and `current_render_state` passes the bare mask to
    a GPU back end. Direct3D 8 keeps `ZWRITEENABLE` on when a title turns `ZENABLE` off, so a
    full-screen pass over a depth buffer that is still bound destroys the scene's depth.
    *Evidence:* Brute Force's depth of field copies the picture into 320x240 and
    160x120 surfaces with the 640x480 depth buffer bound, and then reads that depth to decide how much
    to blur. The upper-left quarter came out blurred, exactly to the middle of the screen
    ([FINDINGS](FINDINGS.md#2026-12-31-the-blurred-quarter-of-the-zoomed-picture)). That was seen with this
    project's D3D11 back end, which followed the same mask; in a test the CPU
    rasterizer lost the same quarter (1,024 of 4,096 pixels). OpenGL, Vulkan and Direct3D 11
    write no depth with the test off, and xemu relies on that. No test on a real
    console was found that shows it directly.
    *Change:* [0068-no-depth-writes-without-the-test.patch](../patches/xboxrecomp/0068-no-depth-writes-without-the-test.patch).
    The CPU rasterizer takes the depth buffer only while the test is on, and
    `Nv2aRenderState.depth_write` is 0 while it is off. A title that wants to write without comparing still
    can, with the test on and `ALWAYS`. As a plain bug fix it has no switch.
    *Tests:* the new `tests/nv2a_depth_test_off` runs the sequence of the zoom, a pass over the
    whole surface, a test that always passes, and the state that a back end receives. It fails six checks on
    the framework without the patch. The other `nv2a` fixtures that draw pass unchanged.
    *Overlap:* checked 2026-12-31 in the titles of the newest 500 pull requests and issues. None covers it, and
    upstream `main` has the same lines. Merged
    [#374](https://github.com/sp00nznet/xboxrecomp/pull/374) (depth read as color) is what
    makes the fault visible. Open [#462](https://github.com/sp00nznet/xboxrecomp/pull/462) and
    [#411](https://github.com/sp00nznet/xboxrecomp/pull/411) are near it.
    *Before filing:* confirm it in the game, look for a console test once more, search upstream again, and request
    explicit user approval before any issue, pull request or comment.
    *Status:* local framework patch. Not filed. The user confirmed the picture in the game on 2026-12-31.

74. **Tell GPU back ends about polygon offset.**
    *Problem:* the CPU rasterizer applies polygon offset since merged
    [#375](https://github.com/sp00nznet/xboxrecomp/pull/375), but `Nv2aRenderState` does not carry it, and
    neither `nv2a_backend.h` nor `nv2a_backend_ext.h` mentions it. A back end that uses all the fields it is given still draws
    a shadow map without the offset, with no message.
    *Evidence:* both of this project's back ends had the fault. In a test, a surface that draws its own shadow map stands
    completely in its own shadow ([FINDINGS](FINDINGS.md#2026-12-31-the-gpu-renderers-ignored-polygon-offset)).
    Brute Force enables the offset for its shadow casters and for `ZBIAS`; a visible fault in the
    game has not been tied to it. The dark character first blamed on it had another cause (item 75).
    *Change:* none in the framework yet. The back ends read `0x0338`, `0x0384` and `0x0388` with
    `nv2a_backend_reg` (`src/gpu/polygon_offset.h`). Upstream could add the three values to the state, or
    name them in the contract's comment as registers to read.
    *Tests:* this project's `test_polygon_offset_*` and the Vulkan fixture compare with the CPU renderer. A change of the contract
    would need a check in `tests/nv2a_ffp_backend`.
    *Overlap:* a search of the pull requests for "polygon offset" on 2026-12-31 found only #375 and two unrelated ones.
    [#306](https://github.com/sp00nznet/xboxrecomp/issues/306) governs changes of the back-end interface.
    *Before filing:* settle the form with #306, search again, and request explicit user approval before any issue, pull
    request or comment.
    *Status:* recorded gap; worked around in this project. Not filed.

75. **Pass a clear of depth on when there is no colour surface.**
    *Problem:* `clear_surface` in `nv2a_pb_exec.c` returns before it calls a back end's `clear` when
    `SET_SURFACE_COLOR_OFFSET` is 0, whatever the flags ask for. The draws of the same pass do reach the back end, with
    the surface that offset 0 resolves to. `zbuf_clear` does not run either, because the back end has a
    `clear`. So a shadow map drawn without colour is never cleared on a GPU, with no message.
    *Evidence:* Brute Force clears and draws a 512x512 `Z24S8` map at colour offset 0 with the colour mask off. On this
    project's D3D11 back end the map kept the nearest depth it ever held, and a character was dark from head to
    foot; on the CPU path he is lit
    ([FINDINGS](FINDINGS.md#2026-12-31-the-dark-soldier-his-shadow-map-was-never-cleared)). xemu decides from the flags alone
    (`pgraph_gl_clear_surface`).
    *Change:* [0069-depth-clear-without-color-surface.patch](../patches/xboxrecomp/0069-depth-clear-without-color-surface.patch).
    With colour offset 0 and a depth surface, the clear goes to the back end without its colour flags. With neither
    surface, or with nothing but colour to clear, it is still dropped. As a plain bug fix it has no switch.
    *Tests:* the new `tests/nv2a_depth_only_clear` checks the CPU path and which flags and surfaces a back end receives. It
    fails three checks on the framework without the patch. This project's
    `test_shadow_map_without_a_color_surface_is_cleared` compares D3D11 with the CPU rasterizer.
    *Overlap:* checked 2026-12-31 in the titles of the newest 500 pull requests and 300 issues. None covers it, and upstream
    `main` (`e71693bb38`) has the same line. Merged [#212](https://github.com/sp00nznet/xboxrecomp/pull/212) brought the
    clear rectangle, and open [#411](https://github.com/sp00nznet/xboxrecomp/pull/411) adds fields to the surface that a back end gets.
    *Before filing:* search upstream again, and request explicit user approval before any issue, pull request or
    comment.
    *Status:* local framework patch. Not filed. The user confirmed the picture in the game on 2026-12-31.

76. **Check more than the address when a texture reads a depth buffer.**
    *Problem:* since merged [#374](https://github.com/sp00nznet/xboxrecomp/pull/374) the CPU rasterizer answers a linear
    32-bit texture from its own depth buffer if the address matches (`zbuf_word` in `nv2a_pb_exec.c`). It checks neither
    the pitch nor what was drawn there last. So the texture still shows the old depth after a color
    picture was drawn at that address, or after the memory was freed and given out again. A 24-bit buffer that is cleared again as
    `Z16` is still read as 24-bit. The shadow comparison of merged
    [#373](https://github.com/sp00nznet/xboxrecomp/pull/373) uses the same lookup (`zbuf_read`).
    *Evidence:* synthetic only, found while giving this project's back ends the same rule. The `cpu-focus-blur` case
    pins what the CPU rasterizer does now ([FINDINGS](FINDINGS.md#2026-12-31-the-zooms-blur-now-goes-by-the-real-distance)). No title is
    known to depend on it.
    *Change:* none. A serial number for each depth buffer and color surface, the allocation's identity and a
    comparison of the pitch are enough in this project's Direct3D 11 and Vulkan back ends, which use them for color reads and
    for [shadow maps](RENDERING.md#shadow-maps).
    *Tests:* `test_focus_blur_reads_the_drawn_depth_by_default` lists the expected values of both.
    *Overlap:* checked 2026-12-31 in the titles of the newest 500 pull requests and 300 issues. Only #374 and merged
    [#373](https://github.com/sp00nznet/xboxrecomp/pull/373) (shadow comparison) touch it.
    [#380](https://github.com/sp00nznet/xboxrecomp/issues/380) asks how often a back end must write surfaces back, which
    decides what guest memory holds here.
    *Before filing:* find a title that shows it, search upstream again, and request explicit user approval before any issue, pull request
    or comment.
    *Status:* recorded gap. Not filed.

77. **Record a frame from a running title and replay it on any back end.**
    *Problem:* two runs of a title never draw exactly the same frame, because animation, timing and the camera differ. So
    a back end could be compared with the CPU rasterizer only on synthetic draws, or on pictures that are
    merely similar. `RECOMP_FRAME_TRACE` prints a frame's methods but not the memory they refer to.
    `nv2a_pb_replay.c` replays hard-coded words of one title's menu.
    *Evidence:* in this project, standing still in the same place, a CPU and a D3D11 capture from two runs differed
    by more than 8/255 in 0.24% of the pixels, with nothing to say how much of that was the renderer.
    *Change:* [0070-record-and-replay-frames.patch](../patches/xboxrecomp/0070-record-and-replay-frames.patch).
    With `RECOMP_FRAME_RECORD=<directory>` and a request file, the next frame is saved whole: the registers in the order of
    their last writes, program memory, constants, contiguous memory, every 3D-class word, and before each
    draw, clear and flip the words of memory that the title changed. Surfaces that the running renderer wrote are left
    out of the changes, and pixels that the title wrote into them are kept. `nv2a_frame_replay` feeds the file
    to `nv2a_pb_exec_method`. `nv2a_pb_scan.c` gets a tap (`nv2a_pb_set_tap`), one test a word when unused. Off
    by default, and the host has to call `nv2a_frame_record_install`.
    *Tests:* the new `tests/nv2a_frame_record` records from a walked pushbuffer and replays after it has overwritten memory,
    registers, program and constants; the pictures must be identical. Twelve deliberate faults in the recorder each fail it.
    This project's `tests/test_frame_replay.py` replays a made-up recording on D3D11 and Vulkan.
    *Limits:* contiguous memory only (offsets outside it are counted), the 3D class only, no PVIDEO or other display state,
    and the title waits while a frame is recorded.
    *Overlap:* checked 2026-12-31: no pull request or issue offers it. Merged
    [#389](https://github.com/sp00nznet/xboxrecomp/pull/389) records controller input, and open
    [#477](https://github.com/sp00nznet/xboxrecomp/pull/477) is about dumping a back end's pictures.
    [#306](https://github.com/sp00nznet/xboxrecomp/issues/306) is where a shared way to compare back ends would be discussed.
    *Used on a real title (2026-12-31):* 21 frames of a 428-second session, no offset outside contiguous memory. They showed two
    faults that no synthetic test had (item 78, and one in this project's D3D11 renderer).
    *Before filing:* search upstream again, and request explicit user approval before any issue,
    pull request or comment.
    *Status:* local framework patch. Not filed.

78. **The CPU rasterizer draws a pixel on a shared edge twice.**
    *Problem:* `raster_triangle` and `xf_rows` count every edge as inside. A pixel whose center lies exactly on the edge between
    two triangles is drawn by both, and a quad whose right and bottom edges run through centers is a column and a row too large. D3D's
    rule, which back ends on a GPU follow, gives such a pixel to a top or a left edge only. Visible with blending: the
    diagonal of a transparent quad is drawn twice. Visibility counts are too high for the same reason: 20 for a 4x4 quad.
    *Evidence:* in 15 of this title's 16 recorded frames (item 77) the CPU picture differed from D3D11 and Vulkan on the diagonals of HUD
    quads and in the last row of text placed on half pixels, by up to 114/255. With the change those differences are gone.
    That the NV2A itself follows the rule is taken from Direct3D's, and was not measured on a console.
    *Change:* [0071-top-left-fill-rule.patch](../patches/xboxrecomp/0071-top-left-fill-rule.patch). A center exactly on an edge is
    drawn if it is a top or a left one, for either winding. Both triangles on an edge measure from the same end of it, so that they get
    exactly opposite values and rounding neither draws a pixel twice nor leaves it out. No switch: it is a plain bug fix.
    *Tests:* the new `tests/nv2a_fill_rule` adds boxes (both diagonals, all windings and first corners, on whole, half and quarter
    pixels), closed fans, and 2,000 edges that run through a center as nearly as floats allow, and counts how often each pixel
    is drawn, with one raster thread and with four. The old code and seven deliberate faults each fail it. The other 18 executor fixtures run
    unchanged.
    *Overlap:* checked 2026-12-31 by title and by search ("fill rule", "top-left", "shared edge"): none offers it. Open
    [#511](https://github.com/sp00nznet/xboxrecomp/pull/511),
    [#470](https://github.com/sp00nznet/xboxrecomp/pull/470) and
    [#231](https://github.com/sp00nznet/xboxrecomp/pull/231) rework the same pixel loops and would need the same rule.
    *Before filing:* search upstream again, measure the cost in a CPU-rendered run, and request explicit user approval.
    *Status:* local framework patch. Not filed.
79. **With VSync off, the window shows at most about 62 pictures a second.**
    *Problem:* the window loop in `fb_present.c` sleeps 16 ms after each picture unless the presenter says that it waited for the
    display. `gpu_present.c` says so only with VSync on, so turning VSync off lowers the rate of shown pictures to that of a 60 Hz
    screen, and the newest frame can be 16 ms old. A registered presentation provider that presents without waiting, as this project's
    Vulkan one, gets the same sleep.
    *Evidence:* read in the code on 2026-12-31 while adding this project's frame rate limit. Not measured in a title.
    *Change:* none yet. The loop could wait for the next flip, with the 16 ms as the limit, instead of sleeping; the flip already goes through
    `fb_publish`.
    *Tests:* none yet. A fixture would publish flips faster than 62 a second and count the pictures presented.
    *Overlap:* checked 2026-12-31 by title: none offers it. Merged
    [#215](https://github.com/sp00nznet/xboxrecomp/pull/215) brought the loop's present form, and open
    [#415](https://github.com/sp00nznet/xboxrecomp/pull/415) touches only the SDL presenter. Open
    [#513](https://github.com/sp00nznet/xboxrecomp/pull/513) lets the idle GPU thread sleep, which matters to the same users (handhelds).
    *Before filing:* measure it, write the change with its fixture, search upstream again, and request explicit user approval.
    *Status:* recorded gap. Not filed.

80. **Record the sound without holding up the sound thread.**
    *Problem:* `RECOMP_AUDIO_WAV` writes its file with `fwrite` from the APU
    frame thread. When the host takes long over a write, no sound is made
    meanwhile, so the diagnostic can cause the dropouts that it is used to find.
    *Evidence:* a retail session of 2027-01-01 logged eleven pauses of 21 to
    60 ms and one dropout, all at whole multiples of 1.365 s, in which the file
    grows by 256 KB ([FINDINGS](FINDINGS.md#2027-01-01-every-positioned-sound-comes-out-in-the-middle)).
    A run without the recording was not made for comparison.
    *Change:* none yet. Hand the samples to a writer thread through a ring.
    *Tests:* extend `tests/apu_wav` with a slow file.
    *Overlap:* not checked upstream.
    *Status:* recorded gap; no local patch.

### Open upstream work to select or coordinate with

These existing PRs may help Brute Force directly or own an interface touched
by a local candidate. Statuses were checked on 2026-12-31. The newer ones worth
selecting, or watching at a rebase, are under
[Pull requests to consider selecting](#pull-requests-to-consider-selecting) and
[Watch at the next rebase](#watch-at-the-next-rebase).
Measure performance changes with the
[benchmark protocol](./PERFPLAN.md#phase-0-measurement-and-ceiling-probes)
before adding them to the selected list. Coordination-only rows should not be
selected as if they were interchangeable implementations.

| Work | Purpose | Relevance | Status |
| --- | --- | --- | --- |
| [#184](https://github.com/sp00nznet/xboxrecomp/pull/184) | Index the portability, kernel and GPU-backend series | Coordination point for 0008 and 0014-0029; explicitly not intended to merge | Open draft index |
| [#306](https://github.com/sp00nznet/xboxrecomp/issues/306) | Incrementally evolve `Nv2aBackend`; keep renderers downstream and presentation host-owned | Governs the contract used by the Vulkan exemplar; #319 is its merged first fixture | Open design record with maintainer direction; build on it, do not duplicate. Q1/Q2 unanswered; [follow-up posted](https://github.com/sp00nznet/xboxrecomp/issues/306#issuecomment-7976451831) on 2026-12-22, no reply by 2026-12-31 |
| [#312](https://github.com/sp00nznet/xboxrecomp/issues/312) | Decide which downstream host-layer hooks belong upstream | Its unanswered presentation question is adjacent to the host-owned Vulkan handoff | Open discussion; no maintainer response |
| [#222](https://github.com/sp00nznet/xboxrecomp/pull/222) | Re-sent NV2A state, window clip, clear rect and face culling | Fold demonstrated 0009/0010 corrections and fixtures here instead of competing | Open |
| [#231](https://github.com/sp00nznet/xboxrecomp/pull/231) | Pipeline the CPU rasterizer behind the executor | CPU reference path; overlaps 0008 and 0013 | Open, stacked on merged #228; not measured. #470 is a newer, opt-in rebase of it; compare that one |
| [#266](https://github.com/sp00nznet/xboxrecomp/pull/266) | Treat a short sequencer-off interval as active | Audio alternative adjacent to local 0030-0034 | Open; do not select without title A/B/A |
| [#400](https://github.com/sp00nznet/xboxrecomp/pull/400) | Title wait hooks sleep until NV2A progress | Generic primitive for 0036; since `b34485c747` the PFB flush clear also notifies | Open; [replied](https://github.com/sp00nznet/xboxrecomp/pull/400#issuecomment-7975736149) 2026-12-22 with synthetic results; re-cut 0036 on it once released |
| [#411](https://github.com/sp00nznet/xboxrecomp/pull/411) | Swizzled-surface, zeta-format and P8-palette back-end fields | Owns the field 0040 extends; drops the palette entry count | Open; commented 2026-12-11, no reply by 2026-12-31 |
| [#429](https://github.com/sp00nznet/xboxrecomp/pull/429) | Rebuild a generated chunk that stalls MSVC, without optimization | The MSVC 19.50+ stall among the [potential issues](#potential-upstream-issues) | Open |
| [#445](https://github.com/sp00nznet/xboxrecomp/pull/445) | Raise the Windows audio frame thread and use a 1 ms timer | The same change as retired 0033 (item 34) | Open; measure before reopening item 34 |
| [#452](https://github.com/sp00nznet/xboxrecomp/pull/452), [#511](https://github.com/sp00nznet/xboxrecomp/pull/511) | Faster DXT sampling; a faster pixel loop behind a switch | Items 10 and 11; #511 would undo 0068 and 0071 while it is on | Open; not measured |
| [#483](https://github.com/sp00nznet/xboxrecomp/pull/483), [#484](https://github.com/sp00nznet/xboxrecomp/pull/484), [#515](https://github.com/sp00nznet/xboxrecomp/pull/515) | Heap block lookup, freed contiguous memory, the reclaim table | The tables that 0041 and 0064 extend (items 46 and 69) | Open; #484 and #515 conflict with the local stack |
| [#513](https://github.com/sp00nznet/xboxrecomp/pull/513) | Let the idle GPU thread sleep | Item 16 | Open; conflicts with the local stack |

v0.18.0 includes #286, #314, #319-#343 and the v0.17.0 set #249, #251,
#253, #258, #261, #272-#274 and #285 as base behavior rather than
standalone selections. The patch stack retains #249's strip winding and
#273's transform-constant fast path with the staged walker's CALL-state
tracking and GPU audit, registers the #285/#319 backend fixtures without
dropping local restrictions, and rebases the external DSP on #286's physical
alias contract. Retail validation remains open.

- **#231:** The upstream [review](https://github.com/sp00nznet/xboxrecomp/pull/231#issuecomment-6270034277)
  flags counter wrap, incomplete worker-state snapshots, and publishing GET
  before workers drain. Cover queue saturation, render-to-texture dependencies,
  and GET, semaphore, flip and flush ordering before evaluating it. Patch 0012
  is complementary rather than overlapping.

The separate GPU series in [#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
is related prior art, not an interchangeable implementation: equivalence of
its constant handling for non-increasing packets is unverified. No gameplay
benchmark has been run for these candidates; compare at least three matched,
alternating A/B/A runs per variant and report distinct world frames and visual
fidelity, not flips alone.

## JSRF-PC prior-art review

On 2026-10-31, the review covered
[spriteice/JSRF-PC](https://github.com/spriteice/JSRF-PC) at
[`36e08c18dd56d03458ab43d79631c43740c867c3`](https://github.com/spriteice/JSRF-PC/commit/36e08c18dd56d03458ab43d79631c43740c867c3):
146 fork commits after its `4d31983557fb15631d31824b08fe80da6f0650b4`
merge base with JSRF Unleashed. The fork says its additions are AI-written;
that is not a correctness finding, but it makes independent fixtures and
Brute Force measurements mandatory rather than treating its changelog as
validation.

The fork's project-owned code is MIT-licensed, while its xemu-derived APU
files remain LGPL-2.1-or-later. No code was copied in this review, so
`THIRD_PARTY_NOTICES.md` did not change. Any later adaptation must credit the
fork and exact commit, retain the applicable notice, and keep title-specific
JSRF hooks and addresses out of generic patches.

The 2026-11-10 refresh confirmed xboxrecomp `main` was v0.17.0 at
`343b6d8901723b37ce568b2418c5df4e1fe1d223`. Targeted title/body searches
through pull requests up to #321 and issues up to #306 found no exact upstream
submission for the flag-entry guard, software-interrupt ABI, index-run
batching, or same-bit vblank race. Merged #42 is related prior art for the
flag-entry guard: it rejects weak immediate references inside an already
decoded instruction, not a branch at a valid instruction boundary that
consumes incoming flags. Then-open #308 changed DPC exclusion but not the
software-interrupt declarations, bridge argument source, or stack-pop table.
Merged #217 is related to voice locking, but it only adds the per-voice lock;
it does not defer a frame until the title releases `VOICE_LOCK`.

Checked again on 2026-12-31: open #494 covers the software-interrupt ABI (J2),
and merged #341 and #365 cover J4 and J5. J1, J3 and J6 are still covered by no
pull request.

### J1. Reject immediate-derived function starts that consume incoming flags

- **Problem:** `_pass_imm_ref_targets` can split a real function between a
  flag-producing instruction and its conditional branch when an unrelated
  immediate happens to equal the branch address. The existing
  `require_entry_frame` callback-table path already rejects that shape, but
  the immediate-reference pass does not.
- **Evidence:** JSRF-PC commit
  [`36e08c1`](https://github.com/spriteice/JSRF-PC/commit/36e08c18dd56d03458ab43d79631c43740c867c3)
  reports a title IOCTL value that named the `jne` after a `cmp`, truncating a
  result-banner update. Its focused eight-case test passed locally. A
  source-and-test-only `git apply --check` succeeded against Brute Force's
  selected-plus-local toolkit tree with only line offsets. This is portability
  evidence, not proof that the supported Brute Force executable changes.
- **Change:** extract the existing arithmetic-flag entry check into
  `DisasmEngine.reads_flags_on_entry` and call it before accepting an
  immediate-reference target. This is generic recompiler logic.
- **Tests:** carry the positive and negative immediate-boundary cases, then
  run all `tools/disasm` tests. Regenerate the supported Brute Force revision
  both ways and review every changed function boundary and translation, rather
  than accepting a lower function count as success.
- **Overlap:** refreshed 2026-12-31. Merged #42 rejects weak immediate
  references that land inside decoded instructions, while this case lands on a
  valid instruction boundary and consumes incoming flags. No exact follow-up
  PR or issue was found. It also complements the missed-callback investigation:
  stronger discovery needs stronger false-positive rejection.
- **Before filing:** test more titles and compiler shapes, especially entries
  that legitimately begin with string operations or partially define flags;
  report the full corpus delta without game bytes.
- **Status:** planned; first in the [submission queue](#submission-queue).

### J2. Correct the software-interrupt exports' fastcall ABI

- **Problem:** the selected kernel declares `HalRequestSoftwareInterrupt` and
  `HalClearSoftwareInterrupt` as `__stdcall`; their bridges read a stack
  argument and report four callee-popped bytes. The Xbox ABI passes the IRQL
  in `cl`/`ecx` and does not pop a stack argument.
- **Evidence:** JSRF-PC commit
  [`a3938ee`](https://github.com/spriteice/JSRF-PC/commit/a3938eeee4d18a1bdb9d69d5555b9284a24479d5)
  changes the declarations, bridge reads, and stack-pop table. The patch
  applies cleanly to the selected-plus-local toolkit tree. Independent
  [nxdk](https://github.com/XboxDev/nxdk/blob/f8c52e4be65bab7d6e10455db8d86d69d232bbe3/lib/xboxkrnl/xboxkrnl.h)
  and
  [Cxbx-Reloaded](https://github.com/Cxbx-Reloaded/Cxbx-Reloaded/blob/585c49a50af1255ab155099e06f24505f9c5a800/src/core/kernel/exports/EmuKrnlHal.cpp)
  declarations also identify `HalRequestSoftwareInterrupt` as fastcall.
- **Change:** use `__fastcall`, marshal the bridge argument from `g_ecx`, and
  return zero stack-pop bytes for ordinals 38 and 48. This is a plain generic
  ABI fix; it does not need an environment switch.
- **Tests:** add a kernel-bridge fixture that places different sentinels in
  `ecx` and the first stack slot, verifies the IRQL received by each export,
  and verifies zero stack cleanup. Compile-time declarations alone are not
  sufficient.
- **Overlap:** open [#494](https://github.com/sp00nznet/xboxrecomp/pull/494) (checked 2026-12-31) corrects both exports, and
  36 others. Closed #308 (not merged) changed DPC exclusion in `kernel_hal.c` but not these declarations,
  bridge reads, or stack-pop entries. The selected tree already bridges
  `NtProtectVirtualMemory` and `KeSetDisableBoostThread`, so those earlier
  JSRF-PC kernel additions need no second adaptation.
- **Status:** do not file; #494 covers it.

### J3. Do not mix a voice while the title holds `VOICE_LOCK`

- **Problem:** merged #217 prevents `VOICE_LOCK` from waiting for an entire
  frame by giving each voice a small spin lock. The current frame walk still
  processes an active voice while its `voice_locked` flag is set, so it can
  observe a partially applied title update and write back position or envelope
  state over that update.
- **Evidence:** JSRF-PC commit
  [`ba86819`](https://github.com/spriteice/JSRF-PC/commit/ba8681947bae653d763d942a0cd61fcdb26523f8)
  gathers active voices, waits on the existing APU condition until all are
  unlocked, and then mixes them. Its fixture changes a locked voice's right
  route while a frame is pending and requires the new route to be used. The
  source patch does not apply directly because the selected APU and local
  tracing have diverged; the behavioral gap remains visible in the current
  frame loop. No Brute Force title trace has established a hit.
- **Change:** manually port the gather/wait/mix separation to the selected APU,
  preserving the existing per-voice spin lock, trapped-idle handling, pause
  behavior, accurate-DSP hooks, and frame statistics.
- **Tests:** extend the existing `apu_vp` fixture with the locked-route case,
  multiple locked voices, pause during the wait, and a missed-wakeup stress
  case. Add default-off wait counters before doing matched title captures.
- **Overlap:** #217 supplies the complementary per-voice lock and remains the
  foundation. Merged #264, open #266 and closed #270 concern sequencer timing,
  not this title-owned voice-update interval.
- **Before filing:** prove the wait cannot deadlock with `d->lock`, shutdown,
  or pause; run fold and external-DSP lifecycle tests; then compare title audio
  and game-thread waits without lowering the host queue.
- **Status:** planned generic correctness adaptation; manual port required.

### J4. Pace voice-processor frames individually

- **Problem:** the selected pacer admits work in 256-sample encode periods, so
  the 32-sample voice-processor frames inside a period can run as a burst.
  A title that waits for the next voice frame to retire an idle voice can
  therefore wait several milliseconds.
- **Evidence:** JSRF-PC commit
  [`4f6012c`](https://github.com/spriteice/JSRF-PC/commit/4f6012c76d2e077d6a82d244b5a87a22898db949)
  reports an isolated mean wait reduction from 5.3 ms to 0.6 ms with ring
  pacing and fewer late JSRF frames. Its source patch conflicts with the
  selected queue pacer and SSL hold, although its new fixture files apply.
  Brute Force has no measurement attributing game-thread cost to this wait.
- **Change:** if profiling justifies it, teach `mcpx_apu_pace_step` about each
  32-sample VP frame while retaining the current 256-sample output period,
  queue high/low water marks, SSL hold, and external-DSP worker.
- **Tests:** adapt the synthetic idle-retirement latency test; also cover
  pause/resume, trapped and held frames, exact sample counts, queue bounds,
  underrun counters, and both fold and external-DSP modes.
- **Overlap:** merged [#341](https://github.com/sp00nznet/xboxrecomp/pull/341) (v0.18.0) paces one 32-sample frame at a time.
  Merged #264, open #266 and closed #270 are adjacent.
- **Status:** closed; #341 is in the pinned release.

### J5. Batch non-incrementing index-word runs

- **Problem:** both selected pushbuffer walkers still dispatch each
  `ARRAY_ELEMENT16` or `ARRAY_ELEMENT32` parameter word separately, even when
  one non-incrementing packet contains thousands of index words.
- **Evidence:** retained complete Brute Force audit generation
  `20261111-002138-a9dbc18a` counted 73,787,237
  `ARRAY_ELEMENT16` words and 115,904 `ARRAY_ELEMENT32` words. They expand to
  147,690,378 indices, exactly matching `ARRAY_REQUESTED` and
  `ARRAY_BUFFERED`; no `DRAW_ARRAYS` method row was present. This proves
  material dispatch volume, not a speedup or reviewed scene identity.
- **Change:** patch
  0046 (retired in the v0.19 rebase) adds exact
  default-off `RECOMP_PB_INDEX_RUNS=1` handling to both selected walkers and
  the executor. It batches only eligible subchannel-zero non-incrementing
  index runs, respects packet, PUT, segment and physical-wrap boundaries,
  preserves final method state and exact capacity behavior, and forces scalar
  dispatch while GPU audit is active.
- **Tests:** project coverage exercises staged and segment walks, split
  packets, CALL/RETURN, physical wrap, other subchannels and increasing
  fallback. Framework fixtures cover complete scalar/run executor-state
  equality, capacity and inactive primitives, exact audit counts, invalid
  options and fail-closed stream handling. The directly affected CTests
  passed 2/2, 4/4 and 9/9; the fully provisioned project suite passed 972;
  framework tools passed 995 plus 134 subtests with two skips; and a fresh
  complete replay verified tree
  `3e3ae3600802d2bf4446d86fc546322d60849047`.
- **Overlap:** the old JSRF commit `e81e29c` was force-removed. Its surviving
  replacement,
  [`bf59dcf`](https://github.com/spriteice/JSRF-PC/commit/bf59dcfcbb9d78813e572007ee64b76d77a68d90),
  reports JSRF-specific volume and renderer-side timing and remains prior art
  only. No code was copied. The complete xboxrecomp PR list and tracking index
  #184 were checked on 2026-11-11; no exact xboxrecomp candidate was found.
  Merged [#365](https://github.com/sp00nznet/xboxrecomp/pull/365) (v0.19.0) has since added method runs, on by default.
- **Status:** closed; patch 0046 was retired in the v0.19 rebase in favor of
  #365. No Brute Force speedup is claimed.

### J6. Stress the local vblank acknowledgement against a concurrent raise

- **Problem:** a status-bit clear based on an earlier observation can erase a
  newly raised interrupt that uses the same bit.
- **Evidence:** JSRF-PC commit
  [`07e20c7`](https://github.com/spriteice/JSRF-PC/commit/07e20c704e90794eb9610bad6d83c86b04292832)
  replaces whole-register completion with compare/exchange and a second PCRTC
  check; its stress fixture reports no losses where the old code lost 0.4-0.9%
  of 200,000 vblanks. Brute Force's selected tree has a different, more
  elaborate ack owner and `tick_busy` protocol, so the patch does not apply.
  That divergence is not proof that every same-bit interleaving is covered.
- **Change:** adapt the race fixture, not the implementation. Force a raise
  between the local watcher's observation and clear, and change the handshake
  only if the current test can lose the new vblank.
- **Tests:** count every raised, claimed, acknowledged and coalesced vblank;
  exercise masked delivery, a late DPC, the nv2a-ack backstop, PGRAPH bits and
  shutdown. Keep the existing flush, semaphore and flip-hold protocols intact.
- **Overlap:** no exact xboxrecomp PR or issue was found in the targeted
  search. This is adjacent to the local vblank-ack and safe-point patches, not
  a clean replacement for them.
- **Before filing:** produce a deterministic local reproducer and isolate the
  smallest generic fix. Do not infer a defect from JSRF's different state
  machine alone.
- **Status:** planned synchronization audit.

### Disposition of the other reviewed improvements

- JSRF-PC's direct DXT upload
  ([`39f73fa`](https://github.com/spriteice/JSRF-PC/commit/39f73fa2e04a4353255d42972124c4e5f9c87cf1))
  and combiner constants as uniforms
  ([`adf4574`](https://github.com/spriteice/JSRF-PC/commit/adf457458a829c98ec5ae1be034dc0e9c46079b1))
  are already present in Brute Force's D3D11 architecture: eligible DXT data
  goes directly to BC1-3 textures, and `GpuRcKey` excludes C0/C1/final
  constants while a persistent constant buffer carries them. No adaptation is
  needed.
- The wider OpenGL vertex-cache hash, GL error polling, reversed depth,
  Linux display pacing and P-core pinning do not map to the current Windows
  D3D11 target or need independent Brute Force evidence before they become
  work items.
- The loading-frame fix
  ([`19630f4`](https://github.com/spriteice/JSRF-PC/commit/19630f4e807bc9dddfa39e554c22f167dfd313fc))
  is specific to JSRF's OpenGL display-buffer bookkeeping. Brute Force's
  prolonged black-frame observation still had scene batches and program
  vertices, so it is not evidence of the same condition.
- JSRF-PC's queued-GPU experiment
  ([`f62e007`](https://github.com/spriteice/JSRF-PC/commit/f62e0072cd6fc2e7572b93cd7bed376241f48576))
  completes the PFB flush at the register write so the title can run ahead.
  That shortcut is **dropped for Brute Force**: it conflicts with the measured
  flush handshake and the explicit rule not to skip or prematurely satisfy
  flushes for speed. Only an event-driven wait on the real acknowledgement,
  plus separately proved GET/fence batching, remains eligible.

## Further investigation and standalone follow-up

- **Hold every flip in a walk, not only the last.**
  - *Problem:* `xbox_FlipHoldStall` releases a pending, unpolled hold when
    the walk reaches a second `FLIP_STALL`, and the ack loop polls holds only
    between walks. A title that queues several frames before the walker runs
    is held only at the last frame of each walk, so `RECOMP_FLIP_PACING`
    cannot enforce the title's own presentation interval.
  - *Evidence:* in one retail Brute Force run, 9,830 swaps all requested
    interval 2, but only 1,516 holds engaged, with no timeouts. Flip rate and
    spacing matched the pacing-off runs, about 84–86 flips/s in movement
    ([FINDINGS](FINDINGS.md#2026-12-11-30-fps-flip-pacing-trial)). Attributing
    this to several stalls per walk is a hypothesis from the source; the
    unpolled releases were not counted.
  - *Change:* none yet. Count the unpolled releases in the hold report first.
    A fix would end or suspend the walk at a held `FLIP_STALL` and resume
    after release. That touches walk segmentation, the PFB flush
    acknowledgement and the event-driven waits (patches 0036 and 0045). It
    must not satisfy a stall early.
  - *Tests:* `tests/flip_hold` with several stalls in one walk; an executor
    fixture that queues several frames and checks that each is released on
    its own vblank target.
  - *Overlap:* merged
    [#192](https://github.com/sp00nznet/xboxrecomp/pull/192) introduced the
    hold. Open [#454](https://github.com/sp00nznet/xboxrecomp/pull/454) limits an immediate swap to one vblank. No open PR or
    issue addresses several stalls per walk (checked 2026-12-31).
  - *Before filing:* instrument and confirm the cause, then design the
    mid-walk suspension with the #400 progress primitive in mind.
  - *Status:* planned.
- **Call the audio model directly for constant register addresses.**
  - *Problem:* each access to the emulated audio registers is a trapped page
    fault, even where the lifter knows the address.
  - *Evidence:* commit `d47ba85a` on the #184 branch (2026-10-12) lets the
    lifter emit direct calls for such `mov` instructions. Its author measured
    7,500-8,000 accesses a second in BLiNX 2, about 410 ms of the title thread
    per second under Proton. That is Wine's cost, not Windows's. The number of
    accesses in Brute Force has not been measured.
  - *Change:* none. Count the accesses first.
  - *Before filing:* nothing to file; it is another project's work. Selecting it
    needs a regeneration and a check against patch 0049, which changes the same
    `apu_mmio_hook.c`.
  - *Status:* recorded 2026-12-31; not planned.
- **Recover missed indirect callback entries safely.** The observed XPP
  callback at `0x0037EE7C` required a
  [title seed](../fingerprints/retail-seeds.json); the indirect call and
  function prologue were observed locally. Investigate whether a general
  function-discovery improvement can recover analogous code without
  misclassifying mixed code/data. A synthetic reproducer and negative cases
  are needed before proposing an upstream change.
  - *More evidence (2026-12-26):* two more entries needed title seeds, each
    with a specific gap. `0x0001D8F0` is an address-taken virtual-call thunk
    after a non-returning call, `int3` and `nop`. `_pass_imm_ref_targets`
    skips targets in `claimed`, and `claimed` includes
    everything an alias entry reaches, here through the padding into the
    thunk. Players' runs crashed on the missing entry. `0x0002E490` is a
    method named by a pointer table, with a prologue, after a switch's byte
    table and `nop` padding; the padding sweep from
    [#239](https://github.com/sp00nznet/xboxrecomp/pull/239) starts only at a
    `ret`.
  - *Possible change:* stop an alias's claim at `int3` or padding that
    follows a call when a 16-byte-aligned, address-taken target begins right
    after it, and start the padding sweep after switch data too.
  - *Overlap (title search of all PRs, 2026-12-26):* #239 and
    [#234](https://github.com/sp00nznet/xboxrecomp/pull/234) touch the same
    passes;
    [#207](https://github.com/sp00nznet/xboxrecomp/pull/207) covers direct
    targets only. None covers these two cases.
  - *Status:* local seeds only; no framework patch or fixture written.
- **Correct the unimplemented-instruction report.** Merged
  [#299](https://github.com/sp00nznet/xboxrecomp/pull/299) now describes the
  generated `RECOMP_UNIMPL(text, va)` runtime calls accurately.
  All seven focused unittest cases passed. The change affects reporting and
  tests only, not generated runtime behavior.

Merged #285 remains separate from the Windows snapshot race fixed by merged
#300: it orders backend readback before consumers, while #300 protects CPU
presentation buffers from reuse during the window thread's copy. Items 12
and 15 must extend the established #285 callback contract if they need a
richer seam; they should not open a competing readback hook.

For reproducing the project's configured native fixtures and tests, see the
[development test instructions](./DEVELOPMENT.md#tests). Keep any disc-derived
evidence, logs, and captures local.

## Earlier rechecks

Each section describes the state on its date. Where it differs from
[Current state](#current-state-2026-12-31), that section is right.

### 2026-12-22 recheck: no rebase target, #400 now covers the PFB flush

A read-only recheck on 2026-12-22 found upstream `main` and the latest
release still at v0.19.0 (`e71693bb38`), the current pin. There is nothing to
rebase onto; the pin, the selected commits of #405 and #406 (heads unchanged)
and tree `72fca06403b68db74f1fe2976728fa10b49b71c6` stay as they are. (Patches
0062 to 0074 have since changed the tree; see NEXTSTEPS.)
No upstream changes were made; the two comments, on #400 and #306, were
posted afterwards with approval.

77 PRs are open, 51 of them new since the 2026-12-11 recheck (#417 and
later). Apart from #405 and #406, each head was merged alone onto the
finished stack in a scratch clone; the unmodified replay reproduced the
pinned tree first. 47 of the 75 merge without a conflict, and 45 of those
also merge together. This is a text check only: none was built or run except
#400. The 28 with conflicts are #184, #209, #222, #231, #266, #346, #399,
#400, #403, #410-#412, #433, #439, #442, #443, #449, #451-#453, #455, #460,
#461, #463 and #470-#473. #449 and #455 conflict only in documentation and
#399 only in a test.

**#400.** Commit `b34485c747` (2026-12-13) does what the 2026-12-11 comment
asked. The clear of `0x100410` bit 16 now notifies waiters, only when the bit
goes from set to clear, and never while a flip hold refuses it. #377's
trap-wait spin uses the same path, which closes the gap found during the
v0.19 rebase. The author asked how it affects Brute Force's KickOff wait.
With approval, [replied](https://github.com/sp00nznet/xboxrecomp/pull/400#issuecomment-7975736149)
on 2026-12-22 with the synthetic results below, the Windows timer-resolution
note and #470's missing stub, stating that there are no in-game numbers yet.

Checked locally (Windows, MSVC, Release, scratch builds, no game run):

- #400's own `nv2a_progress` test passes at its head, ten repeats.
- On the full stack it conflicts in `nv2a_pb_exec.c` (0003's semaphore
  target) and `xbox_memory_layout.c` (declarations and the two PFB clears).
  A trial resolution keeps `nv2a_pfb_flush_ack` as the only clear and
  notifies when it reports one. With it, 15 fixture groups pass:
  `nv2a_progress`, `nv2a_pfb_flush`, `nv2a_idle_wait`, `nv2a_segments`,
  `nv2a_ffp_backend`, `nv2a_pb_walk`, `nv2a_pb_segment`,
  `nv2a_pb_constants`, `nv2a_clear_rect`, `nv2a_shadow_map`,
  `nv2a_raster_batch`, `nv2a_near_clip`, `nv2a_gpu_audit`, `pgraph_trap` and
  `flip_hold`.
- `nv2a_clear_rect` (0053) first needed an `xbox_Nv2aProgressNotify` stub.
  `presenter_capture`'s executor test (0027/0052) compiles the same file and
  should need it too; it was not run.
- Synthetic wake latency, acknowledgement to waiter, matches 0036: medians of
  5-6 us for acknowledgements after 50 and 500 us. After 5 ms it is 9-10 us
  against 0036's 5-6 us.
- The backstop differs. An unsignalled `Wait(epoch, 1)` returned after a
  median 15.5 ms at the default Windows timer resolution and 1.5 ms under
  `timeBeginPeriod(1)`; 0036's high-resolution timer rechecks every 200 us.
  The title's default dispatch gate selects the paced vblank, which requests
  `timeBeginPeriod(1)`.

Other differences that matter for adopting it:

- The primitive does not run `xbox_IrqSafePoint`; the title hook must call it
  after each wake. A posted interrupt does not wake the waiter, so its
  delivery can wait for the backstop.
- It releases the guest CPU while asleep, which 0036 does not. This matters
  only under `RECOMP_GUEST_LOCK=1`, which the title does not set.
- One counter covers semaphore releases, fence mirrors and the flush, so a
  flush waiter also wakes for the other two and must recheck its bit.
- It has no switch, counters, prolonged-wait report or timeout. Those parts
  of 0036 and 0042 would stay local.

**Decision:** do not select #400 now. 0036 already covers this wait, is off
by default, and has the finer backstop. When #400 is released, re-cut 0036 on
it: drop the private event, and keep the switch, diagnostics, safe point and
timeout. Measure the backstop difference in the title before retiring the
200 us timer.

New PRs that touch local work:

| PR | Local work | Assessment |
| --- | --- | --- |
| #461 | CPU reference path, M01_b | Adds the stencil test to the CPU rasterizer, which today ignores stencil, and puts stencil in the low byte of a depth buffer read as colour. This could give the open stale-stencil hypothesis a CPU reference. Conflicts first at 0009. Best candidate for an early selection, after a re-cut and a check of format `0x41`. |
| #456, #462 | Executor and CPU path | Stride of signed shorts in `INLINE_ARRAY`, and size of swizzled depth textures. Plain fixes that merge cleanly; no title evidence for either. |
| #451, #452 | 0012, 0013 | Faster combiners and DXT sampling with bit-exact tests. Compare with 0012/0013 before filing 0013 (queue item 5); one may replace the other. #450 (per-worker pixel counts) merges cleanly. |
| #442 | 0003, title fence hooks | Generic XDK D3D fence handling through `RECOMP_D3D_DEVICE`. Its caught-up fill writes fence values from GET == PUT; keep it off here, because it completes a fence without its release. |
| #453, #433, #439, #412, #410 | 0014, 0061, 0055, 0030, 0053 | Overlapping timing report, wait log, controller profiles, host reverb and 16-bit clears. Re-cut if released. |
| #440 | 0055, launcher controls | Merges cleanly but swaps the bumpers: White moves from RB to LB. The launcher lists White as RB, so its labels, defaults and saved mappings need a decision before a rebase includes it. |
| #473 | `src/main.c` | `RECOMP_USB=0` becomes off in the framework, but the title treats any set value as a request and would then stop at startup. Change the title check in the same rebase. |
| #468 | 0024, 0028 | Presents the surface the title's swap names instead of the largest one drawn. Merges cleanly; check it against scaled and shared presentation. |
| #402, #434, #465, #466 | None | Audio-list, file-share, failed-read and APU-counter fixes from other titles. They merge cleanly; no matching Brute Force symptom is recorded. |

#357, #398 and #467 change `tools/disasm`, `tools/recomp` or the runtime
template, so any rebase that includes one requires regeneration and the
retail comparison.

#411 has no reply to the 2026-12-11 palette-count comment and its head is
unchanged. #306 and #380 have no maintainer answer to Q1/Q2.

**#346 review and #306.** The maintainer's 2026-12-07
[review of #346](https://github.com/sp00nznet/xboxrecomp/pull/346#issuecomment-7469942527)
names this project without an @-mention, and the earlier rechecks missed it.
It does not answer Q1, but it bears on the #306 plan:

- Q1 (pre-transform batches in `Nv2aBatch` or in a separate versioned table)
  is "still open on #306"; #346's author is asked to settle it there first.
  Program batches will be taken "in whatever shape #306 settles on".
- They must pass program words, start slot and constants, not generated HLSL.
- Stages 1-3 and combiner state would be taken as an optional extension,
  coordinated with this project, which has the same item queued on #306.
- Full renderers stay downstream.

#346's author has since filed the other three requested pieces as #409
(NOTICE credit), #410 (16-bit clears) and #411 (back-end fields). As of
2026-12-22 no separate PR adds stage 1-3 or combiner state to the back-end
contract. #346 itself still carries a version (`Nv2aStage` and the combiner
state, passed with a batch), and #184 has its own seam, which the maintainer
is not adopting wholesale. #403, #451 and #464 change only the CPU
rasterizer. The shared header and this piece are now prepared as local
branches (item 66). Both downstream back ends described on #306, rtaranu's
and this project's, use a separate table. With approval,
[commented on #306](https://github.com/sp00nznet/xboxrecomp/issues/306#issuecomment-7976451831)
on 2026-12-22. It asks the maintainer to confirm that shape, describes the two
prepared changes and their test limits, offers #346's author the choice of who
sends the stage/combiner piece, and asks rtaranu (now `recomplicated`) about
sharing one per-stage definition. Awaiting replies.

### 2026-12-11 rebase onto v0.19.0

The local stack was rebased onto release v0.19.0
(`e71693bb389e604cefd2f39dc35cc18b1a8ff5c2`; upstream `main` was still at
that commit when checked on 2026-12-11). Each patch was replayed as a commit
on v0.18.0, which reproduced the previous tree
`a4ff697fa73b7b17347f6dc277a8d58bec6afc96` exactly, and then rebased with
three-way merges. A `git range-diff` against the v0.18 stack was reviewed for
lines lost without a conflict. The result is 46 patches with expected tree
`9575e4dbf5a410d0553bb2a40f35268203062118`; a clean clone plus the
committed patches reproduces it. No upstream changes or communications were
made.

Dispositions:

- **Retired:** 0037 (identical to merged #371; dropped automatically) and
  0046 (index-word runs). #365's default-on method runs cover the same
  walkers and methods plus `INLINE_ARRAY`, so 0046's switch
  `RECOMP_PB_INDEX_RUNS` no longer exists. Two 0046 properties were kept on
  #365's path: runs are declined while the GPU audit (0025) is on, because
  the audit counts every method word, and the segment walker's
  0x100000-word limit applies to runs (0008).
- **Reduced:** 0019 keeps only its `RECOMP_PB_TRACE_CALLS` half; #365's
  `exec_verbose()` replaces the other.
- **0008, ring wrap and segment control flow:** the default segment scan now
  uses #369's wrap following (`nv2a_pb_scan_wrap`, falling back to the lowest
  PUT) and #368's window bound. 0008's allocation-bounded
  `nv2a_pb_scan_wrapped` was removed. A segment-walk JUMP or CALL target
  outside the window is logged by 0008's `pb_bad_target` and then skipped,
  as upstream does, instead of ending the segment. The DMA walker's
  fail-stops are unchanged.
- **0008, software-method traps:** #377's `RECOMP_PGRAPH_TRAP=1` and 0008's
  `RECOMP_PGRAPH_IRQ=1` both remain; enabling both stops with an error,
  because both would trap the same `NO_OPERATION`. The experimental
  tutorial now defaults to `RECOMP_PGRAPH_TRAP=1`; an explicit
  `RECOMP_PGRAPH_IRQ=1` selects the legacy trap. The title registers its
  fence event under either trap.
- **0008, kernel:** 0008's once-only Ke shadow initialization and explicit
  title events were merged with #388's highest-slot bound.
- **0013:** #374's new `depth_texel` called `wrap_coord`, which 0013 replaces
  with `nv2a_texture_wrap_coord`. The text merged cleanly but did not link;
  the call was moved to the shared helper (identical results, plus an
  in-range fast path).
- **0034:** retained over #344's six-buffer default; its fixture now expects
  a 2,304-sample low mark at the 3,072-sample high mark.
- **0036:** #377's trap-wait spin cleared the PFB flush bit directly. It now
  goes through `nv2a_pfb_flush_ack`, so a `RECOMP_PFB_FLUSH_WAIT=1` waiter
  is woken.
- **0045:** PFB release while a trap is pending (the recorded PGRAPH/PFB
  deadlock) now also recognizes #377's trap: with `RECOMP_PGRAPH_TRAP` on,
  only a trap sets `PGRAPH_INTR`. `RECOMP_NV2A_SEGMENTS=1` accepts either
  trap. New `trap-framework` and `no-trap` fixture modes cover the
  requirement and the full ordering case under #377's switch. The
  `nv2a_trap_pending()` helper in `xbox_memory_layout.c` has no direct
  fixture.
- **New 0052:** adds the stack's sources (frame statistics, census, GPU
  audit) and stubs (tagged presentation, the legacy trap) to the v0.19
  fixtures that compile `nv2a_pb_exec.c`. It also carries 0046's former
  `nv2a_pb_walk` adaptations: a subroutine register, plus fail-stop modes
  run through `check_error.cmake`. Finally it adds a `nv2a_pb_constants`
  audit mode that checks runs are declined under the audit.
  Earlier patches therefore do not each build every fixture alone; re-cut
  each candidate before filing, as before.

Framework-level gaps found during the rebase, for the entries below and
#306/#400:

- #377's acknowledgement wait has its own PFB-flush clear. Any wake-up
  primitive like #400's must also notify at that site, not only in
  `nv2a_ack_busy_bits`.
- #377 clears an unacknowledged trap itself after 100 ms and logs only the
  first three. That is fail-open synchronization; 0008's trap fail-stops
  instead.
- #365's runs bypass per-word executor observers. A downstream audit must
  decline them, and nothing upstream enforces that.
- #369's `nv2a_pb_scan_wrap` returns 0 without logging when no JUMP follows
  the last PUT, so a lost ring wrap is visible only through the fallback
  scan. The title's pushbuffer fixture now checks the return value instead
  of 0008's former log line.
- #359 transforms inline and immediate batches in fixed-function mode once
  the composite matrix is set, and the composite flag is never cleared.
  After that, nothing reaches the screen-space path or a back end's base
  `draw` except batches with no transform at all. Three title fixtures relied
  on the old route and were reordered or re-expected (below). The change is
  hardware-correct, and no framework change is proposed.

Validation on the final tree:

- **Framework tools:** 1,104 passed, 2 skipped.
- **Native fixtures:** 37 groups, 108 CTests, all passed, including the new
  v0.19 fixtures. The 0045 fixup then re-passed `nv2a_segments` (11 cases),
  `pgraph_trap` and `nv2a_pfb_flush`.
- **Project tests:** the full suite passes against a v0.19 build of the
  synthetic host and fixtures: 879 passed, 152 skipped on WARP. With
  `BRUTEFORCE_TEST_D3D11_HARDWARE=1`, the D3D11, GPU-audit and window-clip
  modules give 441 passed. Four title fixtures were adapted to v0.19
  semantics. The pushbuffer test uses `nv2a_pb_scan_wrap` and its PUT
  fallback (#369). Three fixtures were adapted to #359:
  - the D3D11 depth fixture's inline `PROJECT3D` quad now draws on the
    extended path, and a black clear keeps the refused Z16 frame
    independent of it;
  - the probe fixture draws its screen-space triangle before setting the
    composite matrix;
  - the GPU-audit rejection fixture draws its collinear screen triangle
    before setting the composite matrix.
  The base path's refusal of a `PROJECT3D` depth texture is no longer
  reachable from these fixtures, and its log assertion was removed.

The regeneration comparison is in
[FINDINGS](FINDINGS.md#2026-12-11-v019-regeneration), with the bounded
retail smokes. Under #377's trap, both the CPU and the D3D11 run reached Basic
Controls; neither logged a `trap not serviced` give-up. The 100 ms fail-open
gap above was therefore not exercised, which shows it did not fire in these
runs, not that it is safe.

### 2026-12-11 recheck: v0.19.0 is the rebase target

A read-only 2026-12-11 recheck found release v0.19.0 ("Out of Turn",
2026-12-07) at `e71693bb38`, with upstream `main` still at that commit. It
merged 49 PRs, including every PR the 2026-12-02 probe found conflicting
except #346 and #357: #344, #365, #368, #369, #371, #372, #374, #375 and
#377, plus the lifter and discovery PRs #345, #347, #348, #350, #351 and
#353. #348 lifts narrow `div`/`idiv`, the work reverted from #315 in v0.18.
The tree changes `tools/`, so a rebase requires regeneration and the retail
comparison. This is the probe the 2026-12-02 decision deferred to v0.19; it
has not been run. On rebase, retire 0037 (#371). Reduce 0019 to its
0008-dependent half (#365). Compare 0046's boundaries with #365, re-cut 0045
on #368/#369, re-cut 0008's PGRAPH trap half on #377, and re-baseline CPU
captures for #372-#376 and #394. No upstream changes or communications were
made during the review; the two comments below were posted afterwards with
approval.

None of this project's work is open as a PR. In #306 the maintainer has not
answered Q1/Q2 or #380 since the 2026-12-02 comment; the only newer comment
is Endlesscorpse's Black data on #380 (2026-12-03). That data independently
supports on-demand readback and host-registered presentation above guest
resolution. #306 therefore stays open, and the header PR stays held for Q1.
#184 remains an open draft index.

New open PRs that touch local candidates:

| PR | Local work | Assessment |
| --- | --- | --- |
| #411 | 0040, item 24 | Passes the stage-0 P8 palette address to back ends and lets `nv2a_backend_decode_texture` decode P8. v0.19 drops `SET_TEXTURE_PALETTE`'s entry-count bits (`param & ~0x3F`), and #411 does not restore them, so a back end cannot bound an index to a 32-, 64- or 128-entry palette. 0040 carries `256 >> ((param >> 2) & 3)`. With approval, [commented](https://github.com/sp00nznet/xboxrecomp/pull/411#issuecomment-7641886240) on 2026-12-11 proposing a `palette_entries` field (0 = 256) and offering the range check and its test as a follow-up; awaiting reply. If adopted, 0040 shrinks to the checked decoder. |
| #400 | 0036, item 17 | Generic `xbox_Nv2aProgressEpoch`/`Wait`/`Notify` for title wait hooks; notifies on semaphore release and fence-mirror updates only. The PFB flush acknowledgement (`0x100410` bit 16, cleared in `nv2a_ack_busy_bits`) is not a notify site, so 0036's wait could not adopt it unchanged. With approval, [commented](https://github.com/sp00nznet/xboxrecomp/pull/400#issuecomment-7641886559) on 2026-12-11 asking for a notify after that clear, never while a flip hold refuses it. Added in `b34485c747` on 2026-12-13; see the [2026-12-22 recheck](#2026-12-22-recheck-no-rebase-target-400-now-covers-the-pfb-flush). |
| #398 | Title XPP `cli`/`sti` handler in `src/recomp_manual.c` | Draft, default-off `RECOMP_PRIVILEGED_INSTRUCTIONS=1`, split from #357; the maintainer wants a title where it changes something on main. Brute Force reaches its XPP `CLI` at `0x00384FA5` at IRQL 2 holding the dispatch gate (FINDINGS), unlike Burnout 3's always-masked path. That has not been tested with #398, and no failure on main without a handler is established. Hold any comment until a #398 run replaces the title handler. |
| #415 | 0049, item 52 | Removes `SDL_Quit` to avoid a window-close audio race on Linux; same exit-while-guest-runs class as item 52 but a different subsystem. Cite it when 0049 is filed; no comment needed. |
| #399, #401, #412 | 0046, project shader cache, 0030/0031 | Contiguous shader-constant runs, a bundled-D3D8 shader cache (Brute Force omits that layer) and a host I3DL2 reverb model. Rebase-conflict risk only; no comment. |

No PR or issue covers queue items 2-5 or items 52-54 (searched 2026-12-11).
None of those is prepared: each entry's *Before filing* list is still open.

### 2026-12-02 recheck: no rebase target

A read-only 2026-12-02 recheck found upstream `main` and the latest release
still at v0.18.0 (`37b61d589168adee3680fabd51805ee81427bf07`); no commit
has landed since the release. Blood Wake `main` and v0.3.3 remain at
`6292340705d9b863351a45ba160174a346a81688`; its only new activity is open
issues #6 (direct launch) and #7 (cheats), with no code. There is therefore
nothing to rebase onto: the pin, the 45-patch stack and tree
`3344142772e2fddaa43ad94026897c579330c771` stay unchanged. No upstream
changes or communications were made.

Upstream instead accumulated 38 open PRs (#344-#384, excluding closed #370)
and issue #380. Each PR head was fetched into a scratch clone, merged alone
onto v0.18.0, and the local stack replayed with `git apply --index`; the
unmodified baseline reproduced the pinned tree exactly. The first failing
patch is the real conflict; later failures in the same probe cascade from it.

| PR | First local conflict | Assessment |
| --- | --- | --- |
| #371 | 0037 | Byte-identical to patch 0037, filed independently by another contributor. Submission-queue item 1 is superseded; retire 0037 when #371 is released. |
| #365 | 0008 (then 0019, 0045, 0046) | Default-on index *and* `INLINE_ARRAY` runs, capped at 128 words, plus a cached `RECOMP_PB_EXEC_VERBOSE`. Supersedes queue item 6 and duplicates 0046's purpose with a different gate and boundary set. Rebase 0046 onto it, or retire it after comparing boundary coverage, once released. |
| #368, #369 | 0008 (then 0019, 0045, 0046) | Pushbuffer-window clamp and ring-`JUMP` wrap following in `nv2a_pb_scan.c`. Plain safety fixes that overlap 0045's guarded segments; 0045 must be re-cut on top of them. |
| #377 | 0008 (cascades through 0048) | Default-off `RECOMP_PGRAPH_TRAP=1` software-method trap delivery. Overlaps 0008's PGRAPH trap half and the trap/acknowledgement coupling recorded for 0045. Largest re-cut risk if merged. |
| #346 | 0009 (cascades through 0048) | Full in-tree D3D11 renderer. Contradicts #306's downstream-renderer direction; do not select. Competes with the project's `src/gpu/` back end. |
| #374 (on #373) | 0013 (cascades through 0048) | CPU-rasterizer shadow-map and depth-as-colour correctness. Changes the CPU reference path; re-baseline CPU/GPU captures after selection. |
| #372 | 0040 (then 0041-0046) | Fixed-function divide matches the program `RCC` path. Changes CPU reference positions in the last bit. |
| #344 | 0034 | Six-buffer XAudio2 default; unchanged decision: not selected, 0034 retained. |
| #357 | 0002 (3-way resolvable) | `cli`/`sti`/`sgdt`/`ljmp`, short jump tables. Relevant to this title's two `cli` and two `sti` untranslated sites; requires regeneration. |

The remaining 26 apply with the full local stack unchanged. Merged
incrementally, 13 runtime-only PRs (#355, #359-#364, #366, #373, #376, #378,
#379, #382) combine and the stack still applies; #375 conflicts with that set
in `nv2a_pb_exec.c`. Adding the lifter PRs #345, #347, #348, #350, #353 and
#357 still combines (#351 conflicts with #350/#353 in `recomp_types.h`) and
only 0002 needs a 3-way apply. No title evidence was found for guest-mode
critical sections (#379, #382) or software-method traps (#377).

rtaranu's 2026-11-27 proposal in #306 (an optional pre-transform
`Nv2aBatchBackend` table and an `Nv2aPresent` hand-off with window-handle,
external-present and overlay accessors) overlaps patches 0016-0018, 0024,
0028 and 0048 and the planned Vulkan work. Issue #380 asks whether on-demand
surface readback is within the contract, which is the same question as the
mandatory-readback decision (F7). Coordinate through #306 rather than filing
the local seam separately. #184's author intends to close the index after
their next push.

With the user's approval, a comment was posted to #306 on 2026-12-02
([issuecomment-7368063429](https://github.com/sp00nznet/xboxrecomp/issues/306#issuecomment-7368063429));
status: awaiting maintainer answers to Q1/Q2 and #380. It supplies the
[per-flip readback measurement](./FINDINGS.md#2026-12-02-per-flip-colour-readback-cost-vulkan-and-d3d11)
for #380 and proposes keeping per-flip readback as the safe default, with
on-demand readback as a declared opt-in. (Found 2026-12-31: its Vulkan times, 7.6 to 12.5 ms a flip, probably include
waiting for the display, a fault of this project's presenter that is now fixed
([FINDINGS](FINDINGS.md#2026-12-31-vsync-held-the-vulkan-renderer-back)).
Repeat the measurement, then correct the comment; both need the user's approval.) It notes that local 0016 also chose a
separate optional table and offers patch 0048's provider as the
host-registered presentation route for rtaranu's Q2. It also proposes a shared
version/size/capability header as the next PR, then durable failure, and
closing #306 once Q1/Q2 and #380 are answered and those are filed.

**Decision:** do not rebase or cherry-pick now. Re-run this probe when
v0.19 is cut; regeneration and retail comparison are then mandatory if any
lifter or discovery PR is included.

### 2026-11-20 release review

As of a read-only 2026-11-20 review, upstream release v0.18.0 is at
`37b61d589168adee3680fabd51805ee81427bf07` with tree
`d93bc9f25a901650ce0390493893da3454cca3f1`. It merged 32 pull requests
after v0.17.0 and reports 1,023 tests passed, one skipped, and 6,368
conformance vectors with no mismatches. The review was read-only; no upstream
changes or communications were made. The project now pins that release with
45 local patches and no separate upstream cherry-picks, producing tree
`3344142772e2fddaa43ad94026897c579330c771`. Patch 0049 (item 52, runtime
only) moved the tree from `23a92b43c0042297160e985b31d61308e0d15da6`; its
fixture and retail close checks pass. Clean replay, exact reverse
application and focused fixtures pass on the earlier tree. Exact retail regeneration review and
bounded one-core, audio-on CPU and D3D11 Basic Controls smokes passed on the
preceding 43-patch tree
`8938ce1b635e25832539a0bc6500b2fe2fa14565`; default-inactive patch 0048 and
its downstream Vulkan WSI consumer have cross-vendor synthetic validation.
One later validation-enabled native retail run reached operator-confirmed
visible Basic Controls. Its two movie observations disabled audio; a matched
bounded audio-on trace later opened the Bink files and carried changing
CPU-owned frames through the provider. This accepts the local base upgrade
and provider seam, not a performance, listening, movement, Accurate-DSP,
physical-movie-review or long-session result.

v0.18.0 absorbs the formerly selected #314, #319 and #320 commits and adds
directly useful generic work:
XISO extraction rejects escaping disc names (#322); decoded instructions are
reused across discovery passes (#336); silent SSE/x87 drops become implemented
or explicit (#329); direct-jump, jump-table, seed-cache and function-ID
discovery are corrected (#275, #324-#328, #333, #338 and #339); memory
placement, reuse, protection and physical naming are corrected (#268, #286,
#330, #331 and #337); CPU-reference clear and RHW-zero drawing are corrected
(#332 and #343); and voice state, idle traps and per-frame pacing are corrected
(#334, #340 and #341). The default-off `RECOMP_APU_SSL_ADVANCE=1` from #342
is base capability only and is not selected for Brute Force without title
evidence. `RECOMP_PORTABLE_MATH` from #335 likewise remains inactive because
this project has no rollback or cross-host determinism requirement.
Merged #319 is also the first implementation step accepted from #306: a
test-only fake-backend contract fixture. The maintainer direction keeps
official `Nv2aBackend`, grows it in small synthetic-test PRs, keeps complete
renderers downstream for now, and leaves presentation with the host service.
The planned Vulkan work below builds on that boundary rather than reviving
#184's larger decoded-state seam wholesale.

PR #315 is marked merged on GitHub, but v0.18.0 immediately reverts its merge
in `1ce3d64b4385a41179b76e92e361f23fd2cb1c61` because the 16-bit `IDIV`
native Windows test failed. Narrow DIV/IDIV therefore remains absent from the
release and unselected here. Open #344 changes the Windows XAudio2 default
from four to six 512-sample buffers. Brute Force already explicitly selects
eight buffers and patch 0034 raises its low-water ratio, so #344 would not
change the title default and should not be cherry-picked independently.

A prior application-only probe found 39 of 43 patches applied unchanged.
The framework milestone resolves the four overlaps as follows:

| Patch | v0.18.0 overlap | Decision |
| --- | --- | --- |
| 0030 | Merged #286 replaces ambiguous low heap numbers with RAM-mirror aliases, while image and stack names remain low identities. | Pass mirror names unchanged to the APU resolver; remove artificial address tags. Keep the last-translation map for unaliased low names, including image/stack names and every low name with `RECOMP_PHYS_RAM_ALIAS=0`. The map cannot disambiguate a later translation that wins before an SGE is observed. |
| 0033 | Merged #341 reshapes the APU worker around per-frame pacing. | Retire the unmeasured fixed-highest-priority frame-worker patch. Compare the v0.18 eight-buffer/three-quarter-low-water path with controlled priority and MMCSS alternatives before considering restoration. The separate experimental DSP worker is unchanged. |
| 0041 | Merged #268, #330 and #337 change heap splitting, address ordering, reused-page protection and memory tests. | Attach identities to the release's actual carve, whole-block reuse and allocation paths without replacing their policies. Test split/whole reuse, merged-slot ordering, protected contiguous reuse and lifetime invalidation together. |
| 0042 | Merged #332 adds another fake-backend test beside the diagnostic registration. | Preserve both tests and link the existing shared backend fixture into the clear/present case to supply the local trap and tagged-present stubs; no runtime semantic change. |

After those provisional edits the remaining patches applied and produced
review index tree `c549a8ebd6ca5bca31072737153e811014cd1ec2`. That tree is not a
candidate toolkit tree: the 0030 physical-identity contract was deliberately
left unresolved. The new tree uses regenerated patches and focused synthetic
fixtures. Because v0.18 changes both `tools/` and `templates/`, the retail
target was regenerated and compared before acceptance. All 22,295 function
boundaries, six unresolved direct-call targets and 11 explicit unimplemented
sites remain; the sole discovery-record delta is a corrected instruction
count for `0x002EA100`. The CPU/D3D11 smoke captures differ by more than
8/255 in 677 of 307,200 pixels (0.2204%). See FINDINGS for build fingerprints,
audio initialization evidence and limitations.

Blood Wake `main` and latest release v0.3.3 remain at
`6292340705d9b863351a45ba160174a346a81688`; the repository has no commits
after 2026-11-08. Its only newer public activity was closed issue #6 requesting
direct launch and reporting local cache-directory growth; it produced no code
or verified root cause. The existing v0.2.5-v0.3.3 prior-art decisions
therefore remain unchanged, and no Blood Wake code was copied.

As of a read-only 2026-11-11 recheck, upstream `main` and release v0.17.0
were at `343b6d8901723b37ce568b2418c5df4e1fe1d223`, the then-pinned base.
No PR newer than #321 was listed, and issue #306 remained open.
The 2026-11-10 semantic comparison covered pull-request metadata through
#321, issue status through #306, the v0.17.0 release contents, and every local
framework patch. It was a targeted review of overlapping and potentially
applicable work, not a line-by-line review of unrelated changes.

A narrower read-only 2026-11-13 recheck covered every upstream pull request
and tracking index
[sp00nznet/xboxrecomp#184](https://github.com/sp00nznet/xboxrecomp/pull/184)
for timed or armed live-controller input. No current overlap was found.
Merged
[sp00nznet/xboxrecomp#144](https://github.com/sp00nznet/xboxrecomp/pull/144)
is the existing live-input implementation and the relevant prior change; no
upstream interaction was performed.

v0.17.0 includes all eight commits previously selected on top of v0.16.0.
It also includes this project's #297, #298, #299 and #300 submissions, so
local patches 0001, 0005 and 0035 have been retired. Issue #301 is closed:
v0.17.0 corrects the raw `XC_VIDEO` high-word encoding. Issue #306 remains
the open renderer-backend contract discussion, and #308 remains relevant to
kernel behavior without correcting the software-interrupt calling convention.

Three post-release changes were selected on top of v0.17.0: #314 fixes FCMOV
carry liveness; both commits from #319 provide a reusable backend contract
fixture; and #320 adds exact-value `RECOMP_VIDEO_WIDESCREEN=1` and
`RECOMP_VIDEO_480P=1` opt-ins while retaining NTSC 4:3 480i/60 defaults.
All three are included in v0.18 and are no longer separately selected.
#315 is deliberately not selected. Its available 32-bit MSVC differential
run compared 24,192 vectors and found 2,643 mismatches, concentrated in signed
16-bit register, memory and alias `IDIV` cases. Its macOS validation had
skipped those native MSVC cases.

The remaining recent PRs were reviewed but are not needed by this Windows
title integration: #313 broadens POSIX test coverage, #316 and #317 change
POSIX/path behavior, and #321 addresses non-default utility-drive cluster
sizes for other title headers. They remain upstream review candidates rather
than speculative local selections.

A separate prior-art refresh on 2026-11-10 compared Blood Wake v0.2.4 at
[`e631edd`](https://github.com/minimalice92/bloodwake-recomp/tree/e631edddfe56d22344e9f696923aeb6d78a9e7ba)
with v0.3.3 at
[`6292340`](https://github.com/minimalice92/bloodwake-recomp/tree/6292340705d9b863351a45ba160174a346a81688),
ten public commits later. A read-only 2026-11-11 recheck found Blood Wake
`main` and its latest v0.3.3 release unchanged at `6292340`. Current Blood
Wake still fingerprints xboxrecomp v0.16.0; it is prior art rather than a
framework update to select. No code was copied from the newer revision.
Candidate-specific overlap and validation requirements are recorded below.

The surviving local stack was rebased onto v0.17.0 plus those selections.
Thirty-three existing patches applied in order with ordinary
`git apply --index`; patch 0037 corrects stale Windows serial-raster worker
telemetry. The earlier 34-patch tree was
`131abd8d1f4559bb36dba4391e4c644925cff5df` and passed clean reconstruction.
The previously recorded 35-patch tree was
`86dcf92c99a87940b3346b3cd3b55b8f6145a881`; a clean local replay of that
patch list instead produced `3978863d9bcbe6f26536315c65daa9313932c8b5`.
The former tree object was unavailable locally, so the discrepancy has not
been attributed to a specific change. The five additional patches 0039-0043
produced the independently replayed and verified 40-patch tree
`e9c4349117b38482bd8ec3a64556996f549682b1`. Patch 0044 now produces the
independently replayed, verified 41-patch tree
`153571c77e95ccb7e337d40aa03a5633233ccb44`. The isolated index and working
files pass `python tools/toolkit.py --verify --checkout build\artifact-toolkit`;
shared setup was not rerun. The earlier integrated framework reported
992 Python tests passed, 2 skipped and 134 subtests passed; the Release
backend-contract, PFB-flush, GPU-audit, raster-batch and EEPROM fixtures also
pass.

Patch [0045](../patches/xboxrecomp/0045-bounded-nv2a-segments-and-waits.patch)
adds a 42nd local patch. Its initial separately reconstructed tree was
`64ce266664a875084be63cb32148b3ae78c55185`; the PGRAPH/PFB deadlock fix
supersedes it with independently replayed tree
`3164795a5ed52658abb41f2630ed8153e6b2cce0`. That was the shared local tree
before patch 0046. Generated title output `20261111-084222-7bdb6e56` has the
same `tools` and `templates` fingerprints, so it was rebuilt against the
runtime-only fix without regenerating unchanged title code. Integrated
validation also corrected patch 0039's
presenter script so each direct `fb_present.c` consumer links
`display_awake.c`. The framework tools report 995 passed, 2 skipped and 134
subtests passed on the fixed tree; the project suite reports 969 passed with
WARP and the available hardware adapter; the presenter suite reports 19
passed. The Phase 4
subset comprises 22 CTests, generated-store coverage reports 3 passed, and 67
title-side synchronization/toolkit cases pass.

Patch 0046 (retired in the v0.19 rebase) adds the 43rd
local patch and produced independently replayed v0.17 tree
`3e3ae3600802d2bf4446d86fc546322d60849047`.
The framework tool result remains 995 passed, 2 skipped and 134 subtests; the
fully provisioned project suite reports 972 passed with WARP and the available
hardware adapter. Eleven focused framework groups report 47 CTests passed.
The patch is runtime-only, so the existing generated title retains identical
`tools` and `templates` fingerprints.
