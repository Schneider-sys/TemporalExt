# Changelog

All notable changes to TemporalExt are recorded here. Format loosely follows Keep a Changelog.

## [1.2] - 2026-12-26

### Changed - configuration source

- All configuration is now read from the engine's `CCINIClass* pINI` passed into `WarheadTypeClass::LoadFromINI` (hook at `0x75DEA0`, `size=5`), instead of the previous approach of scanning and parsing INI files on disk.
- Removed `g_iniFiles`, `CollectIniFiles`, `GetPrivateProfileString*` and every scan/parse of on-disk rules files. Include expansion (Ares `[#include]`, Phobos `[$Include]`) is left to the engine-side reader; TemporalExt reads only the `pINI` it is given.
- `[TemporalDamage]` keys (warhead section, keys prefixed `TemporalDamage.`) and the global `[TemporalTime]` section are read in that same `LoadFromINI` stage: `Config::LoadTemporalDamageConfig(pWH, pINI)` and `Config::LoadTemporalDisplayConfig(pINI)`.
- `[TemporalTime]` is no longer lazily loaded in the draw hook. The draw hook (`0x6D468A`) only reads the in-memory config, so the readout config is available before the first draw. If a warhead section does not exist at all it leaves through the failure epilogue of `LoadFromINI` and keeps the built-in disabled defaults; a `pINI` without `[TemporalTime]` keeps the previously read display config.
- `TemporalDamage.Enabled` is now actually the key that is read (the old source read `Temporal.Damage` while docs and examples said `TemporalDamage.Enabled`). When `TemporalDamage.Enabled` is absent the legacy `Temporal.Damage` key is still honoured; when both exist the new key wins.
- Section names, key names, default values and numeric semantics are otherwise unchanged (see README for the full table).

### Changed - hooks

- Moved the damage settlement hook from `0x4694B4` to `0x4694BB` (6 bytes, `mov ecx, [ecx+0x274]`, an instruction boundary re-checked with capstone). `0x4694B4` belongs to Phobos (`BulletClass_Detonate_CheckTemporalController`). The handler reads `ESI = pBullet`, `ECX = pOwner`, `EDI` = the argument to `Fire`, settles damage and records the trigger context before `Fire`, then returns `0`; the original code now performs `call Fire` and `jmp 0x469AA4` itself. TemporalExt no longer calls `Fire` on its own.
- When target replacement is needed (e.g. the building "remove from prism network" 1-point damage before `Fire`), the handler rewrites the `Fire` argument on the stack (`[esp]`). If the original `Fire` target was killed by the impact damage, it falls back to `pBullet->Target` when still alive, otherwise passes `nullptr` and clears a dangling `TemporalClass::Target`. The handler always returns `0`.
- Shrunk the `TemporalClass::Detach` hook at `0x71ADE0` from 6 bytes to 4 bytes (`push ebx; push esi; mov esi, ecx`) so it ends exactly where Phobos' 5-byte hook at `0x71ADE4` begins; the old 6-byte range overlapped that hook.
- Added the `0x75DEA0` hook (`WarheadTypeClass::LoadFromINI` success epilogue, 5 bytes). It shares the address with Ares(5), Kratos(5) and Phobos(5); all of them return `0`.
- Every TemporalExt hook now returns `0` (`0x4694BB`, `0x75DEA0`, `0x71A895`, `0x71ABC0`, `0x71ADE0`, `0x6D468A`). The "return `0x469AA4`" path was removed.

### Changed - project layout and build

- Split the single 938-line `TemporalExt.cpp` into a layered tree: `src/Core` (INI reader wrapper, log, techno helpers), `src/Config` (pINI config parsing), `src/Features/TemporalDamage` (state, impact/interrupt settlement, target elimination), `src/Features/TemporalDisplay`, `src/Hooks/HookRegistry.cpp` and `src/Entry.cpp`. PascalCase file and directory names.
- Rewrote `build.bat`: relative-path probing for YRpp (`..\_tmp\gh\Phobos-YRpp`, overridable with `YRPP_DIR`) and Visual Studio (`vswhere.exe` → `vcvars32.bat`), explicit list of the 12 source files, all intermediates in `build\`, `TemporalExt.dll` in the project root. No machine-specific path is stored in the script.
- Added `tools/verify_hooks.py` to read `.syhks*` back with pefile, check instruction boundaries with capstone and report same-address / overlapping hooks across all DLLs of a mod folder.
- Moved the sample INIs into `examples/` and changed the section name to the generic placeholder `[MY_TEMPORAL_WARHEAD]`.

### Fixed - documentation

- Rewrote `README.md` / `README.zh-CN.md` to match the code: config-key → LoadFromINI mapping, hook table (address / size / return / occupants), build instructions, layout, limitations.
- Corrected previously inaccurate statements: `Offset` default is `0,0` (the samples use `0,5`); `Percentage=no` prints `erased/total`, not a bare number; `[TemporalTime]` is a global section read from `pINI`, not a warhead key read from disk; the old "no global section keys" / on-disk split-file scanning notes were removed.
- Added `CHANGELOG.md`; extended `.gitignore` (`build/`, `*.ilk`, `*.idb`, `*.iobj`, `*.ipdb`, `*.tmp`, `__pycache__/`).

### Removed

- `TemporalExt.cpp` (superseded by `src/`), root-level `example.ini` / `example.zh-CN.ini` (superseded by `examples/`), and stale root build outputs.

### Notes

- Verified: `build.bat` compiles `TemporalExt.dll`; `.syhks00` read-back lists 6 hooks whose addr/size match the declarations; capstone confirms each hook's start and end lie on instruction boundaries; scanning a snapshot of the mod's 16 DLLs with the new DLL shows only `0x75DEA0` shared (Ares / Kratos / Phobos, all `return 0`), `0x71ADE4` (Phobos) starts exactly at the end of our 4-byte `0x71ADE0` hook, and no other DLL overlaps.
- Not verified: actual in-game runtime behaviour. The game was not started and the mod folder was not modified by this change.
