// 系统：刷怪 / 职责：巡逻队调度器——每隔一段时间挑一条"入口离玩家足够远"的路线，刷一队怪沿路线行进，走到出口就清掉 / 信号：OnSquadSpawned, OnSquadExited / 方法：SpawnSquad, UpdateSquads, CollectRoutes, PickRouteForPlayer / 依赖：AActor, AMJPatrolRoute, AEnemyCharacter, ASurvivalGameMode
// 挂载场景：关卡里放一个；若地图里已有 AMJPatrolRoute 但没放本 Actor，SurvivalGameMode 会自动补一个
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MJPatrolSquadSpawner.generated.h"

class AMJPatrolRoute;
class AEnemyCharacter;

/** 一支在途的巡逻队 */
USTRUCT()
struct FMJPatrolSquad
{
	GENERATED_BODY()

	// 正在走的路线
	UPROPERTY()
	TWeakObjectPtr<AMJPatrolRoute> Route;

	// 队伍成员（弱引用，被销毁后自动失效）
	UPROPERTY()
	TArray<TWeakObjectPtr<AEnemyCharacter>> Members;

	// 第几队（从 0 开始，用于事件里区分）
	UPROPERTY()
	int32 Index = INDEX_NONE;
};

/**
 * 巡逻队调度器。
 *
 * 机制：每隔 SpawnInterval 秒，从地图边缘的一条路线入口刷出 MinSquadSize~MaxSquadSize 只怪，
 * 它们沿路线穿过地图，走到另一端出口就被清理掉。
 *
 * 两条硬约束：
 *   1. 入口离玩家至少 MinSpawnDistanceFromPlayer —— 不允许"贴脸刷新"；
 *   2. 同一条路线同时只跑一队 —— 避免两队叠在一起。
 */
UCLASS()
class WANGYI_API AMJPatrolSquadSpawner : public AActor
{
	GENERATED_BODY()

public:
	AMJPatrolSquadSpawner();

	// 可用的巡逻路线。留空则自动收集关卡里所有 AMJPatrolRoute
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	TArray<TObjectPtr<AMJPatrolRoute>> Routes;

	// 生成的怪物类。建议填敌人蓝图（有模型和武器的那个）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	// 刷队间隔（秒）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "1"))
	float SpawnInterval = 45.f;

	// 开局后第一次刷队的延迟（秒），给玩家一点喘息
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	float FirstSpawnDelay = 20.f;

	// 每队最少/最多几只
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "1"))
	int32 MinSquadSize = 3;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "1"))
	int32 MaxSquadSize = 5;

	// 队员之间的横向间距（厘米），避免叠在同一个点上
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	float SquadSpread = 200.f;

	// 支援型：每队固定刷 1 只，位置固定在队尾（其他队员后方）。留空则不刷。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad")
	TSubclassOf<class AMJEnemy_Support> SupportClass;

	// 队尾相对队首的后撤距离（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	float SupportTailOffset = 400.f;

	// 入口离玩家至少这么远才允许刷（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "0"))
	float MinSpawnDistanceFromPlayer = 3000.f;

	// 同时最多几队在途
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Squad", meta = (ClampMin = "1"))
	int32 MaxActiveSquads = 2;

	// 累计刷出的队伍数
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	int32 TotalSquadsSpawned = 0;

	// 事件：刷出一队（蓝图里可接音效/提示）
	UFUNCTION(BlueprintImplementableEvent, Category = "Squad")
	void OnSquadSpawned(int32 SquadIndex, const FVector& EntryLocation);

	// 事件：一队全部离场
	UFUNCTION(BlueprintImplementableEvent, Category = "Squad")
	void OnSquadExited(int32 SquadIndex);

	// 立刻尝试刷一队；返回是否成功（条件不满足时返回 false，例如没有够远的路线）
	UFUNCTION(BlueprintCallable, Category = "Squad")
	bool SpawnSquad();

	// 清理已经走到出口的队员；Tick 会自动调，测试里也可以手动驱动
	UFUNCTION(BlueprintCallable, Category = "Squad")
	void UpdateSquads();

	// 当前在途队伍数
	UFUNCTION(BlueprintPure, Category = "Squad")
	int32 GetActiveSquadCount() const { return Squads.Num(); }

	// 挑一条可用的路线：入口离玩家够远、且当前没队伍在用；没有则返回 nullptr
	// （公开是为了让测试能直接验证"贴脸不刷"这条约束）
	UFUNCTION(BlueprintPure, Category = "Squad")
	AMJPatrolRoute* PickRouteForPlayer(const AActor* Player) const;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// 在途队伍
	UPROPERTY()
	TArray<FMJPatrolSquad> Squads;

	// 距离下次刷队的倒计时
	float SpawnCountdown = 0.f;

	// 收集关卡里的路线（Routes 为空时才动手）
	void CollectRoutes();

	// 队伍减员：通知队尾的支援型吹号（需求："巡逻队出现减员…吹响号角"）
	void NotifySquadCasualty(struct FMJPatrolSquad& Squad);
};
