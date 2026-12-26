# TemporalExt

English | [简体中文](README.zh-CN.md)

TemporalExt is a standalone Syringe extension DLL for *Command & Conquer: Red Alert 2 – Yuri's Revenge* (`gamemd.exe` + Ares + Phobos + Syringe). For **weapon warheads marked `Temporal=yes`** it adds two capabilities:

1. **Damage settlement** when the bullet hits (OnImpact) and when an ongoing erasure is interrupted (OnInterrupt);
2. **Progress readout** (`[TemporalTime]`): draws the erased progress of a target being warped as `0% → 100%`.

Starting with this revision, **all configuration is read from the engine's `CCINIClass* pINI` passed into `TypeClass::LoadFromINI`**. There is no scanning of on-disk `rulesmd.ini` / `ra2md.ini`, no `GetPrivateProfileString*`, and no enumeration or parsing of any INI file. Ares `[#include]` and Phobos `[$Include]` are expanded by the engine-side INI reader; this extension only reads the already-expanded `pINI`.

- Toolchain: MSVC (x86) + [YRpp headers](https://github.com/Phobos-developers/Phobos-YRpp) (`Syringe.h`, `Helpers/Macro.h`, …)
- Output: `TemporalExt.dll` in the repository root; intermediates in `build/`
- Changes: [CHANGELOG.md](CHANGELOG.md); samples: [examples/example.ini](examples/example.ini), [examples/example.zh-CN.ini](examples/example.zh-CN.ini)

> Note: this revision was verified by compiling, reading the PE `.syhks` section back and statically checking hook occupancy / instruction boundaries. It has **not been run in-game** — see "Known limitations and risks" at the end.

---

## 1. Features and configuration

### 1.1 `[TemporalDamage]`: warhead section (section name = warhead ID)

These keys live in the **warhead's own section** (for example `[MY_TEMPORAL_WARHEAD]`); every key carries the `TemporalDamage.` prefix. If `TemporalDamage.Enabled` is omitted or `no`, every feature is inert for that warhead (the default state).

| Key (inside the warhead section) | Type | Default | Values / semantics |
| --- | --- | --- | --- |
| `TemporalDamage.Enabled` | bool | `no` | Master switch. `yes/YES/true/1` = on, `no/NO/false/0` = off, other text falls back to `no`. When the key is absent the legacy key `Temporal.Damage` is honoured (the old source used that name by mistake); `TemporalDamage.Enabled` wins when both exist. |
| `TemporalDamage.OnImpact` | int | `0` | Damage dealt at the impact frame, once per affected target. `<= 0` does nothing. |
| `TemporalDamage.OnInterrupt` | int | `2` | Interrupt settlement mode. `1` = flat damage; any other value (including `2`) = progress-scaled. |
| `TemporalDamage.InterruptDamage` | int | `-1` | Mode `1`: flat damage, `<= 0` deals nothing. Mode `2`: `< 0` means "use the engine step" (`unitDamage = step`), `>= 0` uses that value as `unitDamage` (`0` deals nothing). |
| `TemporalDamage.OnImpactCellSpread` | float | `0.0` | If `> 0`, overrides the warhead's own `CellSpread` as the impact damage radius. |
| `TemporalDamage.InterruptCellSpread` | float | `0.0` | If `> 0`, interrupt damage splashes around the warped target to every live `TechnoClass` within that radius. The radius is capped in code at `min(6, (int)spread)`; `< 1` means no splash. `0` = main target only. |
| `TemporalDamage.DeathAnim` | string | empty | Death animation (AnimType ID) played when this damage kills the target. Empty/omitted falls back to `[General] WarpAway=`. |

Numeric values are **not clamped** (other than the radius cap noted above), preserving the old semantics: damage is passed to `ReceiveDamage`, so `Verses`, armour and friendly-fire rules apply as usual.

Progress formula for mode `2` (see `src/Features/TemporalDamage/InterruptSettlement.cpp`):

```
step    = sum of per-frame warp steps of every Temporal in the chain
          (fallback: this Temporal's WarpPerStep, or 1)
frames  = erased / step                 erased = 10 * MaxHP - WarpRemaining
unitDamage = (InterruptDamage >= 0 ? InterruptDamage : step)
damage  = frames * unitDamage / 10      (integer arithmetic)
```

With a full warp and `unitDamage = step`, `damage = MaxHP`. If other Temporal links still hold the target (`NextTemporal` / `PrevTemporal` non-null), the interrupt damage is deferred until the last Temporal lets go, and settles at most once per frame (`LastInterruptFrame`).

### 1.2 `[TemporalTime]`: global section (progress readout)

A fixed global section name, not a warhead key. If the section exists and `Enabled` is not `no`, the readout is on. It shows the **erased** amount `0% → 100%` (opposite direction to Phobos' `TemporalLife`).

| Key | Type | Default | Values / semantics |
| --- | --- | --- | --- |
| `Enabled` | bool | `yes` (when the section exists) | Explicit `no` turns the readout off. |
| `Percentage` | bool | `yes` | `yes` prints `45%`; `no` prints `erased/total`, e.g. `450/1000`. |
| `Align` | string | `Center` | Text alignment: `Left` / `Center` / `Right` (case-sensitive; unknown values keep the default). |
| `Anchor` | string | `Center,Bottom` | `horizontal,vertical` or just vertical. Horizontal: `Left/Center/Right`; vertical: `Top/Center/Bottom` (case-sensitive; unrecognised parts keep the default). |
| `Offset` | int,int | `0,0` | Pixel offset. The samples use `0,5` for vehicles/buildings and `0,31` for infantry. |
| `Text.Color` | rgb | `255,255,255` | Normal colour; all three components must be in `0..255` or the whole value is ignored. |
| `Text.Color.Yellow` | rgb | `255,255,0` (when the key is absent) | Colour for the yellow band; the band is enabled only when a valid value is present. |
| `Text.Color.Red` | rgb | `255,0,0` (when the key is absent) | Colour for the red band; the band is enabled only when a valid value is present. |
| `Text.Color.ConditionYellow` | double | `0.5` | Show yellow when progress ratio (0..1) `<=` this value. |
| `Text.Color.ConditionRed` | double | `0.25` | Show red when progress ratio `<=` this value (checked before yellow). |

When `Text.Color.Yellow` / `Text.Color.Red` are absent, the calculation still uses the built-in default yellow/red colours; only the "explicitly enabled" flag stays unset. `ConditionYellow` / `ConditionRed` are read straight as doubles, as before.

### 1.3 Config key → LoadFromINI source mapping

| Scope | Section | Keys | LoadFromINI stage it is read in | Reader (source file) |
| --- | --- | --- | --- | --- |
| Warhead damage config | Warhead section `pWH->ID` (e.g. `[MY_TEMPORAL_WARHEAD]`) | `TemporalDamage.Enabled` (fallback `Temporal.Damage`), `OnImpact`, `OnInterrupt`, `InterruptDamage`, `OnImpactCellSpread`, `InterruptCellSpread`, `DeathAnim` | Success epilogue of `WarheadTypeClass::LoadFromINI`, hook `0x75DEA0` (`size=5`), `pWH = ESI`, `pINI = [esp+0x150]` | `Config::LoadTemporalDamageConfig(pWH, pINI)`, `src/Config/DamageConfig.cpp` |
| Progress readout (global) | `[TemporalTime]` | `Enabled`, `Percentage`, `Align`, `Anchor`, `Offset`, `Text.Color*`, `Text.Color.ConditionYellow/Red` | Same `WarheadTypeClass::LoadFromINI` hook `0x75DEA0`; re-read from the same include-expanded `pINI` on every warhead load | `Config::LoadTemporalDisplayConfig(pINI)`, `src/Config/DisplayConfig.cpp` |

Timing and fallbacks:

- `WarheadTypeClass::LoadFromINI` runs once per warhead during rules loading, **long before the first draw**, so the draw hook `0x6D468A` only reads the in-memory `GetTemporalDisplayConfig()`. It never lazily reads `pINI` and never touches disk.
- Only the success epilogue `0x75DEA0` (`mov al,1; pop edi; pop esi; pop ebp`) is hooked. **A warhead whose section does not exist at all** in the rules leaves through the failure epilogue at `0x75DEAF` and never reaches this hook; it gets the built-in default config (`enabled=false`), so no feature can accidentally turn on.
- If `[TemporalTime]` is **absent** from a given `pINI`, the previously read result is kept (disabled on the first call). This prevents an unrelated `pINI` without that section from wiping a display config that was already read. `pINI == nullptr`, or the section existing with `Enabled=no`, results in "disabled".
- On a rules reload `LoadFromINI` runs again and the config refreshes (the warhead entry is overwritten by `WarheadTypeClass*`; once `TemporalDamage.Enabled` becomes `no`, no runtime settlement happens for it).
- There is no other disk fallback: the source contains no `GetPrivateProfile*`, `g_iniFiles`, `CollectIniFiles` or any scanning/parsing of on-disk rules files. The only file written is the debug log `TemporalExt.log` (see "Logging").

---

## 2. Hook compliance

Rule: **every hook returns `0`** (Ares style). Syringe replays the overwritten original bytes and jumps back into the original function, so `return 0` hooks on the same address chain with Ares / Kratos / Phobos. `size` covers exactly the complete instructions we need and never the middle of another hook's instructions.

| Address | Size | Original bytes (replayed) | Hook name | Return | Same-address occupants (scan) |
| --- | --- | --- | --- | --- | --- |
| `0x4694BB` | 6 | `mov ecx, [ecx+0x274]` | `TemporalExt_BulletClass_Detonate_TemporalDamage` | `0` | none (self only); the old `0x4694B4` was handed over to Phobos |
| `0x75DEA0` | 5 | `mov al, 1; pop edi; pop esi; pop ebp` | `TemporalExt_WarheadTypeClass_LoadFromINI_Config` | `0` | Ares.dll(5), Kratos.dll(5), Phobos.dll(5), all `return 0` |
| `0x71A895` | 5 | `cmp dword [esi+0x28], ebx; jne …` | `TemporalExt_TemporalClass_Update_BuildingUnlink` | `0` | none (self only) |
| `0x71ABC0` | 6 | `push ebx; push esi; mov esi, ecx; xor ebx, ebx` | `TemporalExt_TemporalClass_LetGo_InterruptDamage` | `0` | none (self only) |
| `0x71ADE0` | 4 | `push ebx; push esi; mov esi, ecx` | `TemporalExt_TemporalClass_Detach_InterruptDamage` | `0` | none (self only); the adjacent `0x71ADE4` is Phobos' 5-byte hook and begins where ours ends |
| `0x6D468A` | 5 | `mov eax, [0x886fa4]` | `TemporalExt_TacticalClass_Draw_TemporalTime` | `0` | none (self only) |

All registrations live in `src/Hooks/HookRegistry.cpp`.

### 2.1 Moving `0x4694B4 → 0x4694BB`

Relevant disassembly of the vanilla `BulletClass::Detonate` Temporal branch (`gamemd.exe`, ImageBase `0x400000`):

```
0x4694B4  mov ecx, [esi+0xB0]        ; ecx = pBullet->Owner (pOwner)
0x4694BA  push edi                   ; [esp] = EDI = the argument that will be passed to Fire
0x4694BB  mov ecx, [ecx+0x274]       ; <-- this extension hooks here now (6 bytes)
0x4694C1  call 0x71AF20              ; Fire(...) — executed by the original code
0x4694C6  jmp 0x469AA4
```

- The old implementation hooked `0x4694B4` (6 bytes), which is shared with Phobos' `BulletClass_Detonate_CheckTemporalController`; it also called `Fire` itself and returned `0x469AA4`, violating the chaining rule.
- The new implementation hooks `0x4694BB` (an instruction boundary, confirmed 6 bytes by capstone; FREE in the scan). On entry `ESI = pBullet`, `ECX = pOwner`, `EDI` = the argument about to be passed to `Fire` (`[esp]` holds it). Damage settlement and the `g_temporalWH` / `g_temporalWeapon` trigger records still happen **before `Fire`**; then the handler returns `0`, Syringe replays `mov ecx, [ecx+0x274]` and the original code performs `call Fire` followed by `jmp 0x469AA4`. We no longer call `Fire` ourselves.
- Target replacement: when a building's "remove from prism network with 1 point of damage" logic needs to swap the `Fire` argument, the handler rewrites `[esp]` (`R->Stack<TechnoClass*>(0, replacement)`), so the vanilla `Fire` receives the replacement target. No other register is modified.
- Target already killed by the damage: damage settles before `Fire`, so the original code would still call `Fire` on that pointer. The settlement / trigger path therefore checks whether the target is still alive in the world array (`Techno::IsAliveInArray`, `IsAlive`, `InLimbo`, …) before returning a replacement: it falls back to the original `pBullet->Target` if that is still alive, otherwise passes `nullptr` and clears a dangling `TemporalClass::Target`. **The handler always returns `0`**, and `Fire` and the jump are always executed by the original code. (Same protection logic as the old version; not runtime-tested in-game.)

### 2.2 The 4-byte boundary at `0x71ADE0`

The old version occupied 6 bytes, reaching into Phobos' `0x71ADE4` (`TemporalClass_Release_SlaveTargetFix`, 5 bytes). It is now 4 bytes, exactly `push ebx; push esi; mov esi, ecx` (three complete instructions); after replay, execution lands on `0x71ADE4` and Phobos takes over. Nothing overlaps and no instruction is entered in the middle.

### 2.3 How to re-check

`tools/verify_hooks.py` (needs `pefile` and `capstone`):

```
python tools/verify_hooks.py <path to gamemd.exe> [<mod folder>]
```

1. Reads `.syhks00` of this project's `TemporalExt.dll` with pefile and prints every `(addr, size)`;
2. Disassembles `size` bytes from `addr` with capstone and confirms both ends land on instruction boundaries (`OK` / `BAD-BOUNDARY`);
3. With a mod folder, scans `.syhks*` of every `*.dll` there: lists DLLs sharing an address with each hook (and their sizes) and reports any other DLL whose hook range overlaps ours; duplicate/overlapping self hooks are errors too. Prints `RESULT: PASS` (exit code 0) when everything holds.

The script proves address/range facts only. "Every same-address hook returns `0`" is a source-level property (see `HookRegistry.cpp` and the table above); the script does not disassemble the handlers of those DLLs.

---

## 3. Building

### 3.1 Requirements

- MSVC C++ build tools (x86 toolchain, `vcvars32.bat`), Visual Studio 2017 or later; located through `vswhere.exe`, no machine-specific path is stored.
- YRpp headers (containing `Syringe.h`, `Helpers/Macro.h`, `CCINIClass.h`, …). By default the script probes `..\_tmp\gh\Phobos-YRpp` **relative to the script**; override with an environment variable:

```
set YRPP_DIR=<folder that contains Syringe.h>
build.bat
```

### 3.2 One-click build

```
build.bat
```

- Uses relative paths only (`%~dp0`) and checks `YRPP_DIR\Syringe.h`, `vswhere.exe` and `vcvars32.bat`; a missing item prints `[ERROR]` and exits non-zero;
- Flags: `/nologo /LD /O2 /EHsc /std:c++20 /GS- /MT /utf-8`, plus `SYR_VER=2`, `/DHAS_EXCEPTIONS=0`, `/DNOMINMAX`, `/D_CRT_SECURE_NO_WARNINGS`, `/D_WIN32_WINNT=0x0601`, `/DNTDDI_VERSION=0x06010000`;
- The 12 `.cpp` files are listed explicitly (no wildcards), so the build is reproducible;
- Output: `TemporalExt.dll` in the project root; `.obj`, `.exp`, `.lib`, `.map`, `.pdb` all go to `build\`; no `build.log` is written;
- On failure the script prints `[ERROR] build failed.` and returns non-zero.

Self-check after building:

```
python tools/verify_hooks.py <path to gamemd.exe> <mod folder>
```

(omit the second argument to check only this DLL's `.syhks` and instruction boundaries).

### 3.3 Repository hygiene

`.gitignore` ignores `build/`, `*.obj`, `*.exp`, `*.lib`, `*.pdb`, `*.map`, `*.ilk`, `*.dll`, `*.log`, etc. Build products and logs are not committed; sources, build script, samples and docs are.

---

## 4. Layout

```
TemporalExt/
├─ build.bat                       one-click build (relative-path probing for YRpp / VS)
├─ README.md / README.zh-CN.md     English / Chinese docs
├─ CHANGELOG.md                    change log
├─ examples/
│  ├─ example.ini                  English samples (generic section [MY_TEMPORAL_WARHEAD])
│  └─ example.zh-CN.ini            Chinese samples
├─ tools/
│  └─ verify_hooks.py              PE read-back + instruction boundaries + occupancy check
└─ src/
   ├─ Entry.cpp                    DllMain: log init only, no INI scanning
   ├─ Core/                        infrastructure
   │  ├─ IniReader.{h,cpp}         read-only CCINIClass wrapper (bool/int/float/double/color/point/string/exists)
   │  ├─ Log.{h,cpp}               append-only TemporalExt.log
   │  └─ TechnoUtils.{h,cpp}       alive / array helpers
   ├─ Config/                      pINI config reading (the only config source)
   │  ├─ DamageConfig.{h,cpp}      warhead section [TemporalDamage] keys → per-warhead config table
   │  └─ DisplayConfig.{h,cpp}     global section [TemporalTime] → display config
   ├─ Features/
   │  ├─ TemporalDamage/
   │  │  ├─ TemporalState.{h,cpp}          trigger context cache (warhead / weapon / target)
   │  │  ├─ ImpactSettlement.{h,cpp}       impact damage settlement
   │  │  ├─ InterruptSettlement.{h,cpp}    interrupt damage settlement
   │  │  └─ TargetElimination.{h,cpp}      lethal damage + custom death animation
   │  └─ TemporalDisplay/
   │     └─ TemporalDisplay.{h,cpp}        progress readout drawing
   └─ Hooks/
      └─ HookRegistry.cpp          6 DEFINE_HOOK registrations and register reads (all return 0)
```

---

## 5. Logging

`DllMain` opens `TemporalExt.log` next to the executable (append mode). It never reads any INI. Useful lines when troubleshooting:

- `[init] TemporalExt loaded (config via TypeClass::LoadFromINI pINI)`
- `[config] warhead=<ID> enabled=1 …` (parsed values, only for enabled warheads)
- `[config] TemporalTime enabled=1 …` (when `[TemporalTime]` was read and enabled)

The log is a build/runtime product and is ignored by `.gitignore`.

---

## 6. Known limitations and risks (stated plainly)

- **Not run in-game.** This revision was verified by compiling, reading `.syhks` back and static checks. The new hook sites and timings (`0x75DEA0`, `0x4694BB`, …) come from disassembling `gamemd.exe` and comparing with Phobos sources; runtime behaviour still needs to be checked after loading the DLL into the mod (the game was not started and the mod folder was not modified here).
- **The mod folder still holds the old DLL.** Per the task constraints the mod folder was not touched; the changes take effect only after the newly built `TemporalExt.dll` is copied there.
- `[TemporalTime]` is read only during `WarheadTypeClass::LoadFromINI`: if no warhead goes through that function (e.g. `[WarheadTypes]` is empty), the display config is never read and stays disabled. That is the intended fallback under "no lazy loading, no disk reads".
- If a `pINI` lacks `[TemporalTime]`, the previous value is kept; removing the section from the rules and reloading therefore also keeps the last read value (trade-off to avoid an accidental wipe).
- `TemporalDamage.OnInterrupt` only distinguishes `1` from "anything else": `0` behaves as progress mode, like `2`, as in the old version.
- `InterruptCellSpread` radius is capped at 6 cells and truncated to whole cells (`(int)spread`; `< 1` = no splash), as before.
- The `Fire` protection for a target killed during impact settlement and the deferred settlement for stacked Temporals are carried over from the old logic; no new in-game verification was added.
