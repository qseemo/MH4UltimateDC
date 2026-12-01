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
