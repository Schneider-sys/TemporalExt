#pragma once

class TechnoClass;
class WarheadTypeClass;

namespace TemporalExt::Features::TemporalDamage
{
	// 直接击杀：播 DeathAnim（或 RulesClass::WarpAway）、结算击杀者经验、Limbo + UnInit
	// （跳过引擎默认死亡动画）。建筑会先受 1 点伤害以让 Ares 的光棱网络移除逻辑执行。
	// 注意：调用后 pTarget 可能已经被 UnInit，指针悬空。
	void KillTargetWithAnim(TechnoClass* pTarget, WarheadTypeClass* pWH, TechnoClass* pOwner, int damage);
}
