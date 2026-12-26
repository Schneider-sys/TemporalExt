#include "Features/TemporalDamage/ImpactSettlement.h"

#include "Config/DamageConfig.h"
#include "Core/Log.h"
#include "Core/TechnoUtils.h"
#include "Features/TemporalDamage/TargetElimination.h"
#include "Features/TemporalDamage/TemporalState.h"

#include <FootClass.h>
#include <BulletClass.h>
#include <CellClass.h>
#include <CellSpread.h>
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
		// 命中伤害的目标收集：以弹着点所在格为圆心，按 CellSpread 的菱形距离判定。
		void CollectImpactTargets(BulletClass* pBullet, TechnoClass* pOwner,
			float spread, std::vector<TechnoClass*>& out)
		{
			if (spread <= 0.0f)
			{
				if (TechnoClass* pDirect = abstract_cast<TechnoClass*>(pBullet->Target))
				{
					// 建筑可以吃 OnImpact，但不进入 Temporal 抹消状态。
					if (pDirect->IsAlive && !pDirect->InLimbo)
						out.push_back(pDirect);
				}
				return;
			}

			const CoordStruct center = pBullet->GetCoords();
			const CellStruct centerCell = MapClass::Instance.GetCellAt(center)->MapCoords;
			const int radius = spread > 6.0f ? 6 : static_cast<int>(spread);

			std::set<TechnoClass*> seen;
			for (TechnoClass* pTechno : TechnoClass::Array)
			{
				if (!pTechno || pTechno == pOwner || !pTechno->IsAlive || pTechno->InLimbo)
					continue;

				const CellStruct cell = MapClass::Instance.GetCellAt(pTechno->GetCoords())->MapCoords;
				const int dx = cell.X - centerCell.X;
				const int dy = cell.Y - centerCell.Y;
				if (radius <= 0 || CellSpread::GetDistance(dx, dy) > static_cast<size_t>(radius))
					continue;

				if (seen.insert(pTechno).second)
					out.push_back(pTechno);
			}
		}
	}

	bool OnTemporalDetonate(BulletClass* pBullet, TechnoClass* pOwner, TechnoClass* pFireTarget,
		TechnoClass*& replacement)
	{
		if (!pBullet || !pOwner)
			return false;

		TechnoClass* pTarget = abstract_cast<TechnoClass*>(pBullet->Target);
		WarheadTypeClass* pWH = pBullet->WH;

		// 1) 先结算伤害（普通弹头逻辑：Verses / CellSpread / 友伤都走引擎）
		if (pWH)
		{
			const Config::TemporalDamageConfig& cfg = Config::GetTemporalDamageConfig(pWH);
			if (cfg.enabled && cfg.impact > 0)
			{
				std::vector<TechnoClass*> victims;
				const float impactSpread = (cfg.impactSpread > 0.0f) ? cfg.impactSpread : pWH->CellSpread;
				CollectImpactTargets(pBullet, pOwner, impactSpread, victims);

				for (TechnoClass* pVictim : victims)
				{
					int damage = cfg.impact;
					if (damage >= pVictim->Health)
						KillTargetWithAnim(pVictim, pWH, pOwner, damage);
					else
						pVictim->ReceiveDamage(&damage, 0, pWH, pOwner, false, false, pOwner->Owner);
				}

				Log::Line("[impact] wh=%s owner=%p target=%p damage=%d victims=%d",
					pWH->ID, pOwner, pTarget, cfg.impact, static_cast<int>(victims.size()));
			}
		}

		// 2) 触发上下文：必须在原版 Fire 之前记录（此时 pOwner / pBullet 仍有效）。
		TemporalClass* pTemporal = pOwner->TemporalImUsing;
		if (!pTemporal)
			return false;

		const bool fireAlive = pFireTarget && Techno::IsAliveInArray(pFireTarget)
			&& pFireTarget->IsAlive && !pFireTarget->InLimbo;

		if (fireAlive)
		{
			State::RecordTrigger(pTemporal, pWH, pBullet->WeaponType);
			return false;
		}

		// 原版这里会调用 Fire(EDI)，而 EDI 已经被本次 OnImpact 打死（或已不在世界）：
		// 直接让它进 LetGo/链接会触碰悬空对象。优先退回旧的 pTarget（若仍存活），否则传 null。
		const bool targetAlive = pTarget && Techno::IsAliveInArray(pTarget)
			&& pTarget->IsAlive && !pTarget->InLimbo;

		Log::Line("[detonate-guard] owner=%p temporal=%p fireTarget=%p(fireAlive=0) target=%p(targetAlive=%d)",
			pOwner, pTemporal, pFireTarget, pTarget, targetAlive ? 1 : 0);

		if (targetAlive)
		{
			State::RecordTrigger(pTemporal, pWH, pBullet->WeaponType);
			replacement = pTarget;
			return true;
		}

		// Temporal 自己记着的目标若已经不在世界（本次 OnImpact 打死后被 UnInit），先摘掉，
		// 免得随后 Fire(null) 走进 LetGo 时对已释放对象做 Detach。
		if (pTemporal->Target && !Techno::IsAliveInArray(pTemporal->Target))
			pTemporal->Target = nullptr;

		replacement = nullptr;
		return true;
	}
}
