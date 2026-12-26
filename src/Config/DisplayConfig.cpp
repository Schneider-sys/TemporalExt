#include "Config/DisplayConfig.h"

#include "Core/IniReader.h"
#include "Core/Log.h"

#include <string>

namespace TemporalExt::Config
{
	namespace
	{
		constexpr const char* kDisplaySection = "TemporalTime";

		TemporalDisplayConfig g_displayConfig;

		int ParseHorizontal(const std::string& s)
		{
			if (s == "Left")   return 0;
			if (s == "Center") return 1;
			if (s == "Right")  return 2;
			return -1;
		}

		int ParseVertical(const std::string& s)
		{
			if (s == "Top")    return 0;
			if (s == "Center") return 1;
			if (s == "Bottom") return 2;
			return -1;
		}

		int ParseAlign(const std::string& s)
		{
			if (s == "Left")   return 0;
			if (s == "Center") return 1;
			if (s == "Right")  return 2;
			return -1;
		}
	}

	void LoadTemporalDisplayConfig(CCINIClass* pINI)
	{
		TemporalDisplayConfig cfg;

		if (!pINI)
		{
			g_displayConfig = cfg;
			return;
		}

		const Ini::Reader ini(pINI);

		// 不再依赖 InfoType：本 DLL 无法真正调用 Phobos 的 DigitalDisplayTypeClass，
		// 段存在即启用；想显式关闭可写 Enabled=no。
		//
		// 段不存在时保持上一次的结果（首次即默认的禁用状态）：这个钩子挂在
		// WarheadTypeClass::LoadFromINI 上，如果某个非 rules 的 pINI 也触发它，
		// 不能让一份没有 [TemporalTime] 的 INI 把已经读到的显示配置清掉。
		if (!ini.SectionExists(kDisplaySection))
			return;
		if (!ini.ReadBool(kDisplaySection, "Enabled", true))
		{
			g_displayConfig = cfg;
			return;
		}

		cfg.enabled = true;
		cfg.percentage = ini.ReadBool(kDisplaySection, "Percentage", cfg.percentage);

		std::string text;
		if (ini.ReadString(kDisplaySection, "Align", text))
		{
			const int a = ParseAlign(text);
			if (a >= 0) cfg.align = a;
		}

		if (ini.ReadString(kDisplaySection, "Anchor", text))
		{
			const size_t comma = text.find(',');
			if (comma != std::string::npos)
			{
				const int h = ParseHorizontal(text.substr(0, comma));
				const int v = ParseVertical(text.substr(comma + 1));
				if (h >= 0) cfg.anchorH = h;
				if (v >= 0) cfg.anchorV = v;
			}
			else
			{
				const int v = ParseVertical(text);
				if (v >= 0) cfg.anchorV = v;
			}
		}

		ini.ReadPoint2D(kDisplaySection, "Offset", cfg.offsetX, cfg.offsetY);

		ini.ReadColor(kDisplaySection, "Text.Color", cfg.baseColor);
		if (ini.ReadColor(kDisplaySection, "Text.Color.Yellow", cfg.yellowColor))
			cfg.hasYellow = true;
		if (ini.ReadColor(kDisplaySection, "Text.Color.Red", cfg.redColor))
			cfg.hasRed = true;

		ini.ReadDouble(kDisplaySection, "Text.Color.ConditionYellow", cfg.condYellow);
		ini.ReadDouble(kDisplaySection, "Text.Color.ConditionRed", cfg.condRed);

		g_displayConfig = cfg;

		Log::Line("[config] TemporalTime enabled=1 percentage=%d align=%d anchor=(%d,%d) offset=(%d,%d) yellow=%d red=%d",
			cfg.percentage ? 1 : 0, cfg.align, cfg.anchorH, cfg.anchorV,
			cfg.offsetX, cfg.offsetY, cfg.hasYellow ? 1 : 0, cfg.hasRed ? 1 : 0);
	}

	const TemporalDisplayConfig& GetTemporalDisplayConfig()
	{
		return g_displayConfig;
	}
}
