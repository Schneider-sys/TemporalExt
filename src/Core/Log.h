#pragma once

// 极简日志：写到游戏主程序（gamemd.exe）同目录的 TemporalExt.log，追加模式。
// 启动时由 Entry.cpp 打一行初始化信息；运行期各功能模块按需调用。
namespace TemporalExt::Log
{
	// 打开日志文件（幂等）。失败时静默退回“不记录”。
	void Open();

	// printf 风格一行日志，带 [HH:MM:SS] 前缀。主线程调用。
	void Line(const char* fmt, ...);
}
