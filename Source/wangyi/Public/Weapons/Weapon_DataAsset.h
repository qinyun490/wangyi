// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Weapon_DataAsset.generated.h"

/**
 * 武器数据资产:定义一把武器的所有静态属性(伤害、射速、弹匣……)。
 * 这些是"这把枪天生就定好"的数值,和运行时状态(当前弹药、扩散)分开。
 * 注意:武器"行为"(单发/霰弹/投掷)由 AWeapon_Base 的派生类决定,数据资产只存数值。
 */
UCLASS()
class WANGYI_API UWeapon_DataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	/** 开一枪造成的伤害(点数)。霰弹枪是"每颗弹丸"的伤害,总伤害 = 伤害 × 弹丸数 */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "伤害", ClampMin = 0))
	float Damage = 25.0f;

	/** 射速(每秒发射数) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "射速", ClampMin = 0))
	float RateOfFire = 10.0f;

	/** 弹匣容量(发) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "弹匣容量", ClampMin = 1))
	int32 MagazineSize = 30;

	/** 换弹时间(秒) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "换弹时间", ClampMin = 0))
	float ReloadTime = 2.5f;

	/** 基础扩散(度) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "基础扩散", ClampMin = 0))
	float BaseSpread = 3.0f;

	/** 扩散恢复速度(度/秒,不开火时扩散每秒钟缩小多少) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "扩散恢复速度", ClampMin = 0))
	float SpreadRecoverySpeed = 10.0f;

	/** 有效射程(厘米) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "有效射程", ClampMin = 0))
	float MaxRange = 10000.0f;

	/** 后坐力(视角上抬幅度) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "后坐力", ClampMin = 0))
	float Recoil = 1.5f;

	/** 连发(true=按住连发,false=单发) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "连发"))
	bool bIsAutomatic = true;

	/** 是否可开镜(瞄准镜/ADS) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "可开镜"))
	bool bCanAimDownSights = false;

	/** 霰弹枪每枪的弹丸数(其他枪械忽略此字段) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "弹丸数", ClampMin = 1))
	int32 PelletCount = 8;

	/** 投掷物:爆炸伤害半径(厘米) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "爆炸半径", ClampMin = 0))
	float ExplosionRadius = 300.0f;

	/** 投掷物:引信时间(秒,出手到爆炸) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "引信时间", ClampMin = 0))
	float FuseTime = 3.0f;

	/** 投掷物:出手初速度(厘米/秒) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "投掷速度", ClampMin = 0))
	float ThrowSpeed = 2000.0f;

	/** 近战:挥砍判定宽度(厘米,球体扫掠半径) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "近战判定半径", ClampMin = 0))
	float MeleeRadius = 40.0f;

	/** 购买价格(经济系统) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "购买价格", ClampMin = 0))
	int32 Price = 0;

	/** 击杀奖励(经济系统) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "击杀奖励", ClampMin = 0))
	int32 KillReward = 0;
};
