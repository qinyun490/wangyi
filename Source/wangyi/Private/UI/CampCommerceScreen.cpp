#include "UI/CampCommerceScreen.h"
#include "StorageItemPaint.h"
#include "Brushes/SlateNoResource.h"
#include "Styling/AppStyle.h"
#include "UI/StorageScreen.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Gameplay/RaidDesign.h"
#include "RuinsItemTooltip.h"
#include "Widgets/SToolTip.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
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
void UCampCommerceEntry::Display(const FString& Label,UTexture2D* Icon,int32 Delta)
{
    EntryText->SetText(FText::FromString(Label));
    if(EntryIcon){
        EntryIcon->SetBrushFromTexture(Icon,false);
        EntryIcon->SetVisibility(Icon?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    }
    if(AddedMark)AddedMark->SetVisibility(Delta>0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
    if(SpentMark)SpentMark->SetVisibility(Delta<0?ESlateVisibility::HitTestInvisible:ESlateVisibility::Collapsed);
}
void UCampCommerceEntry::DisplayStack(UInventoryComponent* Bag, UStorageScreen* Style, const FInventoryItem& Item, int32 Delta)
{
    StackBag=Bag;
    StackStyle=Style;
    Stack=Item;
    StackDelta=Delta;
    // 保留 UMG 按钮的焦点与点击行为，所有可见物品内容由仓库绘制器提供。
    FButtonStyle Transparent;
    Transparent.SetNormal(FSlateNoResource()).SetHovered(FSlateNoResource()).SetPressed(FSlateNoResource());
    EntryButton->SetStyle(Transparent);
    if (auto* Content=EntryButton->GetContent()) Content->SetVisibility(ESlateVisibility::Collapsed);
    if (AddedMark) AddedMark->SetVisibility(ESlateVisibility::Collapsed);
    if (SpentMark) SpentMark->SetVisibility(ESlateVisibility::Collapsed);
}

int32 UCampCommerceEntry::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
    FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& WidgetStyle, bool bEnabled) const
{
    const int32 Base=Super::NativePaint(Args,Geometry,Clip,Out,Layer,WidgetStyle,bEnabled);
    if (!StackBag.IsValid()) return Base;
    FStorageItemPaint Paint;
    Paint.Style=StackStyle.Get();
    Paint.Hovered=IsHovered();
    Paint.Selected=bMarked;
    Paint.Delta=StackDelta;
    Paint.Draw(Geometry,Out,Base+1,StackBag.Get(),Stack,FVector2D::ZeroVector,Geometry.GetLocalSize(),Stack.bRotated);
    return Base+6;
}

void UCampCommerceEntry::MarkSelected(bool bSelected)
{
    if(bSelected==bMarked)return;
    FButtonStyle Style=EntryButton->GetStyle();
    if(bSelected)IdleBrush=Style.Normal;
    Style.SetNormal(bSelected?Style.Hovered:IdleBrush);
    EntryButton->SetStyle(Style);
    bMarked=bSelected;
}
FReply UCampCommerceScreen::NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)
{
    if(Key.GetKey()==EKeys::Escape)
    {
        if(!Key.IsRepeat())Back();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry,Key);
}
void UCampCommerceScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);
    if (UClass* Class=LoadClass<UStorageScreen>(nullptr,TEXT("/Game/界面/营地/WBP_仓库.WBP_仓库_C")))
        WarehouseStyle=Class->GetDefaultObject<UStorageScreen>();
    // 与仓库 SScrollBar 使用相同的主题、滑块宽度和内边距。
    WarehouseScroll->SetWidgetBarStyle(FAppStyle::Get().GetWidgetStyle<FScrollBarStyle>("Scrollbar"));
    WarehouseScroll->SetScrollbarThickness(FVector2D(8,8));
    WarehouseScroll->SetScrollbarPadding(FMargin(7,2,2,2));
    WarehouseScroll->OnUserScrolled.AddDynamic(this,&UCampCommerceScreen::UpdateWarehouseCaption);
    if(auto* UpgradeButton=Cast<UButton>(GetWidgetFromName(TEXT("UpgradeButton")))) UpgradeButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Upgrade);
    CloseButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Back);
    ConfirmButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::Confirm);
    PreviewButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::PreviewLayout);
    SmallerButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::UseSmaller);
    if(ModeButton)ModeButton->OnClicked.AddDynamic(this,&UCampCommerceScreen::SwitchMode);
    QuantityInput->SetMinValue(1);QuantityInput->SetMaxValue(99);
    QuantityInput->SetMinSliderValue(1);QuantityInput->SetMaxSliderValue(99);
    QuantityInput->SetDelta(1);
    QuantityInput->SetMinFractionalDigits(0);
    QuantityInput->SetMaxFractionalDigits(0);
    QuantityInput->OnValueChanged.AddDynamic(this,&UCampCommerceScreen::ChangeQuantity);
}
void UCampCommerceScreen::Open(URuinsQuests* InProfile,ECampAction Action,FSimpleDelegate Return)
{
    Profile=InProfile;
    Profile->OnRemoteCampChanged.AddWeakLambda(this, [this]
    {
        if (!IsInViewport()) return;
        NoticeText->SetText(FText::FromString(Profile->Error));
        ChangeMode(Order.Action);
    });ReturnAction=Return;ChangeMode(Action);
}
FString UCampCommerceScreen::NameFor(FName ID)const
{
    const auto* D=Profile->Warehouse->GetDefinition(ID);
    return D && !D->DisplayName.IsEmpty()?D->DisplayName.ToString():ID.ToString();
}
void UCampCommerceScreen::ChangeMode(ECampAction Action)
{
    Order={};Order.Action=Action;After=Action!=ECampAction::Sell;
    const auto* Settings=URaidDesign::Catalog();
    CatalogList->ClearChildren();
    const bool Craft=Action==ECampAction::Craft;
    if(Action!=ECampAction::Sell){
        int32 Count=Craft?Settings->Recipes.Num():Settings->Prices.Num();
        for(int32 I=0;I<Count;++I){
            auto* Lesson=Craft?URaidDesign::Lesson(I):nullptr;
            if(Lesson && Lesson->Rank!=URaidDesign::Level(Profile->State->Milestones,Lesson->Stat)+1)continue;
            if(!Craft && Settings->Prices[I].bSellOnly)continue;
            if(Order.Index==INDEX_NONE)Order.Index=I;
            auto* Entry=CreateWidget<UCampCommerceEntry>(this,ListEntryClass);
            if(!Entry)continue;
            FString Label=Craft?FString::Printf(TEXT("%s × %d"),*NameFor(Settings->Recipes[I].Product),Settings->Recipes[I].Yield)
                              :FString::Printf(TEXT("%s   %d 币"),*NameFor(Settings->Prices[I].Item),Settings->Prices[I].Buy);
            if(Craft && Settings->Recipes[I].Product=="ServiceGear")Label=TEXT("装备维护 · 补满能量和耐久");
            if(Lesson)Label=FString::Printf(TEXT("训练 · %s Lv.%d"),*Lesson->Label,Lesson->Rank);
            const auto* Item=Profile->Warehouse->GetDefinition(Craft?Settings->Recipes[I].Product:Settings->Prices[I].Item);
            Entry->Display(Label,Item?Item->Icon:nullptr);
            if (Item)
                Entry->TakeWidget()->SetToolTip(ItemToolTip(Item->DisplayName.ToString(), Item,
                    Craft ? Settings->Recipes[I].Yield : 1, FIntPoint(Item->SizeX, Item->SizeY)));
            Entry->CatalogIndex=I;
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,I,int32(INDEX_NONE));
            CatalogList->AddChildToVerticalBox(Entry);
        }

    }
    else {
        TMap<FName, int64> Totals;
        for (const auto& Stack : Profile->Warehouse->GetGridItems())
            Totals.FindOrAdd(Stack.ItemID) += Stack.StackCount;
        for (int32 I = 0; I < Settings->Prices.Num(); ++I) {
            const auto& Price = Settings->Prices[I];
            const int64 Count = Totals.FindRef(Price.Item);
            if (Count <= 0 || Price.Sell <= 0 ||
                Settings->Prices.IndexOfByPredicate([&](const FCampPrice& P){ return P.Item == Price.Item; }) != I) continue;
            auto* Entry=CreateWidget<UCampCommerceEntry>(this,ListEntryClass);
            if(!Entry)continue;
            const auto* Item=Profile->Warehouse->GetDefinition(Price.Item);
            Entry->Display(FString::Printf(TEXT("%s ×%lld · %d 币/个"),*NameFor(Price.Item),Count,Profile->UnitSalePrice(Price.Sell)),Item?Item->Icon:nullptr);
            if (Item)
                Entry->TakeWidget()->SetToolTip(ItemToolTip(Item->DisplayName.ToString(), Item,
                    static_cast<int32>(FMath::Min<int64>(Count, MAX_int32)), FIntPoint(Item->SizeX, Item->SizeY)));
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,I,int32(INDEX_NONE));
            Entry->CatalogIndex=I;
            CatalogList->AddChildToVerticalBox(Entry);
        }
    }
    if(auto* Heading=Cast<UTextBlock>(GetWidgetFromName(TEXT("CatalogHeading"))))
        Heading->SetText(FText::FromString(Craft?TEXT("配方与训练"):Action==ECampAction::Sell?TEXT("可出售物品"):TEXT("可购买商品")));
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
    if(Saved)ChangeMode(Order.Action);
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
    const auto* Settings=URaidDesign::Catalog();
    FString Detail;
    FName CurrentItem;
    if(Order.Action==ECampAction::Craft && Settings->Recipes.IsValidIndex(Order.Index)){
        const auto& R=Settings->Recipes[Order.Index];
        CurrentItem=R.Product;
        Detail=FString::Printf(TEXT("%s  ×%lld"),*NameFor(R.Product),int64(R.Yield)*Order.Quantity);
        const auto* Lesson=URaidDesign::Lesson(Order.Index);
        if(Lesson)Detail=FString::Printf(TEXT("%s Lv.%d · 累计 +%.0f"),*Lesson->Label,Lesson->Rank,Lesson->Value);
        if(R.Fee>0)Detail+=FString::Printf(TEXT("\n需 %lld 委托币"),int64(R.Fee)*Order.Quantity);
        const auto Stock=Profile->Warehouse->GetGridItems();
        if(R.Product=="ServiceGear"){
            Detail=TEXT("将需维护的装备放入仓库");
            for(auto& I:Stock){
                auto* V=Profile->Warehouse->GetDefinition(I.ItemID);auto* G=V?V->Gear.LoadSynchronous():nullptr;
                if(G && ((I.Energy>=0 && I.Energy<G->MaxEnergy) || (I.Durability>=0 && I.Durability<G->Life))){
                    CurrentItem=I.ItemID;
                    Detail=FString::Printf(TEXT("维护 %s #%d\n%s ×1 · %d 币"),*NameFor(I.ItemID),I.UID,*NameFor(G->Fuel),G->Fee);
                    break;
                }
            }
        }
        for(const auto& Cost:R.Materials)
        {
            int64 Owned=0;
            for(const auto& Stack:Stock)if(Stack.ItemID==Cost.Item)Owned+=Stack.StackCount;
            Detail+=FString::Printf(TEXT("\n%s   %lld / %lld"),*NameFor(Cost.Item),Owned,int64(Lesson?Cost.Count:Profile->IngredientCount(Cost.Count))*Order.Quantity);
        }
    }else if(Settings->Prices.IsValidIndex(Order.Index) && Order.Action!=ECampAction::Craft){
        const auto& P=Settings->Prices[Order.Index];bool Sell=Order.Action==ECampAction::Sell;
        CurrentItem=P.Item;
        const int32 Unit=Sell?Profile->UnitSalePrice(P.Sell):P.Buy;
        Detail=FString::Printf(TEXT("%s  ×%d\n%s  %lld 委托币"),*NameFor(P.Item),Order.Quantity,Sell?TEXT("回收所得"):TEXT("合计支出"),int64(Unit)*Order.Quantity);
    }else if(Order.Action==ECampAction::Sell)Detail=TEXT("请选择要出售的物品种类。");
    DetailText->SetAutoWrapText(true);
    DetailText->SetText(FText::FromString(Detail));
    if(DetailIcon)
    {
        const auto* Definition=CurrentItem.IsNone()?nullptr:Profile->Warehouse->GetDefinition(CurrentItem);
        UTexture2D* Icon=Definition?Definition->Icon:nullptr;
        DetailIcon->SetBrushFromTexture(Icon,false);
        DetailIcon->SetVisibility(Icon?ESlateVisibility::HitTestInvisible:ESlateVisibility::Hidden);
    }
    for(UWidget* Child:CatalogList->GetAllChildren())
        if(auto* Row=Cast<UCampCommerceEntry>(Child))
            Row->MarkSelected(Row->CatalogIndex==Order.Index && Row->StackUID==Order.UID);
    WalletText->SetText(FText::FromString(FString::Printf(TEXT("委托币  %d"),Profile->State->Credits)));
    const bool Valid=Quote.Issue.IsEmpty(),Preview=Valid && After;
    StatusText->SetText(FText::FromString(Valid?FString::Printf(TEXT("结算后余额：%d"),Quote.Credits):Quote.Issue));
    StatusText->SetColorAndOpacity(FSlateColor(Valid?FLinearColor(.50f,.83f,.70f):FLinearColor(.96f,.51f,.28f)));
    bShowingPreview=Preview;
    if(auto* Caption=Cast<UTextBlock>(GetWidgetFromName(TEXT("PreviewCaption"))))
        Caption->SetText(FText::FromString(Preview?TEXT("查看当前仓库"):TEXT("查看结算预览")));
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
void UCampCommerceScreen::UpdateWarehouseCaption(float Offset)
{
    if (!Profile || !Profile->Warehouse) return;
    const int32 Rows=Profile->Warehouse->GridHeight;
    const float Step=WarehouseGrid->GetDesiredSize().Y/FMath::Max(1,Rows);
    const float Height=WarehouseScroll->GetCachedGeometry().GetLocalSize().Y;
    const int32 Visible=Step>0 && Height>0 ? FMath::Max(1,FMath::RoundToInt(Height/Step)) : 9;
    const int32 First=Step>0 ? FMath::Clamp(FMath::RoundToInt(Offset/Step),0,FMath::Max(0,Rows-Visible)) : 0;
    LayoutText->SetText(FText::FromString(FString::Printf(TEXT("%s   %d–%d / %d"),
        bShowingPreview?TEXT("结算预览"):TEXT("仓库"),First+1,FMath::Min(Rows,First+Visible),Rows)));
}

void UCampCommerceScreen::PaintGrid(bool Preview)
{
    auto* Bag=Profile->Warehouse.Get();
    const FIntPoint Size(Bag->GridWidth,Bag->GridHeight);
    if(Size!=GridSize){
        WarehouseGrid->ClearChildren();ItemWidgets.Reset();GridSize=Size;
        for(int Y=0;Y<Size.Y;++Y)for(int X=0;X<Size.X;++X)
            if(auto* Cell=CreateWidget<UUserWidget>(this,EmptyCellClass)){
                if(auto* Fill=Cast<UBorder>(Cell->GetWidgetFromName(TEXT("CellFill")));Fill && WarehouseStyle)
                    Fill->SetBrushColor(WarehouseStyle->CellColor);
                WarehouseGrid->AddChildToGrid(Cell,Y,X);
            }
    }
    for(auto Weak:ItemWidgets)if(auto* W=Weak.Get())W->RemoveFromParent();
    ItemWidgets.Reset();
    const auto Items=Preview?Quote.Items:Bag->GetGridItems();
    const auto& Prices=URaidDesign::Catalog()->Prices;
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
        const auto* Item=Bag->GetDefinition(I.ItemID);
        Entry->DisplayStack(Bag,WarehouseStyle,I,Delta);
        Entry->TakeWidget()->SetToolTip(ItemToolTip(NameFor(I.ItemID), Item, I.StackCount, FIntPoint(W,H)));
        if(Order.Action==ECampAction::Sell && !Preview){
            int32 Index=Prices.IndexOfByPredicate([&](const auto& P){return P.Item==I.ItemID;});
            Entry->SelectAction=FSimpleDelegate::CreateUObject(this,&UCampCommerceScreen::Select,Index,int32(INDEX_NONE));
            Entry->MarkSelected(Index != INDEX_NONE && Index == Order.Index);
        }
        ItemWidgets.Add(Footprint);
    }
    UpdateWarehouseCaption(WarehouseScroll->GetScrollOffset());
}



