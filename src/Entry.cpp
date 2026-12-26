// TemporalExt.dll —— 入口。
//
// 本 DLL 不扫描、不读取任何磁盘 INI 文件：全部配置都在引擎的
// WarheadTypeClass::LoadFromINI 阶段从传入的 CCINIClass* pINI 读取，
// 由引擎（Ares `[#include]` / Phobos `[$Include]`）负责展开 include。
#include <Windows.h>

#include "Core/Log.h"

bool __stdcall DllMain(HANDLE hInstance, DWORD dwReason, LPVOID)
{
	if (dwReason == DLL_PROCESS_ATTACH)
	{
		DisableThreadLibraryCalls(static_cast<HMODULE>(hInstance));
		TemporalExt::Log::Open();
		TemporalExt::Log::Line("[init] TemporalExt loaded (config via TypeClass::LoadFromINI pINI)");
	}
	return true;
}
