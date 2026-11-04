#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Characters/RuinsMapCharacter.h"
#include "Game/RuinsMapGameMode.h"
#include "Game/MatchGameMode.h"
#include "Player/MatchPlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/PlayerState.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsMapInitialSpawnTest, "Wangyi.MapIntegration.InitialPlayerSpawn", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRuinsMapInitialSpawnTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    ARuinsMapGameMode* Mode = World->SpawnActor<ARuinsMapGameMode>();
    AMatchGameMode* OriginalMode = World->SpawnActor<AMatchGameMode>();
    APlayerStart* Start = World->SpawnActor<APlayerStart>(FVector(1000.f, 2000.f, 300.f), FRotator(0.f, 45.f, 0.f));
    AMatchPlayerController* Controller = World->SpawnActor<AMatchPlayerController>();
    if (!Mode || !OriginalMode || !Start || !Controller)
    {
        AddError(TEXT("Could not create initial-spawn fixture"));
        World->DestroyWorld(false);
        return false;
    }
    Controller->SetAsLocalPlayerController();
    // Login normally supplies PlayerState; this isolated world has no GameSession.
    Controller->SetPlayerState(World->SpawnActor<APlayerState>());
    // This unstarted test world does not execute the login initialization pass.
    // Reproduce APlayerController::PostInitializeComponents without spawning a spectator pawn.
    Controller->StateName = NAME_Spectating;
    TestTrue(TEXT("Fixture reproduces the engine's initial Spectating state"), Controller->IsInState(NAME_Spectating));
    TestNull(TEXT("New player has no game pawn"), Controller->GetPawn());
    TestFalse(TEXT("Other match modes retain their spectator restart policy"), OriginalMode->PlayerCanRestart(Controller));
    TestFalse(TEXT("Missing controller cannot spawn"), Mode->PlayerCanRestart(nullptr));
    TestTrue(TEXT("Map allows the ready player's first spawn from Spectating"), Mode->PlayerCanRestart(Controller));

    // Exercise the engine login entry point, not a direct SpawnActor/Possess shortcut.
    Mode->HandleStartingNewPlayer(Controller);
    ARuinsMapCharacter* Pawn = Cast<ARuinsMapCharacter>(Controller->GetPawn());
    if (TestNotNull(TEXT("Starting a player creates RuinsMapCharacter"), Pawn))
    {
        TestTrue(TEXT("Spawned character is possessed by the joining controller"), Pawn->GetController() == Controller);
        TestTrue(TEXT("PlayerStart placement is used"), Pawn->GetActorLocation().Equals(Start->GetActorLocation(), 1.f));
        TestTrue(TEXT("Joining player transitions to Playing"), Controller->IsInState(NAME_Playing));

        AMatchPlayerController* Observer = World->SpawnActor<AMatchPlayerController>();
        Observer->SetPlayerState(World->SpawnActor<APlayerState>());
        Observer->PlayerState->SetIsOnlyASpectator(true);
        TestFalse(TEXT("Explicit spectator-only player is still rejected"), Mode->PlayerCanRestart(Observer));
        Mode->HandleStartingNewPlayer(Observer);
        TestNull(TEXT("Spectator-only login does not create a game pawn"), Observer->GetPawn());

        TestTrue(TEXT("Spawned character can enter the extraction run"), Mode->StartRun(Pawn));
        TestFalse(TEXT("Active run cannot respawn its player"), Mode->PlayerCanRestart(Controller));
        Mode->HandleStartingNewPlayer(Controller);
        TestTrue(TEXT("A repeated starting-player request keeps the active pawn"), Controller->GetPawn() == Pawn);
        Mode->FinishRun(EExtractionResult::TimedOut);
        TestFalse(TEXT("Finished run cannot respawn through spectator input"), Mode->PlayerCanRestart(Controller));
    }
    World->DestroyWorld(false);
    return true;
}
#endif
