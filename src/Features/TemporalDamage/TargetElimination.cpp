#include "Features/TemporalDamage/TargetElimination.h"

#include "Config/DamageConfig.h"
#include "Core/Log.h"

#include <AnimClass.h>
#include <AnimTypeClass.h>
#include <HouseClass.h>
#include <RulesClass.h>
#include <TechnoClass.h>
#include <WarheadTypeClass.h>

#include <string>

namespace TemporalExt::Features::TemporalDamage
{
	void KillTargetWithAnim(TechnoClass* pTarget, WarheadTypeClass* pWH, TechnoClass* pOwner, int damage)
	{
		if (!pTarget)
			return;

		const int hp = pTarget->Health;

		// DeathAnim 在 WarheadTypeClass::LoadFromINI 阶段已读入；空 = 用 WarpAway。
		const Config::TemporalDamageConfig& cfg = Config::GetTemporalDamageConfig(pWH);
		std::string animId = cfg.deathAnim;

		AnimTypeClass* pAnimType = nullptr;
		if (!animId.empty())
		{
			pAnimType = AnimTypeClass::FindOrAllocate(animId.c_str());
		}
		else if (RulesClass* pRules = RulesClass::Instance)
		{
			pAnimType = pRules->WarpAway;
			if (pAnimType) animId = pAnimType->ID;
		}

		const CoordStruct where = pTarget->GetCoords();
		AnimClass* pAnim = pAnimType ? GameCreate<AnimClass>(pAnimType, where) : nullptr;
		if (pAnim)
			pAnim->Owner = pTarget->Owner;

		Log::Line("[kill] t=%p wh=%s anim=%s type=%p inst=%p at=(%d,%d,%d) damage=%d hp=%d",
			pTarget, pWH ? pWH->ID : "(none)", animId.c_str(), pAnimType, pAnim,
			where.X, where.Y, where.Z, damage, hp);

		// 建筑：和单位一样走 Temporal 那套收尾（跳过引擎的死亡动画与死亡武器），
		// 只是先打 1 点把光棱网络摘干净——Ares 在 BuildingClass::ReceiveDamage(0x4424EF)
		// 挂了 PrismForwarding.RemoveFromNetwork()，不摘就 Limbo+UnInit 会在网络里
		// 留下悬空 Sender 指针。1 点不会致死（建筑 HP 远大于 1），所以不会播死亡动画。
		if (pTarget->WhatAmI() == AbstractType::Building)
		{
			if (!pTarget->IsAlive || pTarget->InLimbo)
			{
				Log::Line("[kill-building-skip] t=%p alive=%d limbo=%d",
					pTarget, pTarget->IsAlive ? 1 : 0, pTarget->InLimbo ? 1 : 0);
				return;
			}

			if (pTarget->Health > 1)
			{
				int one = 1;
				HouseClass* pHouse = (pOwner && pOwner->Owner) ? pOwner->Owner : nullptr;
				pTarget->ReceiveDamage(&one, 0, pWH, pOwner, true, false, pHouse);
				Log::Line("[kill-building-unlink] t=%p hp=%d alive=%d",
					pTarget, pTarget->Health, pTarget->IsAlive ? 1 : 0);
			}

			if (!pTarget->IsAlive || pTarget->InLimbo)
				return;

			if (pOwner)
			{
				pTarget->RegisterDestruction(pOwner);
				if (pOwner->Owner)
					pTarget->RegisterKill(pOwner->Owner);
			}

			pTarget->Limbo();
			pTarget->UnInit();
			Log::Line("[kill-building] t=%p temporal-style done", pTarget);
			return;
		}

		if (pOwner)
		{
			pTarget->RegisterDestruction(pOwner);
			if (pOwner->Owner)
				pTarget->RegisterKill(pOwner->Owner);
		}

		pTarget->Limbo();
		pTarget->UnInit();
	}
}
