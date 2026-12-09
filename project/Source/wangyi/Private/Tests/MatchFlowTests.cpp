#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/EngineBaseTypes.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Game/TeamMatchGameState.h"
#include "Player/MatchPlayerState.h"
#include "Characters/CombatCharacter.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/DamageEvents.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatDamageTest, "Wangyi.Combat.AuthoritativeDamage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatDamageTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Test world"), World)) return false;


    ATeamMatchGameState* State = World->SpawnActor<ATeamMatchGameState>();
    if (TestNotNull(TEXT("Match state"), State))
    {
        State->AddTeamScore(ETeam::T, 1);
        State->AddTeamScore(ETeam::CT, 2);
        TestEqual(TEXT("T score independent"), State->GetTeamScore(ETeam::T), 1);
        TestEqual(TEXT("CT score independent"), State->GetTeamScore(ETeam::CT), 2);
        State->AddTeamScore(ETeam::None, 10);
        TestEqual(TEXT("Draw does not award either team"), State->GetTeamScore(ETeam::CT), 2);
        State->SetTeamScore(ETeam::T, -5);
        TestEqual(TEXT("Score cannot become negative"), State->GetTeamScore(ETeam::T), 0);

        AMatchPlayerState* TPlayer = World->SpawnActor<AMatchPlayerState>();
        AMatchPlayerState* CTPlayer = World->SpawnActor<AMatchPlayerState>();
        if (TestNotNull(TEXT("T player"), TPlayer) && TestNotNull(TEXT("CT player"), CTPlayer))
        {
            TPlayer->Team = ETeam::T;
            CTPlayer->Team = ETeam::CT;
            State->PlayerArray.AddUnique(TPlayer);
            State->PlayerArray.AddUnique(CTPlayer);
            TestEqual(TEXT("T roster"), State->GetTeamPlayerCount(ETeam::T), 1);
            TestEqual(TEXT("CT roster"), State->GetTeamPlayerCount(ETeam::CT), 1);
            State->PlayerArray.Remove(TPlayer);
            TestEqual(TEXT("Removed player is not counted"), State->GetTeamPlayerCount(ETeam::T), 0);
        }
    }

    // 引擎 APawn::ShouldTakeDamage 的判定是：
    //   (GetLocalRole() < ROLE_Authority) || !CanBeDamaged() || !GetWorld()->GetAuthGameMode() || (Damage == 0.f)
    // 不通过就 return 0 —— 也就是说「世界没有 authority GameMode 时，Pawn 受伤一律为 0」。
    // UWorld::CreateWorld 造出来的裸世界没有 GameMode，于是这里的伤害断言会静默全为 0
    // （不是游戏代码的问题，是夹具缺一个 GameMode）。故先补一个最简 authority GameMode：
    // 不调用 InitGame、不建对局，只为满足引擎那条前置判定。
    UGameInstance* GameInstance = NewObject<UGameInstance>(World);
    World->SetGameInstance(GameInstance);
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestTrue(TEXT("Authority GameMode installed"), World->SetGameMode(FURL())))
    {
        World->DestroyWorld(false);
        return false;
    }

    ACombatCharacter* Character = World->SpawnActor<ACombatCharacter>();
    if (TestNotNull(TEXT("Damage target"), Character))
    {
        FDamageEvent Damage;
        TestEqual(TEXT("Negative damage ignored"), Character->TakeDamage(-10.f, Damage, nullptr, nullptr), 0.f);
        TestEqual(TEXT("Health unchanged"), Character->Health, 100.f);
        TestEqual(TEXT("Normal damage applied"), Character->TakeDamage(25.f, Damage, nullptr, nullptr), 25.f);
        TestEqual(TEXT("Health reduced"), Character->Health, 75.f);
        TestEqual(TEXT("Lethal damage clamped"), Character->TakeDamage(100.f, Damage, nullptr, nullptr), 75.f);
        TestEqual(TEXT("Dead health is zero"), Character->Health, 0.f);
        TestEqual(TEXT("Repeated lethal hit ignored"), Character->TakeDamage(100.f, Damage, nullptr, nullptr), 0.f);
    }
    World->DestroyWorld(false);
    return true;
}
#endif
