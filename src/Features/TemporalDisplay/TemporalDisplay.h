#pragma once

namespace TemporalExt::Features::TemporalDisplay
{
	// 每帧绘制钩子（TacticalClass 绘制阶段，0x6D468A）：遍历 TemporalClass::Array，
	// 给每个正在被抹消的目标画一次已抹消进度（0% → 100%）。
	// 显示配置 [TemporalTime] 已在 LoadFromINI 阶段读入，这里只读内存缓存，不做懒加载。
	void DrawTemporalReadout();
}
