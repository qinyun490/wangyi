// 系统：武器 / 职责：武器数据资产，定义伤害、射速、弹匣、换弹时间、扩散、射程、后坐力等静态属性 / 信号：无 / 方法：无（纯数据资产）/ 依赖：UDataAsset
// 挂载场景：作为武器蓝图的数据资产引用
#pragma once

#include "CoreMinimal.h"
#include "Data/MJEnemyTypes.h"
#include "Engine/DataAsset.h"
#include "Weapon_DataAsset.generated.h"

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

	/** 瞄准时扩散收紧比例:瞄准期间扩散的"地板"与每发涨幅都按它缩放(0.35 = 收紧到 35%)。
	 *  小于 1 才有意义;1 = 瞄准不影响精度。 */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "瞄准扩散缩放", ClampMin = 0.05, ClampMax = 1))
	float AimSpreadScale = 0.35f;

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

	/** 穿甲等级(0 无 / 1 轻 / 2 中 / 3 重)。
	 *  与怪物部位护甲比较:穿甲<护甲 打不穿(0 伤害);相等 75%;穿甲>护甲 全额。
	 *  参考配法:弓 1 / 弩 2 / 巨弩 3 / 长剑 2 / 巨剑 3 */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "穿甲等级"))
	EArmorLevel PenetrationLevel = EArmorLevel::None;

	/** 近战:前摇时长(秒),挥砍动作从起手到判定生效 */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "近战前摇", ClampMin = 0))
	float MeleeWindupTime = 0.35f;

	/** 近战:扇形判定半角(度),以挥砍方向为中心的左右张角 */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "近战扇形半角", ClampMin = 1, ClampMax = 180))
	float MeleeArcHalfAngle = 60.0f;

	/** 近战:后摇时长(秒),判定生效后到能再次行动之间的僵直 */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "近战后摇", ClampMin = 0))
	float MeleeRecoveryTime = 0.5f;

	/** 购买价格(经济系统) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "购买价格", ClampMin = 0))
	int32 Price = 0;

	/** 击杀奖励(经济系统) */
	UPROPERTY(EditAnywhere, Category = "Weapon", meta = (DisplayName = "击杀奖励", ClampMin = 0))
	int32 KillReward = 0;
};
