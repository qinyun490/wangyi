// 系统：刷怪 / 职责：分阶段刷怪，按时间调度生成器、控制存活上限、狂暴化 / 信号：OnWaveSpawned, OnStageChanged / 方法：SpawnWave, SetSpawnLimit / 依赖：AActor
// 挂载场景：主地图中作为刷怪管理器放置
// 系统：刷怪 / 职责：分阶段刷怪，按时间调度生成器、控制存活上限、狂暴化 / 信号：OnWaveSpawned, OnStageChanged / 方法：SpawnWave, SetSpawnLimit / 依赖：AActor
// 挂载场景：主地图中作为刷怪管理器放置
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MJTideSystem.generated.h"

// 事件：新波怪刷新
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWaveSpawned);

// 事件：阶段切换
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnStageChanged);

USTRUCT(BlueprintType)
struct FTideStageConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float StartTime = 0.f;           // 该阶段开始时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	TSubclassOf<class AEnemyCharacter> EnemyClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	int32 MaxAliveEnemies = 5;       // 该阶段最大存活数

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float SpawnInterval = 15.f;      // 刷怪间隔（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float SpeedMultiplier = 1.f;     // 移动速度倍率（后期更强）
};

UCLASS()
class WANGYI_API AMJTideSystem : public AActor
{
	GENERATED_BODY()

public:
	AMJTideSystem();

	// 分阶段刷怪配置表
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	TArray<FTideStageConfig> StageConfigs;

	// 当前阶段索引
	UPROPERTY(BlueprintReadOnly, Category = "Tide")
	int32 CurrentStageIndex = 0;

	// 全局敌人存活上限
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	int32 GlobalMaxAliveEnemies = 12;

public:
	// 按时间推进刷怪（由对局状态机每帧调用）
	void UpdateTide(float DeltaSeconds, float ElapsedTime);

	// 执行一波刷怪（由蓝图或状态机调用）
	UFUNCTION(BlueprintCallable, Category = "Tide")
	void SpawnWave();

	// 获取当前阶段配置
	UFUNCTION(BlueprintCallable, Category = "Tide")
	FTideStageConfig GetCurrentStageConfig() const;

	// 事件：新波怪刷新
	UPROPERTY(BlueprintAssignable, Category = "Tide")
	FOnWaveSpawned OnWaveSpawned;

	// 事件：阶段切换
	UPROPERTY(BlueprintAssignable, Category = "Tide")
	FOnStageChanged OnStageChanged;
};
