#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "UI/RuinsStorageView.h"
#include "Widgets/SWidget.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGridStorageTest,"Wangyi.Inventory.GridAndDrag",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FGridStorageTest::RunTest(const FString&)
{
    auto* GI=NewObject<UGameInstance>();
    auto* Q=NewObject<URuinsQuests>(GI);
    const FString Slot=TEXT("GridTest_")+FGuid::NewGuid().ToString();
    FindFProperty<FStrProperty>(Q->GetClass(),TEXT("ProfileSlot"))->SetPropertyValue_InContainer(Q,Slot);
    Q->State=NewObject<URuinsQuestSave>(Q);Q->State->GridVersion=1;
    Q->Warehouse=NewObject<UInventoryComponent>(Q);Q->Safe=NewObject<UInventoryComponent>(Q);
    Q->CampPack=NewObject<UInventoryComponent>(Q);
    auto* Bag=NewObject<UInventoryComponent>(Q);
    Bag->GridWidth=3;Bag->GridHeight=1;
    TestTrue(TEXT("Enter isolated raid"),Q->BeginRun(Bag));
    const auto Sword=FName(TEXT("SurveyBlade")),Vest=FName(TEXT("StoneVest"));
    const int UID=Q->Safe->AddItemToGrid(Sword,0,0);
    TestFalse(TEXT("2x2 cannot fit a 3x1 strip"),Bag->CanPlaceInGrid(Vest,false,0,0));
    const int V=Q->Safe->AddItemToGrid(Vest,1,0);
    TestFalse(TEXT("Vest rejected from helmet"),Bag->CanTransfer(Q->Safe,V,false,{},3));
    TestTrue(TEXT("Vest fits armor"),Bag->CanTransfer(Q->Safe,V,false,{},2));
    FStorageView Screen;
    auto Panel=Screen.Make(Q,Bag,FSimpleDelegate());
    auto Grid=Screen.FocusTarget.Pin();
    const FGeometry G=FGeometry::MakeRoot(FVector2f(900,590),FSlateLayoutTransform());
    TSet<FKey> Buttons{EKeys::LeftMouseButton};
    auto Mouse=[&](FVector2D P){return FPointerEvent(0,P,P,Buttons,EKeys::LeftMouseButton,0,FModifierKeysState());};
    auto Drag=[&](){
        Grid->OnMouseButtonDown(G,Mouse({45,405}));
        Grid->OnMouseMove(G,Mouse({231,120}));
    };
    auto R=[&](){Grid->OnKeyDown(G,FKeyEvent(EKeys::R,FModifierKeysState(),0,false,0,0));};
    Drag();R();Grid->OnMouseButtonUp(G,Mouse({231,120}));
    FInventoryItem I;
    TestTrue(TEXT("R forces illegal vertical preview; release at same cell leaves source"),Q->Safe->FindItem(UID,I) && !I.bRotated && Bag->Contents().IsEmpty());
    Drag();R();R();Grid->OnMouseButtonUp(G,Mouse({231,120}));
    const auto Items=Bag->Contents();
    TestTrue(TEXT("Auto rotated over strip, R twice restores horizontal, valid release moves once"),Items.Num()==1 && Items[0].bRotated && !Q->Safe->FindItem(UID,I));
    if(Items.Num()==1){
        Bag->GridWidth=4;
        TestTrue(TEXT("Overlap own old cells allowed"),Bag->Transfer(Bag,Items[0].UID,true,{1,0},INDEX_NONE));
        TestFalse(TEXT("Adjacent square outside grid rejected"),Bag->Transfer(Bag,Items[0].UID,true,{2,0},INDEX_NONE));
    }
    TestTrue(TEXT("Successful extraction returns pack"),Q->Finish(true,Bag));
    TestTrue(TEXT("Returns rotated geometry, no auto deposit"),Q->State->PackItems.Num()==1 && Q->State->WarehouseItems.IsEmpty());
    TestTrue(TEXT("Next raid gets loadout"),Q->BeginRun(Bag));
    TestTrue(TEXT("Loss keeps safe only"),Q->Finish(false,Bag) && Q->State->PackItems.IsEmpty() && Q->State->SafeItems.Num()==1);
    auto* Old=NewObject<UInventoryComponent>();Old->GridWidth=1;Old->GridHeight=3;
    TestFalse(TEXT("2x2 cannot fit the requested 1x3 space"),Old->CanPlaceInGrid(Vest,false,0,0));
    Old->GridWidth=3;Old->GridHeight=1;
    const int Auto=Old->AddItemAuto(Sword);
    TestTrue(TEXT("Pickup tries second orientation"),Old->FindItem(Auto,I) && I.bRotated);
    UGameplayStatics::DeleteGameInSlot(Slot,0);
    return true;
}
#endif

