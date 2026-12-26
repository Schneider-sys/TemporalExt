#pragma once

class TechnoClass;

namespace TemporalExt::Techno
{
	// 判断 TechnoClass 是否还在全局 TechnoClass::Array 里。
	// KillTargetWithAnim 里的 UnInit() 会真的把对象摘掉，之后外面的指针就悬空了；
	// 在解引用任何指针之前先用它确认对象还活着。
	bool IsAliveInArray(const TechnoClass* pTechno);
}
