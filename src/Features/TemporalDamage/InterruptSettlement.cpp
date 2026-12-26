#include "Features/TemporalDamage/InterruptSettlement.h"

#include "Config/DamageConfig.h"
#include "Core/Log.h"
#include "Core/TechnoUtils.h"
#include "Features/TemporalDamage/TargetElimination.h"
#include "Features/TemporalDamage/TemporalState.h"

#include <CellClass.h>
#include <CellSpread.h>
#include <HouseClass.h>
#include <MapClass.h>
#include <TechnoClass.h>
#include <TemporalClass.h>
#include <WarheadTypeClass.h>
#include <WeaponTypeClass.h>

#include <set>
#include <vector>

namespace TemporalExt::Features::TemporalDamage
{
	namespace
	{
		// 以任意坐标为圆心收集 TechnoClass（中断伤害范围化用）。
		void CollectTargetsAround(CoordStruct center, float spread,
			TechnoClass* pOwner, std::vector<TechnoClass*>& out)
		{
			if (spread <= 0.0f)
				return;

			CellClass* pCenterCell = MapClass::Instance.GetCellAt(center);
			if (!pCenterCell)
				return;
			const CellStruct centerCell = pCenterCell->MapCoords;
			const int radius = spread > 6.0f ? 6 : static_cast<int>(spread);
			if (radius <= 0)
				return;

			std::set<TechnoClass*> seen;
			for (TechnoClass* pTechno : TechnoClass::Array)
			{
				if (!pTechno || pTechno == pOwner || !pTechno->IsAlive || pTechno->InLimbo)
					continue;

				const CellStruct cell = MapClass::Instance.GetCellAt(pTechno->GetCoords())->MapCoords;
				const int dx = cell.X - centerCell.X;
				const int dy = cell.Y - centerCell.Y;
				if (CellSpread::GetDistance(dx, dy) > static_cast<size_t>(radius))
					continue;

				if (seen.insert(pTechno).second)
					out.push_back(pTechno);
			}
		}

		void SettleInterruptDamage(TemporalClass* pThis)
		{
			if (!pThis || !pThis->Target || pThis->WarpRemaining <= 0)
				return;

			TechnoClass* pTarget = pThis->Target;
			TechnoClass* pOwner = pThis->Owner;

			// 目标可能已被同帧的其它结算打死并 UnInit，先确认它还在世界数组里再解引用。
			if (!Techno::IsAliveInArray(pTarget) || !pTarget->IsAlive || pTarget->InLimbo)
				return;

			// 弹头/武器来自触发时缓存（见 TemporalState.h），不回查 Owner->GetWeapon(0)。
			WeaponTypeClass* pWeapon = State::FindWeapon(pThis);
			WarheadTypeClass* pWH = State::FindWarhead(pThis);
			(void)pWeapon;
			if (!pWH)
				return;

			const Config::TemporalDamageConfig& cfg = Config::GetTemporalDamageConfig(pWH);
			if (!cfg.enabled)
				return;

			int damage = 0;
			int progress = 0;
			if (cfg.onInterrupt == 1)
			{
				// 模式 1：固定伤害，直接打 InterruptDamage
				damage = cfg.interruptDamage > 0 ? cfg.interruptDamage : 0;
			}
			else
			{
				// 引擎实际每帧扣的量（叠加时是链上 ΣDamage 的结果，已反映在 WarpRemaining 的下降速度里）。
				// 已经历的帧数按“链上所有 Temporal 的 Damage 之和”来算，和引擎 GetWarpPerStep 一致。
				int chainDamage = 0;
				for (TemporalClass* pCur = pThis; pCur; pCur = pCur->PrevTemporal)
				{
					WeaponTypeClass* pCurWeapon = State::FindWeapon(pCur);
					if (pCurWeapon && pCurWeapon->Damage > 0)
						chainDamage += pCurWeapon->Damage;
					else if (pCur->WarpPerStep > 0)
						chainDamage += pCur->WarpPerStep;
				}
				if (chainDamage <= 0)
					chainDamage = pThis->WarpPerStep > 0 ? pThis->WarpPerStep : 1;
				const int step = chainDamage;
				// InterruptDamage 不给（<0）就用引擎的 step
				const int unitDamage = cfg.interruptDamage >= 0 ? cfg.interruptDamage : step;
				const int maxHP = pTarget->GetTechnoType()->Strength;
				Log::Line("[interrupt-dbg] step=%d unitDamage=%d maxHP=%d warpStep=%d weaponDmg=%d",
					step, unitDamage, maxHP, pThis->WarpPerStep, -1);
				if (step > 0 && unitDamage > 0)
				{
					const int total = 10 * maxHP;
					const int erased = total - pThis->WarpRemaining;   // 已抹掉的进度
					if (erased > 0)
					{
						// 已抹消帧数 = erased / step（叠加抹得快，帧数自然多），
						// 伤害 = 帧数 × 每帧伤害 / 10，满进度且 unitDamage=step 时正好 = maxHP
						const int frames = erased / step;
						damage = static_cast<int>(static_cast<long long>(frames) * unitDamage / 10);
						progress = static_cast<int>(static_cast<long long>(erased) * 100 / total);
					}
				}
			}

			if (damage <= 0)
				return;

			// 还有别的 Temporal 在抹这个目标：不立刻打出，只挂起最高值
			const bool stillWarping = (pThis->NextTemporal != nullptr) || (pThis->PrevTemporal != nullptr);
			if (stillWarping)
			{
				int& pending = State::PendingInterruptDamage(pTarget);
				if (damage > pending) pending = damage;
				Log::Line("[interrupt-defer] t=%p dmg=%d pending=%d progress=%d%%", pTarget, damage, pending, progress);
				return;
			}

			// 最后一个：把挂起的最高值和本次取最大
			int& lastFrame = State::LastInterruptFrame(pTarget);
			const int frame = Unsorted::CurrentFrame;
			if (lastFrame == frame)
				return;
			lastFrame = frame;

			int& pending = State::PendingInterruptDamage(pTarget);
			if (pending > damage) damage = pending;
			pending = 0;

			HouseClass* pHouse = (pOwner && pOwner->Owner) ? pOwner->Owner : nullptr;
			const int before = damage;

			// 中断伤害范围化：以被抹消目标为圆心，范围内每个目标都吃同样的伤害
			std::vector<TechnoClass*> extraVictims;
			if (cfg.interruptSpread > 0.0f)
				CollectTargetsAround(pTarget->GetCoords(), cfg.interruptSpread, pOwner, extraVictims);

			auto applyTo = [&](TechnoClass* pVictim)
			{
				if (!Techno::IsAliveInArray(pVictim) || !pVictim->IsAlive || pVictim->InLimbo)
					return;
				int dmg = damage;
				if (dmg >= pVictim->Health)
					KillTargetWithAnim(pVictim, pWH, pOwner, dmg);
				else
					pVictim->ReceiveDamage(&dmg, 0, pWH, pOwner, true, false, pHouse);
			};

			applyTo(pTarget);
			Log::Line("[interrupt] t=%p wh=%s before=%d remain=%d progress=%d%% victims=%d",
				pTarget, pWH->ID, before, pThis->WarpRemaining, progress,
				static_cast<int>(extraVictims.size()) + 1);

			for (TechnoClass* pExtra : extraVictims)
			{
				if (pExtra == pTarget) continue;
				applyTo(pExtra);
				Log::Line("[interrupt-splash] t=%p wh=%s dmg=%d", pExtra, pWH->ID, damage);
			}
		}
	}

	void OnTemporalUpdateBuildingUnlink(const TemporalClass* pThis)
	{
		if (!pThis || !pThis->Target || !Techno::IsAliveInArray(pThis->Target)
			|| pThis->Target->WhatAmI() != AbstractType::Building
			|| !pThis->Target->IsAlive || pThis->Target->InLimbo)
			return;

		int one = 1;
		HouseClass* pHouse = (pThis->Owner && pThis->Owner->Owner) ? pThis->Owner->Owner : nullptr;
		WarheadTypeClass* pWH = State::FindWarhead(pThis);

		pThis->Target->ReceiveDamage(&one, 0, pWH, pThis->Owner, true, false, pHouse);
		Log::Line("[building-unlink] t=%p alive=%d", pThis->Target, pThis->Target->IsAlive ? 1 : 0);
	}

	void OnTemporalInterrupt(TemporalClass* pThis)
	{
		SettleInterruptDamage(pThis);
	}
}
