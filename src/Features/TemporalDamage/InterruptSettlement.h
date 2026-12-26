#pragma once

class TemporalClass;

namespace TemporalExt::Features::TemporalDamage
{
	// 0x71A895（TemporalClass::Update 倒计时归零分支）：建筑抹消完成前先打 1 点，
	// 让 Ares 的光棱网络移除逻辑（BuildingClass::ReceiveDamage 0x4424EF）把塔摘出去。
	void OnTemporalUpdateBuildingUnlink(const TemporalClass* pThis);

	// 0x71ABC0（TemporalClass::LetGo）与 0x71ADE0（TemporalClass::Detach）：
	// 抹消被中断（未走完倒计时）时对目标结算伤害。
	void OnTemporalInterrupt(TemporalClass* pThis);
}
