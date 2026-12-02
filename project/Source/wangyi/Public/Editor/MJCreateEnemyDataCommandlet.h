// 系统：编辑器工具 / 职责：一键生成 5 种怪物的数值资产 DA_Enemy_* 与 AI 参数资产 DA_AI_*，并回读校验 / 信号：无 / 方法：Main / 依赖：UEnemyData, UAIDataAsset, AWeapon_Melee, AWeapon_Shooting
// 挂载场景：UnrealEditor-Cmd.exe <project>.uproject -run=MJCreateEnemyData -unattended -nopause -nullrhi
#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "MJCreateEnemyDataCommandlet.generated.h"

/**
 * 生成敌人数据资产的编辑器命令let。
 *
 * 为什么必须工具化：敌人"打不出攻击"的根因就是这两个数据资产从来没被建过——
 *   BTTaskNode_Fire 要求 Character->AICharacterAsset（UAIDataAsset）非空，否则一直挂着；
 *   AMJEnemyBase 的武器来自 EnemyData->WeaponClass，EnemyData 为空就没有武器，Fire 直接 Failed。
 * 手建 10 份 DataAsset 既慢又容易漏字段，用脚本生成可以随代码进版本库、重跑即对齐。
 *
 * 只写"真的有消费方"的字段：MaxHealth / MoveSpeed / GoldReward / WeaponClass /
 * 三处部位受伤倍率（走 UEnemyData 默认值 2/1/0.7，不再逐型覆盖）/ SightRadius /
 * HearingRadius / AttackRange / AIAsset，外加 EnemyID 与 Role。
 * UEnemyData 里暂未被读取的字段（AttackDamage / AttackInterval / LoseSightRadius / DropRelicID）
 * 保持类默认值，不填假数据——等有消费方了再补。
 */
UCLASS()
class WANGYI_API UMJCreateEnemyDataCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UMJCreateEnemyDataCommandlet();

	virtual int32 Main(const FString& Params) override;
};
