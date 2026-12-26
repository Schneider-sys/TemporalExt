#include "Features/TemporalDisplay/TemporalDisplay.h"

#include "Config/DisplayConfig.h"
#include "Core/TechnoUtils.h"

#include <BitFont.h>
#include <Surface.h>
#include <TacticalClass.h>
#include <TechnoClass.h>
#include <TemporalClass.h>

#include <set>

namespace TemporalExt::Features::TemporalDisplay
{
	namespace
	{
		const ColorStruct& PickDisplayColor(const Config::TemporalDisplayConfig& cfg, double ratio)
		{
			if (cfg.hasRed && ratio <= cfg.condRed)
				return cfg.redColor;
			if (cfg.hasYellow && ratio <= cfg.condYellow)
				return cfg.yellowColor;
			return cfg.baseColor;
		}

		COLORREF ToColorRef(const ColorStruct& c)
		{
			return static_cast<COLORREF>(c.R) | (static_cast<COLORREF>(c.G) << 8) | (static_cast<COLORREF>(c.B) << 16);
		}

		// 照抄 Phobos TechnoExt::GetScreenLocation + GetFootSelectBracketPosition + Anchor::OffsetPosition
		Point2D GetTemporalDisplayAnchor(const Config::TemporalDisplayConfig& cfg, TechnoClass* pTechno)
		{
			Point2D position = TacticalClass::Instance->CoordsToClient(pTechno->GetCoords()).first;

			const bool isInfantry = pTechno->WhatAmI() == AbstractType::Infantry;
			const int length = isInfantry ? 8 : 17;

			RectangleStruct bracketRect =
			{
				position.X - length + (length == 8) + 1,
				position.Y - 28 + (length == 8),
				length * 2,
				length * 3
			};

			Point2D result { bracketRect.X, bracketRect.Y };
			result.X += static_cast<int>(bracketRect.Width  * (cfg.anchorH / 2.0));
			result.Y += static_cast<int>(bracketRect.Height * (cfg.anchorV / 2.0));
			result += Point2D { cfg.offsetX, cfg.offsetY };
			return result;
		}
	}

	void DrawTemporalReadout()
	{
		const Config::TemporalDisplayConfig& cfg = Config::GetTemporalDisplayConfig();

		if (!cfg.enabled)
			return;
		if (TemporalClass::Array.Count <= 0 || !TacticalClass::Instance || !DSurface::Composite)
			return;

		std::set<TechnoClass*> drawn;

		for (TemporalClass* pTemp : TemporalClass::Array)
		{
			if (!pTemp || !pTemp->Target || !pTemp->Owner)
				continue;

			TechnoClass* pTarget = pTemp->Target;
			if (!Techno::IsAliveInArray(pTarget) || !pTarget->IsAlive || pTarget->InLimbo)
				continue;

			TemporalClass* pMain = pTarget->TemporalTargetingMe;
			if (!pMain || !pMain->Target)
				continue;

			if (!drawn.insert(pTarget).second)
				continue;

			const int maxHP = pTarget->GetTechnoType()->Strength;
			if (maxHP <= 0)
				continue;

			const int total = 10 * maxHP;
			const int erased = total - pMain->WarpRemaining;
			if (erased <= 0)
				continue;

			int percent = static_cast<int>(static_cast<long long>(erased) * 100 / total);
			if (percent < 0) percent = 0;
			if (percent > 100) percent = 100;

			const double ratio = static_cast<double>(percent) / 100.0;
			const COLORREF color = ToColorRef(PickDisplayColor(cfg, ratio));

			Point2D anchor = GetTemporalDisplayAnchor(cfg, pTarget);

			wchar_t text[16];
			if (cfg.percentage)
				swprintf_s(text, L"%d%%", percent);
			else
				swprintf_s(text, L"%d/%d", erased, total);

			int width = 0, height = 0;
			BitFont::Instance->GetTextDimension(text, &width, &height, 120);

			Point2D location = anchor;
			if (cfg.align == 1)
				location.X -= width / 2;
			else if (cfg.align == 2)
				location.X -= width;

			RectangleStruct rect = { 0, 0, 0, 0 };
			DSurface::Composite->GetRect(&rect);
			rect.Height -= 32;

			TextPrintType printType = TextPrintType::FullShadow;
			if (cfg.align == 1)
				printType = static_cast<TextPrintType>(printType | TextPrintType::Center);
			else if (cfg.align == 2)
				printType = static_cast<TextPrintType>(printType | TextPrintType::Right);

			DSurface::Composite->DrawText(text, &rect, &location, color, 0, printType);
		}
	}
}
