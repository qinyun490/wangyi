// 系统：刷怪 / 职责：玩家附近的动态加载——任一成员离玩家超过 Ruins.UnloadRadius 就整队卸载并清理临时点位（走 DestroyTempPoint 账本） / 信号：无 / 方法：TickUnloadFarSquads / 依赖：ARuinsSquadDirector, AEnemyCharacter, ARuinsPatrolPoint, APlayerController, APawn, GRuinsPerf
// 挂载场景：ARuinsSquadDirector::TickEdgeTransit（Ruins.SquadMode=1）每帧调用；不受 AI 移动 LOD 冻结影响

#include "AI/RuinsSquadDirector.h"

#include "AI/EnemyCharacter.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/RuinsSquadTransit.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Systems/RuinsPerfStats.h"

int32 ARuinsSquadDirector::TickUnloadFarSquads()
{
    UWorld* World = GetWorld();
    if (!World) return 0;

    APlayerController* PC = World->GetFirstPlayerController();
    APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Player) return 0;
    const FVector PlayerLocation = Player->GetActorLocation();

    // 滞回保护：卸载半径必须大于加载半径（配错时至少留 1cm，避免边界抖动）
    const float UnloadRadius = FMath::Max(GRuinsUnloadRadius, GRuinsLoadRadius + 1.f);
    int32 Unloaded = 0;

    for (int32 i = Squads.Num() - 1; i >= 0; --i)
    {
        FSquad& Squad = Squads[i];

        // 只处理边缘过境的动态队伍：旧固定点位模式（Ruins.SquadMode=0）保持原样
        if (!Squad.bEdgeTransit || Squad.Members.Num() == 0) continue;

        // 任一成员超出卸载半径 → 整队卸载（不是只删那一个，避免把队伍拆散）
        float MaxDist = 0.f;
        bool bAnyMember = false;
        for (const TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            const AEnemyCharacter* Enemy = Member.Get();
            if (!IsValid(Enemy) || Enemy->IsActorBeingDestroyed()) continue;
            bAnyMember = true;
            MaxDist = FMath::Max(MaxDist, FVector::Dist2D(Enemy->GetActorLocation(), PlayerLocation));
        }
        if (!bAnyMember || MaxDist <= UnloadRadius) continue;

        int32 Removed = 0;
        const double DestroyStart = FPlatformTime::Seconds();
        for (TWeakObjectPtr<AEnemyCharacter>& Member : Squad.Members)
        {
            AEnemyCharacter* Enemy = Member.Get();
            if (IsValid(Enemy) && !Enemy->IsActorBeingDestroyed())
            {
                Enemy->Destroy();
                ++Removed;
            }
        }
        GRuinsPerf.DestroySeconds += FPlatformTime::Seconds() - DestroyStart;
        GRuinsPerf.ActorsDestroyed += Removed;
        Squad.Members.Reset();

        // 临时点位必须走账本：累计生成 == 累计销毁 + 当前
        ReleaseSquadPoints(Squad);

        // 每队最多一条：整队销毁后 FSquad 条目随即移除，同队不会再次打这条日志
        UE_LOG(LogTemp, Display, TEXT("[Squad] %s 超出加载范围（%.0fm > %.0fm）→ 卸载（%d 只）"),
            *Squad.RouteName.ToString(), MaxDist / 100.f, UnloadRadius / 100.f, Removed);
        PushSquadEvent(FString::Printf(TEXT("超出加载范围卸载 %s（%d 只）"), *Squad.RouteName.ToString(), Removed));

        // 关闭该队伍的 FSquad 条目
        Squads.RemoveAt(i);
        ++Unloaded;
    }

    return Unloaded;
}
