# MHXX port (branch `mhxx`)

Work in progress: the same recompiled-code port, retargeted at **Monster Hunter XX (Double Cross)**, 3DS,
Japan, program id `0004000000197100`, update **v1.4.0** (update title `0004000E00197100`).
No game data is ever committed: everything game-derived is built on the player's machine from their own dump.

## Status

- `code.bin` of the v1.4.0 update: recompiled with the unchanged recompiler, seeded with the prologue
  scan of `tools/find_missing_functions.py` (no Ghidra pass yet): 64,726 functions, 2.82 M instructions,
  1,787 jump tables, no problems.
- Code library built for Windows (Zig's clang targeting `x86_64-windows-gnu`) and loaded by this
  release's `azahar.exe`: the game reaches its title menu on recompiled code
  (`running recompiled code from .../recomp/0004000000197100.dll`).
- Not yet: hooks (frame rate, widescreen, HUD), the port's own app for MHXX.

## The CRO problem

Unlike MH4U, MHXX keeps a large part of its game code in **CRO modules** loaded at run time by `LDR:RO`
(about 110 modules, ~7.4 MB of code against ~11.5 MB of `.text`): one per monster (`roEm*`), the hunter's
weapon code in quests (`roPlayerQuest00`-`15`), the Palico (`roOtomo`), village, quest, title, results.
Code outside the code library currently runs in `ARM_Recomp::Interpret`, which steps Azahar's DynCom
interpreter one instruction at a time: correct but far too slow for hunts.

### Plan

1. **JIT bridge** (first): run non-recompiled code in a dynarmic JIT instead of DynCom. Its
   `MemoryReadCode` callback returns `nullopt` for addresses that have a recompiled function, so the
   JIT halts with `NoExecuteFault` exactly where control goes back to native code: a return to the
   recompiled caller, or a CRO calling into the static module (run the recompiled function natively,
   then resume the JIT at LR).
2. **Recompiled CROs** (later): recompile each module from its relocated image, keyed by module name
   and load address, loaded beside the main code library.

## Next steps

- Add MHXX v1.4.0 to `config/versions.json` from a verified dump (hashes only).
- Per-game config directory (`config/mhxx/`): entry list, hooks, tunables.
- JIT bridge in `port/src/arm_recomp.cpp`.

## Findings (2026-12-01)

- **Function discovery is the blocker.** MHXX mixes ARM and Thumb heavily. The ARM prologue scan of
  `find_missing_functions.py` (`push {..., lr}` = `0xE92D4xxx`) matches inside Thumb code too: a Thumb
  instruction `0x4xxx` followed by the first half of a Thumb-2 `push.w` (`0xE92D`) reads as an ARM
  prologue. Seeding the recompiler with those candidates splits real Thumb functions (e.g. the Thumb
  function at `0x00119814` gets an ARM "function" at `0x00119818`): bad jumps at run time, and a missed
  thread main loop that kept almost the whole game in DynCom.
- Without the scan (recompiler discovery only: calls + 39,231 data pointers) the Thumb code is right,
  but ARM functions reached only through computed `blx rN` (e.g. `0x008FC3EC`, `0x0012DA18`, called from
  the Thumb function at `0x002E441C`) are missed, and the game corrupts memory soon after boot.
- Next: a proper discovery pass (Ghidra headless, as for MH4U, on a machine where it can be
  downloaded), or accept scan candidates only where they don't overlap code already decoded as Thumb.
- The runner works here with the real game: with `--cpu jit` MHXX reaches "There is no data to load."
  in English (the translated update) at about real time.

## Findings (2026-12-02)

- `tools/recompile.py` always adds `config/extra_entries.txt` (its `--extra` default is appended to, not
  replaced): with MH4U's 600 entries, MHXX got ARM "functions" in the middle of Thumb code (e.g.
  `0x00119818`). Run it from a copy whose `config/` has empty `extra_entries.txt`, `hooks.txt`,
  `tunables.txt` (a per-game config directory is the proper fix).
- Function list now from Ghidra 12.2 (needs JDK 25): import + auto-analysis, `ExportForAgents`,
  `find_missing_functions.py`, `CreateFunctionsFromList` with the `gap-prologue+data-pointer` candidates
  only, re-analysis, export again: 35,648 functions (1,746 Thumb), in about 12 minutes on 2 cores.
- Seeding: `--no-data-pointers`, plus as `--extra` (a) the data pointers the recompiler would have found
  that are not strictly inside a Ghidra function (22,733; the 427 inside are mostly mid-function), and
  (b) the **anonymous imports of the CRO modules from `|static|`** (import module table at CRO header
  `0xF0`; entries `name, indexed off/num, anonymous off/num`; anonymous entry = segment offset in the
  static module (`seg | off << 4`), relocation): 4,623 targets in `.text`, 1,130 not in Ghidra's list.
  `static.crs` itself only names 97 exports.
- Runtime "missing" addresses are not all function entries: `0x00100672` is a shared epilogue reached
  by a jump. Never add those as entries; the interpreter handles them.
- With that (59.9 k functions, 2.77 M instructions, 9 traps, no invalid memory accesses) MHXX boots on
  recompiled code and runs CRO code in the JIT (roTitle etc.), then hits `svcBreak(PANIC)` at ~2.7 s:
  a pure virtual call (`0x002E3E50` -> panic) on an MT Framework DTI object reached from
  `0x00A22B94` (`dti->vfunc8()`: new instance). Same with `MH4U_NO_JIT=1`, so it's the static code.
  Suspect: a static constructor (DTI registration) that doesn't run or is recompiled wrongly.
  Next: compare the system-call traces thread by thread (`--trace-svc`, JIT vs recompiled) and the
  constructors list.

### Fixed: literals the CRO loader patches (2026-12-02)

The PANIC was a veneer `ldr pc, [pc, #-4]` at `0x00132144` whose literal (`0x00132148`) starts out
pointing at an "unresolved" stub (`b` to the pure-virtual handler) and is overwritten by the CRO loader
with the address of the symbol in the module that defines it. The recompiler had folded the stub. The
static module's import patches (`static.crs`, header `0xF8`: 1,763 R_ARM_ABS32 words, 797 in .text) now
go to `recompile.py --volatile`, which never folds those words. `tools/crs_patches.py` lists them
(`--patched`) and the modules' anonymous imports into .text (`--imports`, for `--extra`).

Result: MHXX boots on recompiled code (`-O0` here) through the warnings, save data creation and
intro to the title in about real time, with 57 CRO functions run in the JIT and no errors.

Recipe (from the player's own dump; nothing game-derived is committed):

```
ghidra: import code ELF (codebin2elf), analyze, ExportForAgents -> functions.tsv,
        find_missing_functions -> keep "gap-prologue+data-pointer", CreateFunctionsFromList,
        re-analyze, ExportForAgents again
crs_patches.py static.crs ro*.cro --patched volatile.txt --imports cro_imports.txt
recompile.py --functions functions.tsv --no-data-pointers \
    --extra <data pointers not inside a Ghidra function> --extra cro_imports.txt \
    --volatile volatile.txt   (with an empty config/extra_entries.txt)
```

## Findings (2026-12-03): the first hooks

- **Frame rate.** `sMain`'s property list (`0x0088d530`: `mActualFps` +0x34, `mMaxFps` +0x30, base rate +0x2c,
  `mDeltaTime` +0x5c, `mGlobalSpeed` +0x68) has MH4U's layout. `sMhMain`'s property list `0x001caf2c` is
  slot 4 of its vtable `0x00cc069c`; slot 7, `0x001cbe20`, is the frame, and its first call after the
  first one, `0x0088e120`, is the limiter (`sMain::updateFrameTiming`). The port's cap hook works as for
  MH4U: in the runner (`MH4U_FPS=60`) the warnings, the intro and the title run at 60 fps with delta 1.0
  (normal speed); the opening film plays at its own 30, as in MH4U.
- **Widescreen (3D view).** `uCamera`'s vtable is `0x00cf924c` (slots 19 and 20 pure); `uMhCamera`'s
  `0x00ccb490`: slot 20, `0x00402470`, is `getProjMatrix` (`mFovType` +0xd4, `mAspect` +0x38, then the
  perspective `0x0099defc`, as in MH4U). Two other `getProjMatrix` (`0x002d5094`, shared by four camera
  classes, and `0x00254bdc`) only call the perspective. No 3D scene was reached in the runner to see it.
  The bottom screen's cameras are told apart by `mAspect` (MHXX has no `sMhCamera` global found yet).
- `config/hooks_mhxx.txt` lists them (recompile with `--hooks config/hooks_mhxx.txt`); `hooks.cpp` uses
  `HOOKS_MHXX` when the library's title is MHXX's, and turns off what needs MH4U's addresses (render
  flags, wide render, HUD, touch panels, kick/target/skip buttons).
- **Render settings** (dither, anti-aliasing, stereo): `sLtRender` is `[sMhMain+0x2f0]` (`mpRender`); its
  setters (`0x00a15e40`, ...) write the word at +0x6b20 (MH Generations' quality cheat writes the same
  offset), with MH4U's bits. In the runner it reads `009F072A`, and `008F072A` with `dither = off`.
- Next: the touch panels and the quest map for the single-screen layout, the HUD to the edges.

## Findings (2026-12-03): the code Ghidra left out

- The game froze as the name keyboard came up: the interpreter was running code that wasn't
  recompiled (16 million instructions a sample at `0x0010140e`, a putc into a buffer). Ghidra's
  functions cover only ~7.5 MB of the 11.4 MB text: 28,000 gaps, 3.9 MB.
- Three sources of entries were added (files in the work folder, not in the repo):
  - `extra_merged.txt` (23): ARM `push {..., lr}` right after a return or a branch, inside a Ghidra
    function (e.g. `0x00929730`, the loop the interpreter was stuck in on the player's PC).
  - `extra_gaps.txt` (8,344): code in the gaps, decoded from each gap's start up to the first return
    past its last forward branch, then on from there; the literals the functions read and the targets
    of their branches (shared tails) are left out. Data decoded this way gives functions that are
    never called (the recompile reports ~1,700 trap instructions, all in them).
  - RVCT's Thumb switch helper `__ARM_common_switch8` (`0x002e4328`) is translated as a jump table
    (tools/recomp/analysis.py, `is_switch8`): 36 of its 37 calls.
- With them: 69,040 functions (the library's lookup table grew to 2^18 slots for it). In the runner
  the game reaches the name keyboard and runs on (it froze there before).
