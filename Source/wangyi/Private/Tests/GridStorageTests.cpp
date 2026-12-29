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
    TestTrue(TEXT("Enter isolated raid"),Q->BeginRun(Bag));
    // BeginRun 会按成长配置设置容量。这里单独构造一条 3×1 空隙和可容纳两件装备的来源。
    Bag->GridWidth=3;Bag->GridHeight=1;
    Q->Safe->GridWidth=3;Q->Safe->GridHeight=3;
    const auto Sword=FName(TEXT("SurveyBlade")),Vest=FName(TEXT("StoneVest"));
    const int UID=Q->Safe->AddItemToGrid(Sword,0,0);
    TestFalse(TEXT("2x2 cannot fit a 3x1 strip"),Bag->CanPlaceInGrid(Vest,false,0,0));
    const int V=Q->Safe->AddItemToGrid(Vest,1,0);
    TestFalse(TEXT("Vest rejected from helmet"),Bag->CanTransfer(Q->Safe,V,false,{},3));
    TestTrue(TEXT("Vest fits armor"),Bag->CanTransfer(Q->Safe,V,false,{},2));

    // A relic fragment keeps its per-cell cap of 10.  A partial merge still
    // fills the target first, while the overflow becomes a second stack.
    auto* FragmentSource=NewObject<UInventoryComponent>(Q);
    auto* FragmentDest=NewObject<UInventoryComponent>(Q);
    FInventoryItem Target,Overflow;
    FragmentSource->GridWidth=FragmentDest->GridWidth=3;
    FragmentSource->GridHeight=FragmentDest->GridHeight=1;
    const int32 SourceUID=FragmentSource->AddItemToGrid(TEXT("RuinsShard"),0,0,7);
    const int32 DestUID=FragmentDest->AddItemToGrid(TEXT("RuinsShard"),0,0,8);
    auto* UnderSource=NewObject<UInventoryComponent>(Q);
    auto* UnderDest=NewObject<UInventoryComponent>(Q);
    UnderSource->GridWidth=UnderDest->GridWidth=2;UnderSource->GridHeight=UnderDest->GridHeight=1;
    const int32 UnderUID=UnderSource->AddItemToGrid(TEXT("RuinsShard"),0,0,1);
    const int32 UnderTarget=UnderDest->AddItemToGrid(TEXT("RuinsShard"),0,0,8);
    TestTrue(TEXT("Under-cap fragments remain mergeable"),UnderDest->Transfer(UnderSource,UnderUID,false,{0,0},INDEX_NONE));
    TestTrue(TEXT("Under-cap merge preserves the combined count"),UnderDest->FindItem(UnderTarget,Target) && Target.StackCount==9);
    const int32 ExactUID=UnderSource->AddItemToGrid(TEXT("RuinsShard"),0,0,1);
    TestTrue(TEXT("Exact-cap fragments merge into one cell"),UnderDest->Transfer(UnderSource,ExactUID,false,{0,0},INDEX_NONE));
    TestTrue(TEXT("Exact-cap merge keeps ten and removes the source"),UnderDest->FindItem(UnderTarget,Target)
        && Target.StackCount==10 && UnderSource->Contents().IsEmpty() && UnderDest->Contents().Num()==1);
    FragmentDest->GridWidth=1;
    TestFalse(TEXT("No space rejects overflow preview"),FragmentDest->CanTransfer(FragmentSource,SourceUID,false,{0,0},INDEX_NONE));
    TestFalse(TEXT("No space rejects overflow transfer"),FragmentDest->Transfer(FragmentSource,SourceUID,false,{0,0},INDEX_NONE));
    TestTrue(TEXT("Rejected transfer preserves both stacks"),FragmentSource->FindItem(SourceUID,Overflow) && Overflow.StackCount==7
        && FragmentDest->FindItem(DestUID,Target) && Target.StackCount==8);
    FragmentDest->GridWidth=3;
    TestTrue(TEXT("Overflow transfer is accepted"),FragmentDest->Transfer(FragmentSource,SourceUID,false,{0,0},INDEX_NONE));
    TestTrue(TEXT("Target stack is filled to ten"),FragmentDest->FindItem(DestUID,Target) && Target.StackCount==10);
    TestTrue(TEXT("Overflow occupies another insurance cell"),FragmentDest->GetGridItems().Num()==2
        && FragmentDest->GetGridItems()[1].StackCount==5);
    TestTrue(TEXT("Source stack is consumed after cross-container split"),FragmentSource->GetGridItems().IsEmpty());

    auto* SameGrid=NewObject<UInventoryComponent>(Q);
    SameGrid->GridWidth=3;SameGrid->GridHeight=1;
    const int32 First=SameGrid->AddItemToGrid(TEXT("RuinsShard"),0,0,8);
    const int32 Second=SameGrid->AddItemToGrid(TEXT("RuinsShard"),1,0,7);
    TestTrue(TEXT("Same safe can split an over-cap merge"),SameGrid->Transfer(SameGrid,First,false,{1,0},INDEX_NONE));
    TestTrue(TEXT("Same safe keeps five in the source cell"),SameGrid->FindItem(First,Overflow) && Overflow.StackCount==5);
    TestTrue(TEXT("Same safe fills the target cell"),SameGrid->FindItem(Second,Target) && Target.StackCount==10);
    FStorageView Screen;
    auto Panel=Screen.Make(Q,Bag,FSimpleDelegate());
    auto Grid=Screen.FocusTarget.Pin();
    const FGeometry G=FGeometry::MakeRoot(FVector2f(900,590),FSlateLayoutTransform());
    TSet<FKey> Buttons{EKeys::LeftMouseButton};
    auto Mouse=[&](FVector2D P){return FPointerEvent(0,P,P,Buttons,EKeys::LeftMouseButton,0,FModifierKeysState());};
    const FName Shard = TEXT("RuinsShard");
    const int32 FromUID = Bag->AddItemToGrid(Shard, 0, 0, 6);
    const int32 ToUID = Bag->AddItemToGrid(Shard, 1, 0, 8);
    FInventoryItem Stack;
    Grid->OnMouseButtonDown(G, Mouse({231,120}));
    Grid->OnMouseMove(G, Mouse({275,120}));
    TestTrue(TEXT("Hover leaves both stacks unchanged"), Bag->FindItem(FromUID,Stack) && Stack.StackCount==6
        && Bag->FindItem(ToUID,Stack) && Stack.StackCount==8);
    Grid->OnMouseButtonUp(G, Mouse({275,120}));
    TestTrue(TEXT("Partial drag keeps the source UID and cell"), Bag->FindItem(FromUID,Stack) && Stack.StackCount==4 && Stack.GridX==0);
    TestTrue(TEXT("Partial drag tops up the target UID"), Bag->FindItem(ToUID,Stack) && Stack.StackCount==10);
    TestFalse(TEXT("A full stack accepts nothing"), Bag->MoveDraggedItem(Bag,FromUID,false,{1,0},INDEX_NONE));
    Bag->ClearInventory();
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

