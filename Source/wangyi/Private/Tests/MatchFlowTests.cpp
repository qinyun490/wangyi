#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Game/TeamMatchGameState.h"
#include "Player/MatchPlayerState.h"
#include "Characters/CombatCharacter.h"
#include "Engine/DamageEvents.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchStateTest, "Wangyi.Match.StateAndDamage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMatchStateTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Test world"), World)) return false;


    // APawn::ShouldTakeDamage requires an authoritative game mode in UE 5.7.
    World->SetGameInstance(NewObject<UGameInstance>());
    FURL URL;
    URL.AddOption(TEXT("game=/Script/Engine.GameModeBase"));
    const bool bModeReady = World->SetGameMode(URL);
    World->SetGameInstance(nullptr);
    if (!TestTrue(TEXT("Authoritative damage world"), bModeReady)) { World->DestroyWorld(false); return false; }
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