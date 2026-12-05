[English](README.md) | **简体中文**

# TemporalExt

给红警2/YR 的 **Temporal 弹头**补上「伤害」能力。

原版 `Temporal=yes` 的弹头只会把目标彻底抹消，倒计时期间不掉一滴血。抹消中途被打断（施法者停火、目标跑出范围、施法者死亡）时更是什么都不发生——倒计时停下，目标带着一身残留的抹消状态和满血走人。

这个 DLL 补的就是这一段：

- **命中瞬间**：按弹头 `CellSpread` 范围打一次伤害
- **抹消中断**：按已经抹掉的进度结算伤害
- **被这套伤害打死**：跳过引擎的死亡流程，改播 Temporal 风格的动画

独立 Syringe 扩展。不改 `TemporalClass` 结构，不替换引擎的抹消循环，也不碰 Ares / Phobos 内部，跟它们并行跑互不抢 hook。

---

## 语句总表

所有键都写在**弹头段**里（比如 `[ChronoBeam]`）。

| 键 | 默认 | 说明 |
|---|---|---|
| `TemporalDamage.Enabled` | `no` | 总开关。不开这个，下面全部无效 |
| `TemporalDamage.OnImpact` | `0` | 命中瞬间对弹着点范围内的目标造成的伤害，`0` = 不触发 |
| `TemporalDamage.OnInterrupt` | `2` | 抹消中断时的伤害模式：`1` = 固定伤害，`2` = 按抹消进度折算 |
| `TemporalDamage.InterruptDamage` | `-1` | 两种模式共用。模式 1 直接当伤害打出去；模式 2 当「每帧伤害」参与折算，`-1` 表示用**武器 Damage** |
| `TemporalDamage.OnImpactCellSpread` | `0` | `OnImpact` 的作用半径。`0` = 用弹头自己的 `CellSpread` |
| `TemporalDamage.InterruptCellSpread` | `0` | 中断伤害的作用半径，圆心是**被抹消的目标**。`0` = 只打主目标 |
| `TemporalDamage.DeathAnim` | 空 | 被这套伤害直接打死时播的动画。不写就用 `[General] WarpAway=` |

没有全局段键。

---

## 伤害规则

### 1. 命中瞬间：`OnImpact`

弹头爆炸那一帧，按 `CellSpread` 收集范围内的目标，每个打 `OnImpact` 点伤害。

- 走正常 `ReceiveDamage`，所以 **Verses、护甲、友伤、`CellSpread` 衰减**都按引擎规则来
- 如果这一下直接把目标打死，转走下面的「击杀收尾」

### 2. 抹消中断：`OnInterrupt`

`TemporalClass` 的抹消被打断时，按已抹掉的进度结算。

**模式 1（`OnInterrupt=1`）**：固定伤害。

```
damage = TemporalDamage.InterruptDamage
```

**模式 2（`OnInterrupt=2`）**：按进度折算。

```
step   = 武器 Damage（即引擎的 WarpPerStep，引擎每帧从剩余进度里扣的量）
unit   = InterruptDamage >= 0 ? InterruptDamage : step
erased = 10 × 最大生命值 - WarpRemaining
frames = erased / step
damage = frames × unit / 10
```

为什么整体除以 10：一次完整抹消一共扣掉 `10 × 最大生命值` 的进度，除掉 10 之后，**满进度正好等于一条命**，抹一半就是半条命。这样直接对齐引擎的真实数值，而不是另造一套刻度。

叠加是自动的：`WarpRemaining` 由引擎维护，多个 Temporal 挂在同一目标上时每帧扣的是 `ΣDamage`。所以 `erased` 涨得快、`frames` 大，中断伤害自然跟着提高，不需要额外参数。

**中断伤害不走 Verses**：用 `IgnoreDefenses=true` 直接打，否则 `ChronoBeam` 那种 `Verses=...,0%` 的末项会把伤害折成 0。

### 3. 击杀收尾：`DeathAnim`

如果上面任一来源的伤害 `>= 目标当前 HP`，不交给引擎正常死亡：

```
播 TemporalDamage.DeathAnim（或 [General] WarpAway=）
  → 建筑：先打 1 点摘光棱网络
  → RegisterDestruction / RegisterKill（补经验）
  → Limbo() + UnInit()
```

所以被 Temporal 打死的目标**不会**出现：

- 引擎的死亡动画（`DeathAnims`）
- 死亡武器（`DeathWeapon`）
- 残骸、爆炸音效

建筑要先吃那 1 点伤害，是因为 Ares 在 `BuildingClass::ReceiveDamage` 里挂了 `PrismForwarding.RemoveFromNetwork()`。光棱塔如果被 `UnInit` 直接抹掉，网络里会留下悬空 Sender，之后地图上任何一次光棱伤害都会跳进已释放的内存。趁塔还活着打 1 点，让 Ares 正常把它摘出去。

---

## 进度显示

可选的屏幕数字，显示每次抹消走到哪了：第一帧是 `0%`，单位被抹掉前是 `100%`。
它仿照 Phobos `DigitalDisplayType` 的配置面实现——键名、锚点算法、`Text.Color`
分档全都一样——但**不会**去调用 Phobos 的 `DigitalDisplayTypeClass`，因为那个类
没有导出。

只有在任意一个已加载的 INI 里存在 `[TemporalTime]` 段时才会启用，没有别的开关。

| 键 | 默认 | 含义 |
|---|---|---|
| `Enabled` | `yes` | 段存在之后的总结开关 |
| `Percentage` | `yes` | 显示 `45%` 还是裸数字 `45` |
| `Align` | `Center` | 文本在其框内的对齐：`Left` / `Center` / `Right` |
| `Anchor` | `Center,Bottom` | 挂在选择框的哪个点上：`Left` / `Center` / `Right` 配 `Top` / `Center` / `Bottom` |
| `Offset` | `0,5` | 锚点之后的像素偏移，`X,Y` |
| `Text.Color` | `255,255,255` | 基础颜色，`R,G,B` |
| `Text.Color.Yellow` | `255,255,0` | 低于黄色阈值时用这个颜色 |
| `Text.Color.Red` | `255,0,0` | 低于红色阈值时用这个颜色 |
| `Text.Color.ConditionYellow` | `0.5` | 进度低于这个比例时切黄 |
| `Text.Color.ConditionRed` | `0.25` | 进度低于这个比例时切红 |

阈值读的是**进度**，不是血量：刚被抹了一下的单位算“红”，快抹完的算“白”。
这一点和 Phobos 的 `TemporalLife` 正好相反，那个是从 100% 往下数剩余。

锚点和偏移跟 Phobos 用同一套算法，所以步兵框（`length = 8`）和载具/建筑框
（`length = 17`）在同一个 `Offset` 下相差 26px。如果数字在步兵头上偏高、在坦克
头上正好，原因就是这个——`Center,Bottom` 配 `Offset=0,5` 是按载具调的，步兵要
用 `Offset=0,31`。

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

## 实例

### 只加命中伤害

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnImpact=30
```

命中即对范围内每个目标打 30，抹消过程本身不变。

### 命中 + 中断按进度

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnImpact=20
TemporalDamage.OnInterrupt=2
TemporalDamage.InterruptDamage=-1
TemporalDamage.DeathAnim=WARPAWAY
```

125 HP 的步兵被抹到一半中断 → 约 62。被这套伤害打死 → 播 `WARPAWAY`。

### 中断固定伤害

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnInterrupt=1
TemporalDamage.InterruptDamage=200
```

不管抹了多少，只要中断就固定打 200。

### 中断伤害放大

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnInterrupt=2
TemporalDamage.InterruptDamage=40
```

`InterruptDamage` 远大于引擎的 `WarpPerStep`，抹到一半的伤害远超半条命，适合做「打断即重罚」。

### 用默认死亡动画

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=yes
TemporalDamage.OnInterrupt=2
; TemporalDamage.DeathAnim 不写 → 用 [General] WarpAway=
```

### 关掉

```ini
[ChronoBeam]
Temporal=yes
TemporalDamage.Enabled=no
; 或者所有 TemporalDamage.* 都不写，效果一样
```

---

## 安装

1. `TemporalExt.dll` 放进 mod 目录（和 `gamemd.exe` 同级）
2. 确认 `SyringeEx.dll` 已加载
3. 在弹头段加语句
4. 进游戏

卸载：删掉 DLL，去掉语句。

**INI 支持拆分**：DLL 会读 `rulesmd.ini`、`ra2md.ini`、`rules.ini`、`ra2.ini`，同目录下所有 `rules*.ini`，以及 `[$Include]` / `[#include]` 引用的文件（递归）。

---

## 编译

`build.bat` 通过 `vswhere` 找 Visual Studio，头文件路径默认 `..\_tmp\gh\Phobos-YRpp`：

```bat
build.bat
```

头文件在别处就设 `YRPP_DIR`。

---

## Hook

三个 hook，都在 `gamemd.exe` 1.001 上逐字节核对过：

| 地址 | size | 作用 |
|---|---|---|
| `0x4694B4` | 6 | `BulletClass::Detonate`：结算 `OnImpact`，再照原版 `Fire` |
| `0x71A895` | 5 | 抹消完成前，建筑先摘光棱网络 |
| `0x71ABC0` | 6 | `TemporalClass::LetGo`：结算中断伤害 |
| `0x71ADE0` | 6 | `TemporalClass::Detach`：同上，走引擎清目标那条路径 |
| `0x6D468A` | 5 | 可选的 `[TemporalTime]` 进度显示 |

`return 0` 会重放被 hook 覆盖的原始字节，不破坏原指令流。

---

## 已知限制

- `[TemporalTime]` 那套显示是仿 Phobos `DigitalDisplayType` 重写的：配置键和锚点算法一样，但**没有**去调用 Phobos 的 `DigitalDisplayTypeClass`。那个类没有导出，硬编码别人 DLL 的偏移是下次更新必崩的做法。
- 在 YR 1.001 + Ares 3.0p1 + Phobos 0.5.0.0-alpha1 上测试。其他构建号地址不同。
- 中断伤害同时从 `LetGo` 和 `Detach` 触发，因为引擎按「目标离开范围」和「目标被清空」走不同路径。两条都走同一个函数，不会重复扣。
