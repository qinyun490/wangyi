#include "UI/RuinsTacticalMap.h"
#include "Characters/RuinsMapCharacter.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Texture2D.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

namespace RuinsMapProjection
{
FVector2D ToUV(const FVector& World)
{
    return {.5 + World.Y / WorldSpan, .5 - World.X / WorldSpan};
}
FVector2D Heading(double YawDegrees)
{
    const double R = FMath::DegreesToRadians(YawDegrees);
    return {FMath::Sin(R), -FMath::Cos(R)};
}
FBox2D VisibleUV(FVector2D PlayerUV, bool bExpanded)
{
    const double Span = bExpanded ? 1. : 8400. / WorldSpan;
    const FVector2D Origin(FMath::Clamp(PlayerUV.X - Span*.5, 0., 1.-Span),
        FMath::Clamp(PlayerUV.Y - Span*.5, 0., 1.-Span));
    return FBox2D(Origin, Origin + FVector2D(Span));
}
bool IsUnderground(double FeetZ, TOptional<bool> Previous)
{
    if (!Previous.IsSet()) return FeetZ <= -700.;
    return Previous.GetValue() ? FeetZ < -640. : FeetZ <= -760.;
}
}

namespace
{
const FLinearColor Ink(.013f,.025f,.028f,.96f), Slate(.026f,.044f,.047f,.96f);
const FLinearColor Gold(.83f,.60f,.31f), Rim(.29f,.23f,.14f), Ivory(.96f,.91f,.77f);
const FLinearColor Jade(.32f,.93f,.72f), Muted(.58f,.66f,.61f);
constexpr int32 LayerCount = 12;

struct FLocation { const TCHAR* Name; FVector Position; };
// Survey control points, in UE world centimetres.
const FLocation SurfaceSites[] = {
    {TEXT("日环神殿"),{-200,-500,0}}, {TEXT("远征者林庭"),{-6200,5800,0}},
    {TEXT("月湾水庭"),{-6100,-4200,0}}, {TEXT("赤帆集市"),{6400,2200,0}},
    {TEXT("圣门高台"),{5500,-6500,0}}, {TEXT("星陨学宫"),{500,6600,0}}
};
const FLocation DungeonSites[] = {
    {TEXT("锁链地牢枢纽"),{-500,500,0}}, {TEXT("囚徒看守厅"),{-6300,3600,0}},
    {TEXT("月影蓄水洞"),{-5700,-4000,0}}, {TEXT("王族石棺墓室"),{2000,-4300,0}},
    {TEXT("深渊仪式场"),{5300,3800,0}}, {TEXT("东侧审判厅"),{6400,-1700,0}}
};
const FVector PassageSites[] = {{-8800,1000,0},{8400,-600,0},{-800,-7000,0}};
const TCHAR* FloorName(bool Underground) { return Underground ? TEXT("地下地牢") : TEXT("地表遗迹"); }

// Draw and pointer hit-tests use the same logical frame at any viewport DPI or aspect ratio.
struct FTacticalMapFrame
{
    FGeometry G;
    FVector2D Origin, Map, Side, Close;
    double MapSize;
    explicit FTacticalMapFrame(const FGeometry& Geometry, bool Expanded)
    {
        const FVector2D Window=Geometry.GetLocalSize();
        const float Scale=FMath::Max(.01f,static_cast<float>(FMath::Min(Window.X/1280.,Window.Y/720.)));
        const FVector2D Size=Window/Scale;
        G=Geometry.MakeChild(Size,FSlateLayoutTransform(Scale));
        if (Expanded)
        {
            MapSize=FMath::Min(670.,Size.Y-134.);
            Origin=(Size-FVector2D(MapSize+230,MapSize+90))*.5;
            Map=Origin+FVector2D(13,65);
            Side=Map+FVector2D(MapSize+17,0);
            Close=Origin+FVector2D(MapSize+145,16);
        }
        else
        {
            MapSize=160.;
            Origin={Size.X-22.-MapSize-8.,22.};
            Map=Origin+FVector2D(4,27);
        }
    }
    FBox2D FloorButton(int32 Index) const
    {
        const FVector2D Start=Side+FVector2D(0.,32.+43.*Index);
        return FBox2D(Start,Start+FVector2D(182,35));
    }
};

struct FMapInk
{
    const FGeometry& G;
    FSlateWindowElementList& Out;
    int32 Base;
    void Box(FVector2D P,FVector2D S,FLinearColor C,int32 Layer,const FSlateBrush* Brush=nullptr) const
    {
        FSlateDrawElement::MakeBox(Out,Base+Layer,G.ToPaintGeometry(FVector2f(S),FSlateLayoutTransform(FVector2f(P))),
            Brush?Brush:FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,C);
    }
    void Line(FVector2D A,FVector2D B,FLinearColor C,int32 Layer,float W=1.f) const
    {
        FSlateDrawElement::MakeLines(Out,Base+Layer,G.ToPaintGeometry(),TArray<FVector2f>{FVector2f(A),FVector2f(B)},ESlateDrawEffect::None,C,true,W);
    }
    void Text(FVector2D P,const FString& S,int32 Size,FLinearColor C,int32 Layer,bool Bold=false) const
    {
        FSlateDrawElement::MakeText(Out,Base+Layer,G.ToPaintGeometry(FVector2f(600,65),FSlateLayoutTransform(FVector2f(P))),
            S,FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",Size),ESlateDrawEffect::None,C);
    }
    void Passage(FVector2D P,int32 Layer) const
    {
        Box(P-FVector2D(6),FVector2D(12),Ink,Layer);
        const FVector2D A=P+FVector2D(-4,3), B=P+FVector2D(-1,0), C=P+FVector2D(2,-3);
        Line(A,A+FVector2D(3,0),Gold,Layer+1,1.5f);
        Line(A+FVector2D(3,0),B,Gold,Layer+1,1.5f);
        Line(B,B+FVector2D(3,0),Gold,Layer+1,1.5f);
        Line(B+FVector2D(3,0),C,Gold,Layer+1,1.5f);
        Line(C,C+FVector2D(3,0),Gold,Layer+1,1.5f);
    }
    void ExplorerMarker(FVector2D P,double Yaw,double ViewYaw) const
    {
        using RuinsMapProjection::Heading;
        const FVector2D Forward=Heading(Yaw),Right(-Forward.Y,Forward.X);
        const FVector2D Tip=P+Forward*11.,A=P-Forward*6.5+Right*7.,B=P-Forward*6.5-Right*7.,Notch=P-Forward*3.;
        static const FSlateRoundedBoxBrush Circle(FLinearColor::White,16.f);
        Box(P-FVector2D(13),FVector2D(26),FLinearColor(.008f,.025f,.025f,.95f),8,&Circle);
        const FVector2D FanLeft=P+Heading(ViewYaw-30.)*23.,FanMid=P+Heading(ViewYaw)*25.,FanRight=P+Heading(ViewYaw+30.)*23.;
        TArray<FSlateVertex> Verts;
        Verts.Reserve(8);
        auto Vertex=[&](FVector2D At,FLinearColor Color)
        {
            Verts.Add(FSlateVertex::Make(G.GetAccumulatedRenderTransform(),FVector2f(At),FVector2f(.5f),Color.ToFColor(true)));
        };
        const auto Fade=FLinearColor(.18f,.92f,.74f,.27f);
        Vertex(P,Fade); Vertex(FanLeft,Fade); Vertex(FanMid,Fade); Vertex(FanRight,Fade);
        Vertex(Tip,Ivory);Vertex(A,Jade);Vertex(Notch,Jade);Vertex(B,Jade);
        const auto& White=*FCoreStyle::Get().GetBrush("WhiteBrush");
        const auto Handle=FSlateApplication::Get().GetRenderer()->GetResourceHandle(White);
        FSlateDrawElement::MakeCustomVerts(Out,Base+9,Handle,Verts,{0,1,2,0,2,3,4,5,6,4,6,7},nullptr,0,0);
        Line(FanLeft,FanMid,Jade,10,1.2f);Line(FanMid,FanRight,Jade,10,1.2f);
        Line(A,Tip,Ivory,10,1.3f);Line(Tip,B,Ivory,10,1.3f);
    }
};
}

void SRuinsTacticalMap::Construct(const FArguments& Args)
{
    Explorer=Args._Player;
    SurfaceBrush.SetResourceObject(Args._SurfaceMap);
    UndergroundBrush.SetResourceObject(Args._UndergroundMap);
    bExpanded=Args._Expanded;
    Dismiss=Args._OnDismiss;
    ForceVolatile(true);
    UpdateFloor();
}
void SRuinsTacticalMap::UpdateFloor()
{
    if (const auto* Pawn=Explorer.Get())
    {
        const bool Underground=Pawn->IsOnUndergroundMap();
        if (PlayerFloor.IsSet() && PlayerFloor.GetValue()!=Underground) InspectionFloor.Reset();
        PlayerFloor=Underground;
    }
}
void SRuinsTacticalMap::Tick(const FGeometry&, double, float) { UpdateFloor(); }

int32 SRuinsTacticalMap::OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,FSlateWindowElementList& Out,
    int32 Layer,const FWidgetStyle&,bool) const
{
    const auto* Pawn=Explorer.Get();
    if (!Pawn || Geometry.GetLocalSize().GetMin()<=0) return Layer;
    const FTacticalMapFrame Frame(Geometry,bExpanded);
    const FMapInk Draw{Frame.G,Out,Layer};
    const bool Under=PlayerFloor.Get(false), Shown=InspectionFloor.Get(Under);
    const FVector World=Pawn->GetActorLocation();
    const FVector2D PlayerUV=RuinsMapProjection::ToUV(World);
    const FBox2D UV=RuinsMapProjection::VisibleUV(PlayerUV,bExpanded);
    const double Size=Frame.MapSize, Width=UV.GetSize().X;
    const auto Project=[&](FVector2D Point){return Frame.Map+(Point-UV.Min)*(Size/Width);};
    const FSlateBrush& Sheet=Shown?UndergroundBrush:SurfaceBrush;
    const FLocation* Sites=Shown?DungeonSites:SurfaceSites;
    const int32 SiteCount=Shown?UE_ARRAY_COUNT(DungeonSites):UE_ARRAY_COUNT(SurfaceSites);
    const TCHAR* Nearest=nullptr;
    double NearLimit=FMath::Square(2600.);
    const TConstArrayView<FLocation> PlayerSites=Under?MakeArrayView(DungeonSites):MakeArrayView(SurfaceSites);
    for (const FLocation& Site:PlayerSites)
    {
        const double Dist=FVector::DistSquared2D(World,Site.Position);
        if (Dist<NearLimit) { NearLimit=Dist;Nearest=Site.Name; }
    }
    if (bExpanded)
    {
        Draw.Box(FVector2D::ZeroVector,Frame.G.GetLocalSize(),FLinearColor(.006f,.012f,.016f,.80f),0);
        Draw.Box(Frame.Origin,FVector2D(Size+230,Size+90),Rim,1);
        Draw.Box(Frame.Origin+FVector2D(2),FVector2D(Size+226,Size+86),Ink,2);
        Draw.Text(Frame.Origin+FVector2D(19,10),TEXT("遗迹地图"),23,Ivory,3,true);
        Draw.Box(Frame.Close,{69,31},Slate,3);
        Draw.Text(Frame.Close+FVector2D(8,5),TEXT("关闭  ×"),12,Ivory,4);
        Draw.Line(Frame.Origin+FVector2D(13,53),Frame.Origin+FVector2D(Size+216,53),Rim,4);
        Draw.Text(Frame.Side,TEXT("地图楼层"),13,Gold,3,true);
        for (int32 Index=0;Index<2;++Index)
        {
            const FBox2D Rect=Frame.FloorButton(Index);
            const bool Selected=Shown==(Index==1);
            Draw.Box(Rect.Min,Rect.GetSize(),Selected?FLinearColor(.06f,.16f,.14f):Slate,3);
            if (Selected) Draw.Box(Rect.Min,{3.,Rect.GetSize().Y},Jade,4);
            Draw.Text(Rect.Min+FVector2D(12,8),FloorName(Index==1),12,Selected?Ivory:Muted,4,true);
            if (Under==(Index==1)) Draw.Text(Rect.Min+FVector2D(125,9),TEXT("所在层"),10,Jade,4);
        }
        Draw.Text(Frame.Side+FVector2D(0,145),TEXT("图例"),13,Gold,3,true);
        Draw.ExplorerMarker(Frame.Side+FVector2D(10,190),0,0);
        Draw.Text(Frame.Side+FVector2D(32,180),TEXT("你的位置与视野"),12,Ivory,4);
        Draw.Passage(Frame.Side+FVector2D(10,222),3);
        Draw.Text(Frame.Side+FVector2D(32,211),TEXT("楼层通道"),12,Ivory,4);
        Draw.Line(Frame.Side+FVector2D(0,262),Frame.Side+FVector2D(182,262),Rim,3);
        Draw.Text(Frame.Side+FVector2D(0,277),TEXT("当前位置"),12,Gold,3,true);
        Draw.Text(Frame.Side+FVector2D(0,302),Nearest?Nearest:FloorName(Under),15,Ivory,4,true);
        Draw.Text(Frame.Side+FVector2D(0,Size-28),TEXT("M / Esc   关闭地图"),11,Muted,3);
    }
    else
    {
        Draw.Box(Frame.Origin,FVector2D(Size+8,Size+56),Rim,1);
        Draw.Box(Frame.Origin+FVector2D(1),FVector2D(Size+6,Size+54),Ink,2);
        Draw.Text(Frame.Origin+FVector2D(8,3),FloorName(Under),12,Ivory,3,true);
        Draw.Text(Frame.Origin+FVector2D(Size-15,4),TEXT("北"),10,Gold,3);
        Draw.Text(Frame.Map+FVector2D(1,Size+5),Nearest?Nearest:FloorName(Under),10,Muted,3);
        Draw.Text(Frame.Map+FVector2D(Size-49,Size+5),TEXT("M  地图"),10,Gold,3,true);
    }

    const FVector2D MapEnd=Frame.Map+FVector2D(Size);
    Draw.Box(Frame.Map-FVector2D(1),FVector2D(Size+2),Rim,3);
    Out.PushClip(FSlateClippingZone(Frame.G.MakeChild(FVector2D(Size),FSlateLayoutTransform(FVector2f(Frame.Map)))));
    Draw.Box(Frame.Map,FVector2D(Size),Slate,4);
    if (Sheet.GetResourceObject()) Draw.Box(Project(FVector2D::ZeroVector),FVector2D(Size/Width),FLinearColor::White,4,&Sheet);
    for(const auto& Pos:PassageSites)
    {
        const FVector2D Point=RuinsMapProjection::ToUV(Pos);
        if (UV.IsInsideOrOn(Point)) Draw.Passage(Project(Point),5);
    }
    if (bExpanded)
    {
        const auto Font=FCoreStyle::GetDefaultFontStyle("Bold",11);
        const auto Measure=FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const FVector2D PlayerPoint=Project(PlayerUV);
        for (int32 Index=0;Index<SiteCount;++Index)
        {
            const FVector2D P=Project(RuinsMapProjection::ToUV(Sites[Index].Position));
            const FString Label=Sites[Index].Name;
            const double LabelWidth=Measure->Measure(Label,Font).X+10.;
            FVector2D Caption=P+FVector2D(-LabelWidth*.5,7);
            if (Shown==Under && FMath::Abs(P.X-PlayerPoint.X)<LabelWidth*.5+22 &&
                FMath::Abs(Caption.Y+10.-PlayerPoint.Y)<32.)
            {
                Caption.Y=FMath::Clamp(PlayerPoint.Y-45.,Frame.Map.Y+2.,MapEnd.Y-22.);
            }
            Draw.Box(Caption,{LabelWidth,20},Ink,5);
            Draw.Text(Caption+FVector2D(5,1),Label,11,Ivory,6,true);
        }
        const FVector2D N=Frame.Map+FVector2D(15,15);
        Draw.Box(N-FVector2D(9,8),{25,42},Ink,5);
        Draw.Line(N+FVector2D(3,0),N+FVector2D(3,12),Gold,6,2);
        Draw.Line(N+FVector2D(-1,6),N+FVector2D(3,0),Gold,6,2);
        Draw.Line(N+FVector2D(3,0),N+FVector2D(7,6),Gold,6,2);
        Draw.Text(N+FVector2D(-4,13),TEXT("北"),10,Ivory,6,true);
        const double Ruler=Size*2000./RuinsMapProjection::WorldSpan;
        const FVector2D End=MapEnd-FVector2D(12,10),Start=End-FVector2D(Ruler,0);
        Draw.Box(Start-FVector2D(5,24),FVector2D(Ruler+11,30),Ink,5);
        Draw.Text(Start-FVector2D(0,23),TEXT("20 米"),10,Ivory,6);
        Draw.Line(Start,End,Ivory,6);Draw.Line(Start,Start-FVector2D(0,4),Ivory,6);Draw.Line(End,End-FVector2D(0,4),Ivory,6);
    }
    if (Shown==Under)
    {
        const FVector2D P=Project(PlayerUV);
        const FVector2D Pad(9);
        const FVector2D Anchor(FMath::Clamp(P.X,Frame.Map.X+Pad.X,MapEnd.X-Pad.X),FMath::Clamp(P.Y,Frame.Map.Y+Pad.Y,MapEnd.Y-Pad.Y));
        Draw.ExplorerMarker(Anchor,Pawn->GetActorRotation().Yaw,Pawn->GetViewRotation().Yaw);
    }
    Out.PopClip();
    return Layer+LayerCount;
}

SRuinsTacticalMap::EButton SRuinsTacticalMap::ButtonAt(const FGeometry& Geometry,FVector2D ScreenPoint) const
{
    if (!bExpanded) return EButton::None;
    const FTacticalMapFrame Frame(Geometry,true);
    const FVector2D Local=Frame.G.AbsoluteToLocal(ScreenPoint);
    if(FBox2D(Frame.Close,Frame.Close+FVector2D(69,31)).IsInsideOrOn(Local)) return EButton::Close;
    if(Frame.FloorButton(0).IsInsideOrOn(Local)) return EButton::Surface;
    if(Frame.FloorButton(1).IsInsideOrOn(Local)) return EButton::Underground;
    return EButton::None;
}
FReply SRuinsTacticalMap::OnMouseButtonDown(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if (!bExpanded || Event.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    Pressed=ButtonAt(Geometry,Event.GetScreenSpacePosition());
    return FReply::Handled().SetUserFocus(AsShared());
}
FReply SRuinsTacticalMap::OnMouseButtonUp(const FGeometry& Geometry,const FPointerEvent& Event)
{
    if (!bExpanded || Event.GetEffectingButton()!=EKeys::LeftMouseButton) return FReply::Unhandled();
    const EButton Clicked=Pressed;
    Pressed=EButton::None;
    if(Clicked==ButtonAt(Geometry,Event.GetScreenSpacePosition()))
    {
        if(Clicked==EButton::Close) Dismiss.ExecuteIfBound();
        else if(Clicked!=EButton::None) InspectionFloor=Clicked==EButton::Underground;
    }
    return FReply::Handled();
}
FReply SRuinsTacticalMap::OnKeyDown(const FGeometry&,const FKeyEvent& Event)
{
    if (bExpanded && (Event.GetKey()==EKeys::M || Event.GetKey()==EKeys::Escape))
    {
        if (!Event.IsRepeat()) Dismiss.ExecuteIfBound();
        return FReply::Handled();
    }
    return FReply::Unhandled();
}
FCursorReply SRuinsTacticalMap::OnCursorQuery(const FGeometry& Geometry,const FPointerEvent& Event) const
{
    return ButtonAt(Geometry,Event.GetScreenSpacePosition())==EButton::None?FCursorReply::Unhandled():FCursorReply::Cursor(EMouseCursor::Hand);
}
