#pragma once

class TechnoClass;
class TemporalClass;
class WarheadTypeClass;
class WeaponTypeClass;

// Temporal 触发时的上下文缓存（按 TemporalClass* 索引）。
// 触发弹头/武器在 Fire 之前记录，供之后的抹消完成/中断结算使用，不再回查
// Owner->GetWeapon(0)（Owner 可能已销毁，且 GetWeapon 被 Phobos 的 trampoline 接管）。
namespace TemporalExt::Features::TemporalDamage::State
{
	void RecordTrigger(TemporalClass* pTemporal, WarheadTypeClass* pWH, WeaponTypeClass* pWeapon);
	WarheadTypeClass* FindWarhead(const TemporalClass* pTemporal);
	WeaponTypeClass* FindWeapon(const TemporalClass* pTemporal);

	// 同一目标上还有其它 Temporal 时挂起的最高中断伤害 / 上一帧去重标记。
	int& PendingInterruptDamage(TechnoClass* pTarget);
	int& LastInterruptFrame(TechnoClass* pTarget);
}
