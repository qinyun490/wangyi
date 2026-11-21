// 系统：数据 / 职责：游戏全局配置数据资产，定义对局时长、撤离开放时间、背包大小、金币上限、刷怪参数、商店强化价格等全局数值 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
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
	UMJGameConfigData();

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

	// ==== 瞄准（按住右键）====
	// 只有"手持远程武器"时才能进入瞄准；数值放这里，策划改表即可调手感。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	float AimArmLength = 160.f;            // 瞄准时弹簧臂长度（厘米），越小镜头越贴角色

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	float AimFOV = 55.f;                   // 瞄准时相机视野（度），越小放大倍率越高

	// ==== 刷怪参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	int32 MaxAliveEnemies = 12;            // 最大存活敌人数量

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float SpawnInterval = 15.f;            // 基础刷怪间隔（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float TideStage1Time = 120.f;          // 第1阶段开始时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float TideStage2Time = 240.f;          // 第2阶段开始时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tide")
	float StrongMonsterSpeedMultiplier = 1.15f; // 强化怪移速倍数

	// ==== AI 感知参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	float SightRadius = 800.0f;            // 视距（厘米）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	float LoseSightRadius = 1500.0f;       // 丢失视距（厘米）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "AI")
	float PeripheralVisionAngleDegrees = 45.0f; // 视野角度

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	int32 KillReward = 10;                 // 击杀奖励金币

	// ==== 交互与拾取 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction")
	float InteractionDistance = 200.f;     // 交互距离（厘米）

	// ==== 商店强化 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	int32 SpeedUpgradePrice = 50;          // 移速强化价格（金币）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	float SpeedUpgradeMultiplier = 1.2f;   // 移速强化倍数

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	int32 HealthUpgradePrice = 50;         // 生命强化价格（金币）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Shop")
	float HealthUpgradePercent = 0.25f;    // 生命强化百分比（最大生命 + 当前生命）

	// ==== 武器配置 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponDamage = 25.0f;            // 基础伤害

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponRateOfFire = 10.0f;        // 射速（每秒发射数）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 WeaponMagazineSize = 30;         // 弹匣容量

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponReloadTime = 2.5f;         // 换弹时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponBaseSpread = 3.0f;         // 基础扩散（度）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponSpreadRecoverySpeed = 10.0f; // 扩散恢复速度（度/秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponMaxRange = 10000.0f;       // 有效射程（厘米）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponRecoil = 1.5f;             // 后坐力

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 WeaponPelletCount = 8;           // 霰弹枪每枪弹丸数

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponExplosionRadius = 300.0f;  // 投掷物爆炸半径（厘米）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponFuseTime = 3.0f;           // 投掷物引信时间（秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponThrowSpeed = 2000.0f;      // 投掷物出手初速度（厘米/秒）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	float WeaponMeleeRadius = 40.0f;       // 近战挥砍判定宽度（厘米）

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 WeaponPrice = 0;                 // 购买价格

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weapon")
	int32 WeaponKillReward = 0;            // 击杀奖励
};
