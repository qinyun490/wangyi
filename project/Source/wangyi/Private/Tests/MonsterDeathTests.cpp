// 系统：AI / 职责：五种遗迹怪物的死亡表现验证器——不是自动化测试，是一条控制台命令，在真实 PIE 会话里对 5 只怪各打一次致死伤害，并检查死亡动画是否从头播、以及播完后是否被移除 / 信号：无 / 方法：Ruins.TestMonsterDeaths（控制台命令） / 依赖：ARuinsPatrolGuard, UGameplayStatics, AnimSingleNodeInstance
// 挂载场景：PIE 控制台；用法：进游戏后按 ~ 敲 Ruins.TestMonsterDeaths，结果打在日志里（MonsterDeath ...）
// 为什么不做成自动化测试：它要读蓝图资产（/Game/AI/BP_*）并在真实游戏世界里跑计时器，属于人工验收工具。
#if WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolGuard.h"
#include "AI/EnemyCharacter.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
void ExerciseMonsterDeaths(UWorld* World)
{
    // 刷在玩家正前方一字排开。
    // 2026-11-16 修：原先是固定世界坐标 FVector(Index*450, 0, 200)，完全不管玩家在哪——
    // 逻辑上死亡动画确实在播（日志 interrupted/playing/removed 都是 1），
    // 但怪可能落在玩家身后几百米、甚至埋在墙里/地下，肉眼什么都看不到，
    // 于是"不播死亡动画"这个结论就出来了。改成玩家相对位置后，站原地就能看全。
    AEnemyCharacter* Player = nullptr;
    if (APlayerController* PC = World->GetFirstPlayerController())
    {
        Player = Cast<AEnemyCharacter>(PC->GetPawn());
    }
    const FVector Base = Player ? Player->GetActorLocation() : FVector::ZeroVector;
    const FRotator Rot = Player ? Player->GetActorRotation() : FRotator::ZeroRotator;
    const FVector Forward = Rot.Vector();
    const FVector Right = Forward.RotateAngleAxis(90.f, FVector::UpVector);
    UE_LOG(LogTemp, Display, TEXT("[MonsterDeath] 玩家位置 %s；5 只怪刷在正前方 1000 处、左右各展开"),
        *Base.ToCompactString());

    // 自 main 并入：路径改成完整包名（中文目录照抄；老英文路径 /Game/AI/BP_* 仍在，但这里跟 main 走）
    const TCHAR* Names[] = {TEXT("/Game/怪物/普通怪物/苔石守卫/BP_苔石守卫"), TEXT("/Game/怪物/普通怪物/幽蓝墓卫/BP_幽蓝墓卫"), TEXT("/Game/怪物/区域首领/日轮圣卫/BP_日轮圣卫"),
        TEXT("/Game/怪物/区域首领/深庭典狱长/BP_深庭典狱长"), TEXT("/Game/怪物/隐藏首领/无冕之王/BP_无冕之王")};
    const int32 Count = UE_ARRAY_COUNT(Names);
    for (int32 Index=0; Index<Count; ++Index)
    {
        const FString Package=Names[Index];
        const FString Name=FPaths::GetCleanFilename(Package);
        const FString Path=FString::Printf(TEXT("%s.%s_C"),*Package,*Name);
        UClass* Class=LoadClass<ARuinsPatrolGuard>(nullptr,*Path);
        if (!Class) { UE_LOG(LogTemp,Error,TEXT("Death test missing %s"),*Name);continue; }
        const FVector SpawnLocation = Base + Forward * 1000.f
            + Right * ((Index - (Count-1)*0.5f) * 350.f) + FVector(0.f, 0.f, 20.f);
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
        auto* Enemy=World->SpawnActor<ARuinsPatrolGuard>(Class, SpawnLocation, (-Forward).Rotation(), Params);
        if (!Enemy || !Enemy->DeathAnimation)
        {
            UE_LOG(LogTemp,Error,TEXT("Death test unconfigured %s（DeathAnimation=%s）"),*Name,
                (Enemy && Enemy->DeathAnimation) ? TEXT("有") : TEXT("<无>"));
            continue;
        }
        UE_LOG(LogTemp,Display,TEXT("[MonsterDeath] %s 刷在 %s"),*Name,*SpawnLocation.ToCompactString());
        UGameplayStatics::ApplyDamage(Enemy,Enemy->Health+1,nullptr,nullptr,nullptr);
        const float Repeat=UGameplayStatics::ApplyDamage(Enemy,100,nullptr,nullptr,nullptr);
        auto* Instance=Enemy->GetMesh()->GetSingleNodeInstance();
        const bool Started=Enemy->Health==0 && Repeat==0 && !Enemy->GetController() && Instance
            && Instance->GetCurrentAsset()==Enemy->DeathAnimation && !Instance->IsLooping();
        auto Ref=TWeakObjectPtr<ARuinsPatrolGuard>(Enemy);
        const float Duration=Enemy->DeathAnimation->GetPlayLength();
        FTimerHandle Mid, End;
        World->GetTimerManager().SetTimer(Mid,FTimerDelegate::CreateLambda([Ref,Name,Started,Duration](){
            const bool Playing=Ref.IsValid() && Ref->GetMesh()->GetPosition()>Duration*.55f;
            UE_LOG(LogTemp,Display,TEXT("MonsterDeath %s interrupted=%d playing=%d"),*Name,Started,Playing);
        }), Duration*.8f,false);
        World->GetTimerManager().SetTimer(End,FTimerDelegate::CreateLambda([Ref,Name](){
            UE_LOG(LogTemp,Display,TEXT("MonsterDeath %s removed=%d"),*Name,!Ref.IsValid());
        }),Duration+.4f,false);
    }
}
FAutoConsoleCommandWithWorld TestCommand(TEXT("Ruins.TestMonsterDeaths"),TEXT("Exercise five lethal hits in a disposable game session."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World){
        if (!World || !World->IsGameWorld() || !World->GetAuthGameMode()) return;
        FTimerHandle Handle;
        World->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateStatic(&ExerciseMonsterDeaths,World),2.f,false);
    }));
}
#endif
