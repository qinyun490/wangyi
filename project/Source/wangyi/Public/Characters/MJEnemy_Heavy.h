// 系统：AI / 职责：强力型怪物——全身重甲、移速慢、视听极差；自身不主动发现玩家，靠其他怪发现后同步仇恨；分近战（长剑挥砍）与远程（巨弩）两型 / 信号：无 / 方法：构造函数设默认数值, OnAllySpottedPlayer / 依赖：AMJEnemyBase
// 挂载场景：资源点营地与巡逻队少量刷出
#pragma once

#include "CoreMinimal.h"
#include "Characters/MJEnemyBase.h"
#include "MJEnemy_Heavy.generated.h"

/** 强力型：躯干重甲(3) 头部轻甲(1) 四肢中甲(2)——低穿甲武器必须打头才有伤害 */
UCLASS()
class WANGYI_API AMJEnemy_Heavy : public AMJEnemyBase
{
	GENERATED_BODY()

public:
	AMJEnemy_Heavy();

	// 同步仇恨半径（厘米）：其他怪在这个距离内发现玩家时，强力型一起进入战斗
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Heavy", meta = (ClampMin = "0"))
	float AggroShareRadius = 2500.f;

	// 是否近战型（true=长剑挥砍，false=巨弩远程）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Heavy")
	bool bMeleeVariant = true;

	// 同伴发现玩家：同步仇恨（需求："只有其他怪物发现玩家后才会同步仇恨追击玩家"）
	UFUNCTION(BlueprintCallable, Category = "Enemy|Heavy")
	void OnAllySpottedPlayer(AActor* Player, const FVector& PlayerLocation);

	// 近战型的挥砍伤害倍率（需求："挥砍造成巨量伤害"）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Heavy", meta = (ClampMin = "1"))
	float MeleeDamageMultiplier = 3.0f;

	// 远程型的弩箭伤害倍率（需求："发射造成巨量伤害的弩箭"）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Heavy", meta = (ClampMin = "1"))
	float RangedDamageMultiplier = 3.0f;

	// 近战型给长剑倍率、远程型给巨弩倍率（倍率设在武器实例上，不动共享的数据资产）
	virtual float GetVariantDamageMultiplier() const override;
};
