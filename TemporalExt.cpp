// TemporalExt.dll —— 只做一件事：让 Temporal 弹头在命中时先结算一次普通伤害。
//
// 原版 Temporal 分支（BulletClass::Detonate 的 0x469423 分支）会直接
// owner->TemporalImUsing->Fire(target) 然后 jmp 0x469AA4，绕过全部普通伤害与
// CellSpread 结算，所以 Temporal 弹头打出去只有“抹消”，一点血都不掉。
//
// 本扩展在 0x4694B4 重新实现这一段：先按弹头自己的 Verses/CellSpread 结算一次
// 伤害，再照原版调用 Fire。是否结算由弹头的 Temporal.Damage 语句控制。

#include <Windows.h>
#include <Syringe.h>
#include <Helpers/Macro.h>
#include <TechnoClass.h>
#include <TechnoTypeClass.h>
#include <BulletClass.h>
#include <WarheadTypeClass.h>
#include <WeaponTypeClass.h>
#include <MapClass.h>
#include <HouseClass.h>
#include <TemporalClass.h>
#include <AnimClass.h>
#include <AnimTypeClass.h>
#include <RulesClass.h>
#include <CellSpread.h>
#include <CellClass.h>
#include <Surface.h>
#include <TacticalClass.h>
#include <BitFont.h>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include <set>

static bool IsTechnoAlive(TechnoClass* pTechno);

// ---------------------------------------------------------------------------
// 日志
// ---------------------------------------------------------------------------
static FILE* g_pLog = nullptr;

static void OpenLog()
{
	if (g_pLog)
		return;

	char path[MAX_PATH] = { 0 };
	GetModuleFileNameA(nullptr, path, MAX_PATH);
	std::string file(path);
	const size_t slash = file.find_last_of("\\/");
	if (slash != std::string::npos)
		file.erase(slash + 1);
	file += "TemporalExt.log";

	if (fopen_s(&g_pLog, file.c_str(), "a") != 0)
		g_pLog = nullptr;
}

static void LogLine(const char* fmt, ...)
{
	if (!g_pLog)
		OpenLog();
	if (!g_pLog)
		return;

	SYSTEMTIME st;
	GetLocalTime(&st);
	fprintf(g_pLog, "[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);

	va_list args;
	va_start(args, fmt);
	vfprintf(g_pLog, fmt, args);
	va_end(args);
	fputc('\n', g_pLog);
	fflush(g_pLog);
}

// ---------------------------------------------------------------------------
// INI
// ---------------------------------------------------------------------------
static std::vector<std::string> g_iniFiles;

static bool ReadString(const char* pSection, const char* pKey, std::string& out)
{
	char buffer[512];
	for (const std::string& file : g_iniFiles)
	{
		GetPrivateProfileStringA(pSection, pKey, "", buffer, sizeof(buffer), file.c_str());
		if (buffer[0])
		{
			out = buffer;
			return true;
		}
	}
	return false;
}

static bool SectionExists(const char* pSection)
{
	char buffer[8] = {};
	for (const std::string& file : g_iniFiles)
	{
		if (GetPrivateProfileSectionA(pSection, buffer, sizeof(buffer), file.c_str()) > 0)
			return true;
	}
	return false;
}

static bool ReadBool(const char* pSection, const char* pKey, bool defaultValue)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return defaultValue;
	if (text == "yes" || text == "YES" || text == "true" || text == "1")
		return true;
	if (text == "no" || text == "NO" || text == "false" || text == "0")
		return false;
	return defaultValue;
}

static int ReadInt(const char* pSection, const char* pKey, int defaultValue)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return defaultValue;
	return atoi(text.c_str());
}

static float ReadFloat(const char* pSection, const char* pKey, float defaultValue)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return defaultValue;
	return static_cast<float>(atof(text.c_str()));
}

static int ReadTristate(const char* pSection, const char* pKey)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return -1;
	if (text == "yes" || text == "YES" || text == "true" || text == "1")
		return 1;
	if (text == "no" || text == "NO" || text == "false" || text == "0")
		return 0;
	return -1;
}

static void CollectIniFiles();

bool __stdcall DllMain(HANDLE hInstance, DWORD dwReason, LPVOID)
{
	if (dwReason == DLL_PROCESS_ATTACH)
	{
		DisableThreadLibraryCalls(static_cast<HMODULE>(hInstance));
		CollectIniFiles();
		LogLine("[init] TemporalExt loaded, rules files=%d", static_cast<int>(g_iniFiles.size()));
	}
	return true;
}

static void CollectIniFiles()
{
	if (!g_iniFiles.empty())
		return;

	char path[MAX_PATH] = { 0 };
	GetModuleFileNameA(nullptr, path, MAX_PATH);
	std::string base(path);
	const size_t slash = base.find_last_of("\\/");
	if (slash != std::string::npos)
		base.erase(slash + 1);

	const char* names[] = { "rulesmd.ini", "ra2md.ini", "rules.ini", "ra2.ini" };
	for (const char* name : names)
	{
		std::string full = base + name;
		if (GetFileAttributesA(full.c_str()) != INVALID_FILE_ATTRIBUTES)
			g_iniFiles.push_back(full);
	}

	WIN32_FIND_DATAA fd;
	HANDLE hFind = FindFirstFileA((base + "rules*.ini").c_str(), &fd);
	if (hFind != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			{
				std::string full = base + fd.cFileName;
				bool known = false;
				for (const std::string& existing : g_iniFiles)
				{
					if (_stricmp(existing.c_str(), full.c_str()) == 0)
					{
						known = true;
						break;
					}
				}
				if (!known)
					g_iniFiles.push_back(full);
			}
		} while (FindNextFileA(hFind, &fd));
		FindClose(hFind);
	}

	// Ares 的 [$Include] 与 [#include] 段：每行是 key=文件名；被引入的文件本身也可能再 include
	static const char* kIncludeSections[] = { "$Include", "#include" };
	char sectionBuffer[16384];
	for (size_t i = 0; i < g_iniFiles.size(); ++i)
	{
		const std::string mainFile = g_iniFiles[i];
		for (const char* section : kIncludeSections)
		{
			const DWORD length = GetPrivateProfileSectionA(
				section, sectionBuffer, sizeof(sectionBuffer), mainFile.c_str());
			if (length == 0)
				continue;

			for (const char* entry = sectionBuffer; *entry; entry += strlen(entry) + 1)
			{
				const char* eq = strchr(entry, '=');
				const char* value = eq ? eq + 1 : entry;
				if (!value || !*value)
					continue;

				std::string full = base + value;
				bool known = false;
				for (const std::string& existing : g_iniFiles)
				{
					if (_stricmp(existing.c_str(), full.c_str()) == 0)
					{
						known = true;
						break;
					}
				}
				if (known || GetFileAttributesA(full.c_str()) == INVALID_FILE_ATTRIBUTES)
					continue;

				g_iniFiles.push_back(full);
			}
		}
	}

	LogLine("[init] TemporalExt loaded, rules files=%d", static_cast<int>(g_iniFiles.size()));
}

// ---------------------------------------------------------------------------
// 配置缓存
// ---------------------------------------------------------------------------
struct Cfg
{
	bool enabled = false;      // Temporal.Damage
	int  impact = 0;           // TemporalDamage.OnImpact
	int  onInterrupt = 2;      // TemporalDamage.OnInterrupt: 1=固定 2=Temporal式
	int  interruptDamage = -1; // TemporalDamage.InterruptDamage, -1=武器 Damage
	float impactSpread = -1.0f;    // TemporalDamage.OnImpactCellSpread, -1=用弹头 CellSpread
	float interruptSpread = 0.0f;  // TemporalDamage.InterruptCellSpread, 0=只打主目标
};

static std::map<WarheadTypeClass*, Cfg> g_cfg;
// TemporalClass -> 触发它的弹头。半透明同步时不再回查 Owner->GetWeapon(0)
// （Owner 可能已销毁，且 GetWeapon 被 Phobos 的 trampoline 接管，重复调用不安全）
static std::map<TemporalClass*, WarheadTypeClass*> g_temporalWH;
static std::map<TemporalClass*, WeaponTypeClass*>   g_temporalWeapon;
static std::map<TechnoClass*, int>                  g_lastInterruptFrame;
static std::map<TechnoClass*, int>                  g_pendingInterruptDamage;

static Cfg& GetCfg(WarheadTypeClass* pWH)
{
	auto it = g_cfg.find(pWH);
	if (it != g_cfg.end())
		return it->second;

	Cfg& cfg = g_cfg[pWH];
	if (pWH)
	{
		cfg.enabled = ReadBool(pWH->ID, "TemporalDamage.Enabled", false);
		cfg.impact = ReadInt(pWH->ID, "TemporalDamage.OnImpact", 0);
		cfg.onInterrupt = ReadInt(pWH->ID, "TemporalDamage.OnInterrupt", 2);
		cfg.interruptDamage = ReadInt(pWH->ID, "TemporalDamage.InterruptDamage", -1);
		cfg.impactSpread = ReadFloat(pWH->ID, "TemporalDamage.OnImpactCellSpread", -1.0f);
		cfg.interruptSpread = ReadFloat(pWH->ID, "TemporalDamage.InterruptCellSpread", 0.0f);
	}
	return cfg;
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// 仿 Phobos DigitalDisplayType 的 TemporalTime 显示
// 语义与 Phobos 的 TemporalLife 相反：TemporalLife 显示剩余（100→0），
// TemporalTime 显示已抹消进度（0→100）。
// 配置段名固定为 [TemporalTime]，键名与 Phobos 的 DigitalDisplayType 对齐：
//   InfoType=TemporalTime
//   Percentage=yes
//   Align=Center
//   Anchor=Center,Bottom
//   Offset=0,5
//   Text.Color=255,255,255
//   Text.Color.Yellow / Text.Color.Red（可选，按进度分档）
//   Text.Color.ConditionYellow / Text.Color.ConditionRed
// ---------------------------------------------------------------------------
struct TemporalDisplayCfg
{
	bool        enabled      = false;
	bool        percentage   = true;
	int         align        = 1;          // 0=left 1=center 2=right
	int         anchorH      = 1;          // 0=left 1=center 2=right
	int         anchorV      = 2;          // 0=top  1=center 2=bottom
	int         offsetX      = 0;
	int         offsetY      = 0;
	bool        hasYellow    = false;
	bool        hasRed       = false;
	ColorStruct baseColor    = { 255, 255, 255 };
	ColorStruct yellowColor  = { 255, 255, 0 };
	ColorStruct redColor     = { 255, 0, 0 };
	double      condYellow   = 0.5;
	double      condRed      = 0.25;
};

static TemporalDisplayCfg g_displayCfg;
static bool               g_displayCfgLoaded = false;

static bool ReadDouble(const char* pSection, const char* pKey, double& out)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return false;
	return std::sscanf(text.c_str(), "%lf", &out) == 1;
}

static bool ReadColor(const char* pSection, const char* pKey, ColorStruct& out)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return false;
	int r = -1, g = -1, b = -1;
	if (std::sscanf(text.c_str(), "%d,%d,%d", &r, &g, &b) != 3)
		return false;
	if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
		return false;
	out.R = static_cast<BYTE>(r);
	out.G = static_cast<BYTE>(g);
	out.B = static_cast<BYTE>(b);
	return true;
}

static bool ReadPoint2D(const char* pSection, const char* pKey, int& x, int& y)
{
	std::string text;
	if (!ReadString(pSection, pKey, text))
		return false;
	return std::sscanf(text.c_str(), "%d,%d", &x, &y) == 2;
}

static int ParseHorizontal(const std::string& s)
{
	if (s == "Left")   return 0;
	if (s == "Center") return 1;
	if (s == "Right")  return 2;
	return -1;
}

static int ParseVertical(const std::string& s)
{
	if (s == "Top")    return 0;
	if (s == "Center") return 1;
	if (s == "Bottom") return 2;
	return -1;
}

static int ParseAlign(const std::string& s)
{
	if (s == "Left")   return 0;
	if (s == "Center") return 1;
	if (s == "Right")  return 2;
	return -1;
}

static void LoadTemporalDisplayCfg()
{
	g_displayCfgLoaded = true;

	const char* section = "TemporalTime";

	// 不再依赖 InfoType：本 DLL 无法真正调用 Phobos 的 DigitalDisplayTypeClass，
	// 段存在即启用；想显式关闭可写 Enabled=no。
	if (!SectionExists(section))
		return;
	if (!ReadBool(section, "Enabled", true))
		return;

	g_displayCfg.enabled = true;
	g_displayCfg.percentage = ReadBool(section, "Percentage", true);

	std::string text;
	if (ReadString(section, "Align", text))
	{
		const int a = ParseAlign(text);
		if (a >= 0) g_displayCfg.align = a;
	}

	if (ReadString(section, "Anchor", text))
	{
		const size_t comma = text.find(',');
		if (comma != std::string::npos)
		{
			const int h = ParseHorizontal(text.substr(0, comma));
			const int v = ParseVertical(text.substr(comma + 1));
			if (h >= 0) g_displayCfg.anchorH = h;
			if (v >= 0) g_displayCfg.anchorV = v;
		}
		else
		{
			const int v = ParseVertical(text);
			if (v >= 0) g_displayCfg.anchorV = v;
		}
	}

	ReadPoint2D(section, "Offset", g_displayCfg.offsetX, g_displayCfg.offsetY);

	ReadColor(section, "Text.Color", g_displayCfg.baseColor);
	if (ReadColor(section, "Text.Color.Yellow", g_displayCfg.yellowColor))
		g_displayCfg.hasYellow = true;
	if (ReadColor(section, "Text.Color.Red", g_displayCfg.redColor))
		g_displayCfg.hasRed = true;

	ReadDouble(section, "Text.Color.ConditionYellow", g_displayCfg.condYellow);
	ReadDouble(section, "Text.Color.ConditionRed", g_displayCfg.condRed);
}

static const ColorStruct& PickDisplayColor(double ratio)
{
	if (g_displayCfg.hasRed && ratio <= g_displayCfg.condRed)
		return g_displayCfg.redColor;
	if (g_displayCfg.hasYellow && ratio <= g_displayCfg.condYellow)
		return g_displayCfg.yellowColor;
	return g_displayCfg.baseColor;
}

static COLORREF ToColorRef(const ColorStruct& c)
{
	return static_cast<COLORREF>(c.R) | (static_cast<COLORREF>(c.G) << 8) | (static_cast<COLORREF>(c.B) << 16);
}

// 照抄 Phobos TechnoExt::GetScreenLocation + GetFootSelectBracketPosition + Anchor::OffsetPosition
static Point2D GetTemporalDisplayAnchor(TechnoClass* pTechno)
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
	result.X += static_cast<int>(bracketRect.Width  * (g_displayCfg.anchorH / 2.0));
	result.Y += static_cast<int>(bracketRect.Height * (g_displayCfg.anchorV / 2.0));
	result += Point2D { g_displayCfg.offsetX, g_displayCfg.offsetY };
	return result;
}

DEFINE_HOOK(0x6D468A, TacticalClass_Draw_TemporalTime, 5)
{
	if (!g_displayCfgLoaded)
		LoadTemporalDisplayCfg();

	if (!g_displayCfg.enabled)
		return 0;
	if (TemporalClass::Array.Count <= 0 || !TacticalClass::Instance || !DSurface::Composite)
		return 0;

	std::set<TechnoClass*> drawn;

	for (TemporalClass* pTemp : TemporalClass::Array)
	{
		if (!pTemp || !pTemp->Target || !pTemp->Owner)
			continue;

		TechnoClass* pTarget = pTemp->Target;
		if (!IsTechnoAlive(pTarget) || !pTarget->IsAlive || pTarget->InLimbo)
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
		const COLORREF color = ToColorRef(PickDisplayColor(ratio));

		Point2D anchor = GetTemporalDisplayAnchor(pTarget);

		wchar_t text[16];
		if (g_displayCfg.percentage)
			swprintf_s(text, L"%d%%", percent);
		else
			swprintf_s(text, L"%d/%d", erased, total);

		int width = 0, height = 0;
		BitFont::Instance->GetTextDimension(text, &width, &height, 120);

		Point2D location = anchor;
		if (g_displayCfg.align == 1)
			location.X -= width / 2;
		else if (g_displayCfg.align == 2)
			location.X -= width;

		RectangleStruct rect = { 0, 0, 0, 0 };
		DSurface::Composite->GetRect(&rect);
		rect.Height -= 32;

		TextPrintType printType = TextPrintType::FullShadow;
		if (g_displayCfg.align == 1)
			printType = static_cast<TextPrintType>(printType | TextPrintType::Center);
		else if (g_displayCfg.align == 2)
			printType = static_cast<TextPrintType>(printType | TextPrintType::Right);

		DSurface::Composite->DrawText(text, &rect, &location, color, 0, printType);
	}

	return 0;
}

// Hook：Temporal 分支重新实现（伤害 + 原版 Fire）
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// 直接击杀：播 DeathAnim、结算击杀者经验、Limbo + UnInit（跳过引擎默认死亡动画）
// ---------------------------------------------------------------------------
// 判断 TechnoClass 是否还在全局 Array 里。KillTargetWithAnim 里的 UnInit()
// 会真的把对象摘掉，之后外面的 pTarget / victims 指针就全悬空了。
static bool IsTechnoAlive(TechnoClass* pTechno)
{
	if (!pTechno)
		return false;
	for (TechnoClass* pCurrent : TechnoClass::Array)
	{
		if (pCurrent == pTechno)
			return true;
	}
	return false;
}

static void KillTargetWithAnim(TechnoClass* pTarget, WarheadTypeClass* pWH, TechnoClass* pOwner, int damage)
{
	const int hp = pTarget->Health;

	std::string animId;
	AnimTypeClass* pAnimType = nullptr;
	if (ReadString(pWH->ID, "TemporalDamage.DeathAnim", animId))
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

	LogLine("[kill] t=%p wh=%s anim=%s type=%p inst=%p at=(%d,%d,%d) damage=%d hp=%d",
		pTarget, pWH->ID, animId.c_str(), pAnimType, pAnim,
		where.X, where.Y, where.Z, damage, hp);

	// 建筑：和单位一样走 Temporal 那套收尾（跳过引擎的死亡动画与死亡武器），
	// 只是先打 1 点把光棱网络摘干净——Ares 在 BuildingClass::ReceiveDamage(0x4424EF)
	// 挂了 PrismForwarding.RemoveFromNetwork()，不摘就 Limbo+UnInit 会在网络里
	// 留下悬空 Sender 指针。1 点不会致死（建筑 HP 远大于 1），所以不会播死亡动画。
	if (pTarget->WhatAmI() == AbstractType::Building)
	{
		if (!pTarget->IsAlive || pTarget->InLimbo)
		{
			LogLine("[kill-building-skip] t=%p alive=%d limbo=%d",
				pTarget, pTarget->IsAlive ? 1 : 0, pTarget->InLimbo ? 1 : 0);
			return;
		}

		if (pTarget->Health > 1)
		{
			int one = 1;
			HouseClass* pHouse = (pOwner && pOwner->Owner) ? pOwner->Owner : nullptr;
			pTarget->ReceiveDamage(&one, 0, pWH, pOwner, true, false, pHouse);
			LogLine("[kill-building-unlink] t=%p hp=%d alive=%d",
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
		LogLine("[kill-building] t=%p temporal-style done", pTarget);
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

// ---------------------------------------------------------------------------
// 命中伤害的目标收集：以弹着点所在格为圆心，按 CellSpread 的菱形距离判定
// ---------------------------------------------------------------------------
static void CollectImpactTargets(BulletClass* pBullet, TechnoClass* pOwner,
	WarheadTypeClass* pWH, float spread, std::vector<TechnoClass*>& out)
{
	if (spread <= 0.0f)
	{
		if (TechnoClass* pDirect = abstract_cast<TechnoClass*>(pBullet->Target))
		{
			// 建筑可以吃 OnImpact，但不进入 Temporal 抹消状态：
			// 原版抹消建筑会在完成时触发 Ares 的 BuildingClass_ReceiveDamage_PrismForward
			// (0x4424EF) 清理光棱网络，与 UnInit 时序冲突会留下悬空 Sender 指针并跳飞。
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

// 以任意坐标为圆心收集 TechnoClass（中断伤害范围化用）
static void CollectTargetsAround(CoordStruct center, float spread,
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

DEFINE_HOOK(0x4694B4, BulletClass_Detonate_TemporalDamage, 6)
{
	GET(BulletClass*, pBullet, ESI);

	TechnoClass* pOwner = pBullet ? pBullet->Owner : nullptr;
	TechnoClass* pTarget = pBullet ? abstract_cast<TechnoClass*>(pBullet->Target) : nullptr;
	WarheadTypeClass* pWH = pBullet ? pBullet->WH : nullptr;

	// 1) 先结算伤害（普通弹头逻辑：Verses / CellSpread / 友伤都走引擎）
	if (pWH && pOwner)
	{
		const Cfg& cfg = GetCfg(pWH);
		if (cfg.enabled && cfg.impact > 0)
		{
			std::vector<TechnoClass*> victims;
			const float impactSpread = (cfg.impactSpread >= 0.0f) ? cfg.impactSpread : pWH->CellSpread;
			CollectImpactTargets(pBullet, pOwner, pWH, impactSpread, victims);

			for (TechnoClass* pVictim : victims)
			{
				int damage = cfg.impact;
				if (damage >= pVictim->Health)
					KillTargetWithAnim(pVictim, pWH, pOwner, damage);
				else
					pVictim->ReceiveDamage(&damage, 0, pWH, pOwner, false, false, pOwner->Owner);
			}

			LogLine("[impact] wh=%s owner=%p target=%p damage=%d victims=%d",
				pWH->ID, pOwner, pTarget, cfg.impact, static_cast<int>(victims.size()));
		}
	}

	// 2) 照原版继续：owner->TemporalImUsing->Fire(target)
	if (pOwner && pTarget && pOwner->TemporalImUsing)
	{
		// 建筑：开火前先打 1 点伤害。Ares 在 BuildingClass::ReceiveDamage(0x4424EF)
		// 挂了 PrismForwarding.RemoveFromNetwork()，这一下能让这座塔在“网络还完好”的
		// 时候先被摘出去；否则等抹消完成再 UnInit，网络里会留下悬空 Sender 指针并跳飞。
		if (IsTechnoAlive(pTarget) && pTarget->IsAlive && !pTarget->InLimbo)
		{
			pOwner->TemporalImUsing->Fire(pTarget);
			g_temporalWH[pOwner->TemporalImUsing] = pWH;
			if (pBullet && pBullet->WeaponType)
				g_temporalWeapon[pOwner->TemporalImUsing] = pBullet->WeaponType;
		}
	}

	return 0x469AA4;
}


// ---------------------------------------------------------------------------
// Hook：建筑抹消完成前先摘光棱网络
// ---------------------------------------------------------------------------
// Ares 在 BuildingClass::ReceiveDamage(0x4424EF) 挂了 PrismForwarding.RemoveFromNetwork()。
// 抹消完成走 UnInit 时不经过这里，网络里会留下悬空 Sender 指针，之后任何一次
// BuildingClass::ReceiveDamage 都会跳飞。0x71A895 是倒计时归零后唯一的入口，
// 在这里先打 1 点把塔从网络摘出去，再交给原版完成流程。
DEFINE_HOOK(0x71A895, TemporalClass_Update_BuildingUnlink, 5)
{
	GET(TemporalClass*, pThis, ESI);

	if (pThis && pThis->Target && IsTechnoAlive(pThis->Target)
		&& pThis->Target->WhatAmI() == AbstractType::Building
		&& pThis->Target->IsAlive && !pThis->Target->InLimbo)
	{
		int one = 1;
		HouseClass* pHouse = (pThis->Owner && pThis->Owner->Owner) ? pThis->Owner->Owner : nullptr;
		WarheadTypeClass* pWH = nullptr;
		auto it = g_temporalWH.find(pThis);
		if (it != g_temporalWH.end())
			pWH = it->second;

		pThis->Target->ReceiveDamage(&one, 0, pWH, pThis->Owner, true, false, pHouse);
		LogLine("[building-unlink] t=%p alive=%d", pThis->Target, pThis->Target->IsAlive ? 1 : 0);
	}

	return 0;   // 重放 cmp [esi+0x28],ebx; jne 0x71a8bd
}

// ---------------------------------------------------------------------------
// Hook：抹消被中断（未走完倒计时）时对目标结算伤害
// ---------------------------------------------------------------------------
static void SettleInterruptDamage(TemporalClass* pThis)
{
	if (pThis && pThis->Target && pThis->WarpRemaining > 0)
	{
		TechnoClass* pTarget = pThis->Target;
		TechnoClass* pOwner = pThis->Owner;

		if (pTarget->IsAlive && !pTarget->InLimbo)
		{
			// 不再调 pOwner->GetWeapon(0)：Owner 可能已销毁，且该函数被 Phobos
			// 的 trampoline 接管（0x520E75），悬空 owner 进去会跳飞。弹头从触发时缓存里取。
			WeaponTypeClass* pWeapon = nullptr;
			WarheadTypeClass* pWH = nullptr;
			auto whIt = g_temporalWH.find(pThis);
			if (whIt != g_temporalWH.end())
				pWH = whIt->second;

			if (pWH)
			{
				const Cfg& cfg = GetCfg(pWH);
				if (cfg.enabled)
				{
					int damage = 0;
					int progress = 0;
					if (cfg.onInterrupt == 1)
					{
						// 模式 1：固定伤害，直接打 InterruptDamage
						damage = cfg.interruptDamage > 0 ? cfg.interruptDamage : 0;
					}
					else
					{
						// 引擎实际每帧扣的量（叠加时是链上 ΣDamage 的结果，已反映在 WarpRemaining 的下降速度里）
						// 已经历的帧数要按“链上所有 Temporal 的 Damage 之和”来算，
						// 和引擎 GetWarpPerStep 一致：多个 Temporal 叠在同一目标上时每帧扣的是 ΣDamage
						int chainDamage = 0;
						for (TemporalClass* pCur = pThis; pCur; pCur = pCur->PrevTemporal)
						{
							auto wIt = g_temporalWeapon.find(pCur);
							if (wIt != g_temporalWeapon.end() && wIt->second && wIt->second->Damage > 0)
								chainDamage += wIt->second->Damage;
							else if (pCur->WarpPerStep > 0)
								chainDamage += pCur->WarpPerStep;
						}
						if (chainDamage <= 0)
							chainDamage = pThis->WarpPerStep > 0 ? pThis->WarpPerStep : 1;
						const int step = chainDamage;
						// InterruptDamage 不给（<0）就用引擎的 step
						const int unitDamage = cfg.interruptDamage >= 0 ? cfg.interruptDamage : step;
						const int maxHP = pTarget->GetTechnoType()->Strength;
						LogLine("[interrupt-dbg] step=%d unitDamage=%d maxHP=%d warpStep=%d weaponDmg=%d",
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
								damage = static_cast<int>(
									static_cast<long long>(frames) * unitDamage / 10);
								progress = static_cast<int>(static_cast<long long>(erased) * 100 / total);
							}
						}
					}

					if (damage > 0)
					{
						// 还有别的 Temporal 在抹这个目标：不立刻打出，只挂起最高值
						const bool stillWarping =
							(pThis->NextTemporal != nullptr) || (pThis->PrevTemporal != nullptr);
						if (stillWarping)
						{
							int& pending = g_pendingInterruptDamage[pTarget];
							if (damage > pending) pending = damage;
							LogLine("[interrupt-defer] t=%p dmg=%d pending=%d progress=%d%%", pTarget, damage, pending, progress);
							return;
						}
						// 最后一个：把挂起的最高值和本次取最大
						const int frame = Unsorted::CurrentFrame;
						if (g_lastInterruptFrame[pTarget] == frame)
							return;
						g_lastInterruptFrame[pTarget] = frame;
						int& pending = g_pendingInterruptDamage[pTarget];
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
							if (!pVictim || !IsTechnoAlive(pVictim) || !pVictim->IsAlive || pVictim->InLimbo)
								return;
							int dmg = damage;
							if (dmg >= pVictim->Health)
								KillTargetWithAnim(pVictim, pWH, pOwner, dmg);
							else
								pVictim->ReceiveDamage(&dmg, 0, pWH, pOwner, true, false, pHouse);
						};

						applyTo(pTarget);
						LogLine("[interrupt] t=%p wh=%s before=%d remain=%d progress=%d%% victims=%d",
							pTarget, pWH->ID, before, pThis->WarpRemaining, progress,
							static_cast<int>(extraVictims.size()) + 1);

						for (TechnoClass* pExtra : extraVictims)
						{
							if (pExtra == pTarget) continue;
							applyTo(pExtra);
							LogLine("[interrupt-splash] t=%p wh=%s dmg=%d", pExtra, pWH->ID, damage);
						}
					}
					}
				}
			}
		}
}

// ---------------------------------------------------------------------------
// 两个可能的中断点：LetGo（跑出范围）与 Detach（目标被引擎清空）
// ---------------------------------------------------------------------------
DEFINE_HOOK(0x71ABC0, TemporalClass_LetGo_InterruptDamage, 6)
{
	GET(TemporalClass*, pThis, ECX);
	SettleInterruptDamage(pThis);
	return 0;
}

DEFINE_HOOK(0x71ADE0, TemporalClass_Detach_InterruptDamage, 6)
{
	GET(TemporalClass*, pThis, ECX);
	SettleInterruptDamage(pThis);
	return 0;
}



