#include "UI/CampCommerceScreen.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/GridPanel.h"
#include "Components/GridSlot.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/SpinBox.h"

void UCampCommerceEntry::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    EntryButton->OnClicked.AddDynamic(this,&UCampCommerceEntry::Choose);
}
void UCampCommerceEntry::Display(const FString& Label,int32 Delta)
{
    EntryText->SetText(FText::FromString(Label));
    if(AddedMark)AddedMark->SetVisibility(Delta>0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    if(SpentMark)SpentMark->SetVisibility(Delta<0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
}
void UCampCommerceScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if(auto* UpgradeButton=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton")))) UpgradeButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Upgrade);
    CloseButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Back);
    ConfirmButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Confirm);
    PreviewButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::PreviewLayout);
    SmallerButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::UseSmaller);
    if(ModeButton)ModeButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::SwitchMode);
    QuantityInput->SetMinValue(1);QuantityInput->SetMaxValue(99);
    QuantityInput->SetMinSliderValue(1);QuantityInput->SetMaxSliderValue(99);
    QuantityInput->SetDelta(1);QuantityInput->SetMaxFractionalDigits(0);
    QuantityInput->OnValueChanged.AddDynamic(this,&UCampCommerceScreen::ChangeQuantity);
}
void UCampCommerceScreen::Open(URuinsQuests* InProfile,ECampAction Action,FSimpleDelegate Return)
{
    Profile=InProfile;ReturnAction=Return;ChangeMode(Action);
}
FString UCampCommerceScreen::NameFor(FName ID)const
{
    const auto* D=Profile->Warehouse->GetDefinition(ID);
    return D && !D->DisplayName.IsEmpty()?D->DisplayName.ToString():ID.ToString();
}
void UCampCommerceScreen::ChangeMode(ECampAction Action)
{
    Order={};Order.Action=Action;After=Action!=ECampAction::Sell;
    const auto* Settings=GetDefault<UCampCommerceSettings>();
    CatalogList->ClearChildren();
    const bool Craft=Action==ECampAction::Craft;
    if(Action!=ECampAction::Sell){
        int32 Count=Craft?Settings->Recipes.Num():Settings->Prices.Num();
        for(int32 I=0;I<Count;++I){
            if(!Craft && Settings->Prices[I].bSellOnly)continue;
            if(Order.Index==INDEX_NONE)Order.Index=I;
            auto* Entry=CreateWidget<UCampCommerceEntry>(this,ListEntryClass);
            if(!Entry)continue;
            FString Label=Craft?FString::Printf(TEXT("%s × %d"),*NameFor(Settings->Recipes[I].Product),Settings->Recipes[I].Yield)
                              :FString::Printf(TEXT("%s   %d 币"),*NameFor(Settings->Prices[I].Item),Settings->Prices[I].Buy);
            Entry->Display(Label);
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,I,int32(INDEX_NONE));
            CatalogList->AddChildToVerticalBox(Entry);
        }

    }
    else {
        for(const auto& Stack:Profile->Warehouse->GetGridItems()){
            int32 I=Settings->Prices.IndexOfByPredicate([&](const FCampPrice& P){return P.Item==Stack.ItemID;});
            if(I==INDEX_NONE)continue;
            auto* Entry=CreateWidget<UCampCommerceEntry>(this,ListEntryClass);
            if(!Entry)continue;
            Entry->Display(FString::Printf(TEXT("%s ×%d · %d 币/个"),*NameFor(Stack.ItemID),Stack.StackCount,Profile->UnitSalePrice(Settings->Prices[I].Sell)));
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,I,Stack.UID);
            CatalogList->AddChildToVerticalBox(Entry);
        }
    }
    if(auto* Heading=Cast<UTextBlock>(GetWidgetFromName(TEXT("CatalogHeading"))))
        Heading->SetText(FText::FromString(Craft?TEXT("配方"):Action==ECampAction::Sell?TEXT("可出售的堆叠"):TEXT("可购买商品")));
    if(ModeText)ModeText->SetText(FText::FromString(Action==ECampAction::Sell?TEXT("切换到购买"):TEXT("切换到出售")));
    ConfirmText->SetText(FText::FromString(Craft?TEXT("确认合成"):After?TEXT("确认购买"):TEXT("确认出售")));
    NoticeText->SetText(FText::GetEmpty());
    QuantityInput->SetValue(1);UpdateQuote();
}
void UCampCommerceScreen::Select(int32 Index,int32 UID)
{
    Order.Index=Index;Order.UID=UID;Order.Quantity=1;
    NoticeText->SetText(Index==INDEX_NONE?FText::FromString(TEXT("商店不回收此物品")):FText::GetEmpty());
    QuantityInput->SetValue(1);UpdateQuote();
}
void UCampCommerceScreen::ChangeQuantity(float Value)
{
    int32 N=FMath::Clamp(FMath::RoundToInt(Value),1,99);
    if(!Profile || N==Order.Quantity)return;
    Order.Quantity=N;NoticeText->SetText(FText::GetEmpty());UpdateQuote();
}
void UCampCommerceScreen::UseSmaller()
{
    if(Available>0){QuantityInput->SetValue(Available);ChangeQuantity(Available);}
}
void UCampCommerceScreen::SwitchMode(){ChangeMode(Order.Action==ECampAction::Buy?ECampAction::Sell:ECampAction::Buy);}
void UCampCommerceScreen::PreviewLayout(){After=!After;UpdateQuote();}
void UCampCommerceScreen::Confirm()
{
    const bool Saved=Profile->ConfirmCamp(Order,Quote);
    if(Saved && Order.Action==ECampAction::Sell)ChangeMode(ECampAction::Sell);
    NoticeText->SetText(FText::FromString(Saved?TEXT("已结算并保存"):Profile->Error));
    UpdateQuote();
}
void UCampCommerceScreen::Upgrade()
{
    const bool Saved=Profile->UpgradeFacility(Order.Action==ECampAction::Craft?ECampFacility::Craft:ECampFacility::Shop);
    if(Saved)ChangeMode(Order.Action);
    NoticeText->SetText(FText::FromString(Saved?TEXT("设施已升级并保存"):Profile->Error));
}
void UCampCommerceScreen::UpdateQuote()
{
    auto Facility=Order.Action==ECampAction::Craft?ECampFacility::Craft:ECampFacility::Shop;
    if(auto* Label=Cast<UTextBlock>(GetWidgetFromName(TEXT("UpgradeText"))))Label->SetText(FText::FromString(Profile->UpgradeLabel(Facility)));
    if(auto* Button=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton")))){Button->SetIsEnabled(Profile->FacilityLevel(Facility)<3); Button->SetToolTipText(FText::FromString(Profile->UpgradeRequirements(Facility)));}
    Quote=Profile->QuoteCamp(Order);
    const auto* Settings=GetDefault<UCampCommerceSettings>();
    FString Detail;
    if(Order.Action==ECampAction::Craft && Settings->Recipes.IsValidIndex(Order.Index)){
        const auto& R=Settings->Recipes[Order.Index];
        Detail=TEXT("制作：")+NameFor(R.Product);
        for(const auto& Cost:R.Materials)Detail+=FString::Printf(TEXT("\n%s × %lld"),*NameFor(Cost.Item),int64(Profile->IngredientCount(Cost.Count))*Order.Quantity);
    }else if(Settings->Prices.IsValidIndex(Order.Index) && Order.Action!=ECampAction::Craft){
        const auto& P=Settings->Prices[Order.Index];bool Sell=Order.Action==ECampAction::Sell;
        Detail=FString::Printf(TEXT("%s %s  ·  %lld 委托币"),Sell?TEXT("出售"):TEXT("购买"),*NameFor(P.Item),int64(Sell?Profile->UnitSalePrice(P.Sell):P.Buy)*Order.Quantity);
    }else if(Order.Action==ECampAction::Sell)Detail=TEXT("请在仓库现状中点选要出售的物品。");
    DetailText->SetText(FText::FromString(Detail));
    WalletText->SetText(FText::FromString(FString::Printf(TEXT("委托币  %d"),Profile->State->Credits)));
    const bool Valid=Quote.Issue.IsEmpty(),Preview=Valid && After;
    StatusText->SetText(FText::FromString(Valid?FString::Printf(TEXT("结算后余额：%d"),Quote.Credits):Quote.Issue));
    LayoutText->SetText(FText::FromString(Preview?TEXT("结算后布局 · 绿色标出入库位置"):TEXT("仓库现状 · 橙色标出扣除位置")));
    ConfirmButton->SetIsEnabled(Valid);PreviewButton->SetIsEnabled(Valid);
    Available=0;
    if(!Valid){
        FCampOrder Smaller=Order;
        while(--Smaller.Quantity>0)if(Profile->QuoteCamp(Smaller).Issue.IsEmpty()){Available=Smaller.Quantity;break;}
    }
    SmallerButton->SetVisibility(Available?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(Available)SmallerText->SetText(FText::FromString(FString::Printf(TEXT("改为可完成的 %d 份"),Available)));
    PaintGrid(Preview);
}
void UCampCommerceScreen::PaintGrid(bool Preview)
{
    auto* Bag=Profile->Warehouse.Get();
    const FIntPoint Size(Bag->GridWidth,Bag->GridHeight);
    if(Size!=GridSize){
        WarehouseGrid->ClearChildren();ItemWidgets.Reset();GridSize=Size;
        for(int Y=0;Y<Size.Y;++Y)for(int X=0;X<Size.X;++X)
            if(auto* Cell=CreateWidget<UUserWidget>(this,EmptyCellClass))WarehouseGrid->AddChildToGrid(Cell,Y,X);
    }
    for(auto Weak:ItemWidgets)if(auto* W=Weak.Get())W->RemoveFromParent();
    ItemWidgets.Reset();
    const auto Items=Preview?Quote.Items:Bag->GetGridItems();
    const auto& Prices=GetDefault<UCampCommerceSettings>()->Prices;
    for(const auto& I:Items){
        auto* Entry=CreateWidget<UCampCommerceEntry>(this,WarehouseItemClass);if(!Entry)continue;
        int W,H;Bag->GetItemSize(I.ItemID,W,H);if(I.bRotated)Swap(W,H);
        // Empty cell templates determine track sizes; long item names must not widen individual columns.
        auto* Footprint=NewObject<USizeBox>(this);
        Footprint->SetWidthOverride(0);Footprint->SetHeightOverride(0);
        Footprint->SetClipping(EWidgetClipping::ClipToBounds);
        Footprint->AddChild(Entry);
        auto* GridSlot=WarehouseGrid->AddChildToGrid(Footprint,I.GridY,I.GridX);
        GridSlot->SetLayer(1);GridSlot->SetColumnSpan(W);GridSlot->SetRowSpan(H);
        int32 Delta=Quote.Issue.IsEmpty()?(Preview?Quote.Added.FindRef(I.UID):-Quote.Consumed.FindRef(I.UID)):0;
        FString Label=FString::Printf(TEXT("%s ×%d"),*NameFor(I.ItemID),I.StackCount);
        if(Delta)Label+=FString::Printf(TEXT(" (%+d)"),Delta);
        Entry->SetToolTipText(FText::FromString(Label));
        Entry->Display(Label,Delta);
        if(Order.Action==ECampAction::Sell && !Preview){
            int32 Index=Prices.IndexOfByPredicate([&](const auto& P){return P.Item==I.ItemID;});
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,Index,I.UID);
        }
        ItemWidgets.Add(Footprint);
    }
}



