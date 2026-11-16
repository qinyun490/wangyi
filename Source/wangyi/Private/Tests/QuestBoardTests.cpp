#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "UI/QuestBoardScreen.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "Components/Button.h"
#include "Components/VerticalBox.h"
#include "Components/TextBlock.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FVerifyQuestBoard,FAutomationTestBase*,Test);
bool FVerifyQuestBoard::Update()
{
    UWorld* World=GEditor->PlayWorld;
    if(!World){Test->AddError(TEXT("Missing PIE world"));return true;}
    auto* Hub=World->GetAuthGameMode<AQuestHubMode>();
    auto* Q=NewObject<URuinsQuests>(World->GetGameInstance());
    Q->State=NewObject<URuinsQuestSave>(Q);Q->Warehouse=NewObject<UInventoryComponent>(Q);
    Q->List=NewObject<URuinsQuestList>(Q);
    FString Slot=TEXT("QuestBoardTest_")+FGuid::NewGuid().ToString();
    FindFProperty<FStrProperty>(Q->GetClass(),TEXT("ProfileSlot"))->SetPropertyValue_InContainer(Q,Slot);
    FRuinsQuest A;A.ID=TEXT("Delivery");A.Title=FText::FromName(A.ID);A.Goal=EQuestGoal::Deliver;
    A.Item=TEXT("RuinsShard");A.Count=3;A.Reward=21;
    FRuinsQuest B;B.ID=TEXT("Next");B.Title=FText::FromName(B.ID);
    FQuestRequirement R;R.IDs={A.ID};B.Requires.Add(R);
    FRuinsQuest Hidden=B;Hidden.ID=TEXT("Secret");Hidden.bHidden=true;
    Q->List->Quests={A,B,Hidden};
    Q->Warehouse->AddItemAuto(A.Item,4);Q->State->WarehouseItems=Q->Warehouse->Contents();
    auto* Screen=CreateWidget<UQuestBoardScreen>(World,LoadClass<UQuestBoardScreen>(nullptr,TEXT("/Game/Quests/UI/WBP_QuestBoard.WBP_QuestBoard_C")));
    if(!Test->TestNotNull(TEXT("Board asset loads"),Screen))return true;
    Screen->AddToViewport(100);Screen->Open(Q,Hub,FString());
    auto* Details=Screen->Detail.Get();
    Test->TestEqual(TEXT("Hidden locked quest excluded"),Screen->QuestList->GetChildrenCount(),2);
    auto Choose=[&](int32 Index){auto* Row=Cast<UQuestBoardRow>(Screen->QuestList->GetChildAt(Index));if(Row)Row->SelectButton->OnClicked.Broadcast();else Test->AddError(TEXT("Missing selectable row"));};
    Choose(1);
    Test->TestTrue(TEXT("Locked detail shows prerequisite"),Details->Conditions->GetText().ToString().Contains(A.Title.ToString()));
    Test->TestFalse(TEXT("Locked accept disabled"),Details->AcceptButton->GetIsEnabled());
    Choose(0);Details->AcceptButton->OnClicked.Broadcast();
    Test->TestTrue(TEXT("Accept commits selected ID"),Q->State->Active==A.ID);
    Details->AbandonButton->OnClicked.Broadcast();
    Test->TestTrue(TEXT("First click requests confirmation"),Details->KeepButton->IsVisible() && Q->State->Active==A.ID);
    Details->KeepButton->OnClicked.Broadcast();
    Test->TestFalse(TEXT("Cancel dismisses confirmation"),Details->KeepButton->IsVisible());
    Test->TestTrue(TEXT("Delivery button available"),Details->ClaimButton->GetIsEnabled());
    Details->ClaimButton->OnClicked.Broadcast();Details->ClaimButton->OnClicked.Broadcast();
    Test->TestEqual(TEXT("Reward paid once"),Q->State->Credits,21);
    Test->TestEqual(TEXT("Items consumed by existing quest logic"),Q->Warehouse->GetGridItems()[0].StackCount,1);
    Test->TestEqual(TEXT("Hidden quest now visible"),Screen->QuestList->GetChildrenCount(),3);
    Test->TestTrue(TEXT("Unlock feedback"),Screen->NoticeText->GetText().ToString().Contains(B.Title.ToString()));
    Choose(1);Details->AcceptButton->OnClicked.Broadcast();Choose(2);
    Test->TestFalse(TEXT("One active task enforced"),Details->AcceptButton->GetIsEnabled());
    Choose(1);Details->AbandonButton->OnClicked.Broadcast();Details->AbandonButton->OnClicked.Broadcast();
    Test->TestTrue(TEXT("Confirmed abandonment clears active slot"),Q->State->Active.IsNone());
    auto Saved=Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    Test->TestTrue(TEXT("Completion and currency persisted"),Saved && Saved->Completed.Contains(A.ID) && Saved->Credits==21);
    Screen->RemoveFromParent();
    UGameplayStatics::DeleteGameInSlot(Slot,0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FQuestBoardTest,"Wangyi.Quests.DesignerBoard",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FQuestBoardTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Quests/L_QuestHub")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyQuestBoard(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif

