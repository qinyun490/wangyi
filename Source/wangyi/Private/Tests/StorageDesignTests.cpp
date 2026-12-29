#include "Components/Button.h"
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "UI/RuinsStorageView.h"
#include "UI/StorageScreen.h"
#include "Quests/RuinsQuests.h"
#include "Gameplay/RaidDesign.h"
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
    auto* Design=const_cast<URaidDesign*>(URaidDesign::Get());
    if(!Test->TestNotNull(TEXT("玩法配置"),Design))return true;
    auto* Table=NewObject<UDataTable>();
    Table->RowStruct=FRaidUpgrade::StaticStruct();
    TGuardValue<TObjectPtr<UDataTable>> UseTable(Design->Upgrades,Table);
    FRaidUpgrade Rule;
    Rule.Costs.Add(TEXT("RuinsShard"),3);
    Rule.Bonus=8;
    Table->AddRow(TEXT("仓库2"),Rule);
    Q->State->WarehouseRows=Q->Warehouse->GridHeight;
    const int32 ExpectedRows=Q->State->WarehouseRows+Rule.Bonus;
    Q->Warehouse->AddItemAuto(TEXT("RuinsShard"),3);
    auto* Upgrade=Cast<UButton>(Screen->GetWidgetFromName(TEXT("UpgradeButton")));
    if(Test->TestNotNull(TEXT("Storage upgrade button"),Upgrade)) Upgrade->OnClicked.Broadcast();
    Test->TestEqual(TEXT("Storage button expands live warehouse"),Q->Warehouse->GridHeight,ExpectedRows);
    Test->TestEqual(TEXT("升级后扣除委托币"),Q->State->Credits,0);
    Test->TestTrue(TEXT("升级后扣除材料"),Q->Warehouse->Contents().IsEmpty());
    auto* ScrollHost=Cast<UNativeWidgetHost>(Screen->GetWidgetFromName(TEXT("WarehouseScrollBar")));
    Test->TestTrue(TEXT("Warehouse scrollbar mounted"),ScrollHost && ScrollHost->GetContent().IsValid());
    auto* Slot=CastChecked<UCanvasPanelSlot>(Screen->PackRegion->Slot);
    Slot->SetAnchors(FAnchors(0.f, 0.f));
    Slot->SetAlignment(FVector2D::ZeroVector);
    Slot->SetPosition({60,80});Slot->SetSize({144,144});
    if (auto* SafeSlot = Cast<UCanvasPanelSlot>(Screen->SafeRegion->Slot))
    {
        SafeSlot->SetAnchors(FAnchors(0.f, 0.f));
        SafeSlot->SetAlignment(FVector2D::ZeroVector);
        SafeSlot->SetPosition({230,80});
        SafeSlot->SetSize({90,90});
    }
    return true;
}
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDragInInventoryDesign,FAutomationTestBase*,Test,FFixtureRef,Fixture);
bool FDragInInventoryDesign::Update()
{
    if(auto* Screen=Fixture->Screen.Get()){
        const auto& Geometry=Fixture->Grid->GetCachedGeometry();
        const auto Center = [](const UWidget* Region, const UInventoryComponent* Bag, double X, double Y)
        {
            const FGeometry& Bounds = Region->GetCachedGeometry();
            const FVector2D Size = Bounds.GetLocalSize();
            const double Cell = FMath::Min(Size.X / Bag->GridWidth, Size.Y / Bag->GridHeight);
            return Bounds.LocalToAbsolute(FVector2D((X + .5) * Cell, (Y + .5) * Cell));
        };
        const FVector2D Pick = Center(Screen->SafeRegion, Fixture->Profile->Safe, 0, 0);
        const FVector2D Drop = Center(Screen->PackRegion, Fixture->Pack.Get(), 2, 1);
        auto Mouse=[](FVector2D P){return FPointerEvent(0,P,P,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0,FModifierKeysState());};
        const FReply PickReply = Fixture->Grid->OnMouseButtonDown(Geometry, Mouse(Pick));
        Test->TestTrue(FString::Printf(TEXT("Pick captures drag: safe geometry %s, pack geometry %s"),
            *Screen->SafeRegion->GetCachedGeometry().GetLocalSize().ToString(),
            *Screen->PackRegion->GetCachedGeometry().GetLocalSize().ToString()), PickReply.GetMouseCaptor().IsValid());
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
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/地图/营地/L_营地")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FArrangeInventoryDesign(this,Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FDragInInventoryDesign(this,Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif



