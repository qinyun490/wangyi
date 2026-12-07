// 系统：刷怪 / 职责：编队调度器的开局移速审计（五种怪的 CDO 移速 vs 玩家走/冲刺速度，谁太快一行看清） / 信号：无 / 方法：LogWalkSpeedAudit / 依赖：ARuinsSquadDirector, AMJEnemyBase 与五个子类, ARuinsMapCharacter
// 挂载场景：由 ARuinsSquadDirector::RegisterLevel 在第一次登记路线时调用一次；也从 Ruins.SquadStatus 手动触发；
//           从 RuinsSquadDirector.cpp 拆出（2026-12-07，原文件已超 400 行）

#include "AI/RuinsSquadDirector.h"

#include "Characters/MJEnemyBase.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"
#include "Characters/RuinsMapCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"

// 需求方反馈"怪物移动速度太快"。改怪移速的地方不止一处（数据资产、侦察突进倍率、波次强化倍率、
// 潮汐阶段倍率…），光看代码很难回答"到底谁比玩家快"。这里把五种怪的 CDO 移速和玩家的行走/冲刺速度
// 并排打一行，并把"怪 > 玩家冲刺速度"的型额外打一条 Warn —— 一眼有数。
void ARuinsSquadDirector::LogWalkSpeedAudit(bool bForce) const
{
    if (!bForce && (bSpeedAuditLogged || !bLogWalkSpeedAudit))
    {
        return;
    }
    bSpeedAuditLogged = true;

    struct FTypeEntry
    {
        const TCHAR* Label;
        UClass* Class;
    };
    const FTypeEntry Types[] =
    {
        { TEXT("基础型"), AMJEnemy_Basic::StaticClass() },
        { TEXT("远程型"), AMJEnemy_Ranged::StaticClass() },
        { TEXT("支援型"), AMJEnemy_Support::StaticClass() },
        { TEXT("侦察型"), AMJEnemy_Scout::StaticClass() },
        { TEXT("强力型"), AMJEnemy_Heavy::StaticClass() },
    };

    // 玩家速度取秘境图的探索角色（ARuinsMapCharacter 继承 AMyCharacter 的 WalkSpeed/SprintSpeed）
    const ARuinsMapCharacter* PlayerCDO = ARuinsMapCharacter::StaticClass()->GetDefaultObject<ARuinsMapCharacter>();
    const float PlayerWalk = PlayerCDO ? PlayerCDO->WalkSpeed : -1.f;
    const float PlayerSprint = PlayerCDO ? PlayerCDO->SprintSpeed : -1.f;
    const AMJEnemyBase* BaseCDO = AMJEnemyBase::StaticClass()->GetDefaultObject<AMJEnemyBase>();
    const float SpeedCap = BaseCDO ? BaseCDO->MaxWalkSpeedCap : -1.f;

    UE_LOG(LogTemp, Display, TEXT("[Move] 开局移速审计：玩家 走 %.0f / 冲刺 %.0f（%s）；怪移速上限 %.0f"),
        PlayerWalk, PlayerSprint, PlayerCDO ? TEXT("ARuinsMapCharacter") : TEXT("未找到"), SpeedCap);

    for (const FTypeEntry& Entry : Types)
    {
        const AMJEnemyBase* CDO = Entry.Class ? Entry.Class->GetDefaultObject<AMJEnemyBase>() : nullptr;
        const UCharacterMovementComponent* Movement = CDO ? CDO->GetCharacterMovement() : nullptr;
        const float Speed = Movement ? Movement->MaxWalkSpeed : -1.f;
        const bool bTooFast = (PlayerSprint > 0.f) && (Speed > PlayerSprint);

        // 日志等级必须是编译期字面量（UE_LOG 的 Verbosity 不是运行时参数），所以这里分两条写
        if (bTooFast)
        {
            UE_LOG(LogTemp, Warning, TEXT("[Move] 开局移速审计：%-8s MaxWalkSpeed=%.0f  ← 比玩家冲刺速度还快"),
                Entry.Label, Speed);
        }
        else
        {
            UE_LOG(LogTemp, Display, TEXT("[Move] 开局移速审计：%-8s MaxWalkSpeed=%.0f"),
                Entry.Label, Speed);
        }
    }
}
