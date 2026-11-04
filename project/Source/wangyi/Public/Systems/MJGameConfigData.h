// 系统：数据 / 职责：游戏全局配置资产，定义对局时长、撤离开放时间、背包大小、金币上限、刷怪参数等全局数值 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被游戏模式、角色组件等引用
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "MJGameConfigData.generated.h"

/**
 * 游戏全局配置数据资产。所有跨系统共享的游戏数值（速度、伤害、冷却、时间、上限等）
 * 均应定义在此，避免代码中出现魔法数字（§6.1 魔法数字进表）。
 */
UCLASS()
class WANGYI_API UMJGameConfigData : public UDataAsset
{
	GENERATED_BODY()

public:
	// ==== 对局节奏 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match")
	float RoundDuration = 360.f;           // 对局总时长（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match")
	float ExitOpenTime = 120.f;            // 撤离点开放时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Match")
	float ExtractionDuration = 8.f;        // 撤离读秒时长（秒）

	// ==== 背包与经济 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 GoldLimit = 999;                 // 金币上限

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 GridWidth = 6;                   // 背包主网格宽度（格）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory")
	int32 GridHeight = 6;                  // 背包主网格高度（格）

	// ==== 移动参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 600.f;               // 基础移速（units/s）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float SprintSpeed = 950.f;             // 奔跑移速（units/s）

	// ==== 刷怪参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	int32 MaxAliveEnemies = 12;            // 最大存活敌人数量

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float SpawnInterval = 15.f;            // 基础刷怪间隔（秒）

	// ==== 商店强化 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	int32 SpeedUpgradePrice = 50;          // 移速强化价格（金币）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	float SpeedUpgradeMultiplier = 1.2f;   // 移速强化倍数

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	int32 HealthUpgradePrice = 50;         // 生命强化价格（金币）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	float HealthUpgradePercent = 0.25f;    // 生命强化百分比（最大生命 + 当前生命）
};
