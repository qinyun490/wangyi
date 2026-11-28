#if WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/RuinsRitual.h"
#include "EngineUtils.h"
#include "Engine/LevelStreaming.h"
#include "TimerManager.h"

// Run in a disposable standalone profile, with both boss chances set to 1.
static FAutoConsoleCommandWithWorld BossRouteQA(TEXT("Ruins.VerifyBossRoutes"),TEXT("Observe both bosses in the authored ruins map"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if(!World || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(),TEXT("BossRouteQA")))return;
    for(auto* Level:World->GetStreamingLevels())if(Level)
    {
        Level->SetShouldBeLoaded(true);
        Level->SetShouldBeVisible(true);
    }
    auto Starts=MakeShared<TMap<FString,FVector>>();
    auto Moving=MakeShared<TSet<FString>>();
    auto Samples=MakeShared<int32>(0);
    auto Offered=MakeShared<bool>(false);
    FTimerHandle Timer;
    World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateLambda([World,Starts,Moving,Samples,Offered]()
    {
        ++*Samples;
        int Altars=0;
        ARuinsCoreAltar* Sun=nullptr;
        ARuinsCoreAltar* Vault=nullptr;
        for(TActorIterator<ARuinsCoreAltar> It(World);It;++It)
        {
            ++Altars;
            (It->IsDungeon()?Vault:Sun)=*It;
            if(*Samples==5)UE_LOG(LogTemp,Display,TEXT("BossRouteQA altar dungeon=%d at %s"),It->IsDungeon(),*It->GetActorLocation().ToString());
        }
        for(TActorIterator<ARuinsPatrolGuard> It(World);It;++It)
        {
            if(!It->SpawnSlot.StartsWith(TEXT("Boss/")))continue;
            if(It->EncounterState!=ERuinsGuardState::Patrol || !It->GetPatrolTarget())continue;
            if(!Starts->Contains(It->SpawnSlot))Starts->Add(It->SpawnSlot,It->GetActorLocation());
            if(FVector::Dist2D(Starts->FindChecked(It->SpawnSlot),It->GetActorLocation())>100)
                Moving->Add(It->SpawnSlot);
        }
        auto* Mode=World->GetAuthGameMode<ARuinsMapGameMode>();
        auto* Player=Mode?Cast<ARuinsMapCharacter>(Mode->GetRunPlayer()):nullptr;
        if(!*Offered && Sun && Vault && Player && Moving->Num()==2)
        {
            *Offered=true;
            auto* Bag=Player->FindComponentByClass<UInventoryComponent>();
            const FVector Home=Player->GetActorLocation();
            Player->SetActorLocation(Sun->GetActorLocation()+FVector(-75,0,90));
            const int32 Core=Bag->AddItemAuto(TEXT("B01SolarCore"));
            Player->ToggleStorage();
            const bool Dropped=Player->DropAtFeet(Bag,Core);
            Player->CloseStorage();
            UE_LOG(LogTemp,Display,TEXT("BossRouteQA handoff drop=%d sunLit=%d"),Dropped,Mode->IsAltarLit(false));
            Player->SetActorLocation(Vault->GetActorLocation()+FVector(-75,0,90));
            Bag->AddItemAuto(TEXT("B02VaultCore"));
            Vault->Offer(Player);
            Player->SetActorLocation(Home);
        }
        const bool Done=Altars==2 && Moving->Num()==3 && Mode && Mode->IsAltarLit(false) && Mode->IsAltarLit(true);
        if(Done || *Samples>=45)
        {
            UE_LOG(LogTemp,Display,TEXT("BossRouteQA result=%s altars=%d observed=%d patrolling=%d"),Done?TEXT("PASS"):TEXT("FAIL"),Altars,Starts->Num(),Moving->Num());
            FPlatformMisc::RequestExit(false);
        }
    }),1.f,true,2.f);
}));
#endif
