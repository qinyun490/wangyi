#if WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolGuard.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
void ExerciseMonsterDeaths(UWorld* World)
{
    const TCHAR* Names[] = {TEXT("BP_MossGuard"), TEXT("BP_TombGuard"), TEXT("BP_SunSentinel"),
        TEXT("BP_DeepWarden"), TEXT("BP_UncrownedKing")};
    for (int32 Index=0; Index<UE_ARRAY_COUNT(Names); ++Index)
    {
        const FString Name=Names[Index];
        const FString Path=FString::Printf(TEXT("/Game/AI/%s.%s_C"),*Name,*Name);
        UClass* Class=LoadClass<ARuinsPatrolGuard>(nullptr,*Path);
        if (!Class) { UE_LOG(LogTemp,Error,TEXT("Death test missing %s"),*Name);continue; }
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Enemy=World->SpawnActor<ARuinsPatrolGuard>(Class,FVector(Index*450,0,200),FRotator::ZeroRotator,Params);
        if (!Enemy || !Enemy->DeathAnimation) { UE_LOG(LogTemp,Error,TEXT("Death test unconfigured %s"),*Name);continue; }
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
