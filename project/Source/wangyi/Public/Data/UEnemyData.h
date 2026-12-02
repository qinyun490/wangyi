// 系统：数据 / 职责：敌人数据资产——血量/移速/攻击/掉落/视力与听力分离/各部位受伤倍率/武器与定位 / 信号：无 / 方法：GetDamageMultiplierForPart（纯数据资产）/ 依赖：UDataAsset, MJEnemyTypes
// 挂载场景：作为 DataAsset 实例被 AMJEnemyBase 及其 5 个子类引用
#pragma once

#include "CoreMinimal.h"
#include "Data/MJEnemyTypes.h"
#include "Engine/DataAsset.h"
#include "UEnemyData.generated.h"

/**
 * 敌人数据资产。5 种怪物共用这一份结构，靠字段差异出定位。
 *
 * 感知拆成两个字段：视力（SightRadius）与听力（HearingRadius）。
 * 需求里每一型都分别描述"可视距离"和"听力"，合成一个值表达不了。
 */
UCLASS()
class WANGYI_API UEnemyData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	FName EnemyID;

	// 怪物定位：决定刷怪点与默认行为
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy")
	EEnemyRole Role = EEnemyRole::Basic;

	// ==== 生存与移动 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Stats")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Stats")
	float MoveSpeed = 400.f;

	// ==== 攻击 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Attack")
	float AttackDamage = 20.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Attack")
	float AttackRange = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Attack")
	float AttackInterval = 1.5f;

	// 攻击武器类（近战=长剑/巨剑，远程=弩/巨弩）。留空则用角色自带的 WeaponClass
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Attack")
	TSubclassOf<class AWeapon_Base> WeaponClass;

	// AI 行为参数（点射发数/点射间隔/瞄准误差/反应时间）。
	// 留空则该型不会开火——BTTaskNode_Fire 会因为没有 AICharacterAsset 而一直挂着。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Attack")
	TObjectPtr<class UAIDataAsset> AIAsset;

	// ==== 感知（视力与听力分开）====
	// 视觉发现距离（厘米）。强力型极小，远程型/侦察型很大
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Perception", meta = (ClampMin = "0"))
	float SightRadius = 800.f;

	// 听觉距离（厘米）。基础型/支援型/侦察型强，远程型/强力型差
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Perception", meta = (ClampMin = "0"))
	float HearingRadius = 800.f;

	// 失去目标后继续追的距离（厘米）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Perception", meta = (ClampMin = "0"))
	float LoseSightRadius = 1500.f;

	// ==== 部位受伤倍率（头/躯干/四肢）====
	// "精准打击弱点"就是靠这里：头部 2 倍、躯干 1 倍、四肢 0.7 倍。
	// 没有护甲/穿甲分级，伤害只跟部位倍率与生命上限有关。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Damage", meta = (ClampMin = "0"))
	float HeadDamageMultiplier = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Damage", meta = (ClampMin = "0"))
	float TorsoDamageMultiplier = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Damage", meta = (ClampMin = "0"))
	float LimbDamageMultiplier = 0.7f;

	// ==== 掉落 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Loot")
	int32 GoldReward = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Loot")
	FName DropRelicID; // 掉落的遗物 ID（可选）

	// 取某个部位的受伤倍率
	UFUNCTION(BlueprintPure, Category = "Enemy|Damage")
	float GetDamageMultiplierForPart(EHitPart Part) const;
};
