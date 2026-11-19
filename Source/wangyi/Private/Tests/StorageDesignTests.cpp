#include "Components/Button.h"
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "UI/RuinsStorageView.h"
#include "UI/StorageScreen.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Inventory/InventoryComponent.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/NativeWidgetHost.h"
#include "Kismet/GameplayStatics.h"
#include "Editor.h"

namespace
{
struct FDesignerFixture
{
    TStrongObjectPtr<URuinsQuests> Profile;
    TStrongObjectPtr<UInventoryComponent> Pack;
    TWeakObjectPtr<UStorageScreen> Screen;
    TSharedPtr<SWidget> Panel,Grid;
    FString SaveSlot=TEXT("DesignerDrag_")+FGuid::NewGuid().ToString();
    int32 UID=INDEX_NONE;
};
using FFixtureRef=TSharedPtr<FDesignerFixture>;
}
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FArrangeInventoryDesign,FAutomationTestBase*,Test,FFixtureRef,Fixture);
bool FArrangeInventoryDesign::Update()
{
    UWorld* World=GEditor->PlayWorld;
    if(!World){Test->AddError(TEXT("PIE world missing"));return true;}
    auto* Q=NewObject<URuinsQuests>(World->GetGameInstance());Fixture->Profile.Reset(Q);
    FindFProperty<FStrProperty>(Q->GetClass(),TEXT("ProfileSlot"))->SetPropertyValue_InContainer(Q,Fixture->SaveSlot);
    Q->State=NewObject<URuinsQuestSave>(Q);Q->State->GridVersion=1;
    Q->CampPack=NewObject<UInventoryComponent>(Q);Q->Safe=NewObject<UInventoryComponent>(Q);
    Q->Warehouse=NewObject<UInventoryComponent>(Q);
    // Use camp mode: transfers must pass the production profile and save path.
    auto* Bag=Q->CampPack.Get();Fixture->Pack.Reset(Bag);
    Q->Safe->GridWidth=3;Q->Safe->GridHeight=3;
    Fixture->UID=Q->Safe->AddItemToGrid(TEXT("SurveyBlade"),0,0);
    FStorageView Builder;
    Fixture->Panel=Builder.Make(Q,Bag,FSimpleDelegate());Fixture->Grid=Builder.FocusTarget.Pin();
    World->GetGameViewport()->AddViewportWidgetContent(Fixture->Panel.ToSharedRef(),100);
    for(TObjectIterator<UStorageScreen> It;It;++It)
        if(It->InteractionSurface && It->InteractionSurface->GetContent()==Fixture->Grid){Fixture->Screen=*It;break;}
    auto* Screen=Fixture->Screen.Get();
    if(!Test->TestNotNull(TEXT("Real designer blueprint owns interaction surface"),Screen))return true;
    Q->State->Credits=100;
    auto* Settings=GetMutableDefault<UCampCommerceSettings>();
    TGuardValue<FCampUpgradeCosts> Costs(Settings->StorageCosts,{});
    Settings->StorageCosts.Level2.Add(TEXT("RuinsShard"),3);
    Q->Warehouse->AddItemAuto(TEXT("RuinsShard"),3);
    auto* Upgrade=Cast<UButton>(Screen->GetWidgetFromName(TEXT("UpgradeButton")));
    if(Test->TestNotNull(TEXT("Storage upgrade button"),Upgrade)) Upgrade->OnClicked.Broadcast();
    Test->TestEqual(TEXT("Storage button expands live warehouse"),Q->Warehouse->GridHeight,40);
    auto* ScrollHost=Cast<UNativeWidgetHost>(Screen->GetWidgetFromName(TEXT("WarehouseScrollBar")));
    Test->TestTrue(TEXT("Warehouse scrollbar mounted"),ScrollHost && ScrollHost->GetContent().IsValid());
    auto* Slot=CastChecked<UCanvasPanelSlot>(Screen->PackRegion->Slot);
    Slot->SetPosition({60,80});Slot->SetSize({144,144});
    return true;
}
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDragInInventoryDesign,FAutomationTestBase*,Test,FFixtureRef,Fixture);
bool FDragInInventoryDesign::Update()
{
    if(auto* Screen=Fixture->Screen.Get()){
        const auto& Geometry=Fixture->Grid->GetCachedGeometry();
        const FVector2D Pick=Screen->SafeRegion->GetCachedGeometry().LocalToAbsolute(FVector2D(12,12));
        // A 144px wide 6-column region has 24px cells. Drop in (2,1).
        const FVector2D Drop=Screen->PackRegion->GetCachedGeometry().LocalToAbsolute(FVector2D(60,36));
        auto Mouse=[](FVector2D P){return FPointerEvent(0,P,P,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0,FModifierKeysState());};
        Fixture->Grid->OnMouseButtonDown(Geometry,Mouse(Pick));
        Fixture->Grid->OnMouseMove(Geometry,Mouse(Drop));
        Fixture->Grid->OnMouseButtonUp(Geometry,Mouse(Drop));
        const auto Items=Fixture->Pack->GetGridItems();
        Test->TestTrue(TEXT("Moved and resized grid receives sword at (2,1)"),Items.Num()==1 && Items[0].GridX==2 && Items[0].GridY==1);
        Test->TestTrue(TEXT("Safe relinquishes the transferred instance"),Fixture->Profile->Safe->GetGridItems().IsEmpty());
    }
    if(GEditor->PlayWorld && Fixture->Panel)GEditor->PlayWorld->GetGameViewport()->RemoveViewportWidgetContent(Fixture->Panel.ToSharedRef());
    UGameplayStatics::DeleteGameInSlot(Fixture->SaveSlot,0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDesignerInventoryTest,"Wangyi.Inventory.DesignerLayout",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FDesignerInventoryTest::RunTest(const FString&)
{
    auto Fixture=MakeShared<FDesignerFixture>();
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Quests/L_QuestHub")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FArrangeInventoryDesign(this,Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FDragInInventoryDesign(this,Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif



