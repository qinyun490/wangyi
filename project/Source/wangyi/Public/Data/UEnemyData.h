// 系统：数据 / 职责：敌人数据资产，定义血量、移速、攻击、掉落、感知距离 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被敌人 Actor 引用
// 系统：数据 / 职责：敌人数据资产，定义血量、移速、攻击、掉落、感知距离 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为 DataAsset 实例被敌人 Actor 引用
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UEnemyData.generated.h"

/**
 * 敌人数据资产。定义敌人基础属性，用于生成不同强度的敌人变体。
 */
UCLASS()
class WANGYI_API UEnemyData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	FName EnemyID;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float MoveSpeed = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float AttackDamage = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float AttackRange = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float AttackInterval = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	float PerceptionRadius = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	int32 GoldReward = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	FName DropRelicID; // 掉落的遗物 ID（可选）
};
