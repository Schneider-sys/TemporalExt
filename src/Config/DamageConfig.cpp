#include "Config/DamageConfig.h"

#include "Core/IniReader.h"
#include "Core/Log.h"

#include <WarheadTypeClass.h>

#include <map>
#include <utility>

namespace TemporalExt::Config
{
	namespace
	{
		std::map<const WarheadTypeClass*, TemporalDamageConfig> g_warheadConfigs;

		bool ParseBoolText(const std::string& text, bool defaultValue)
		{
			if (text == "yes" || text == "YES" || text == "true" || text == "1")
				return true;
			if (text == "no" || text == "NO" || text == "false" || text == "0")
				return false;
			return defaultValue;
		}

		TemporalDamageConfig ParseTemporalDamageConfig(const char* pSection, const Ini::Reader& ini)
		{
			TemporalDamageConfig cfg;

			// 文档与示例一直写 TemporalDamage.Enabled；旧版源码里曾误写成 Temporal.Damage。
			// 这里以 TemporalDamage.Enabled 为准，键不存在时再兼容旧的 Temporal.Damage。
			std::string enabledText;
			if (ini.ReadString(pSection, "TemporalDamage.Enabled", enabledText))
				cfg.enabled = ParseBoolText(enabledText, cfg.enabled);
			else if (ini.ReadString(pSection, "Temporal.Damage", enabledText))
				cfg.enabled = ParseBoolText(enabledText, cfg.enabled);
			cfg.impact = ini.ReadInt(pSection, "TemporalDamage.OnImpact", cfg.impact);
			cfg.onInterrupt = ini.ReadInt(pSection, "TemporalDamage.OnInterrupt", cfg.onInterrupt);
			cfg.interruptDamage = ini.ReadInt(pSection, "TemporalDamage.InterruptDamage", cfg.interruptDamage);
			cfg.impactSpread = ini.ReadFloat(pSection, "TemporalDamage.OnImpactCellSpread", cfg.impactSpread);
			cfg.interruptSpread = ini.ReadFloat(pSection, "TemporalDamage.InterruptCellSpread", cfg.interruptSpread);
			ini.ReadString(pSection, "TemporalDamage.DeathAnim", cfg.deathAnim);

			return cfg;
		}
	}

	void LoadTemporalDamageConfig(WarheadTypeClass* pWH, CCINIClass* pINI)
	{
		if (!pWH)
			return;

		TemporalDamageConfig cfg;
		if (pINI)
		{
			const Ini::Reader ini(pINI);
			cfg = ParseTemporalDamageConfig(pWH->ID, ini);
		}

		g_warheadConfigs[pWH] = std::move(cfg);

		if (cfg.enabled)
		{
			Log::Line("[config] warhead=%s enabled=1 impact=%d onInterrupt=%d interruptDamage=%d impactSpread=%.3f interruptSpread=%.3f deathAnim=%s",
				pWH->ID, cfg.impact, cfg.onInterrupt, cfg.interruptDamage,
				static_cast<double>(cfg.impactSpread), static_cast<double>(cfg.interruptSpread),
				cfg.deathAnim.empty() ? "(default)" : cfg.deathAnim.c_str());
		}
	}

	const TemporalDamageConfig& GetTemporalDamageConfig(const WarheadTypeClass* pWH)
	{
		static const TemporalDamageConfig kDefault;

		if (!pWH)
			return kDefault;

		const auto it = g_warheadConfigs.find(pWH);
		if (it == g_warheadConfigs.end())
			return kDefault;

		return it->second;
	}
}
