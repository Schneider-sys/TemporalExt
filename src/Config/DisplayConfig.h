#pragma once

#include <CCINIClass.h>

namespace TemporalExt::Config
{
	// 仿 Phobos DigitalDisplayType 的 TemporalTime 显示配置。
	// 段名固定 [TemporalTime]，是全局段（不是 TypeClass 段）：在
	// WarheadTypeClass::LoadFromINI 的钩子里从同一个 pINI 读入（见 HookRegistry.cpp）。
	// 语义与 Phobos 的 TemporalLife 相反：TemporalLife 显示剩余（100→0），
	// TemporalTime 显示已抹消进度（0→100）。
	struct TemporalDisplayConfig
	{
		bool        enabled = false;
		bool        percentage = true;
		int         align = 1;          // 0=left 1=center 2=right
		int         anchorH = 1;        // 0=left 1=center 2=right
		int         anchorV = 2;        // 0=top  1=center 2=bottom
		int         offsetX = 0;
		int         offsetY = 0;
		bool        hasYellow = false;
		bool        hasRed = false;
		ColorStruct baseColor = { 255, 255, 255 };
		ColorStruct yellowColor = { 255, 255, 0 };
		ColorStruct redColor = { 255, 0, 0 };
		double      condYellow = 0.5;
		double      condRed = 0.25;
	};

	// 从 pINI 重新解析 [TemporalTime]（先恢复默认值再覆盖）。
	//   - pINI 为空、或段存在但 Enabled=no：结果 enabled=false；
	//   - 段不存在：保持上一次读到的结果（首次即默认的 enabled=false），
	//     避免某份不含该段的 pINI 把已读到的显示配置清掉。
	void LoadTemporalDisplayConfig(CCINIClass* pINI);

	// 绘制阶段使用；配置只在 LoadFromINI 阶段写入，这里从不懒加载、不读盘。
	// 若 LoadFromINI 阶段尚未读到配置，则为默认的禁用状态（不绘制）。
	const TemporalDisplayConfig& GetTemporalDisplayConfig();
}
