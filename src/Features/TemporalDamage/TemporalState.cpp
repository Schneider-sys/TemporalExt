#include "Features/TemporalDamage/TemporalState.h"

#include <TemporalClass.h>

#include <map>

namespace TemporalExt::Features::TemporalDamage::State
{
	namespace
	{
		// TemporalClass -> 触发它的弹头 / 武器
		std::map<const TemporalClass*, WarheadTypeClass*> g_temporalWH;
		std::map<const TemporalClass*, WeaponTypeClass*>   g_temporalWeapon;

		std::map<TechnoClass*, int> g_pendingInterruptDamage;
		std::map<TechnoClass*, int> g_lastInterruptFrame;
	}

	void RecordTrigger(TemporalClass* pTemporal, WarheadTypeClass* pWH, WeaponTypeClass* pWeapon)
	{
		if (!pTemporal)
			return;

		g_temporalWH[pTemporal] = pWH;
		if (pWeapon)
			g_temporalWeapon[pTemporal] = pWeapon;
	}

	WarheadTypeClass* FindWarhead(const TemporalClass* pTemporal)
	{
		const auto it = g_temporalWH.find(pTemporal);
		return it == g_temporalWH.end() ? nullptr : it->second;
	}

	WeaponTypeClass* FindWeapon(const TemporalClass* pTemporal)
	{
		const auto it = g_temporalWeapon.find(pTemporal);
		return it == g_temporalWeapon.end() ? nullptr : it->second;
	}

	int& PendingInterruptDamage(TechnoClass* pTarget)
	{
		return g_pendingInterruptDamage[pTarget];
	}

	int& LastInterruptFrame(TechnoClass* pTarget)
	{
		return g_lastInterruptFrame[pTarget];
	}
}
