#include "UI/RuinsStorageView.h"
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
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Engine/Texture2D.h"

namespace {
constexpr float Tile=44;
constexpr int VisibleRows=9;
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
    if(Player.IsValid() && Now>=NextRefresh){NextRefresh=Now+.18;UpdateNearby();Invalidate(EInvalidateWidgetReason::Paint);}
 }
 void AttachDesign(UStorageScreen* InDesign)
 {
    Design=InDesign;
    SourceCaption=InDesign->SourceTitle->GetText().ToString();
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
        if(External)Add(External,Design->SourceRegion,bAtCamp?FMath::Min(VisibleRows,External->GridHeight):External->GridHeight,External->GridWidth,-1,bAtCamp?Scroll:0,8,VisibleRows);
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
 bool Pick(const FGridHit& H)
 {
    if(!H.Bag)return false;
    for(const auto& I:H.Bag->Contents())
    {
        if(H.Slot!=I.SlotIndex)continue;
        FIntPoint Off=H.Cell-FIntPoint(I.GridX,I.GridY);
        FIntPoint D=Extent(H.Bag,I,I.bRotated);
        if(H.Slot==-1 && (Off.X<0 || Off.Y<0 || Off.X>=D.X || Off.Y>=D.Y))continue;
        Item=I;Source=H.Bag;Rotated=I.bRotated;Grip=H.Slot==-1?Off:FIntPoint::ZeroValue;
        DragStep=Tile;
        for(const auto& Area:Areas())if(Area.Bag==H.Bag && Area.Slot==H.Slot){DragStep=Area.Step;break;}
        Last=H;Manual=false;Preview(false);return true;
    }
    return false;
 }
 void Turn()
 {
    const FIntPoint D=Extent(Source.Get(),Item,Rotated);
    Grip=Rotated ? FIntPoint(Grip.Y,D.X-1-Grip.X) : FIntPoint(D.Y-1-Grip.Y,Grip.X);
    Rotated=!Rotated;
 }
 bool Fits()const
 {
    if(Last.Bag && Last.Slot==INDEX_NONE && Source.IsValid() && Cast<ARaidGroundLoot>(Source->GetOwner()) && Last.Bag->StackRoom(Source.Get(),Item.UID,Last.Cell-Grip)>0)return true;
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
 {if(Source.IsValid())Move(G.AbsoluteToLocal(E.GetScreenSpacePosition()));return FReply::Handled();}
 virtual FReply OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)override
 {
    if(E.GetEffectingButton()==EKeys::LeftMouseButton && Source.IsValid()){
        Move(G.AbsoluteToLocal(E.GetScreenSpacePosition()));
        if(Player.IsValid() && DropHit(Pointer)){
            if(!Player->DropAtFeet(Source.Get(),Item.UID))Message=TEXT("无法丢弃此物品");
        }else if(Valid && !Profile->TransferItem(Source.Get(),Item.UID,Last.Bag,Rotated,Last.Slot==-1?Last.Cell-Grip:FIntPoint::ZeroValue,Last.Slot))Message=Profile->Error;
        if(bAtCamp)RefreshCaption();
        if(Design.IsValid() && !Message.IsEmpty())Design->HintText->SetText(FText::FromString(Message));
        return Cancel();
    }
    return FReply::Handled();
 }
 virtual void OnMouseCaptureLost(const FCaptureLostEvent&)override{Source.Reset();Valid=false;Invalidate(EInvalidateWidgetReason::Paint);}
 virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent& E)override
 {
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
 virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,int32 L,const FWidgetStyle&,bool)const override
 {
    auto Geo=[&](FVector2D P,FVector2D S){return G.ToPaintGeometry(FVector2f(S),FSlateLayoutTransform(FVector2f(P)));};
    auto Box=[&](FVector2D P,FVector2D S,FLinearColor C,int Layer){FSlateDrawElement::MakeBox(Out,L+Layer,Geo(P,S),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,C);};
    auto Text=[&](FVector2D P,const FString& S,int Font,int Layer){FSlateDrawElement::MakeText(Out,L+Layer,Geo(P,{850,48}),S,FCoreStyle::GetDefaultFontStyle("Regular",Font),ESlateDrawEffect::None,Design.IsValid()?Design->ItemTextColor:FLinearColor(.93,.88,.74));};
    if(!Design.IsValid())Box({0,0},{900,590},FLinearColor(.023,.039,.043,1),0);
    if(!Profile.IsValid() || !Pack.IsValid())return L+1;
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
            if(Nearby.IsEmpty())Text(Right.Origin+FVector2D(10,17),TEXT("附近没有可拾取物品"),12,2);
            for(int Row=0;Row<VisibleRows && Nearby.IsValidIndex(Scroll+Row);++Row){
                auto Ground=Nearby[Scroll+Row].Get();if(!Ground)continue;
                auto Items=Ground->Items->GetGridItems();if(Items.IsEmpty())continue;
                auto& I=Items[0];auto D=Pack->GetDefinition(I.ItemID);
                FVector2D P=Right.Origin+FVector2D(0,Row*RowHeight);
                Box(P,{Right.Extent.X,FMath::Max(1.,RowHeight-2)},FLinearColor(.09,.14,.15,1),1);
                const double Side=FMath::Clamp(RowHeight-4.,1.,40.);
                if(D && D->Icon){
                    FSlateBrush Brush;Brush.SetResourceObject(D->Icon);
                    FSlateDrawElement::MakeBox(Out,L+2,Geo(P+FVector2D(3,2),FVector2D(Side)),&Brush);
                }
                Text(P+FVector2D(D && D->Icon?Side+7:7,8),FString::Printf(TEXT("%s  ×%d     %.1f m"),D?*D->DisplayName.ToString():*I.ItemID.ToString(),I.StackCount,Ground->GetDistanceTo(Player.Get())*.01),12,2);
            }
        }
        if(!Design.IsValid()){Box({520,505},{350,40},FLinearColor(.17,.105,.07,1),1);Text({535,513},TEXT("拖到这里 · 丢到脚边"),13,2);}
    }
    if(!Design.IsValid() && bAtCamp){
        Text({505,66},FString::Printf(TEXT("仓库    %d–%d / %d 行"),Scroll+1,Scroll+VisibleRows,Profile->Warehouse->GridHeight),15,1);
        Text({510,520},TEXT("全部入库 →"),15,1);
    }
    if(!Design.IsValid())Text({24,555},Message.IsEmpty()?TEXT("左键拖拽　 R 旋转　 Esc 取消或关闭"):Message,12,1);
    auto DrawItem=[&](UInventoryComponent* Bag,const FInventoryItem& I,FVector2D P,FVector2D S,bool R,int Layer,bool Ghost){
        const FLinearColor C=Ghost?(Valid?FLinearColor(.09,.42,.27,.92):FLinearColor(.52,.12,.11,.92)):FLinearColor(.16,.23,.25,1);
        Box(P+FVector2D(1),S-FVector2D(2),Design.IsValid()?(Ghost?(Valid?Design->ValidColor:Design->InvalidColor):Design->ItemColor):C,Layer);
        const auto* D=Bag->GetDefinition(I.ItemID);
        if(D && D->Icon){
          FSlateBrush Brush;Brush.SetResourceObject(D->Icon);Brush.DrawAs=ESlateBrushDrawType::Image;
          FVector2D ImageSize=FVector2D(FMath::Min(S.X,S.Y));
          FSlateDrawElement::MakeRotatedBox(Out,L+Layer+1,Geo(P+(S-ImageSize)*.5,ImageSize),&Brush,ESlateDrawEffect::None,R?HALF_PI:0.f);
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
            FSlateDrawElement::MakeLines(Out,L+Layer+1,G.ToPaintGeometry(),Shape,ESlateDrawEffect::None,Design.IsValid()?Design->IconColor:FLinearColor(.71,.64,.39),true,2.f);
        }
        Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(S),FSlateLayoutTransform(FVector2f(P)))));
        Text(P+FVector2D(3,3),D?D->DisplayName.ToString():I.ItemID.ToString(),Design.IsValid()?Design->ItemFontSize:9,Layer+2);
        if(I.StackCount>1)Text(P+FVector2D(4,S.Y-22),FString::FromInt(I.StackCount),10,Layer+2);
        Out.PopClip();
    };
    for(const auto& A:Areas()){
        Out.PushClip(FSlateClippingZone(G.MakeChild(FVector2f(Size(A)),FSlateLayoutTransform(FVector2f(A.Origin)))));
        for(int y=0;y<A.Rows;y++)for(int x=0;x<A.Cols;x++)
            Box(A.Origin+FVector2D(x,y)*A.Step,FVector2D(A.Step-1),Design.IsValid()?Design->CellColor:FLinearColor(.071,.102,.11,1),1);
        if(A.Slot!=-1){
            static const TMap<FName,FString> Names={{TEXT("Primary"),TEXT("主武器")},{TEXT("Secondary"),TEXT("副武器")},{TEXT("Armor"),TEXT("护甲")},{TEXT("Helmet"),TEXT("头盔")}};
            const FName SlotName=Pack->Slots[A.Slot].SlotName;
            const auto* Name=Names.Find(SlotName);
            Text(A.Origin+FVector2D(5,10),Name?*Name:SlotName.ToString(),11,2);
        }
        for(const auto& I:A.Bag->Contents()){
            if(I.SlotIndex!=A.Slot)continue;
            FIntPoint D=Extent(A.Bag,I,I.bRotated);
            FVector2D P=A.Slot==-1?A.Origin+FVector2D(I.GridX,I.GridY-A.First)*A.Step:A.Origin;
            const FVector2D ItemSize=A.Slot==-1?FVector2D(D)*A.Step:Size(A);
            DrawItem(A.Bag,I,P,ItemSize,I.bRotated,3,false);
            if(Source.Get()==A.Bag && Item.UID==I.UID)Box(P,ItemSize,FLinearColor(.03,.04,.05,.65),6);
        }
        if(Source.IsValid() && Last.Bag==A.Bag && Last.Slot==A.Slot){
            FIntPoint D=Extent(Source.Get(),Item,Rotated),Cell=Last.Cell-Grip;
            FVector2D P=A.Slot==-1?A.Origin+FVector2D(Cell.X,Cell.Y-A.First)*A.Step:A.Origin;
            DrawItem(Source.Get(),Item,P,A.Slot==-1?FVector2D(D)*A.Step:Size(A),Rotated,7,true);
        }
        Out.PopClip();
    }
    if(Source.IsValid() && !Last.Bag)DrawItem(Source.Get(),Item,Pointer-FVector2D(Grip)*DragStep,FVector2D(Extent(Source.Get(),Item,Rotated))*DragStep,Rotated,8,true);
    return L+12;
 }
private:
 TWeakObjectPtr<UStorageScreen> Design;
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
    const TCHAR* Path=Bag==Q->CampPack?TEXT("/Game/UI/Inventory/WBP_CampStorage.WBP_CampStorage_C"):TEXT("/Game/UI/Inventory/WBP_RaidInventory.WBP_RaidInventory_C");
    if(auto Class=LoadClass<UStorageScreen>(nullptr,Path)){
        if(auto* Screen=CreateWidget<UStorageScreen>(GI,Class)){
            Body=Screen->TakeWidget();
            if(Screen->InteractionSurface && Screen->SourceTitle && Screen->HintText){
                Grid->AttachDesign(Screen);Screen->CloseAction=Close;Screen->InteractionSurface->SetContent(Grid);
            }else Body=Grid;
        }
    }
 }
 return SNew(SBorder).BorderBackgroundColor(FLinearColor(.01,.014,.019,.93))
 [SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(900).HeightOverride(590)[Body]]];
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



