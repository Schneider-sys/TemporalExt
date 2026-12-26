#pragma once

class BulletClass;
class TechnoClass;

namespace TemporalExt::Features::TemporalDamage
{
	// 0x4694BB 处（原版即将执行 call Fire）的命中结算：
	//   1) 按 TemporalDamage 配置先结算一次普通伤害（影响范围 = CellSpread 或 OnImpactCellSpread）；
	//   2) 记录触发弹头/武器（供抹消完成/中断结算使用），在 Fire 之前完成。
	//
	// 返回值：false = 原样执行原版 Fire(EDI)；
	//         true  = Fire 的实参需要改写为 replacement（可能为 nullptr），由调用方写回栈顶。
	bool OnTemporalDetonate(BulletClass* pBullet, TechnoClass* pOwner, TechnoClass* pFireTarget,
		TechnoClass*& replacement);
}
