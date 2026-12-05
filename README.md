**English** | [简体中文](README.zh-CN.md)

# TemporalExt

Gives the **Temporal warhead** in Yuri's Revenge the one thing it never had: damage.

A `Temporal=yes` warhead in vanilla does one thing — erase the target after a countdown. During those frames the target takes zero damage. If the warp gets interrupted halfway (caster stops firing, target walks out of range, caster dies), nothing happens at all: the countdown just stops and the unit walks away with a leftover warp state and full health.

This DLL fills that hole:

- **On impact** — deal a flat amount of damage over the warhead's normal `CellSpread`
- **On interrupt** — pay out damage proportional to how far the warp already got
- **On kill** — if either of the above kills the target, skip the engine's death path entirely and play a Temporal-style animation instead

Written as a standalone Syringe extension. It does not modify `TemporalClass`, does not replace the engine's warp loop, and does not touch Ares or Phobos internals, so it runs alongside them without stepping on their hooks.

---

## Warhead keys

Everything lives on the **warhead** section (`[ChronoBeam]`, whatever you use).

| Key | Default | What it does |
|---|---|---|
| `TemporalDamage.Enabled` | `no` | Master switch. Nothing below works until this is `yes` |
| `TemporalDamage.OnImpact` | `0` | Damage applied once, on the frame the bullet detonates, across `CellSpread` |
| `TemporalDamage.OnInterrupt` | `2` | Damage mode when the warp is cut short. `1` = flat value, `2` = scaled by progress |
| `TemporalDamage.InterruptDamage` | `-1` | Shared by both modes. Mode 1 uses it as the damage. Mode 2 uses it as per-frame damage; `-1` means "use the weapon's Damage" |
| `TemporalDamage.OnImpactCellSpread` | `0` | Radius used by `OnImpact`. `0` = the warhead's own `CellSpread` |
| `TemporalDamage.InterruptCellSpread` | `0` | Radius used by interrupt damage, centred on the warped target. `0` = target only |
| `TemporalDamage.DeathAnim` | empty | Animation played when this damage kills. Empty = `[General] WarpAway=` |

No global section keys.

---

## How the damage works

### 1. On impact

The frame the bullet goes off, every valid target inside `CellSpread` takes `OnImpact` damage.

This goes through the normal `ReceiveDamage` path, so **Verses, armor, friendly fire and CellSpread falloff all apply exactly as the engine would**.

If that hit happens to kill, it falls through to the kill handling below.

### 2. On interrupt

When a `TemporalClass` gets torn down before its countdown finishes — caster stops firing, target leaves range, caster dies — damage is paid out based on progress.

**Mode 1 (`OnInterrupt=1`)** — flat:

```
damage = TemporalDamage.InterruptDamage
```

**Mode 2 (`OnInterrupt=2`)** — scaled:

```
step   = weapon Damage          (the engine's WarpPerStep, how much it removes each frame)
unit   = InterruptDamage >= 0 ? InterruptDamage : step
erased = 10 * MaxHP - WarpRemaining
frames = erased / step
damage = frames * unit / 10
```

Why `/10` and not something simpler: a full warp removes `10 * MaxHP` worth of progress, so dividing by 10 makes a *complete* warp deal exactly `MaxHP` — one clean kill — and a half-finished warp deal half that. It lines up with the engine's real numbers instead of inventing a second scale.

The nice part is stacking: `WarpRemaining` is maintained by the engine, and when several Temps are latched onto the same target the engine subtracts `ΣDamage` per frame. So `erased` grows faster, `frames` is larger, and the interrupt payout automatically scales with however many casters were involved. No extra config needed.

**Interrupt damage ignores Verses.** It is applied with `IgnoreDefenses=true` on purpose — otherwise a `Verses=...,0%` tail on a ChronoBeam-style warhead folds the whole thing to zero.

### 3. On kill

If either source produces damage `>= current HP`, the engine's death path is skipped:

```
play TemporalDamage.DeathAnim (or [General] WarpAway=)
  -> buildings: one point of damage first, to drop the prism network
  -> RegisterDestruction / RegisterKill (so the killer still gets veterancy)
  -> Limbo() + UnInit()
```

So a unit killed this way never plays:

- its `DeathAnims`
- its `DeathWeapon`
- wreck debris or the death sound

Buildings get that one point of damage first for a reason. Ares hooks `BuildingClass::ReceiveDamage` to call `PrismForwarding.RemoveFromNetwork()`. If a prism tower just disappears via `UnInit`, the network keeps a dangling sender pointer and the next prism damage anywhere on the map jumps into freed memory. One point of damage while the tower is still valid lets Ares unhook it cleanly.

---

## Progress readout

An optional on-screen counter showing how far each warp has got, `0%` at the
first tick and `100%` right before the unit is removed. It re-implements
Phobos's `DigitalDisplayType` config surface rather than calling into it —
same key names, same anchor maths, same `Text.Color` ladder — because
`DigitalDisplayTypeClass` lives in Phobos and is not exported.

It is off until a `[TemporalTime]` section exists in any of the loaded INI
files. Nothing else enables it.

| Key | Default | Meaning |
|---|---|---|
| `Enabled` | `yes` | Master switch once the section exists |
| `Percentage` | `yes` | Print `45%` instead of `45`. `no` shows the bare number |
| `Align` | `Center` | Text alignment inside its box: `Left` / `Center` / `Right` |
| `Anchor` | `Center,Bottom` | Which point of the selection bracket the text hangs off: `Left` / `Center` / `Right` and `Top` / `Center` / `Bottom` |
| `Offset` | `0,5` | Pixel offset applied after the anchor, `X,Y` |
| `Text.Color` | `255,255,255` | Base colour, `R,G,B` |
| `Text.Color.Yellow` | `255,255,0` | Colour used below the yellow threshold |
| `Text.Color.Red` | `255,0,0` | Colour used below the red threshold |
| `Text.Color.ConditionYellow` | `0.5` | Fraction of progress below which yellow kicks in |
| `Text.Color.ConditionRed` | `0.25` | Fraction of progress below which red kicks in |

The thresholds are read as *progress*, not as health: a warp that has only
just started counts as "red", one nearly finished counts as "white". That is
the opposite direction from Phobos's `TemporalLife`, which counts down from
100%.

Anchor and offset follow the same maths as Phobos, which means the infantry
bracket (`length = 8`) and the vehicle/building bracket (`length = 17`) sit
26px apart for the same `Offset`. If the counter looks high over infantry and
right over tanks, that is why — `Center,Bottom` with `Offset=0,5` is tuned for
vehicles, and infantry will need `Offset=0,31`.

```ini
[TemporalTime]
Enabled=yes
Percentage=yes
Align=Center
Anchor=Center,Bottom
Offset=0,5
Text.Color=255,255,255
Text.Color.Yellow=255,220,0
Text.Color.Red=255,80,80
Text.Color.ConditionYellow=0.5
Text.Color.ConditionRed=0.25
```

---

## Examples

### Just impact damage

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnImpact=30
```

Every target in the blast takes 30 on the hit frame. The warp itself is untouched.

### Impact + progress-scaled interrupt

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnImpact=20
TemporalDamage.OnInterrupt=2
TemporalDamage.InterruptDamage=-1
TemporalDamage.DeathAnim=WARPAWAY
```

A 125 HP infantry warped halfway then interrupted takes about 62. If that kills it, `WARPAWAY` plays instead of the normal death.

### Flat interrupt penalty

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnInterrupt=1
TemporalDamage.InterruptDamage=200
```

Doesn't matter how far the warp was — interrupting it costs a flat 200.

### Amplified interrupt

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnInterrupt=2
TemporalDamage.InterruptDamage=40
```

`InterruptDamage` is far above the engine's `WarpPerStep`, so interrupting halfway hits much harder than half a health bar. Good for "break the beam, pay for it".

### Default death animation

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnInterrupt=2
; TemporalDamage.DeathAnim omitted -> [General] WarpAway=
```

### Off

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=no
; or just omit every TemporalDamage.* key, which is the same thing
```

---

## Installation

1. Drop `TemporalExt.dll` into the mod folder, next to `gamemd.exe`
2. Make sure `SyringeEx.dll` is loaded
3. Add the keys to your warhead section
4. Start the game

Removing it is just deleting the DLL and the keys.

**INI is read from split files.** The DLL walks `rulesmd.ini`, `ra2md.ini`, `rules.ini`, `ra2.ini`, every `rules*.ini` next to it, plus anything reachable through `[$Include]` / `[#include]`, recursively.

---

## Building

The included `build.bat` locates Visual Studio through `vswhere` and defaults the header path to `..\_tmp\gh\Phobos-YRpp`:

```bat
build.bat
```

Set `YRPP_DIR` to your Syringe/YRpp header folder if it lives elsewhere.

---

## Hooks

Three hooks, each verified byte-by-byte against `gamemd.exe` 1.001:

| Address | Size | Purpose |
|---|---|---|
| `0x4694B4` | 6 | `BulletClass::Detonate` — settle `OnImpact`, then continue the vanilla `Fire` |
| `0x71A895` | 5 | Before the warp completes — let a building drop its prism network |
| `0x71ABC0` | 6 | `TemporalClass::LetGo` — settle interrupt damage |
| `0x71ADE0` | 6 | `TemporalClass::Detach` — same, for the engine-clears-target path |
| `0x6D468A` | 5 | Optional `[TemporalTime]` progress readout |

`return 0` replays whatever bytes the hook overwrote, so the original instruction stream stays intact.

---

## Known limits

- The `[TemporalTime]` readout is a re-implementation of Phobos's `DigitalDisplayType`. Same config keys and same anchor math, but it does **not** call Phobos's `DigitalDisplayTypeClass` — that class isn't exported, and hardcoding offsets into someone else's DLL is how you break on their next release.
- Tested against YR 1.001 with Ares 3.0p1 and Phobos 0.5.0.0-alpha1. Other build numbers will have different addresses.
- The interrupt payout fires from both `LetGo` and `Detach` because the engine uses both paths depending on whether the target left range or got cleared. Both go through one shared function, so no double-pay.
