// 系统：AI / 职责：基础型怪物——地图上最多最常见的小怪，用剑，可视范围近、血量低、听力较强 / 信号：无 / 方法：构造函数设默认数值 / 依赖：AMJEnemyBase, AWeapon_Melee
// 挂载场景：由 AIPoint / 巡逻队 / 资源点驻军刷出
#pragma once

#include "CoreMinimal.h"
#include "Characters/MJEnemyBase.h"
#include "MJEnemy_Basic.generated.h"

/** 基础型：数量最多、最好打，靠听力（1200）而不是视力（600）发现玩家 */
UCLASS()
class WANGYI_API AMJEnemy_Basic : public AMJEnemyBase
{
	GENERATED_BODY()

public:
	AMJEnemy_Basic();
};
