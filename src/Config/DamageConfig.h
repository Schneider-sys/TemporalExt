#pragma once

#include <string>

class CCINIClass;
class WarheadTypeClass;

namespace TemporalExt::Config
{
	// [TemporalDamage] 每个弹头一份配置：段名 = 弹头 ID（WarheadTypeClass::ID），
	// 键名统一带 TemporalDamage. 前缀。全部在 WarheadTypeClass::LoadFromINI 里读入。
	struct TemporalDamageConfig
	{
		bool        enabled = false;          // TemporalDamage.Enabled
		int         impact = 0;               // TemporalDamage.OnImpact
		int         onInterrupt = 2;          // TemporalDamage.OnInterrupt: 1=固定 2=Temporal 式
		int         interruptDamage = -1;     // TemporalDamage.InterruptDamage, -1=武器 Damage
		float       impactSpread = 0.0f;      // TemporalDamage.OnImpactCellSpread, 0=用弹头 CellSpread
		float       interruptSpread = 0.0f;   // TemporalDamage.InterruptCellSpread, 0=只打主目标
		std::string deathAnim;                // TemporalDamage.DeathAnim, 空=用 RulesClass::WarpAway
	};

	// 读取单个弹头的配置并写入内部表（覆盖旧值，供规则重载时刷新）。
	// pINI 为空时写入一份默认（禁用）配置，不触碰任何磁盘文件。
	void LoadTemporalDamageConfig(WarheadTypeClass* pWH, CCINIClass* pINI);

	// 取配置。从未在 LoadFromINI 阶段见过的弹头返回内置默认值（enabled=false）。
	const TemporalDamageConfig& GetTemporalDamageConfig(const WarheadTypeClass* pWH);
}
