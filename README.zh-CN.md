# TemporalExt

[English](README.md) | 简体中文

TemporalExt 是给《红色警戒 2：尤里的复仇》（Yuri's Revenge，`gamemd.exe` + Ares + Phobos + Syringe）用的独立 Syringe 扩展 DLL，为**带 `Temporal=yes` 的武器弹头**补充两类能力：

1. **伤害结算**：命中瞬间（OnImpact）与抹消被打断时（OnInterrupt）对目标造成伤害；
2. **进度读数**：在正在被抹消的目标上方绘制 `0% → 100%` 的已抹消进度（`[TemporalTime]`）。

本版本起，**全部配置都从引擎 `TypeClass::LoadFromINI(CCINIClass*)` 传入的 `pINI` 读取**：不再扫描磁盘上的 `rulesmd.ini` / `ra2md.ini`，不再使用 `GetPrivateProfileString*`，也不再枚举/解析任何 INI 文件。Ares 的 `[#include]` 与 Phobos 的 `[$Include]` 由引擎侧的 INI 读取器自行展开，本扩展只读取 `pINI` 里已经展开好的内容。

- 构建：MSVC（x86）+ [YRpp 头文件](https://github.com/Phobos-developers/Phobos-YRpp)（`Syringe.h`、`Helpers/Macro.h` 等）
- 输出：`TemporalExt.dll`（项目根目录），中间产物在 `build/`
- 版本变更：[CHANGELOG.md](CHANGELOG.md)；示例：[examples/example.zh-CN.ini](examples/example.zh-CN.ini)、[examples/example.ini](examples/example.ini)

> 说明：本次整改完成了编译、PE 回读（`.syhks` 段）与 hook 占用/指令边界静态校验；**没有在游戏内实际运行验证过**，见文末「已知限制与风险」。

---

## 1. 功能与配置

### 1.1 `[TemporalDamage]`：弹头段（段名 = 弹头 ID）

这些键写在**某个弹头自己的段**里（例如 `[MY_TEMPORAL_WARHEAD]`），键名统一带 `TemporalDamage.` 前缀。`TemporalDamage.Enabled` 省略或为 `no` 时该弹头全部功能不生效（默认状态）。

| 键（写在弹头段内） | 类型 | 默认值 | 取值/语义 |
| --- | --- | --- | --- |
| `TemporalDamage.Enabled` | bool | `no` | 总开关。`yes/YES/true/1` 为开，`no/NO/false/0` 为关，其它文本按默认 `no`。键不存在时兼容旧键 `Temporal.Damage`（旧源码里曾误用这个键名，现已统一为 `TemporalDamage.Enabled`，后者优先）。 |
| `TemporalDamage.OnImpact` | int | `0` | 命中瞬间伤害（每个受波及目标各结算一次）。`<= 0` 不做任何事。 |
| `TemporalDamage.OnInterrupt` | int | `2` | 打断/中断结算模式。`1` = 固定伤害；其它值（含 `2`）= 按抹消进度缩放。 |
| `TemporalDamage.InterruptDamage` | int | `-1` | 模式 `1`：固定伤害，`<= 0` 视为不打伤害。模式 `2`：`< 0` 表示沿用引擎步长（`unitDamage = step`），`>= 0` 时用它做 `unitDamage`，`0` 则不打伤害。 |
| `TemporalDamage.OnImpactCellSpread` | float | `0.0` | `> 0` 时命中伤害改用它作为波及半径，否则用弹头自身的 `CellSpread`。 |
| `TemporalDamage.InterruptCellSpread` | float | `0.0` | `> 0` 时打断伤害按该半径（以目标为中心）溅射到范围内所有存活的 `TechnoClass`；半径在代码里被限制为 `min(6, (int)spread)`，`< 1` 不溅射。`0` = 只打被抹消的主目标。 |
| `TemporalDamage.DeathAnim` | string | 空 | 该伤害击杀目标时播放的死亡动画（AnimType ID）。省略/空串时回退到 `[General] WarpAway=`。 |

数值**不做额外的区间裁剪**（除上面注明的半径上限），沿用旧版语义：伤害直接作为 `ReceiveDamage` 的入参，因此 `Verses`、护甲、友伤等规则照常生效；`OnImpact <= 0` 不结算。

模式 `2` 的进度伤害公式（见 `src/Features/TemporalDamage/InterruptSettlement.cpp`）：

```
step    = 链上所有 Temporal 的每帧抹消量之和（回退：本 Temporal 的 WarpPerStep，或 1）
frames  = erased / step                 erased = 10 * MaxHP - WarpRemaining
unitDamage = (InterruptDamage >= 0 ? InterruptDamage : step)
damage  = frames * unitDamage / 10      （整数运算）
```

满进度且 `unitDamage = step` 时 `damage = MaxHP`。若目标上还叠着其它 Temporal（`NextTemporal` / `PrevTemporal` 非空），打断伤害会挂起到最后一个 Temporal 离开时再结算，同一帧最多结算一次（`LastInterruptFrame`）。

### 1.2 `[TemporalTime]`：全局段（显示进度读数）

固定的全局段名，不是弹头段键。段存在且 `Enabled` 不为 `no` 即开启读数；进度方向为**已抹消量** `0% → 100%`（与 Phobos 的 `TemporalLife` 剩余量方向相反）。

| 键 | 类型 | 默认值 | 取值/语义 |
| --- | --- | --- | --- |
| `Enabled` | bool | `yes`（段存在时） | 显式 `no` 关闭读数（等效清掉配置）。 |
| `Percentage` | bool | `yes` | `yes` 显示 `45%`；`no` 显示 `已抹消/总量`（例如 `450/1000`）。 |
| `Align` | string | `Center` | 文本对齐：`Left` / `Center` / `Right`（区分大小写，非法值忽略并保留默认）。 |
| `Anchor` | string | `Center,Bottom` | `水平,垂直` 或只写垂直；水平为 `Left/Center/Right`，垂直为 `Top/Center/Bottom`（区分大小写，无法识别的分量保持默认）。 |
| `Offset` | int,int | `0,0` | 屏幕像素偏移。示例里的 `0,5` 适合载具/建筑，步兵常用 `0,31`。 |
| `Text.Color` | rgb | `255,255,255` | 普通进度颜色；三个分量都必须落在 `0..255`，否则整条忽略。 |
| `Text.Color.Yellow` | rgb | `255,255,0`（未写该键时） | 进度进入黄色区间时的颜色；写了合法值才启用黄段。 |
| `Text.Color.Red` | rgb | `255,0,0`（未写该键时） | 进度进入红色区间时的颜色；写了合法值才启用红段。 |
| `Text.Color.ConditionYellow` | double | `0.5` | 进度比例（0..1）`<=` 该值时显示黄色。 |
| `Text.Color.ConditionRed` | double | `0.25` | 进度比例（0..1）`<=` 该值时显示红色（优先于黄色判定）。 |

未写 `Text.Color.Yellow` / `Text.Color.Red` 时，计算仍使用内置的默认黄/红颜色，只是不额外记录「显式启用」标志；`ConditionYellow` / `ConditionRed` 按旧行为直接读 double。

### 1.3 配置键 → LoadFromINI 来源映射表

| 配置范围 | 段 | 键 | 从哪个 `LoadFromINI` 阶段读取 | 读取函数（源文件） |
| --- | --- | --- | --- | --- |
| 弹头伤害配置 | 弹头段 `pWH->ID`（如 `[MY_TEMPORAL_WARHEAD]`） | `TemporalDamage.Enabled`（回退 `Temporal.Damage`）、`OnImpact`、`OnInterrupt`、`InterruptDamage`、`OnImpactCellSpread`、`InterruptCellSpread`、`DeathAnim` | `WarheadTypeClass::LoadFromINI` 成功尾声，hook `0x75DEA0`（`size=5`），`pWH = ESI`、`pINI = [esp+0x150]` | `Config::LoadTemporalDamageConfig(pWH, pINI)`，`src/Config/DamageConfig.cpp` |
| 进度读数（全局） | `[TemporalTime]` | `Enabled`、`Percentage`、`Align`、`Anchor`、`Offset`、`Text.Color*`、`Text.Color.ConditionYellow/Red` | 同一个 `WarheadTypeClass::LoadFromINI` 钩子 `0x75DEA0`，每次弹头加载都用同一个已展开 include 的 `pINI` 重读 `[TemporalTime]` | `Config::LoadTemporalDisplayConfig(pINI)`，`src/Config/DisplayConfig.cpp` |

时机与兜底：

- `WarheadTypeClass::LoadFromINI` 在 rules 加载期间对每个弹头各调用一次，**远早于首次绘制**，所以绘制钩子 `0x6D468A` 只读内存里的 `GetTemporalDisplayConfig()`，从不懒加载 `pINI`、从不读盘。
- 只挂成功尾声 `0x75DEA0`（`mov al,1; pop edi; pop esi; pop ebp`）。**段本身在 rules 中不存在的弹头**会从 `0x75DEAF` 的失败尾声提前返回，不会触发本钩子；这类弹头取内置默认配置（`enabled=false`），不会误开任何功能。
- `[TemporalTime]` 段在本次 `pINI` 中**不存在**时保持上一次读到的结果（首次即默认禁用），避免某份不含该段的 `pINI` 把已读到的显示配置清掉；`pINI == nullptr` 或段存在但 `Enabled=no` 时结果为禁用。
- 规则重载时 `LoadFromINI` 会再次被调用，配置随之刷新（旧弹头配置按 `WarheadTypeClass*` 覆盖写回；`TemporalDamage.Enabled` 变为 `no` 后其运行时状态不再结算）。
- 没有其它兜底读盘路径：源码里不存在 `GetPrivateProfile*`、`g_iniFiles`、`CollectIniFiles` 或任何对磁盘 rules 文件的扫描/解析。唯一的文件写入是调试日志 `TemporalExt.log`（见「日志」）。

---

## 2. Hook 合规

原则：**每个 hook 都 `return 0`**（Ares 风格）。被覆盖的原始指令由 Syringe 原样重放后跳回原函数，因此与同地址上的 Ares / Kratos / Phobos `return 0` hook 链式共存；`size` 必须恰好覆盖本扩展需要介入的完整指令，不覆盖他人 hook 的地址或指令中间。

| 地址 | 大小 | 原始指令（被重放） | 钩子名 | 返回值 | 同址占用（扫描结果） |
| --- | --- | --- | --- | --- | --- |
| `0x4694BB` | 6 | `mov ecx, [ecx+0x274]` | `TemporalExt_BulletClass_Detonate_TemporalDamage` | `0` | 无（仅自身）；旧的 `0x4694B4` 已让给 Phobos |
| `0x75DEA0` | 5 | `mov al, 1; pop edi; pop esi; pop ebp` | `TemporalExt_WarheadTypeClass_LoadFromINI_Config` | `0` | Ares.dll(5)、Kratos.dll(5)、Phobos.dll(5)，均为 `return 0` |
| `0x71A895` | 5 | `cmp dword [esi+0x28], ebx; jne …` | `TemporalExt_TemporalClass_Update_BuildingUnlink` | `0` | 无（仅自身） |
| `0x71ABC0` | 6 | `push ebx; push esi; mov esi, ecx; xor ebx, ebx` | `TemporalExt_TemporalClass_LetGo_InterruptDamage` | `0` | 无（仅自身） |
| `0x71ADE0` | 4 | `push ebx; push esi; mov esi, ecx` | `TemporalExt_TemporalClass_Detach_InterruptDamage` | `0` | 无（仅自身）；相邻的 `0x71ADE4` 是 Phobos 的 5 字节 hook，本 hook 在它之前结束 |
| `0x6D468A` | 5 | `mov eax, [0x886fa4]` | `TemporalExt_TacticalClass_Draw_TemporalTime` | `0` | 无（仅自身） |

所有注册都在 `src/Hooks/HookRegistry.cpp`。

### 2.1 `0x4694B4 → 0x4694BB` 的迁移

原版 `BulletClass::Detonate` 的 Temporal 分支（`gamemd.exe`，ImageBase `0x400000`）反汇编要点：

```
0x4694B4  mov ecx, [esi+0xB0]        ; ecx = pBullet->Owner（pOwner）
0x4694BA  push edi                   ; [esp] = EDI = 将要传给 Fire 的实参
0x4694BB  mov ecx, [ecx+0x274]       ; <-- 本扩展现在从这里挂钩（6 字节）
0x4694C1  call 0x71AF20              ; Fire(pBullet, [esp]) —— 原版自己执行
0x4694C6  jmp 0x469AA4
```

- 旧实现在 `0x4694B4`（6 字节），与 Phobos 的 `BulletClass_Detonate_CheckTemporalController` 同址，而且自己调用 `Fire` 后返回 `0x469AA4`，违反链式共存约定。
- 新实现挂在 `0x4694BB`（完整指令边界，capstone 复核为 6 字节；`0x4694BB` 在扫描中为 FREE）。进入 handler 时 `ESI = pBullet`、`ECX = pOwner`、`EDI` = 即将传给 `Fire` 的实参（`[esp]` 就是它），伤害结算与 `g_temporalWH` / `g_temporalWeapon` 触发记录**仍在 `Fire` 之前完成**；随后 `return 0`，Syringe 重放 `mov ecx, [ecx+0x274]`，原版继续执行 `call Fire` 与 `jmp 0x469AA4`。不再自己调用 `Fire`。
- 目标替换：当建筑「摘网络 1 点伤害」等逻辑需要改换 `Fire` 的实参时，handler 改写 `[esp]`（`R->Stack<TechnoClass*>(0, replacement)`）；重放代码从栈上取该实参，所以原版 `Fire` 收到的是替换后的目标。其余寄存器不被修改。
- 目标已被伤害打死：伤害在 `Fire` 之前结算，若目标在结算中死亡，原版随后仍会对该指针调用 `Fire`。因此结算/触发记录路径在返回替换目标前会检查目标是否仍在世界数组中存活（`Techno::IsAliveInArray`、`IsAlive`、`InLimbo` 等）；若已无有效目标则回退为不替换或跳过，**但 handler 始终 `return 0`**，`Fire` 与 `jmp` 始终由原版执行。（此保护逻辑与旧版同一套，未在游戏内实测。）

### 2.2 `0x71ADE0` 的 4 字节边界

原实现占 6 字节，会延伸到 Phobos 的 `0x71ADE4`（`TemporalClass_Release_SlaveTargetFix`，5 字节）。现缩为 4 字节，恰好是 `push ebx; push esi; mov esi, ecx` 三条完整指令；重放后落到 `0x71ADE4`，由 Phobos 接管，互不覆盖、互不踩指令中间。

### 2.3 如何复核

`tools/verify_hooks.py`（需要 `pefile`、`capstone`）：

```
python tools/verify_hooks.py <gamemd.exe 的路径> [<mod 目录>]
```

1. 用 pefile 回读本项目 `TemporalExt.dll` 的 `.syhks00` 段，打印每条 `(addr, size)`；
2. 用 capstone 从 `addr` 反汇编 `size` 字节，确认起止都落在指令边界（`OK` / `BAD-BOUNDARY`）；
3. 给了 mod 目录时，扫描其中所有 `*.dll` 的 `.syhks*`：列出与每条 hook 同址的 DLL 及大小，并检查是否有其它 DLL 的 hook 区间与本 hook 区间重叠；自身重复/重叠也会报错。全部通过时输出 `RESULT: PASS`（退出码 0）。

注意：脚本只能证明地址与区间事实；「同址 hook 都 `return 0`」是源码级属性（见 `HookRegistry.cpp` 与上表），脚本不会反汇编那些 DLL 的 handler。

---

## 3. 构建

### 3.1 依赖

- MSVC C++ 生成工具（x86 工具链，`vcvars32.bat`），Visual Studio 2017 及以上；脚本通过 `vswhere.exe` 自动定位，不保存任何机器相关路径。
- YRpp 头文件（包含 `Syringe.h`、`Helpers/Macro.h`、`CCINIClass.h` 等）。默认按**相对本脚本**的位置 `..\_tmp\gh\Phobos-YRpp` 探测；也可用环境变量覆盖：

```
set YRPP_DIR=<包含 Syringe.h 的 YRpp 目录>
build.bat
```

### 3.2 一键构建

```
build.bat
```

- 脚本全部使用相对路径（`%~dp0`），先校验 `YRPP_DIR\Syringe.h`、`vswhere.exe`、`vcvars32.bat`，任一缺失都会打印 `[ERROR]` 并以非零退出码结束；
- 编译选项：`/nologo /LD /O2 /EHsc /std:c++20 /GS- /MT /utf-8`，并定义 `SYR_VER=2 /DHAS_EXCEPTIONS=0 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_WIN32_WINNT=0x0601 /DNTDDI_VERSION=0x06010000`；
- 源文件在脚本里显式列出（12 个 `.cpp`），不使用通配符，构建结果可重现；
- 产物：`TemporalExt.dll` 输出到项目根目录；`.obj`、`.exp`、`.lib`、`.map`、`.pdb` 全部在 `build\`；没有 `build.log` 落盘；
- 构建失败时打印 `[ERROR] build failed.` 并返回非零。

构建后自查：

```
python tools/verify_hooks.py <gamemd.exe 的路径> <mod 目录>
```

（若只想查本 DLL 的 `.syhks` 与指令边界，省略第二个参数即可。）

### 3.3 仓库卫生

`.gitignore` 忽略 `build/`、`*.obj`、`*.exp`、`*.lib`、`*.pdb`、`*.map`、`*.ilk`、`*.dll`、`*.log` 等，不提交构建产物与日志；源码、构建脚本、示例与文档入库。

---

## 4. 目录结构

```
TemporalExt/
├─ build.bat                       一键构建脚本（相对路径探测 YRpp / VS）
├─ README.md / README.zh-CN.md     英文 / 中文说明
├─ CHANGELOG.md                    变更记录
├─ examples/
│  ├─ example.ini                  英文示例（通用段名 [MY_TEMPORAL_WARHEAD]）
│  └─ example.zh-CN.ini            中文示例
├─ tools/
│  └─ verify_hooks.py              PE 回读 + 指令边界 + 同址占用校验
└─ src/
   ├─ Entry.cpp                    DllMain：日志初始化，无任何 INI 扫描
   ├─ Core/                        基础设施
   │  ├─ IniReader.{h,cpp}         CCINIClass 只读封装（bool/int/float/double/color/point/string/段存在性）
   │  ├─ Log.{h,cpp}               TemporalExt.log 追加日志
   │  └─ TechnoUtils.{h,cpp}       存活/数组判定等通用工具
   ├─ Config/                      pINI 配置读取（唯一的配置来源）
   │  ├─ DamageConfig.{h,cpp}      弹头段 [TemporalDamage] 系列键 → 每弹头配置表
   │  └─ DisplayConfig.{h,cpp}     全局段 [TemporalTime] → 显示配置
   ├─ Features/
   │  ├─ TemporalDamage/
   │  │  ├─ TemporalState.{h,cpp}          触发上下文缓存（弹头/武器/目标）
   │  │  ├─ ImpactSettlement.{h,cpp}       命中瞬间伤害结算
   │  │  ├─ InterruptSettlement.{h,cpp}    打断/中断伤害结算
   │  │  └─ TargetElimination.{h,cpp}      致死伤害 + 自定义死亡动画
   │  └─ TemporalDisplay/
   │     └─ TemporalDisplay.{h,cpp}        进度读数绘制
   └─ Hooks/
      └─ HookRegistry.cpp          6 个 DEFINE_HOOK 注册与寄存器取参（全部 return 0）
```

---

## 5. 日志

`DllMain` 打开可执行文件目录下的 `TemporalExt.log`（追加写），不会读取任何 INI。排查时可关注：

- `[init] TemporalExt loaded (config via TypeClass::LoadFromINI pINI)`
- `[config] warhead=<ID> enabled=1 …`（仅对开启的弹头打印解析结果）
- `[config] TemporalTime enabled=1 …`（读到 `[TemporalTime]` 且启用时）

日志文件是构建/运行产物，已被 `.gitignore` 忽略。

---

## 6. 已知限制与风险（如实说明）

- **未在游戏内实测**：本次只做了编译、`.syhks` 回读与静态校验。`0x75DEA0`、`0x4694BB` 等新 hook 位置与返回时机来自对 `gamemd.exe` 的反汇编与 Phobos 源码对照，实际运行表现需加载到 mod 中验证（本次未主动启动游戏，也未改动 mod 目录）。
- **mod 目录里的旧 DLL 未被替换**：按任务约束本次没有动 mod 目录；只有把新构建的 `TemporalExt.dll` 复制进 mod 目录后整改才会生效。
- `[TemporalTime]` 只在 `WarheadTypeClass::LoadFromINI` 阶段读取：如果一份规则里没有任何弹头经过该函数（例如 `[WarheadTypes]` 全空），显示配置不会被读到，保持禁用；这是「不懒加载、不读盘」约束下的预期兜底。
- `[TemporalTime]` 段在非 rules 的 `pINI` 中不存在时保留旧值；若用户从 rules 中整段删掉 `[TemporalTime]` 并重载，也保留上一次读到的值（这是为了避免错误的清空而做的取舍）。
- `TemporalDamage.OnInterrupt` 只区分 `1` 与「其它」；`0` 与 `2` 一样按进度模式处理，与旧版一致。
- `InterruptCellSpread` 的半径上限为 6 格且按整数格取整（`(int)spread`，小于 1 不溅射），与旧版一致。
- 目标在命中结算中死亡后对 `Fire` 的保护、多个 Temporal 叠加时的挂起结算属于旧版既有逻辑的移植，未新增游戏内验证。
