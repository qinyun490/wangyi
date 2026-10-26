#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Game/SurvivalGameMode.h"
#include "MyCharacter.h"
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
#endif
