#include "Core/Log.h"

#include <Windows.h>

#include <cstdarg>
#include <cstdio>
#include <string>

namespace TemporalExt::Log
{
	namespace
	{
		FILE* g_pLog = nullptr;

		std::string GetExeDirectory()
		{
			char path[MAX_PATH] = {};
			GetModuleFileNameA(nullptr, path, MAX_PATH);
			std::string dir(path);
			const size_t slash = dir.find_last_of("\\/");
			if (slash != std::string::npos)
				dir.erase(slash + 1);
			else
				dir.clear();
			return dir;
		}
	}

	void Open()
	{
		if (g_pLog)
			return;

		const std::string file = GetExeDirectory() + "TemporalExt.log";
		if (fopen_s(&g_pLog, file.c_str(), "a") != 0)
			g_pLog = nullptr;
	}

	void Line(const char* fmt, ...)
	{
		Open();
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
}
