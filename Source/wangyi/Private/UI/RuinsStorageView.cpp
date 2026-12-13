#include "UI/RuinsStorageView.h"
#include "StorageItemPaint.h"
#include "Gameplay/RaidDesign.h"
#include "RuinsItemTooltip.h"
#include "UI/RuinsMenuFrame.h"
#include "UI/StorageScreen.h"
#include "Components/TextBlock.h"
#include "Components/NativeWidgetHost.h"
#include "Engine/GameInstance.h"
#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/RaidLoot.h"
#include "Gameplay/ExtractionActors.h"
#include "EngineUtils.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SScrollBar.h"
#include "Components/Button.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SToolTip.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Rendering/DrawElements.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"
#include "Engine/Texture2D.h"

namespace {
constexpr float Tile=44;
constexpr int VisibleRows=9;
struct FItemInk
{
    const TCHAR* Category;
    FLinearColor Color;
};
FItemInk InkFor(EItemType Type)
{
    switch(Type)
    {
    case EItemType::Weapon: return {TEXT("武器"),{.77f,.48f,.22f}};
    case EItemType::Ammo: return {TEXT("弹药"),{.66f,.56f,.26f}};
    case EItemType::Medical: return {TEXT("医疗品"),{.38f,.70f,.53f}};
    case EItemType::Equipment: return {TEXT("装备"),{.35f,.59f,.68f}};
    case EItemType::Relic: return {TEXT("遗物"),{.65f,.45f,.72f}};
    default: return {TEXT("其他"),{.64f,.61f,.47f}};
    }
}

const FRaidGrade* QualityOf(const FItemDefinition* Def){
 auto* D=URaidDesign::Get();
 return D && D->Grades && Def?D->Grades->FindRow<FRaidGrade>(FName(*FString::FromInt(Def->Quality)),TEXT("品质"),false):nullptr;
}
FString UsageInfo(const FItemDefinition& Def)
{
    TArray<FString> Parts;
    if (Def.HealAmount > 0.f) Parts.Add(FString::Printf(TEXT("生命 +%g"), Def.HealAmount));
    if (Def.StaminaAmount > 0.f) Parts.Add(FString::Printf(TEXT("体力 +%g"), Def.StaminaAmount));
    if (Def.IsUsable()) Parts.Add(Def.UseSeconds > 0.f ? FString::Printf(TEXT("%.1f 秒"), Def.UseSeconds) : FString(TEXT("即时")));
    if (Def.Type == EItemType::Equipment)
        Parts.Add(FString::Printf(TEXT("减伤 %.0f%%"), (1.f-Def.DamageTakenScale)*100.f));
    if (!FMath::IsNearlyZero(Def.StaminaRegenBonus))
        Parts.Add(FString::Printf(TEXT("体力恢复 %+.0f/秒"), Def.StaminaRegenBonus));
    return FString::Join(Parts,TEXT(" · "));
}

} // namespace

TSharedRef<SToolTip> ItemToolTip(const FString& Name, const FItemDefinition* Def, int32 Count, FIntPoint Size)
{
    auto Ink=InkFor(Def?Def->Type:EItemType::Other);
    if(auto* G=QualityOf(Def))Ink.Color=G->Tint;
    FString Details=FString::Printf(TEXT("%s    %d × %d 格"),Ink.Category,Size.X,Size.Y);
    if(auto* G=QualityOf(Def))Details=G->Label+TEXT(" · ")+Details;
    if(Def && Def->MaxStackSize>1) Details+=FString::Printf(TEXT("    堆叠 %d / %d"),Count,Def->MaxStackSize);
    if (Def && !UsageInfo(*Def).IsEmpty()) Details += TEXT("\n") + UsageInfo(*Def);
    if (Def && !Def->Describe().IsEmpty()) Details += TEXT("\n\n") + Def->Describe();
    const FSlateBrush* Fill=FCoreStyle::Get().GetBrush("WhiteBrush");
    return SNew(SToolTip).BorderImage(Fill).TextMargin(0)
    [
        SNew(SBorder).BorderImage(Fill).BorderBackgroundColor(Ink.Color).Padding(FMargin(2,1,1,1))
        [
            SNew(SBorder).BorderImage(Fill).BorderBackgroundColor(FLinearColor(.023f,.035f,.036f))
            .Padding(FMargin(13,8))
            [
                SNew(SVerticalBox)
                +SVerticalBox::Slot().AutoHeight()
                [SNew(STextBlock).Text(FText::FromString(Name)).Font(FCoreStyle::GetDefaultFontStyle("Bold",13))
                    .ColorAndOpacity(FLinearColor(.98f,.91f,.75f))]
                +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)
                [SNew(STextBlock).Text(FText::FromString(Details)).WrapTextAt(300.f).Font(FCoreStyle::GetDefaultFontStyle("Regular",10))
                    .ColorAndOpacity(Ink.Color)]
            ]
        ]
    ];
}
void FStorageItemPaint::Draw(const FGeometry& G, FSlateWindowElementList& Out, int32 L,
    UInventoryComponent* Bag, const FInventoryItem& I, FVector2D Position, FVector2D Size, bool R) const
{
    auto Geo=[&](FVector2D P,FVector2D S){return G.ToPaintGeometry(FVector2f(S),FSlateLayoutTransform(FVector2f(P)));};
    auto Box=[&](FVector2D P,FVector2D S,FLinearColor C,int Layer){FSlateDrawElement::MakeBox(Out,L+Layer,Geo(P,S),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,C);};
    auto Label=[&](FVector2D P,const FString& S,int Font,int Layer,FLinearColor Ink)
    {
        FSlateDrawElement::MakeText(Out,L+Layer,Geo(P,{850,48}),S,FCoreStyle::GetDefaultFontStyle("Regular",Font),ESlateDrawEffect::None,Ink);
    };
    const FLinearColor Ivory=Style?Style->ItemTextColor:FLinearColor(.93,.88,.74);
    auto Text=[&](FVector2D P,const FString& S,int Font,int Layer){Label(P,S,Font,Layer,Ivory);};
    auto Gradient=[&](FVector2D P,FVector2D S,FLinearColor Top,FLinearColor Base,int Layer)
    {
        FSlateDrawElement::MakeGradient(Out,L+Layer,Geo(P,S),
            {{FVector2f::ZeroVector,Top},{FVector2f(S),Base}},Orient_Vertical);
    };
    const auto P=Position;
    const auto S=Size;
    const auto* D=Bag->GetDefinition(I.ItemID);
    const auto* Grade=QualityOf(D);
    const auto Accent=Grade?Grade->Tint:InkFor(D?D->Type:EItemType::Other).Color;
    const FLinearColor ValidInk=Style?Style->ValidColor:FLinearColor(.09,.42,.27);
    const FLinearColor InvalidInk=Style?Style->InvalidColor:FLinearColor(.52,.12,.11);
    FLinearColor Base=Style?Style->ItemColor:FLinearColor(.075,.087,.083);
    FLinearColor Edge=Accent;
    if(Ghost && OverTarget)
    {
        Base=Valid?ValidInk:InvalidInk;
        Edge=Valid?FLinearColor(.50,.94,.67):FLinearColor(1,.42,.32);
    }
    Gradient(P+FVector2D(1),S-FVector2D(2),FMath::Lerp(Base,Edge,Hovered?.23f:.10f),Base*.66f,0);
    Box(P+FVector2D(1,S.Y-3),{S.X-2,2},Edge,2);
    if(Ghost || Hovered || Selected)
    {
        Box(P+FVector2D(1,1),{S.X-2,1},Edge,2);
        Box(P+FVector2D(1,1),{1,S.Y-2},Edge,2);
        Box(P+FVector2D(S.X-2,1),{1,S.Y-2},Edge,2);
    }
    Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(S),FSlateLayoutTransform(FVector2f(P)))));
    if(D && D->Icon){
      FSlateBrush Brush;Brush.SetResourceObject(D->Icon);Brush.DrawAs=ESlateBrushDrawType::Image;
      const bool LongItem=D->SizeX>=D->SizeY*2 || D->SizeY>=D->SizeX*2;
      const FVector2D ImageSize((Equipped?S.Y:LongItem?FMath::Max(S.X,S.Y):FMath::Min(S.X,S.Y))*.90);
      const FVector2D ImageArea=Equipped?FVector2D(S.Y):S;
      FSlateDrawElement::MakeRotatedBox(Out,L+1,Geo(P+(ImageArea-ImageSize)*.5,ImageSize),&Brush,ESlateDrawEffect::None,R?HALF_PI:0.f);
    }
    else
    {
        TArray<FVector2f> Shape;
        if(I.ItemID==TEXT("SurveyBlade")) Shape={{.5f,.05f},{.68f,.22f},{.56f,.69f},{.81f,.70f},{.81f,.75f},{.56f,.75f},{.56f,.94f},{.44f,.94f},{.44f,.75f},{.19f,.75f},{.19f,.70f},{.44f,.69f},{.32f,.22f},{.5f,.05f}};
        else if(I.ItemID==TEXT("StoneVest")) Shape={{.2f,.18f},{.36f,.1f},{.45f,.23f},{.55f,.23f},{.64f,.1f},{.8f,.18f},{.79f,.4f},{.7f,.45f},{.72f,.82f},{.5f,.94f},{.28f,.82f},{.3f,.45f},{.21f,.4f},{.2f,.18f}};
        else Shape={{.5f,.12f},{.78f,.4f},{.55f,.88f},{.24f,.61f},{.5f,.12f}};
        for(auto& V:Shape){
            if(R)V={1.f-V.Y,V.X};
            V=FVector2f(P)+V*FVector2f(S);
        }
        FSlateDrawElement::MakeLines(Out,L+1,G.ToPaintGeometry(),Shape,ESlateDrawEffect::None,Style?Style->IconColor:FLinearColor(.71,.64,.39),true,2.f);
    }
    const FString Name=D?D->DisplayName.ToString():I.ItemID.ToString();
    const int32 FontSize=Style?Style->ItemFontSize:9;
    if(Equipped)
    {
        Text(P+FVector2D(S.Y+2,(S.Y-15)*.5),Name,FontSize,3);
    }
    else if(S.X>=(Name.Len()*FontSize*1.5+6)){
        Box(P+FVector2D(1,S.Y-18),{S.X-2,15},FLinearColor(.018,.024,.024,.86),2);
        Text(P+FVector2D(4,S.Y-18),Name,FontSize,3);
    }
    if(I.StackCount>1){
        const FString Count=FString::Printf(TEXT("×%d"),I.StackCount);
        const float Width=8.f+Count.Len()*8.f;
        Box(P+FVector2D(S.X-Width-2,2),{Width,15},FLinearColor(.026,.035,.033,.95),2);
        Text(P+FVector2D(S.X-Width,2),Count,9,3);
    }
    if (Delta != 0)
    {
        const FString Change=FString::Printf(TEXT("%+d"),Delta);
        const FLinearColor Tint=Delta>0?FLinearColor(.37f,1.f,.72f):FLinearColor(1.f,.54f,.32f);
        const float Width=6.f+Change.Len()*7.f;
        const float Top=I.StackCount>1 && Width+34>S.X ? 18.f : 2.f;
        Box(P+FVector2D(2,Top),{Width,15},FLinearColor(.009f,.024f,.026f,.97f),4);
        Label(P+FVector2D(4,Top),Change,9,5,Tint);
    }
    Out.PopClip();
}

namespace {
struct FGridArea
{
    UInventoryComponent* Bag;
    FVector2D Origin;
    int First, Rows, Cols, Slot;
    double Step=Tile;
};
struct FGridHit
{
    UInventoryComponent* Bag=nullptr;
    FIntPoint Cell=FIntPoint::ZeroValue;
    int Slot=INDEX_NONE;
    bool operator==(const FGridHit& Other)const{return Bag==Other.Bag && Cell==Other.Cell && Slot==Other.Slot;}
};
class SStorageGrid final : public SLeafWidget
{
public:
 SLATE_BEGIN_ARGS(SStorageGrid){} SLATE_END_ARGS()
 void Construct(const FArguments&,URuinsQuests* Q,UInventoryComponent* Bag,FSimpleDelegate Done)
 {Profile=Q;Pack=Bag;Close=Done;bAtCamp=Bag==Q->CampPack;Player=Cast<ARuinsMapCharacter>(Bag->GetOwner());UpdateNearby();}
 virtual bool SupportsKeyboardFocus()const override{return true;}
 virtual FVector2D ComputeDesiredSize(float)const override{return {900,590};}
 void UpdateNearby()
 {
    Nearby.Reset();
    if(!Player.IsValid() || !Player->SearchedChest.IsExplicitlyNull())return;
    for(TActorIterator<ARaidGroundLoot> It(Player->GetWorld());It;++It)
        if(It->Reachable(Player.Get()) && !It->Items->GetGridItems().IsEmpty())Nearby.Add(*It);
    Nearby.Sort([this](const auto& A,const auto& B){return Player->GetSquaredDistanceTo(A.Get())<Player->GetSquaredDistanceTo(B.Get());});
    Scroll=FMath::Clamp(Scroll,0,FMath::Max(0,Nearby.Num()-VisibleRows));
 }
 virtual void Tick(const FGeometry& G,double Now,float Dt)override
 {
    SLeafWidget::Tick(G,Now,Dt);
    if(InspectionRegion.IsValid() && Design.IsValid() && Design->DropZone)
        Design->DropZone->SetRenderOpacity(Source.IsValid()?1.f:0.f);
    if(Player.IsValid() && Now>=NextRefresh){
        NextRefresh=Now+.18;
        UpdateNearby();
        RefreshInspection();
        Invalidate(EInvalidateWidgetReason::Paint);
    }
 }
 void AttachDesign(UStorageScreen* InDesign)
 {
    Design=InDesign;
    SourceCaption=InDesign->SourceTitle->GetText().ToString();
    UsageRegion=InDesign->GetWidgetFromName(TEXT("PackUsageRegion"));
    InspectionRegion=InDesign->GetWidgetFromName(TEXT("ItemPreviewRegion"));
    for(int i=0;i<Pack->Slots.Num();++i)
        EquipmentRegions.Add(InDesign->GetWidgetFromName(FName(*FString::Printf(TEXT("Equip%d"),i))));
    InDesign->DepositAction=FSimpleDelegate::CreateSP(this,&SStorageGrid::Deposit);
    if(bAtCamp){
        InDesign->UpgradeAction=FSimpleDelegate::CreateSP(this,&SStorageGrid::UpgradeStorage);
        if(auto* Host=Cast<UNativeWidgetHost>(InDesign->GetWidgetFromName(TEXT("WarehouseScrollBar")))){
            Host->SetContent(SAssignNew(Bar,SScrollBar).AlwaysShowScrollbar(true).OnUserScrolled(this,&SStorageGrid::ScrollTo));
        }
    }
    RefreshCaption();
 }
 void UpgradeStorage()
 {
    bool Saved=Profile->UpgradeFacility(ECampFacility::Storage);
    Design->HintText->SetText(FText::FromString(Saved?TEXT("扩建成功，新增 8 行已可使用"):Profile->Error));
    RefreshCaption();
 }
 void ScrollTo(float Offset)
 {
    Scroll=FMath::Clamp(FMath::RoundToInt(Offset*Profile->Warehouse->GridHeight),0,FMath::Max(0,Profile->Warehouse->GridHeight-VisibleRows));
    RefreshCaption();Invalidate(EInvalidateWidgetReason::Paint);
 }
 void Deposit()
 {
    bool Saved=Profile->DepositAll();
    RefreshCaption();
    Message=Saved?(Pack->GetGridItems().IsEmpty()?TEXT("已全部入库"):TEXT("剩余物品没有合适的空位")):Profile->Error;
    if(Design.IsValid())Design->HintText->SetText(FText::FromString(Message));
    Invalidate(EInvalidateWidgetReason::Paint);
 }
 void RefreshCaption()
 {
    if(!Design.IsValid())return;
    if(bAtCamp){
        const float Rows=FMath::Max(1,Profile->Warehouse->GridHeight);
        if(Bar)Bar->SetState(Scroll/Rows,FMath::Min(1.f,VisibleRows/Rows));
        if(auto* Label=Cast<UTextBlock>(Design->GetWidgetFromName(TEXT("UpgradeText"))))Label->SetText(FText::FromString(Profile->UpgradeLabel(ECampFacility::Storage)));
        if(auto* Button=Cast<UButton>(Design->GetWidgetFromName(TEXT("UpgradeButton")))){Button->SetIsEnabled(Profile->FacilityLevel(ECampFacility::Storage)<3); Button->SetToolTipText(FText::FromString(Profile->UpgradeRequirements(ECampFacility::Storage)));}
    }
    FString S=SourceCaption;
    if(bAtCamp)S+=FString::Printf(TEXT("   %d–%d / %d"),Scroll+1,FMath::Min(Scroll+VisibleRows,Profile->Warehouse->GridHeight),Profile->Warehouse->GridHeight);
    else if(Player.IsValid())if(auto Chest=Player->SearchedChest.Get())S=Chest->LootLabel();
    Design->SourceTitle->SetText(FText::FromString(S));
 }
 FString DropAction() const
 {
    if(Player.IsValid() && DropHit(Pointer))return TEXT("松开丢到脚边");
    if(!Last.Bag)return TEXT("移到目标位置");
    if(!Valid)return Last.Slot==INDEX_NONE?TEXT("无法放置"):TEXT("装备槽不匹配");
    if(Last.Slot!=INDEX_NONE)return TEXT("松开装备");
    const int32 Merged=Last.Bag->StackRoom(Source.Get(),Item.UID,Last.Cell-Grip);
    if(Merged>0) return FString::Printf(TEXT("松开并入 %d 件"),Merged);
    return TEXT("松开放置");
 }
 struct FPanelRect {FVector2D Origin,Extent;};
 FPanelRect Bounds(const UWidget* Widget)const
 {
    if(!Widget || !Widget->IsVisible())return {{0,0},{0,0}};
    const auto& Region=Widget->GetCachedGeometry();
    const auto& Host=GetCachedGeometry();
    FVector2D A=Host.AbsoluteToLocal(Region.LocalToAbsolute(FVector2D::ZeroVector));
    FVector2D B=Host.AbsoluteToLocal(Region.LocalToAbsolute(Region.GetLocalSize()));
    return {A,B-A};
 }
 FPanelRect SourceBounds()const
 {
    if(Design.IsValid())return Bounds(Design->SourceRegion);
    return {{bAtCamp?505.:520.,100},{8*Tile,VisibleRows*Tile}};
 }
 bool DropHit(FVector2D P)const
 {
    if(!Design.IsValid())return Inside(P,{520,505},{350,40});
    auto R=Bounds(Design->DropZone);return Inside(P,R.Origin,R.Extent);
 }
 TArray<FGridArea> Areas()const
 {
    TArray<FGridArea> Out;
    if(!Profile.IsValid() || !Pack.IsValid())return Out;
    if(Design.IsValid()){
        auto Add=[&](UInventoryComponent* Bag,UWidget* Region,int Rows,int Cols,int Slot,int First,int LayoutCols,int LayoutRows){
            auto R=Bounds(Region);
            double Step=FMath::Min(R.Extent.X/FMath::Max(LayoutCols,1),R.Extent.Y/FMath::Max(LayoutRows,1));
            if(Step>0)Out.Add({Bag,R.Origin,First,Rows,Cols,Slot,Step});
        };
        Add(Pack.Get(),Design->PackRegion,Pack->GridHeight,Pack->GridWidth,-1,0,Pack->GridWidth,Pack->GridHeight);
        Add(Profile->Safe,Design->SafeRegion,Profile->Safe->GridHeight,Profile->Safe->GridWidth,-1,0,Profile->Safe->GridWidth,Profile->Safe->GridHeight);
        for(int i=0;i<EquipmentRegions.Num();++i)Add(Pack.Get(),EquipmentRegions[i].Get(),1,3,i,0,3,1);
        UInventoryComponent* External=bAtCamp?Profile->Warehouse.Get():nullptr;
        if(!bAtCamp && Player.IsValid())if(auto C=Player->SearchedChest.Get())External=C->Loot;
        if(External)Add(External,Design->SourceRegion,bAtCamp?FMath::Min(VisibleRows,External->GridHeight):External->GridHeight,External->GridWidth,-1,bAtCamp?Scroll:0,
            bAtCamp?8:External->GridWidth,bAtCamp?VisibleRows:External->GridHeight);
        return Out;
    }
    if(!bAtCamp){
        Out.Add({Pack.Get(),{210,100},0,Pack->GridHeight,Pack->GridWidth,-1});
        Out.Add({Profile->Safe,{24,385},0,Profile->Safe->GridHeight,Profile->Safe->GridWidth,-1});
        for(int i=0;i<Pack->Slots.Num();++i)Out.Add({Pack.Get(),{24.,100.+i*55},0,1,3,i});
        if(Player.IsValid())if(auto Chest=Player->SearchedChest.Get())
            Out.Add({Chest->Loot,{520,100},0,Chest->Loot->GridHeight,Chest->Loot->GridWidth,-1});
        return Out;
    }
    Out.Add({Pack.Get(),{24,100},0,Pack->GridHeight,Pack->GridWidth,-1});
    Out.Add({Profile->Safe,{310,100},0,Profile->Safe->GridHeight,Profile->Safe->GridWidth,-1});
    for(int i=0;i<Pack->Slots.Num();++i)
        Out.Add({Pack.Get(),{24.+(i%2)*145,418.+(i/2)*57},0,1,3,i});
    if(bAtCamp)Out.Add({Profile->Warehouse,{505,100},Scroll,VisibleRows,Profile->Warehouse->GridWidth,-1});
    return Out;
 }
 static FVector2D Size(const FGridArea& A){return {A.Cols*A.Step,A.Rows*A.Step};}
 static bool Inside(FVector2D P,FVector2D O,FVector2D S)
 {return P.X>=O.X && P.Y>=O.Y && P.X<O.X+S.X && P.Y<O.Y+S.Y;}
 FGridHit Hit(FVector2D P)const
 {
    for(const auto& A:Areas()) if(Inside(P,A.Origin,Size(A)))
    {
        FVector2D V=(P-A.Origin)/A.Step;
        return {A.Bag,{FMath::FloorToInt32(V.X),FMath::FloorToInt32(V.Y)+A.First},A.Slot};
    }
    return {};
 }
 static FIntPoint Extent(UInventoryComponent* Bag,const FInventoryItem& I,bool Rotated)
 {int W,H;Bag->GetItemSize(I.ItemID,W,H);return Rotated?FIntPoint(H,W):FIntPoint(W,H);}
 bool FindAt(const FGridHit& H,FInventoryItem& Found) const
 {
    if(!H.Bag)return false;
    for(const auto& I:H.Bag->Contents())
    {
        if(H.Slot!=I.SlotIndex)continue;
        FIntPoint Off=H.Cell-FIntPoint(I.GridX,I.GridY);
        FIntPoint D=Extent(H.Bag,I,I.bRotated);
        if(H.Slot==-1 && (Off.X<0 || Off.Y<0 || Off.X>=D.X || Off.Y>=D.Y))continue;
        Found=I;return true;
    }
    return false;
 }
 bool Pick(const FGridHit& H)
 {
    if(!FindAt(H,Item))return false;
    Inspect(H.Bag,Item);
    Source=H.Bag;Rotated=Item.bRotated;
    Grip=H.Slot==-1?H.Cell-FIntPoint(Item.GridX,Item.GridY):FIntPoint::ZeroValue;
    DragStep=Tile;
    for(const auto& Area:Areas())if(Area.Bag==H.Bag && Area.Slot==H.Slot){DragStep=Area.Step;break;}
    SetToolTip(nullptr);
    HoverText.Reset();
    Last=H;Manual=false;Preview(false);return true;
 }
 void Turn()
 {
    const FIntPoint D=Extent(Source.Get(),Item,Rotated);
    Grip=Rotated ? FIntPoint(Grip.Y,D.X-1-Grip.X) : FIntPoint(D.Y-1-Grip.Y,Grip.X);
    Rotated=!Rotated;
 }
 bool Fits()const
 {
    if(Last.Bag && Last.Slot==INDEX_NONE && Source.IsValid() && Last.Bag->StackRoom(Source.Get(),Item.UID,Last.Cell-Grip)>0)return true;
    if(Last.Bag && Last.Slot!=INDEX_NONE && Source.IsValid() &&
        Last.Bag->CanTransferWithSlotSwap(Source.Get(),Item.UID,Rotated,Last.Slot))return true;
    return Last.Bag && Last.Bag->CanTransfer(Source.Get(),Item.UID,Rotated,Last.Slot==-1?Last.Cell-Grip:FIntPoint::ZeroValue,Last.Slot);
 }
 void Preview(bool Auto)
 {
    Invalidate(EInvalidateWidgetReason::Paint);
    Valid=Fits();
    if(!Valid && Last.Bag && Auto && !Manual)
    {
        Turn();
        Valid=Fits();
        if(!Valid && Last.Slot==INDEX_NONE)
        {
            const FIntPoint OriginalGrip=Grip;
            const FIntPoint D=Extent(Source.Get(),Item,Rotated);
            for(int y=0;y<D.Y && !Valid;y++)for(int x=0;x<D.X && !Valid;x++)
            {
                Grip={x,y};Valid=Fits();
            }
            if(!Valid) Grip=OriginalGrip;
        }
        if(!Valid)Turn();
    }
 }
 void Move(FVector2D P)
 {
    Pointer=P;Invalidate(EInvalidateWidgetReason::Paint);FGridHit NewHit=Hit(P);
    if(!(NewHit==Last)){Last=NewHit;Manual=false;Preview(true);}
 }
 FReply Cancel(){Source.Reset();Valid=false;Invalidate(EInvalidateWidgetReason::Paint);return FReply::Handled().ReleaseMouseCapture();}
 virtual FReply OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)override
 {
    if (E.GetEffectingButton() == EKeys::RightMouseButton && !bAtCamp && Player.IsValid() && !Source.IsValid())
    {
        const FGridHit Cell = Hit(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
        FInventoryItem Stack;
        if (Cell.Bag == Pack.Get() && Cell.Slot == INDEX_NONE && FindAt(Cell, Stack))
        {
            const auto* Def = Pack->GetDefinition(Stack.ItemID);
            if (Def && Def->IsUsable())
            {
                if (!Player->UseInventoryStack(Stack.UID)) Message = TEXT("当前无法使用该物品");
                return FReply::Handled();
            }
        }
    }
    if(E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Unhandled();
    Pointer=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    if(!Design.IsValid() && Inside(Pointer,{786,14},{95,45})){Close.ExecuteIfBound();return FReply::Handled();}
    if(!Design.IsValid() && bAtCamp && Inside(Pointer,{505,514},{158,38})){
        bool Saved=Profile->DepositAll();Invalidate(EInvalidateWidgetReason::Paint);
        Message=Saved?(Pack->GetGridItems().IsEmpty()?TEXT("已全部入库"):TEXT("剩余物品没有合适的空位")):Profile->Error;
        return FReply::Handled().SetUserFocus(AsShared());}
    const auto Right=SourceBounds();
    if(!bAtCamp && Inside(Pointer,Right.Origin,Right.Extent)){
        int Row=Scroll+FMath::FloorToInt((Pointer.Y-Right.Origin.Y)/(Right.Extent.Y/VisibleRows));
        if(Player.IsValid() && Player->SearchedChest.IsExplicitlyNull() && Nearby.IsValidIndex(Row))
            if(auto Ground=Nearby[Row].Get();Ground && Ground->Reachable(Player.Get()) && Pick({Ground->Items,{0,0},INDEX_NONE}))
                return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
    }
    if(Pick(Hit(Pointer)))return FReply::Handled().CaptureMouse(AsShared()).SetUserFocus(AsShared());
    return FReply::Handled().SetUserFocus(AsShared());
 }
 virtual FReply OnMouseMove(const FGeometry& G,const FPointerEvent& E)override
 {
    const FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    if(Source.IsValid())Move(P);
    else {
        FGridHit H=Hit(P);
        const auto Right=SourceBounds();
        if(!H.Bag && Player.IsValid() && Player->SearchedChest.IsExplicitlyNull() && Inside(P,Right.Origin,Right.Extent))
        {
            const int32 Row=Scroll+FMath::FloorToInt((P.Y-Right.Origin.Y)/(Right.Extent.Y/VisibleRows));
            if(Nearby.IsValidIndex(Row) && Nearby[Row].IsValid()) H={Nearby[Row]->Items,{0,0},INDEX_NONE};
        }
        Pointer=P;
        FInventoryItem Hover;
        FString Caption;
        if(FindAt(H,Hover)){
            const auto* D=H.Bag->GetDefinition(Hover.ItemID);
            Caption=FString::Printf(TEXT("%s:%d:%d:%d:%d"),*Hover.ItemID.ToString(),Hover.StackCount,Hover.bRotated,Hover.Energy,Hover.Durability);
            Inspect(H.Bag,Hover);
            if(!InspectionRegion.IsValid() && Caption!=HoverText){
                FString Name=D?D->DisplayName.ToString():Hover.ItemID.ToString();
                if(D)if(auto* Gear=D->Gear.LoadSynchronous();Gear && Gear->MaxEnergy>0)
                    Name+=FString::Printf(TEXT("  能量 %d/%d · 耐久 %d"),Hover.Energy<0?Gear->MaxEnergy:Hover.Energy,Gear->MaxEnergy,Hover.Durability<0?Gear->Life:Hover.Durability);
                SetToolTip(ItemToolTip(Name,D,Hover.StackCount,Extent(H.Bag,Hover,Hover.bRotated)));
            }
        }
        else if(!HoverText.IsEmpty()) SetToolTip(nullptr);
        HoverText=Caption;
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    return FReply::Handled();
 }
 virtual FReply OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)override
 {
    if(E.GetEffectingButton()==EKeys::LeftMouseButton && Source.IsValid()){
        Move(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
        TOptional<bool> DropResult;
        if(Player.IsValid() && DropHit(Pointer)){
            if(Player->HasNetworkRaidStatus()){
                const FRaidContainerRef From=Player->MakeRaidContainerRef(Source.Get());
                if(From.Kind==ERaidContainerKind::Self)
                    Player->RequestRaidDrop(From,Item.UID);
                else
                    Message=TEXT("不能丢弃容器内物品");
            }else{
                DropResult=Player->DropAtFeet(Source.Get(),Item.UID);
                if(!DropResult.GetValue())Message=TEXT("无法丢弃此物品");
            }
        }else if(Last.Bag){
            const FIntPoint Cell=Last.Slot==INDEX_NONE?Last.Cell-Grip:FIntPoint::ZeroValue;
            const bool SamePlace=Source.Get()==Last.Bag && Item.SlotIndex==Last.Slot &&
                (Last.Slot!=INDEX_NONE || (Cell==FIntPoint(Item.GridX,Item.GridY) && Rotated==Item.bRotated));
            if(!SamePlace){
                if (Player.IsValid() && Player->HasNetworkRaidStatus())
                {
                    const FRaidContainerRef From=Player->MakeRaidContainerRef(Source.Get());
                    const FRaidContainerRef To=Player->MakeRaidContainerRef(Last.Bag);
                    if(!From.IsValid() || !To.IsValid())
                        Message=TEXT("容器已关闭或不在可操作范围");
                    else if(To.Kind==ERaidContainerKind::Ground)
                        Message=TEXT("不能把物品直接放进地面");
                    else
                        Player->RequestRaidTransfer(From,To,Item.UID,Rotated,Cell,Last.Slot);
                }
                else
                {
                    DropResult=Valid && Profile->TransferItem(Source.Get(),Item.UID,Last.Bag,Rotated,Cell,Last.Slot);
                    if(Valid && !DropResult.GetValue())Message=Profile->Error;
                }
            }
        }
        if(Design.IsValid() && DropResult.IsSet())
            FSlateApplication::Get().PlaySound(DropResult.GetValue()?Design->DropAcceptedSound:Design->DropRejectedSound,E.GetUserIndex());
        if(bAtCamp)RefreshCaption();
        if(Design.IsValid() && !Message.IsEmpty())Design->HintText->SetText(FText::FromString(Message));
        return Cancel();
    }
    return FReply::Handled();
 }
 virtual void OnMouseCaptureLost(const FCaptureLostEvent&)override{Source.Reset();Valid=false;Invalidate(EInvalidateWidgetReason::Paint);}
 virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent& E)override
 {
    if(E.GetKey()==EKeys::M && Player.IsValid() && !bAtCamp)
    {
        if(!E.IsRepeat())Player->ToggleTacticalMap();
        return FReply::Handled().ReleaseMouseCapture();
    }
    if(E.GetKey()==EKeys::R && Source.IsValid()){
        if(!E.IsRepeat()){Turn();Manual=true;Preview(false);}return FReply::Handled();}
    if(E.GetKey()==EKeys::Escape || E.GetKey()==EKeys::Tab){
        if(Source.IsValid() && E.GetKey()==EKeys::Escape)return Cancel();
        if(!E.IsRepeat())Close.ExecuteIfBound();return FReply::Handled().ReleaseMouseCapture();}
    return FReply::Handled();
 }
 virtual FReply OnMouseWheel(const FGeometry& G,const FPointerEvent& E)override
 {
    FVector2D P=G.AbsoluteToLocal(E.GetScreenSpacePosition());
    const auto Right=SourceBounds();
    if(!bAtCamp && Inside(P,Right.Origin,Right.Extent)){
        Scroll=FMath::Clamp(Scroll-FMath::RoundToInt(E.GetWheelDelta()*3),0,FMath::Max(0,Nearby.Num()-VisibleRows));
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    if(bAtCamp && Inside(P,Right.Origin,Right.Extent)){
        Scroll=FMath::Clamp(Scroll-FMath::RoundToInt(E.GetWheelDelta()*3),0,FMath::Max(0,Profile->Warehouse->GridHeight-VisibleRows));
        Invalidate(EInvalidateWidgetReason::Paint);
        RefreshCaption();if(Source.IsValid())Move(P);
    }
    return FReply::Handled();
 }
 void Inspect(UInventoryComponent* Bag,const FInventoryItem& Entry)
 {
    if(!InspectionRegion.IsValid())return;
    InspectedBag=Bag;
    InspectedItem=Entry;
 }
 void RefreshInspection()
 {
    if(!InspectionRegion.IsValid() || !Player.IsValid())return;
    if(InspectedBag.IsValid()){
        auto* Bag=InspectedBag.Get();
        if((Bag==Pack.Get() || Bag==Profile->Safe || Player->CanUseLoot(Bag))
            && Bag->FindItem(InspectedItem.UID,InspectedItem))return;
    }
    InspectedBag.Reset();
    auto* Chest=Player->SearchedChest.Get();
    auto* Available=Chest?Chest->Loot.Get():nullptr;
    if(!Chest && Nearby.IsValidIndex(Scroll) && Nearby[Scroll].IsValid())Available=Nearby[Scroll]->Items;
    if(Available){
        const auto Items=Available->GetGridItems();
        if(!Items.IsEmpty())Inspect(Available,Items[0]);
    }
 }
 virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 L,const FWidgetStyle&,bool)const override
 {
    auto Geo=[&](FVector2D P,FVector2D S){return G.ToPaintGeometry(FVector2f(S),FSlateLayoutTransform(FVector2f(P)));};
    auto Box=[&](FVector2D P,FVector2D S,FLinearColor C,int Layer){FSlateDrawElement::MakeBox(Out,L+Layer,Geo(P,S),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,C);};
    auto Label=[&](FVector2D P,const FString& S,int Font,int Layer,FLinearColor Ink)
    {
        FSlateDrawElement::MakeText(Out,L+Layer,Geo(P,{850,48}),S,FCoreStyle::GetDefaultFontStyle("Regular",Font),ESlateDrawEffect::None,Ink);
    };
    const FLinearColor Ivory=Design.IsValid()?Design->ItemTextColor:FLinearColor(.93,.88,.74);
    const FLinearColor Brass=Design.IsValid()?Design->IconColor:FLinearColor(.71,.53,.28);
    auto Text=[&](FVector2D P,const FString& S,int Font,int Layer){Label(P,S,Font,Layer,Ivory);};
    auto Gradient=[&](FVector2D P,FVector2D S,FLinearColor Top,FLinearColor Base,int Layer)
    {
        FSlateDrawElement::MakeGradient(Out,L+Layer,Geo(P,S),
            {{FVector2f::ZeroVector,Top},{FVector2f(S),Base}},Orient_Vertical);
    };
    auto Stroke=[&](FVector2D P,float Scale,std::initializer_list<FVector2f> Points,FLinearColor Color,int Layer,float Width=1.f)
    {
        TArray<FVector2f> Line;
        Line.Reserve(Points.size());
        for(const auto& V:Points) Line.Add(FVector2f(P)+V*Scale);
        FSlateDrawElement::MakeLines(Out,L+Layer,G.ToPaintGeometry(),Line,ESlateDrawEffect::None,Color,true,Width);
    };
    if(!Design.IsValid())Box({0,0},{900,590},FLinearColor(.023,.039,.043,1),0);
    if(!Profile.IsValid() || !Pack.IsValid())return L+1;
    if(InspectionRegion.IsValid() && InspectedBag.IsValid())
    {
        const auto R=Bounds(InspectionRegion.Get());
        const auto* D=InspectedBag->GetDefinition(InspectedItem.ItemID);
        if(D && R.Extent.X>0 && R.Extent.Y>64){
            Text(R.Origin,D->DisplayName.ToString(),17,2);
            Box(R.Origin+FVector2D(0,32),{R.Extent.X,1},Brass*.56f,2);
            FString Info = UsageInfo(*D);
            if (D->IsUsable() && !bAtCamp && InspectedBag == Pack)
                Info += TEXT(" · 右键使用");
            const float Extra = Info.IsEmpty() ? 0.f : 18.f;
            if (Extra > 0.f) Label(R.Origin+FVector2D(0,R.Extent.Y-37),Info,10,2,Ivory);
            const FVector2D Available(R.Extent.X,FMath::Max(1.,R.Extent.Y-62-Extra));
            if(D->Icon){
                const FVector2D Pixels(D->Icon->GetSizeX(),D->Icon->GetSizeY());
                const double Scale=FMath::Min(Available.X/FMath::Max(1.,Pixels.X),Available.Y/FMath::Max(1.,Pixels.Y));
                const auto Size=Pixels*Scale;
                FSlateBrush Brush;Brush.SetResourceObject(D->Icon);
                FSlateDrawElement::MakeBox(Out,L+2,Geo(R.Origin+FVector2D(0,36)+(Available-Size)*.5,Size),&Brush);
            }
            const FIntPoint Cells=Extent(InspectedBag.Get(),InspectedItem,InspectedItem.bRotated);
            Label(R.Origin+FVector2D(0,R.Extent.Y-19),FString::Printf(TEXT("%s     %d × %d 格     数量 %d"),InkFor(D->Type).Category,Cells.X,Cells.Y,InspectedItem.StackCount),11,2,Ivory);
        }
    }
    if(UsageRegion.IsValid())
    {
        const auto R=Bounds(UsageRegion.Get());
        if(R.Extent.X>=60 && R.Extent.Y>=18)
        {
            int32 Used=0;
            for(const auto& Entry:Pack->GetGridItems())
            {
                const FIntPoint Cells=Extent(Pack.Get(),Entry,Entry.bRotated);
                Used+=Cells.X*Cells.Y;
            }
            const int32 Total=FMath::Max(1,Pack->GridWidth*Pack->GridHeight);
            const FString Count=FString::Printf(TEXT("%d / %d 格"),Used,Total);
            if(R.Extent.Y<48)
            {
                Label(R.Origin,Count,11,2,Ivory);
            }
            else
            {
                Label(R.Origin,TEXT("背包容量"),10,2,Brass);
                Text(R.Origin+FVector2D(0,17),Count,13,2);
                const double Width=R.Extent.X-6;
                Box(R.Origin+FVector2D(0,42),{Width,3},FLinearColor(.075,.10,.095),2);
                if(Used>0)
                    Box(R.Origin+FVector2D(0,42),{Width*FMath::Clamp(double(Used)/Total,0.,1.),3},
                        Used==Total?FLinearColor(.86,.49,.22):FLinearColor(.38,.69,.59),3);
            }
        }
    }
    if(!Design.IsValid()){Text({24,18},bAtCamp?TEXT("营地整备"):TEXT("随身装备"),22,1);
    Text({790,22},TEXT("关闭 ×"),14,1);
    if(bAtCamp){Text({24,66},TEXT("背包"),15,1);Text({310,66},TEXT("保险箱 · 阵亡保留"),13,1);Text({24,378},TEXT("装备栏"),15,1);}
    }
    if(!bAtCamp){
        if(!Design.IsValid()){Text({24,66},TEXT("装备"),15,1);Text({24,350},TEXT("保险箱 · 阵亡保留"),13,1);
        Text({210,66},TEXT("随身背包"),15,1);
        }
        auto Chest=Player.IsValid()?Player->SearchedChest.Get():nullptr;
        if(!Design.IsValid())Text({520,66},Chest?Chest->LootLabel():TEXT("附近地面物品"),15,1);
        if(!Chest){
            auto Right=SourceBounds();
            double RowHeight=Right.Extent.Y/VisibleRows;
            if(Nearby.IsEmpty() && Right.Extent.X>=155 && Right.Extent.Y>=80)
            {
                const FVector2D Center=Right.Origin+Right.Extent*.5;
                const FLinearColor Mark(.31,.38,.34);
                Stroke(Center,1,{{-17,-17},{-7,-17},{-3,-21},{4,-21},{8,-17},{17,-17},{17,1},{-17,1},{-17,-17}},Mark,2);
                Stroke(Center,1,{{-16,-12},{0,-6},{16,-12}},Mark,2);
                Label(Center+FVector2D(-64,13),TEXT("附近没有可拾取物品"),11,2,FLinearColor(.59,.65,.59));
            }
            for(int Row=0;Row<VisibleRows && Nearby.IsValidIndex(Scroll+Row);++Row){
                auto Ground=Nearby[Scroll+Row].Get();if(!Ground)continue;
                auto Items=Ground->Items->GetGridItems();if(Items.IsEmpty())continue;
                auto& I=Items[0];auto D=Pack->GetDefinition(I.ItemID);
                FVector2D P=Right.Origin+FVector2D(0,Row*RowHeight);
                const auto Accent=QualityOf(D)?QualityOf(D)->Tint:InkFor(D?D->Type:EItemType::Other).Color;
                const bool Hovered=IsHovered() && !Source.IsValid() && Inside(Pointer,P,{Right.Extent.X,RowHeight});
                Gradient(P,{Right.Extent.X,FMath::Max(1.,RowHeight-2)},Hovered?FLinearColor(.105,.14,.13):FLinearColor(.052,.073,.072),FLinearColor(.032,.051,.052),1);
                Box(P,{2,FMath::Max(1.,RowHeight-2)},Accent,2);
                const double Side=FMath::Clamp(RowHeight-4.,1.,40.);
                if(D && D->Icon){
                    FSlateBrush Brush;Brush.SetResourceObject(D->Icon);
                    FSlateDrawElement::MakeBox(Out,L+2,Geo(P+FVector2D(3,2),FVector2D(Side)),&Brush);
                }
                const double Inset=D && D->Icon?Side+8.:8.;
                Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(FMath::Max(1.,Right.Extent.X-Inset-52),RowHeight),FSlateLayoutTransform(FVector2f(P+FVector2D(Inset,0))))));
                Text(P+FVector2D(Inset,(RowHeight-18)*.5),FString::Printf(TEXT("%s  ×%d"),D?*D->DisplayName.ToString():*I.ItemID.ToString(),I.StackCount),11,2);
                Out.PopClip();
                Label(P+FVector2D(Right.Extent.X-46,(RowHeight-15)*.5),FString::Printf(TEXT("%.1f m"),Ground->GetDistanceTo(Player.Get())*.01),10,2,FLinearColor(.61,.72,.66));
            }
        }
        if(!Design.IsValid()){Box({520,505},{350,40},FLinearColor(.17,.105,.07,1),1);Text({535,513},TEXT("拖到这里 · 丢到脚边"),13,2);}
    }
    if(!Design.IsValid() && bAtCamp){
        Text({505,66},FString::Printf(TEXT("仓库    %d–%d / %d 行"),Scroll+1,Scroll+VisibleRows,Profile->Warehouse->GridHeight),15,1);
        Text({510,520},TEXT("全部入库 →"),15,1);
    }
    if(!Design.IsValid())Text({24,555},Message.IsEmpty()?TEXT("左键拖拽　 R 旋转　 Esc 取消或关闭"):Message,12,1);
    auto DrawItem=[&](UInventoryComponent* Bag,const FInventoryItem& I,FVector2D P,FVector2D S,bool R,int Layer,bool Ghost,bool Equipped=false){
        FStorageItemPaint Paint;
        Paint.Style=Design.Get();
        Paint.Hovered=!Source.IsValid() && IsHovered() && Inside(Pointer,P,S);
        Paint.Equipped=Equipped;
        Paint.Ghost=Ghost;
        Paint.OverTarget=Last.Bag!=nullptr;
        Paint.Valid=Valid;
        Paint.Draw(G,Out,L+Layer,Bag,I,P,S,R);
    };
    for(const auto& A:Areas()){
        Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(Size(A)),FSlateLayoutTransform(FVector2f(A.Origin)))));
        const FLinearColor Cell=Design.IsValid()?Design->CellColor:FLinearColor(.033,.047,.05);
        if(A.Slot==INDEX_NONE)for(int y=0;y<A.Rows;y++)for(int x=0;x<A.Cols;x++){
            const auto Corner=A.Origin+FVector2D(x,y)*A.Step;
            Box(Corner,FVector2D(A.Step-1),Cell,1);
        }
        if(A.Slot!=-1){
            static const TMap<FName,FString> Names={{TEXT("Primary"),TEXT("主武器")},{TEXT("Secondary"),TEXT("副武器")},{TEXT("Armor"),TEXT("护甲")},{TEXT("Helmet"),TEXT("头盔")}};
            const FName SlotName=Pack->Slots[A.Slot].SlotName;
            const auto* Name=Names.Find(SlotName);
            Gradient(A.Origin,Size(A)-FVector2D(1),Cell,FLinearColor(.020,.032,.034),1);
            const float Radius=A.Step*.29;
            const FVector2D Center=A.Origin+FVector2D(A.Step*.52,A.Step*.50);
            const FLinearColor Mark(.34,.40,.36);
            if(SlotName==TEXT("Armor"))
                Stroke(Center,Radius,{{-.68f,-.62f},{-.26f,-.88f},{0,-.60f},{.26f,-.88f},{.68f,-.62f},{.84f,-.14f},{.53f,.02f},{.50f,.69f},{0,.90f},{-.50f,.69f},{-.53f,.02f},{-.84f,-.14f},{-.68f,-.62f}},Mark,2);
            else if(SlotName==TEXT("Helmet"))
                Stroke(Center,Radius,{{-.7f,.48f},{-.77f,-.16f},{-.53f,-.66f},{0,-.89f},{.53f,-.66f},{.77f,-.16f},{.7f,.48f},{.38f,.72f},{.38f,.04f},{0,.20f},{-.38f,.04f},{-.38f,.72f},{-.7f,.48f}},Mark,2);
            else if(SlotName==TEXT("Secondary"))
            {
                Stroke(Center,Radius,{{-.74f,-.63f},{.1f,-.45f},{.60f,.05f},{.78f,.77f},{.10f,.42f},{-.45f,-.07f},{-.74f,-.63f},{.75f,.75f}},Mark,2);
                Stroke(Center,Radius,{{-.7f,.60f},{.81f,-.84f},{.57f,-.77f}},Mark,2);
            }
            else if(SlotName==TEXT("Primary"))
            {
                Stroke(Center,Radius,{{-.36f,.23f},{.4f,-.70f},{.85f,-.89f},{.70f,-.42f},{-.17f,.42f}},Mark,2);
                Stroke(Center,Radius,{{-.56f,.08f},{.00f,.62f}},Mark,2);
                Stroke(Center,Radius,{{-.26f,.36f},{-.77f,.89f}},Mark,2,2.f);
            }
            else
                Stroke(Center,Radius,{{0,-.75f},{.65f,0},{0,.75f},{-.65f,0},{0,-.75f}},Mark,2);
            Label(A.Origin+FVector2D(A.Step*1.04,(A.Step-17)*.5),Name?*Name:SlotName.ToString(),10,2,FLinearColor(.60,.65,.59));
        }
        for(const auto& I:A.Bag->Contents()){
            if(I.SlotIndex!=A.Slot)continue;
            FIntPoint D=Extent(A.Bag,I,I.bRotated);
            if(A.Slot==INDEX_NONE && (I.GridY+D.Y<=A.First || I.GridY>=A.First+A.Rows))continue;
            FVector2D P=A.Slot==-1?A.Origin+FVector2D(I.GridX,I.GridY-A.First)*A.Step:A.Origin;
            const FVector2D ItemSize=A.Slot==-1?FVector2D(D)*A.Step:Size(A);
            DrawItem(A.Bag,I,P,ItemSize,I.bRotated,3,false,A.Slot!=INDEX_NONE);
            if(Source.Get()==A.Bag && Item.UID==I.UID)Box(P,ItemSize,FLinearColor(.03,.04,.05,.65),6);
        }
        if(Source.IsValid() && Last.Bag==A.Bag && Last.Slot==A.Slot){
            FIntPoint D=Extent(Source.Get(),Item,Rotated),DropCell=Last.Cell-Grip;
            FVector2D P=A.Slot==-1?A.Origin+FVector2D(DropCell.X,DropCell.Y-A.First)*A.Step:A.Origin;
            DrawItem(Source.Get(),Item,P,A.Slot==-1?FVector2D(D)*A.Step:Size(A),Rotated,7,true,A.Slot!=INDEX_NONE);
        }
        Out.PopClip();
    }
    if(Source.IsValid() && !Last.Bag)DrawItem(Source.Get(),Item,Pointer-FVector2D(Grip)*DragStep,FVector2D(Extent(Source.Get(),Item,Rotated))*DragStep,Rotated,8,true);
    if(Source.IsValid())
    {
        const FString Action=DropAction();
        const double Width=Action.Len()*14.+20.;
        const FVector2D Pos(FMath::Clamp(Pointer.X+14.,0.,FMath::Max(0.,G.GetLocalSize().X-Width)),
            FMath::Clamp(Pointer.Y+20.,0.,FMath::Max(0.,G.GetLocalSize().Y-24.)));
        const FLinearColor Mark=Player.IsValid() && DropHit(Pointer)?FLinearColor(.95,.57,.23):
            !Last.Bag?Brass:Valid?FLinearColor(.49,.85,.67):FLinearColor(.98,.43,.28);
        Box(Pos,{Width,23},FLinearColor(.017,.027,.028,.98),12);
        Box(Pos,{2,23},Mark,13);
        Label(Pos+FVector2D(8,3),Action,10,14,Mark);
    }
    return L+14;
 }
private:
 TWeakObjectPtr<UStorageScreen> Design;
 TWeakObjectPtr<UWidget> UsageRegion;
 TWeakObjectPtr<UWidget> InspectionRegion;
 TWeakObjectPtr<UInventoryComponent> InspectedBag;
 FInventoryItem InspectedItem;
 TArray<TWeakObjectPtr<UWidget>> EquipmentRegions;
 FString SourceCaption;
 TWeakObjectPtr<ARuinsMapCharacter> Player;
 TArray<TWeakObjectPtr<ARaidGroundLoot>> Nearby;
 double NextRefresh=0,DragStep=Tile;
 TWeakObjectPtr<URuinsQuests> Profile;
 TWeakObjectPtr<UInventoryComponent> Pack,Source;
 FSimpleDelegate Close;
 FInventoryItem Item;
 FGridHit Last;
 FString HoverText;
 FIntPoint Grip=FIntPoint::ZeroValue;
 FVector2D Pointer{};
 TSharedPtr<SScrollBar> Bar;
 int Scroll=0;
 bool Rotated=false,Manual=false,Valid=false,bAtCamp=false;
 FString Message;
};
}
TSharedRef<SWidget> FStorageView::Make(URuinsQuests* Q,UInventoryComponent* Bag,FSimpleDelegate Close)
{
 auto Grid=SNew(SStorageGrid,Q,Bag,Close);
 FocusTarget=Grid;
 TSharedRef<SWidget> Body=Grid;
 if(auto* GI=Q->GetGameInstance();GI && GI->GetWorld()){
    const TCHAR* Path=Bag==Q->CampPack?TEXT("/Game/界面/营地/WBP_仓库.WBP_仓库_C"):TEXT("/Game/界面/背包/WBP_搜刮背包.WBP_搜刮背包_C");
    if(auto Class=LoadClass<UStorageScreen>(nullptr,Path)){
        if(auto* Screen=CreateWidget<UStorageScreen>(GI,Class)){
            Body=Screen->TakeWidget();
            if(Screen->InteractionSurface && Screen->SourceTitle && Screen->HintText){
                Grid->AttachDesign(Screen);Screen->CloseAction=Close;Screen->InteractionSurface->SetContent(Grid);
                return SNew(SRuinsMenuFrame)[Body];
            }else Body=Grid;
        }
    }
 }
 return SNew(SRuinsMenuFrame).DesignSize(FVector2D(900,590)).BackdropOpacity(.78f)[Body];
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/GameInstance.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStorageScrollTest,"Wangyi.Inventory.WarehouseScroll",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FStorageScrollTest::RunTest(const FString&)
{
    auto* Profile=NewObject<URuinsQuests>(NewObject<UGameInstance>());
    Profile->Safe=NewObject<UInventoryComponent>(Profile);
    Profile->Safe->GridWidth=3;Profile->Safe->GridHeight=3;
    Profile->Warehouse=NewObject<UInventoryComponent>(Profile);
    Profile->Warehouse->GridWidth=8;Profile->Warehouse->GridHeight=32;
    Profile->CampPack=NewObject<UInventoryComponent>(Profile);
    auto Grid=SNew(SStorageGrid,Profile,Profile->CampPack.Get(),FSimpleDelegate());
    const FGeometry G=FGeometry::MakeRoot(FVector2f(900,590),FSlateLayoutTransform());
    const FVector2D Target(528,120);
    const TSet<FKey> Buttons;
    auto Wheel=[&](FVector2D P,float Delta){
        Grid->OnMouseWheel(G,FPointerEvent(0,P,P,Buttons,FKey(),Delta,FModifierKeysState()));
    };
    Wheel(Target,-4.f);
    TestEqual(TEXT("Scrolled drop address is actual row 12"),Grid->Hit(Target).Cell.Y,12);
    Wheel({45,120},-4.f);
    TestEqual(TEXT("Wheel over pack leaves warehouse unchanged"),Grid->Hit(Target).Cell.Y,12);
    TestEqual(TEXT("Pack coordinates unchanged"),Grid->Hit({45,120}).Cell.Y,0);
    Wheel(Target,-100.f);
    TestEqual(TEXT("Final visible cell maps to bottom row"),Grid->Hit(Target+FVector2D(0,8*Tile)).Cell.Y,31);
    return true;
}
#endif



