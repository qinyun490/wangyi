#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Quests/RuinsQuests.h"
#include "Gameplay/RaidDesign.h"
#include "Inventory/InventoryComponent.h"
#include "Editor.h"
#include "UI/CampCommerceScreen.h"
#include "Components/Button.h"
#include "Components/GridPanel.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/SpinBox.h"
#include "Engine/GameInstance.h"
#include "Misc/AutomationTest.h"
#include "Kismet/GameplayStatics.h"
#include "Tests/AutomationEditorCommon.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FVerifyCampCommerce, FAutomationTestBase*, Test);
bool FVerifyCampCommerce::Update()
{
    UWorld* World=GEditor->PlayWorld;
    if(!World || !World->GetAuthGameMode<AQuestHubMode>()){Test->AddError(TEXT("Camp PIE world missing"));return true;}
    // Use a separate profile, inventory and unique slot even when run from an existing editor.
    auto* Q=NewObject<URuinsQuests>(World->GetGameInstance());
    Q->State=NewObject<URuinsQuestSave>(Q);
    Q->Warehouse=NewObject<UInventoryComponent>(Q);
    Q->Warehouse->GridWidth=3;
    Q->Warehouse->GridHeight=1;
    Q->State->Credits=100;
    const FString Slot=TEXT("CommerceTest_")+FGuid::NewGuid().ToString();
    FindFProperty<FStrProperty>(Q->GetClass(),TEXT("ProfileSlot"))->SetPropertyValue_InContainer(Q,Slot);

    auto* Settings=const_cast<UCampCommerceSettings*>(URaidDesign::Catalog());
    TGuardValue<TArray<FCampRecipe>> Recipes(Settings->Recipes, {});
    TGuardValue<TArray<FCampPrice>> Prices(Settings->Prices, {});
    FCampRecipe Recipe;Recipe.Product=TEXT("SurveyBlade");
    FCampIngredient Cost;Cost.Item=TEXT("RuinsShard");Cost.Count=5;
    Recipe.Materials.Add(Cost);Settings->Recipes.Add(Recipe);
    FCampPrice Price;Price.Item=Cost.Item;Price.Buy=8;Price.Sell=4;Settings->Prices.Add(Price);

    int32 First=Q->Warehouse->AddItemToGrid(Cost.Item,0,0,3);
    int32 Second=Q->Warehouse->AddItemToGrid(Cost.Item,2,0,2);
    FCampOrder Order;Order.Index=0;
    auto Plan=Q->QuoteCamp(Order);
    Test->TestEqual(TEXT("small stack consumed"),Plan.Consumed.FindRef(Second),2);
    Test->TestEqual(TEXT("other stack consumed"),Plan.Consumed.FindRef(First),3);
    Test->TestTrue(TEXT("rotation after spending frees the row"),Plan.Items.Num()==1 && Plan.Items[0].bRotated);
    Test->TestEqual(TEXT("preview leaves live stacks"),Q->Warehouse->GetGridItems().Num(),2);
    Test->TestTrue(TEXT("craft commits"),Q->ConfirmCamp(Order,Plan));
    Order.Action=ECampAction::Buy;
    Test->TestFalse(TEXT("full warehouse cannot buy"),Q->QuoteCamp(Order).Issue.IsEmpty());
    Q->Warehouse->LoadContents({});
    First=Q->Warehouse->AddItemToGrid(Cost.Item,0,0,9);
    Second=Q->Warehouse->AddItemToGrid(Cost.Item,1,0,2);
    Order.Quantity=2;
    Plan=Q->QuoteCamp(Order);
    Test->TestEqual(TEXT("first stack topped up"),Plan.Added.FindRef(First),1);
    Test->TestEqual(TEXT("second stack topped up"),Plan.Added.FindRef(Second),1);
    Test->TestTrue(TEXT("purchase commits"),Q->ConfirmCamp(Order,Plan));
    Test->TestEqual(TEXT("purchase charged once"),Q->State->Credits,84);
    Test->TestFalse(TEXT("stale preview rejected"),Q->ConfirmCamp(Order,Plan));
    Order.Action=ECampAction::Sell;Order.UID=INDEX_NONE;Order.Quantity=11;
    Plan=Q->QuoteCamp(Order);
    Test->TestTrue(TEXT("one order sells across stacks"),Q->ConfirmCamp(Order,Plan));
    FInventoryItem Remaining;
    Test->TestTrue(TEXT("second stack has two left"),Q->Warehouse->FindItem(Second,Remaining) && Remaining.StackCount==2);
    Test->TestTrue(TEXT("first stack exhausted"),!Q->Warehouse->FindItem(First,Remaining));
    auto* Saved=Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    Test->TestTrue(TEXT("wallet and inventory saved together"),Saved && Saved->Credits==128 && Saved->WarehouseItems.Num()==1);
    Order.Action=ECampAction::Buy;Order.Quantity=99;
    Test->TestFalse(TEXT("unaffordable batch rejected"),Q->QuoteCamp(Order).Issue.IsEmpty());
    Q->Warehouse->LoadContents({});Q->Warehouse->GridWidth=1;
    Q->State->Credits=1000;Order.Quantity=11;
    Test->TestFalse(TEXT("reject whole oversized batch"),Q->QuoteCamp(Order).Issue.IsEmpty());
    Order.Quantity=10;
    Test->TestTrue(TEXT("smaller batch fits"),Q->QuoteCamp(Order).Issue.IsEmpty());
    // Exercise the saved Designer assets and their delegates using this isolated inventory.
    auto OpenScreen=[&](const TCHAR* Path,ECampAction Action){
        auto* Screen=CreateWidget<UCampCommerceScreen>(World,LoadClass<UCampCommerceScreen>(nullptr,Path));
        if(Screen){Screen->TakeWidget();Screen->Open(Q,Action,FSimpleDelegate());}
        return Screen;
    };
    Q->Warehouse->GridWidth=3;
    Q->Warehouse->AddItemAuto(Cost.Item,5);
    if(auto* Craft=OpenScreen(TEXT("/Game/界面/营地/WBP_合成台.WBP_合成台_C"),ECampAction::Craft)){
        auto* Rows=CastChecked<UVerticalBox>(Craft->GetWidgetFromName(TEXT("CatalogList")));
        Test->TestEqual(TEXT("Recipe list populated from settings"),Rows->GetChildrenCount(),1);
        auto* Grid=CastChecked<UGridPanel>(Craft->GetWidgetFromName(TEXT("WarehouseGrid")));
        Test->TestEqual(TEXT("Three background cells and one crafted sword"),Grid->GetChildrenCount(),4);
        CastChecked<UButton>(Craft->GetWidgetFromName(TEXT("PreviewButton")))->OnClicked.Broadcast();
        Test->TestEqual(TEXT("Preview toggle does not spend materials"),Q->Warehouse->GetGridItems()[0].StackCount,5);
        CastChecked<UButton>(Craft->GetWidgetFromName(TEXT("ConfirmButton")))->OnClicked.Broadcast();
        Test->TestTrue(TEXT("Designer confirm calls craft settlement"),Q->Warehouse->GetGridItems()[0].ItemID==Recipe.Product);
    }else Test->AddError(TEXT("Craft designer asset failed to load"));
    Q->Warehouse->LoadContents({});
    First=Q->Warehouse->AddItemToGrid(Cost.Item,0,0,8);
    Second=Q->Warehouse->AddItemToGrid(Cost.Item,1,0,3);
    Q->State->Credits=40;
    if(auto* Shop=OpenScreen(TEXT("/Game/界面/营地/WBP_商店.WBP_商店_C"),ECampAction::Buy)){
        auto* Rows=CastChecked<UVerticalBox>(Shop->GetWidgetFromName(TEXT("CatalogList")));
        auto* Product=Cast<UCampCommerceEntry>(Rows->GetChildAt(0));
        if(Product)Product->EntryButton->OnClicked.Broadcast();else Test->AddError(TEXT("Product row missing"));
        auto* Confirm=CastChecked<UButton>(Shop->GetWidgetFromName(TEXT("ConfirmButton")));
        auto* Qty=CastChecked<USpinBox>(Shop->GetWidgetFromName(TEXT("QuantityInput")));
        Qty->SetValue(8);Qty->OnValueChanged.Broadcast(8);
        Test->TestFalse(TEXT("Invalid purchase disables designer confirm"),Confirm->GetIsEnabled());
        CastChecked<UButton>(Shop->GetWidgetFromName(TEXT("SmallerButton")))->OnClicked.Broadcast();
        Test->TestEqual(TEXT("Accept affordable five"),Qty->GetValue(),5.f);
        Confirm->OnClicked.Broadcast();
        Test->TestEqual(TEXT("Purchase settles through button"),Q->State->Credits,0);
        CastChecked<UButton>(Shop->GetWidgetFromName(TEXT("ModeButton")))->OnClicked.Broadcast();
        auto* Grid=CastChecked<UGridPanel>(Shop->GetWidgetFromName(TEXT("WarehouseGrid")));
        auto* Footprint=Cast<USizeBox>(Grid->GetChildAt(4));
        auto* Selected=Footprint?Cast<UCampCommerceEntry>(Footprint->GetContent()):nullptr;
        if(Selected){
            Selected->EntryButton->OnClicked.Broadcast();Qty->SetValue(2);Qty->OnValueChanged.Broadcast(2);
            Confirm->OnClicked.Broadcast();
            Test->TestEqual(TEXT("Sale paid once"),Q->State->Credits,8);
            Test->TestTrue(TEXT("grid click selects the item type"),Q->Warehouse->FindItem(Second,Remaining) && Remaining.StackCount==6);
            Test->TestTrue(TEXT("sale draws from the first stack"),Q->Warehouse->FindItem(First,Remaining) && Remaining.StackCount==8);
        }else Test->AddError(TEXT("Warehouse item template unavailable"));
    }else Test->AddError(TEXT("Shop designer asset failed to load"));
    Test->TestFalse(TEXT("Insufficient credits reject upgrade"),Q->UpgradeFacility(ECampFacility::Storage));
    // 正式逻辑优先读取升级数据表。用临时表模拟两种材料和跨堆扣除，离开作用域即恢复。
    auto* Design=const_cast<URaidDesign*>(URaidDesign::Get());
    if(!Test->TestNotNull(TEXT("玩法配置"),Design))return true;
    auto* Table=NewObject<UDataTable>();
    Table->RowStruct=FRaidUpgrade::StaticStruct();
    TGuardValue<TObjectPtr<UDataTable>> UseTable(Design->Upgrades,Table);
    FRaidUpgrade Rule;
    Rule.Costs.Add(Cost.Item,1);
    Table->AddRow(TEXT("合成台2"),Rule);
    Rule.Bonus=8;
    Table->AddRow(TEXT("仓库2"),Rule);
    Rule.Fee=200;
    Table->AddRow(TEXT("仓库3"),Rule);
    Rule.Fee=100;
    Rule.Bonus=10;
    Rule.Costs.Add(Cost.Item,11);
    Q->State->Credits=1000;
    Rule.Costs.Add(TEXT("SunSigil"),1);
    Table->AddRow(TEXT("商店2"),Rule);
    Test->TestFalse(TEXT("Missing second ingredient cancels upgrade"),Q->UpgradeFacility(ECampFacility::Shop));
    Test->TestTrue(TEXT("Failed upgrade leaves materials and wallet intact"),Q->Warehouse->FindItem(First,Remaining) && Remaining.StackCount==8 && Q->State->Credits==1000);
    Rule.Costs.Remove(TEXT("SunSigil"));
    Table->AddRow(TEXT("商店2"),Rule);
    Q->State->WarehouseRows=Q->Warehouse->GridHeight;
    auto ClickUpgrade=[&](const TCHAR* Path, ECampAction Action){
        auto* Screen=OpenScreen(Path,Action);
        auto* Button=Screen?Cast<UButton>(Screen->GetWidgetFromName(TEXT("UpgradeButton"))):nullptr;
        if(Test->TestNotNull(TEXT("Designer upgrade button"),Button)) Button->OnClicked.Broadcast();
    };
    ClickUpgrade(TEXT("/Game/界面/营地/WBP_商店.WBP_商店_C"),ECampAction::Buy);
    Test->TestEqual(TEXT("Shop button upgrades facility"),Q->State->ShopLevel,2);
    Test->TestTrue(TEXT("Materials drawn across both stacks"),!Q->Warehouse->FindItem(First,Remaining) && Q->Warehouse->FindItem(Second,Remaining) && Remaining.StackCount==3);
    Order.Action=ECampAction::Sell;Order.Index=0;Order.Quantity=2;Order.UID=Second;
    Test->TestEqual(TEXT("Higher payout for the item type"),Q->QuoteCamp(Order).Credits,Q->State->Credits+10);
    ClickUpgrade(TEXT("/Game/界面/营地/WBP_合成台.WBP_合成台_C"),ECampAction::Craft);
    Test->TestEqual(TEXT("Craft button upgrades facility"),Q->State->CraftLevel,2);
    Order.Action=ECampAction::Craft;Order.Quantity=1;
    Test->TestEqual(TEXT("Craft spends four instead of five"),Q->IngredientCount(5),4);
    Test->TestTrue(TEXT("Storage upgrade"),Q->UpgradeFacility(ECampFacility::Storage));
    Test->TestTrue(TEXT("Last storage expansion"),Q->UpgradeFacility(ECampFacility::Storage));
    Test->TestFalse(TEXT("Cap prevents another charge"),Q->UpgradeFacility(ECampFacility::Storage));
    Saved=Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    Test->TestTrue(TEXT("Upgrades and cost persist"),Saved && Saved->StorageLevel==3 && Saved->WarehouseRows==17 && Saved->CraftLevel==2 && Saved->ShopLevel==2 && Saved->Credits==500);
    Q->Warehouse->LoadContents({});
    Q->Warehouse->GridWidth=1;
    Q->Warehouse->GridHeight=1;
    const FString RaidClaim=TEXT("RaidClaimTest");
    const TArray<TPair<FName, int32>> Loot={{Cost.Item, 2}, {Cost.Item, 1}};
    Test->TestTrue(TEXT("claim is saved before travel"),Q->RememberRaidClaim(RaidClaim));
    Test->TestFalse(TEXT("partial warehouse fit rolls back"),Q->ImportRaidClaim(RaidClaim,Loot));
    Test->TestTrue(TEXT("warehouse remains unchanged"),Q->Warehouse->Contents().IsEmpty());
    Test->TestTrue(TEXT("failed claim remains pending"),Q->State->PendingRaidClaims.Contains(RaidClaim));
    Q->Warehouse->GridWidth=2;
    Test->TestTrue(TEXT("retry deposits all stacks"),Q->ImportRaidClaim(RaidClaim,Loot));
    Test->TestFalse(TEXT("duplicate response cannot deposit again"),Q->ImportRaidClaim(RaidClaim,Loot));
    const auto* Reloaded=Cast<URuinsQuestSave>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    Test->TestTrue(TEXT("items and claim removal are persisted together"),
        Reloaded && Reloaded->WarehouseItems.Num()==2 && !Reloaded->PendingRaidClaims.Contains(RaidClaim));
    UGameplayStatics::DeleteGameInSlot(Slot,0);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampCommerceTest,"Wangyi.Inventory.CampCommerce",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FCampCommerceTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/地图/营地/L_营地")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyCampCommerce(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif






