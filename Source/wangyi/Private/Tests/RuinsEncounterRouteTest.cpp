#if WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Game/RuinsMapGameMode.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "TimerManager.h"

namespace
{
// Standalone regression. Use a disposable profile and -EncounterRouteQA.
struct FEncounterRouteProbe
{
    TWeakObjectPtr<ARuinsPatrolGuard> Mage;
    FVector Home, PlayerStart, CastPosition;
    int32 Stage = 0;
    double Deadline = 0;
    bool bSawChase = false;
    bool bSawRetreat = false;
    bool bSawReturn = false;

    bool Place(UWorld* World, ACombatCharacter* Player)
    {
        auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        if (!Nav) return false;
        TArray<ARuinsPatrolPoint*> Route;
        for (TActorIterator<ARuinsPatrolPoint> It(World); It; ++It)
            if (It->Route == TEXT("D02")) Route.Add(*It);
        if (Route.Num() < 2) return false;
        Route.Sort([](const ARuinsPatrolPoint& A,const ARuinsPatrolPoint& B){ return A.Order < B.Order; });
        auto* Class = LoadClass<ARuinsPatrolGuard>(nullptr,TEXT("/Game/怪物/普通怪物/幽蓝墓卫/BP_幽蓝墓卫.BP_幽蓝墓卫_C"));
        for (int32 I = 0; I < Route.Num(); ++I)
        {
            FNavLocation Base, Goal;
            FVector HitLocation;
            if (!Nav->ProjectPointToNavigation(Route[I]->GetActorLocation(),Base,FVector(90,90,160))) continue;
            // Pick a clear sight line longer than the mage's cast range but inside its detection range.
            const FVector Lift(0,0,Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
            for (int32 Yaw = 0; Yaw < 360; Yaw += 45)
            {
                const FVector At = Base.Location + FRotator(0,Yaw,0).Vector()*1180;
                if (!Nav->ProjectPointToNavigation(At,Goal,FVector(60,60,100)) ||
                    Nav->NavigationRaycast(World,Base.Location,Goal.Location,HitLocation) ||
                    World->LineTraceTestByChannel(Base.Location+Lift,Goal.Location+Lift,ECC_Visibility)) continue;
                Mage = ARuinsPatrolGuard::SpawnOnRoute(Route[I]->GetLevel(),Class,Route,I,TEXT("QA/Caster"));
                if (!Mage.IsValid()) continue;
                Home = Mage->GetActorLocation();
                PlayerStart = Player->GetActorLocation();
                Player->SetActorLocation(Goal.Location+Lift);
                return true;
            }
        }
        return false;
    }

    void Sample(UWorld* World)
    {
        auto* Mode = World->GetAuthGameMode<ARuinsMapGameMode>();
        auto* Player = Mode ? Mode->GetRunPlayer() : nullptr;
        if (World->GetTimeSeconds() > Deadline)
        {
            UE_LOG(LogTemp,Error,TEXT("EncounterRouteQA FAIL stage=%d chase=%d retreat=%d return=%d"),Stage,bSawChase,bSawRetreat,bSawReturn);
            FPlatformMisc::RequestExitWithStatus(false,1);
            return;
        }
        if (!Player) return;
        if (Stage == 0)
        {
            if (Place(World,Player)) ++Stage;
            return;
        }
        auto* Guard = Mage.Get();
        auto* AI = Guard ? Cast<AAIController>(Guard->GetController()) : nullptr;
        auto* Board = AI ? AI->GetBlackboardComponent() : nullptr;
        if (!Board) return;
        switch (Stage)
        {
        case 1:
            bSawChase |= Board->GetValueAsBool(TEXT("NeedsApproach")) && Guard->GetVelocity().Size2D() > 10;
            if (bSawChase && Guard->EncounterState == ERuinsGuardState::Attacking)
            {
                CastPosition = Guard->GetActorLocation();
                const FVector TowardPlayer = (Player->GetActorLocation()-CastPosition).GetSafeNormal2D();
                Player->SetActorLocation(CastPosition+TowardPlayer*180);
                ++Stage;
            }
            break;
        case 2:
            bSawRetreat |= Board->IsVectorValueSet(TEXT("RetreatLocation")) && !Board->GetValueAsBool(TEXT("StrikeReady")) &&
                Guard->GetVelocity().Size2D() > 10;
            if (bSawRetreat && Guard->GetDistanceTo(Player) > 260)
            {
                Player->SetActorLocation(PlayerStart);
                ++Stage;
            }
            break;
        case 3:
            bSawReturn |= Board->GetValueAsBool(TEXT("ReturnRequired"));
            if (bSawReturn && Guard->EncounterState == ERuinsGuardState::Patrol &&
                FVector::Dist2D(Home,Guard->GetActorLocation()) < 180)
            {
                UE_LOG(LogTemp,Display,TEXT("EncounterRouteQA PASS chase, cast, cooldown retreat, return and patrol"));
                FPlatformMisc::RequestExit(false);
            }
            break;
        }
    }
};
FAutoConsoleCommandWithWorld VerifyEncounterRoute(TEXT("Ruins.VerifyEncounterRoute"),TEXT("Verify guard decisions on the ruins navmesh"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(),TEXT("EncounterRouteQA"))) return;
    auto Probe = MakeShared<FEncounterRouteProbe>();
    Probe->Deadline = World->GetTimeSeconds()+50;
    FTimerHandle Handle;
    World->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateLambda([World,Probe]{ Probe->Sample(World); }), .08f,true,2.f);
}));
}
#endif
