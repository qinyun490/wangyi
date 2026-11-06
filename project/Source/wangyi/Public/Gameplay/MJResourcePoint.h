// 系统：刷怪 / 职责：资源点——高价值目标（金币/遗物）＋ 怪物营地驻军（按配置刷怪、控制在存活上限、死亡后补刷） / 信号：OnGarrisonSpawned, OnRewardClaimed / 方法：ClaimReward, SpawnGarrison, GetGarrisonAliveCount / 依赖：AActor, AMJEnemyBase, AMJPatrolRoute
// 挂载场景：地图上金币较多的地方摆一个，怪就在这儿驻守
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MJResourcePoint.generated.h"

class AMJEnemyBase;
class AMJPatrolRoute;
class UBillboardComponent;

/** 驻军配置：一种怪刷几只 */
USTRUCT(BlueprintType)
struct FMJGarrisonEntry
{
	GENERATED_BODY()

	// 怪物类，必须是 AMJEnemyBase 的子类
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garrison")
	TSubclassOf<AMJEnemyBase> EnemyClass;

	// 这一种刷几只
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Garrison", meta = (ClampMin = "1"))
	int32 Count = 1;
};

/**
 * 资源点。
 *
 * 需求口径："地图上后续会有金币较多的资源点，这些地方会有怪物营地刷新怪物驻守。"
 * 所以资源点同时是「高价值目标」和「刷怪点」，做成一个 Actor：
 *
 *   - 奖励：玩家来领（ClaimReward 只发一次），金币 + 可选遗物
 *   - 驻军：按 Garrison 配置刷怪，受 MaxAlive 限制；打光了会按 RespawnInterval 补刷
 *   - 驻军活动范围：在 SpawnRadius 内。侦察型这类"沿路径巡逻"的可以挂一条 PatrolRoute
 *
 * 只做逻辑，不依赖任何美术资产；模型留空即可。
 */
UCLASS()
class WANGYI_API AMJResourcePoint : public AActor
{
	GENERATED_BODY()

public:
	AMJResourcePoint();

	// ==== 奖励 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Reward", meta = (ClampMin = "0"))
	int32 GoldReward = 200;

	// 可选：领取时一并给玩家的遗物 ID
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Reward")
	FName RelicID;

	// ==== 驻军 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Garrison")
	TArray<FMJGarrisonEntry> Garrison;

	// 刷怪半径（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Garrison", meta = (ClampMin = "0"))
	float SpawnRadius = 600.f;

	// 同时存活的驻军上限（含所有种类）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Garrison", meta = (ClampMin = "1"))
	int32 MaxAlive = 8;

	// 打光后是否补刷
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Garrison")
	bool bRespawnGarrison = true;

	// 补刷间隔（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Garrison", meta = (ClampMin = "1"))
	float RespawnInterval = 30.f;

	// 可选：驻军沿这条路线巡逻（侦察型"沿营地路径巡逻"用）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resource|Garrison")
	TObjectPtr<AMJPatrolRoute> PatrolRoute;

	// ==== 状态 ====
	UPROPERTY(BlueprintReadOnly, Category = "Resource")
	bool bRewardClaimed = false;

	// 领奖励：只能领一次。返回实际拿到的金币
	UFUNCTION(BlueprintCallable, Category = "Resource")
	int32 ClaimReward(AActor* Claimer);

	// 当前存活的驻军数量
	UFUNCTION(BlueprintPure, Category = "Resource")
	int32 GetGarrisonAliveCount() const;

	// 立刻按配置刷一轮驻军（受 MaxAlive 限制）
	UFUNCTION(BlueprintCallable, Category = "Resource")
	int32 SpawnGarrison();

	// 事件
	UFUNCTION(BlueprintImplementableEvent, Category = "Resource")
	void OnGarrisonSpawned(int32 SpawnedCount);

	UFUNCTION(BlueprintImplementableEvent, Category = "Resource")
	void OnRewardClaimed(AActor* Claimer, int32 Gold);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// 驻军（弱引用，销毁后自动失效）
	UPROPERTY()
	TArray<TWeakObjectPtr<AMJEnemyBase>> GarrisonMembers;

	float RespawnTimer = 0.f;
};
