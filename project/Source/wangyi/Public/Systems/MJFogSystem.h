// 系统：迷雾 / 职责：分区动态迷雾，读阶段数据驱动迷雾体积/粒子 + 雾中伤害 / 信号：OnFogZoneChanged / 方法：ActivateZone, DeactivateZone, GetActiveZones / 依赖：AActor
// 挂载场景：主地图中作为全局迷雾管理器放置
// 系统：迷雾 / 职责：分区动态迷雾，读阶段数据驱动迷雾体积/粒子 + 雾中伤害 / 信号：OnFogZoneChanged / 方法：ActivateZone, DeactivateZone, GetActiveZones / 依赖：AActor
// 挂载场景：主地图中作为全局迷雾管理器放置
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MJFogSystem.generated.h"

// 事件：迷雾阶段变化
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnFogZoneChanged);

UENUM(BlueprintType)
enum class EFogStage : uint8
{
	Safe,          // 安全期
	Eroding,       // 外围侵蚀
	Dangerous,     // 高风险宝箱期
	Final          // 最终警告
};

USTRUCT(BlueprintType)
struct FFogZoneConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	FName ZoneName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	float ActivateAt = 0.f;        // 激活时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	float DamagePerSecond = 0.f;   // 雾中持续伤害

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	float WarningSeconds = 15.f;   // 提前预警秒数

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	bool bHighValueTreasure = false; // 是否生成高价值宝箱
};

UCLASS()
class WANGYI_API AMJFogSystem : public AActor
{
	GENERATED_BODY()

public:
	AMJFogSystem();

	// 迷雾阶段配置表（按时间点）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	TArray<FFogZoneConfig> ZoneConfigs;

	// 当前迷雾阶段
	UPROPERTY(BlueprintReadOnly, Category = "Fog")
	EFogStage CurrentStage = EFogStage::Safe;

	// 最近一次 UpdateFog 传入的对局时间，供 GetActiveZones 判断哪些区域已激活
	UPROPERTY(BlueprintReadOnly, Category = "Fog")
	float LastElapsedTime = 0.f;

	// 全局迷雾伤害（每秒，雾中区域额外叠加）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	float GlobalDamagePerSecond = 0.f;

	// 预警广播
	UPROPERTY(BlueprintAssignable, Category = "Fog")
	FOnFogZoneChanged OnFogZoneChanged;

public:
	// 按时间推进迷雾阶段（由对局状态机每帧调用）
	void UpdateFog(float DeltaSeconds, float ElapsedTime);

	// 获取当前激活的迷雾区域
	TArray<FName> GetActiveZones() const;

	// 是否在迷雾中（位置检查，由子类或蓝图实现具体区域判定）
	UFUNCTION(BlueprintCallable, Category = "Fog")
	bool IsInFogZone(FName ZoneName) const;
};
