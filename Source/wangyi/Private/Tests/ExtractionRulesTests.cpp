#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Game/RuinsMapGameMode.h"
#include "Game/MatchedRaidGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/ExtractionActors.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExtractionRulesTest,"Wangyi.Extraction.Rules",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FExtractionRulesTest::RunTest(const FString& Parameters)
{
 const UWorld::InitializationValues Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
 UWorld* World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
 if (!TestNotNull(TEXT("World"),World)) return false;
 AMyCharacter* Player=World->SpawnActor<AMyCharacter>();
 ASurvivalGameMode* Mode=World->SpawnActor<ASurvivalGameMode>();
 if (!TestNotNull(TEXT("Player"),Player) || !TestNotNull(TEXT("Mode"),Mode)) { World->DestroyWorld(false); return false; }
 TestFalse(TEXT("No reward before start"),Mode->AddGold(10));
 TestTrue(TEXT("Start once"),Mode->StartRun(Player));
 TestFalse(TEXT("Cannot restart active run"),Mode->StartRun(Player));
 TestFalse(TEXT("Reject negative gold"),Mode->AddGold(-10));
 TestTrue(TEXT("Gold capped"),Mode->AddGold(2000));
 TestEqual(TEXT("Gold limit"),Mode->Gold,999);
 TestFalse(TEXT("Full wallet rejects pickup"),Mode->AddGold(1));
 Mode->AdvanceRun(119.f);
 TestFalse(TEXT("Exit initially closed"),Mode->bExitOpen);
 Mode->AdvanceRun(1.f);
 TestTrue(TEXT("Exit opens at 120"),Mode->bExitOpen);
 TestEqual(TEXT("No zone means no extraction"),Mode->ExitProgress,0.f);
 Mode->AdvanceRun(240.f);
 TestEqual(TEXT("Timeout fails"),Mode->Result,EExtractionResult::TimedOut);
 TestEqual(TEXT("Timeout loses gold"),Mode->Gold,0);
 TestEqual(TEXT("Timeout banks nothing"),Mode->ExtractedValue,0);
 Mode->FinishRun(EExtractionResult::Extracted);
 TestEqual(TEXT("Outcome immutable"),Mode->Result,EExtractionResult::TimedOut);
 TestFalse(TEXT("No rewards after ending"),Mode->AddGold(10));
 TestFalse(TEXT("No upgrades after ending"),Mode->BuyUpgrade(true));

 UInventoryComponent* Inventory=Player->InventoryComponent;
 UDataTable* Table=NewObject<UDataTable>(Inventory); Table->RowStruct=FItemDefinition::StaticStruct();
 FItemDefinition Definition; Definition.ItemID=TEXT("Relic"); Definition.Type=EItemType::Relic; Definition.ExtractionValue=100;
 Table->AddRow(TEXT("Relic"),Definition); Inventory->ItemTable=Table;
 TestTrue(TEXT("Add relic"),Inventory->AddItemAuto(TEXT("Relic"))!=INDEX_NONE);
 TestEqual(TEXT("Relic value"),Inventory->GetRelicValue(),100);
 ASurvivalGameMode* Success=World->SpawnActor<ASurvivalGameMode>();
 Success->StartRun(Player); Success->AddGold(20); Success->FinishRun(EExtractionResult::Extracted);
 TestEqual(TEXT("Success banks relics"),Success->ExtractedValue,100);
 TestEqual(TEXT("Success keeps wallet"),Success->Gold,20);
 ASurvivalGameMode* Failure=World->SpawnActor<ASurvivalGameMode>();
 Failure->StartRun(Player); Failure->FinishRun(EExtractionResult::Dead);
 TestEqual(TEXT("Death clears inventory"),Inventory->GetGridItems().Num(),0);
 TestEqual(TEXT("Death banks nothing"),Failure->ExtractedValue,0);
 World->DestroyWorld(false); return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMatchedRaidExtractionTest, "Wangyi.Extraction.MatchedRaid",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMatchedRaidExtractionTest::RunTest(const FString& Parameters)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Authority world"), World)) return false;

    auto* Mode = World->SpawnActor<AMatchedRaidGameMode>();
    auto* Exit = World->SpawnActor<AExtractionZone>();
    auto* First = World->SpawnActor<ARuinsMapCharacter>();
    auto* Second = World->SpawnActor<ARuinsMapCharacter>();
    auto* Third = World->SpawnActor<ARuinsMapCharacter>();
    if (!Mode || !Exit || !First || !Second || !Third)
    {
        AddError(TEXT("Failed to spawn the raid fixture"));
        World->DestroyWorld(false);
        return false;
    }
    First->SetActorLocation(FVector::ZeroVector);
    Second->SetActorLocation(FVector(1600,0,0));
    Third->SetActorLocation(FVector(2600,0,0));
    Mode->Result = EExtractionResult::Playing;
    Mode->ExitOpenTime = 0.f;
    Mode->ExtractionDuration = 2.f;
    Mode->RoundDuration = 30.f;
    Mode->Remaining = 30.f;
    for (auto* Pawn : {First, Second, Third})
        Mode->Participants.AddDefaulted_GetRef().Pawn = Pawn;

    TestEqual(TEXT("Guard selects the nearest participant"), Mode->FindRaidTarget(Second->GetActorLocation()),
        static_cast<ACombatCharacter*>(Second));
    Mode->AdvanceRun(1.f);
    TestEqual(TEXT("Only the player in the zone gets progress"), First->GetNetworkExtraction(), .5f);
    TestEqual(TEXT("Other player has no extraction progress"), Second->GetNetworkExtraction(), 0.f);
    Third->Health = 0.f;
    Mode->AdvanceRun(1.f);
    TestEqual(TEXT("First player extracted"), First->GetNetworkRaidOutcome(), uint8(EExtractionResult::Extracted));
    TestEqual(TEXT("Third player died"), Third->GetNetworkRaidOutcome(), uint8(EExtractionResult::Dead));
    TestTrue(TEXT("Second player keeps the raid open"), Mode->IsActiveRaidPlayer(Second));
    TestFalse(TEXT("Extracted player is no longer a guard target"), Mode->IsActiveRaidPlayer(First));
    auto* PreviousController = World->SpawnActor<AMatchedRaidPlayerController>();
    auto* ReconnectingController = World->SpawnActor<AMatchedRaidPlayerController>();
    if (!PreviousController || !ReconnectingController)
    {
        AddError(TEXT("Reconnect controller fixture missing"));
        World->DestroyWorld(false);
        return false;
    }
    auto& Entry = Mode->Participants[1];
    Entry.Seat = 1;
    Mode->SeatByTicket.Add(TEXT("test-seat"), 1);
    PreviousController->Possess(Second);
    Second->Health = 37.f;
    TestTrue(TEXT("Disconnect retains the pawn"), Mode->RetainDisconnectedPawn(PreviousController));
    TestEqual(TEXT("Ticket resolves the abandoned seat"), Mode->FindReconnectSeat(TEXT("test-seat")), 1);
    TestEqual(TEXT("Wrong ticket cannot reconnect"), Mode->FindReconnectSeat(TEXT("other-seat")), INDEX_NONE);
    Mode->SeatByController.Add(ReconnectingController, 1);
    TestEqual(TEXT("A reserved seat rejects a second connection"), Mode->FindReconnectSeat(TEXT("test-seat")), INDEX_NONE);
    Mode->HandleStartingNewPlayer_Implementation(ReconnectingController);
    TestTrue(TEXT("Reconnect possesses the original pawn"), ReconnectingController->GetPawn() == Second);
    TestEqual(TEXT("Reconnect preserves health"), Second->Health, 37.f);
    TestEqual(TEXT("Reconnected seat rejects replay"), Mode->FindReconnectSeat(TEXT("test-seat")), INDEX_NONE);
    Mode->AdvanceRun(28.f);
    TestEqual(TEXT("Remaining player timed out"), Second->GetNetworkRaidOutcome(), uint8(EExtractionResult::TimedOut));
    TestFalse(TEXT("Raid closes after every personal outcome"), Mode->IsRunning());
    World->DestroyWorld(false);
    return true;
}
#endif
