// TemporalExt 的全部 Syringe hook 注册与回调。
//
// 规则（见 README「Hook 合规」）：
//   - 每个 hook 都 return 0：被覆盖的原始指令由 Syringe 重放，再跳回原函数，
//     与同地址的其它扩展（Ares / Phobos / Kratos 的 return 0 hook）链式共存；
//   - 不覆盖别人指令的中间：size 必须等于我们关心的那几条完整指令的字节数，
//     特别是 0x71ADE0 只占 4 字节（push ebx; push esi; mov esi, ecx），
//     不碰 Phobos 在 0x71ADE4 的 TemporalClass_Release_SlaveTargetFix(5)；
//   - 0x4694B4 归 Phobos（BulletClass_Detonate_CheckTemporalController），
//     本扩展已移到 0x4694BB（mov ecx, [ecx+0x274]，ESI=pBullet、ECX=pOwner、
//     EDI=Fire 的实参），伤害结算与触发记录都在原版 call Fire 之前完成，
//     随后由原版自己执行 Fire 与 jmp 0x469AA4。
#include <Windows.h>
#include <Syringe.h>
#include <Helpers/Macro.h>

#include <FootClass.h>
#include <BulletClass.h>
#include <CCINIClass.h>
#include <TacticalClass.h>
#include <TechnoClass.h>
#include <TemporalClass.h>
#include <WarheadTypeClass.h>

#include "Config/DamageConfig.h"
#include "Config/DisplayConfig.h"
#include "Features/TemporalDamage/ImpactSettlement.h"
#include "Features/TemporalDamage/InterruptSettlement.h"
#include "Features/TemporalDisplay/TemporalDisplay.h"

// ---------------------------------------------------------------------------
// 0x4694BB：子弹命中 Temporal 分支的伤害结算 + 触发上下文记录。
// 原函数此时：ESI = pBullet，ECX = pOwner，EDI = 即将压栈传给 Fire 的实参，
// 栈顶 [esp] = EDI。全部 return 0，原版 Fire / jmp 0x469AA4 由引擎继续执行。
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x4694BB, TemporalExt_BulletClass_Detonate_TemporalDamage, 6)
{
	GET(BulletClass*, pBullet, ESI);
	GET(TechnoClass*, pOwner, ECX);
	GET(TechnoClass*, pFireTarget, EDI);

	TechnoClass* replacement = nullptr;
	if (TemporalExt::Features::TemporalDamage::OnTemporalDetonate(pBullet, pOwner, pFireTarget, replacement))
		R->Stack<TechnoClass*>(0, replacement);   // 改写 [esp]，即原版 call Fire 的实参

	return 0;
}

// ---------------------------------------------------------------------------
// 0x75DEA0：WarheadTypeClass::LoadFromINI 的成功尾声（mov al,1; pop edi; pop esi; pop ebp）。
// 此函数在 rules 加载期间对每个弹头各调用一次，pINI 是引擎已展开 include 的 CCINIClass。
//   - [TemporalDamage] 的每条弹头键从 pWH->ID 段读入（键名带 TemporalDamage. 前缀）；
//   - [TemporalTime] 全局段也从同一 pINI 读入（每次调用都重读，规则重载后生效）。
// 同址：Ares(5) / Kratos(5) / Phobos(5)，全部 return 0。
// 只挂成功尾声：段根本不存在的弹头会从 0x75DEAF 提前返回，它们没有可读的配置，
// 使用内置默认（全部禁用）。
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x75DEA0, TemporalExt_WarheadTypeClass_LoadFromINI_Config, 5)
{
	GET(WarheadTypeClass*, pWH, ESI);
	GET_STACK(CCINIClass*, pINI, 0x150);

	TemporalExt::Config::LoadTemporalDamageConfig(pWH, pINI);
	TemporalExt::Config::LoadTemporalDisplayConfig(pINI);

	return 0;
}

// ---------------------------------------------------------------------------
// 0x71A895：TemporalClass::Update 倒计时归零分支。建筑抹消完成前先打 1 点把塔
// 从光棱网络里摘出去（Ares 的 PrismForwarding.RemoveFromNetwork 挂在
// BuildingClass::ReceiveDamage 0x4424EF）。return 0 后重放 cmp [esi+0x28],ebx; jne。
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x71A895, TemporalExt_TemporalClass_Update_BuildingUnlink, 5)
{
	GET(TemporalClass*, pThis, ESI);

	TemporalExt::Features::TemporalDamage::OnTemporalUpdateBuildingUnlink(pThis);

	return 0;
}

// ---------------------------------------------------------------------------
// 0x71ABC0：TemporalClass::LetGo。抹消被中断时结算伤害。return 0。
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x71ABC0, TemporalExt_TemporalClass_LetGo_InterruptDamage, 6)
{
	GET(TemporalClass*, pThis, ECX);

	TemporalExt::Features::TemporalDamage::OnTemporalInterrupt(pThis);

	return 0;
}

// ---------------------------------------------------------------------------
// 0x71ADE0：TemporalClass::Detach。抹消被中断时结算伤害。
// size 必须是 4：只覆盖 push ebx; push esi; mov esi, ecx（3 条完整指令共 4 字节），
// 原样重放后落到 0x71ADE4，由 Phobos 的 TemporalClass_Release_SlaveTargetFix(5) 接管。
// 同址 0x71ADE4 的占用属于 Phobos，不在本 hook 的 [0x71ADE0, 0x71ADE4) 范围内。
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x71ADE0, TemporalExt_TemporalClass_Detach_InterruptDamage, 4)
{
	GET(TemporalClass*, pThis, ECX);

	TemporalExt::Features::TemporalDamage::OnTemporalInterrupt(pThis);

	return 0;
}

// ---------------------------------------------------------------------------
// 0x6D468A：TacticalClass 绘制阶段，可选的 [TemporalTime] 进度读数。
// 显示配置已在 LoadFromINI 阶段读入内存，这里不读盘、不懒加载 pINI。return 0 后重放
// mov eax, [0x886fa4]。
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x6D468A, TemporalExt_TacticalClass_Draw_TemporalTime, 5)
{
	TemporalExt::Features::TemporalDisplay::DrawTemporalReadout();

	return 0;
}
