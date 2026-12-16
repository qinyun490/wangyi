#include "UI/RuinsMapHUD.h"
#include "Abilities/RuinsAttributes.h"
#include "AI/RuinsPatrolGuard.h"
#include "CanvasItem.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Game/RuinsMapGameMode.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/ExtractionActors.h"
#include "Inventory/InventoryComponent.h"
#include "Quests/RuinsQuests.h"
#include "Systems/RuinsPerfStats.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
/* DrawHUD 的耗时探针（2026-12-08）：
   DrawHUD 里有多处 early return（没 Canvas / 没 Pawn / 打开了背包/战术地图…），
   手工前后取差会漏分支，所以用 RAII —— 析构时一定累加。
   注意：**不在这里打日志**，只累加到全局计数器，由 ARuinsSquadDirector 的 5 秒汇总统一输出，
   否则 HUD 每帧写一行日志，仪表自己就成了新的卡顿源。 */
struct FHudDrawScope
{
    const double StartSeconds = FPlatformTime::Seconds();
    ~FHudDrawScope()
    {
        const double Elapsed = FPlatformTime::Seconds() - StartSeconds;
        GRuinsPerf.HudDrawSeconds += Elapsed;
        GRuinsPerf.HudDrawLastSeconds = Elapsed;
        ++GRuinsPerf.HudDrawCalls;
    }
};

const FLinearColor HudInk(.012f, .021f, .024f, .94f);
const FLinearColor HudEdge(.28f, .22f, .13f);
const FLinearColor HudBrass(.86f, .58f, .26f);
const FLinearColor HudIvory(.98f, .91f, .76f);
const FLinearColor HudMuted(.60f, .66f, .62f);
const FLinearColor HudJade(.24f, .81f, .65f);
const FLinearColor HudEmber(.94f, .25f, .15f);

FString ClockTime(float Seconds)
{
    const int32 T = FMath::Max(0, FMath::CeilToInt(Seconds));
    return FString::Printf(TEXT("%02d:%02d"), T / 60, T % 60);
}

// Coordinates and type sizes below are in a 1280 × 720 safe frame.
struct FSurveyDisplay
{
    AHUD& HUD;
    UCanvas& Canvas;
    float S;
    UFont* Font;
    FSlateFontInfo Typeface(float Points, bool Bold) const
    {
        return FSlateFontInfo(Font,FMath::Max(1,FMath::RoundToInt(Points*S)),Bold?FName("Bold"):FName("Regular"));
    }
    float Width(const FString& Value, float Points, bool Bold = false) const
    {
        return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Value,Typeface(Points,Bold)).X/S;
    }
    void Text(const FString& Value, float X, float Y, float Points, FLinearColor Color, bool Bold = false, bool Centered = false) const
    {
        FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X*S),FMath::RoundToFloat(Y*S)),FText::FromString(Value),Typeface(Points,Bold),Color);
        Item.bCentreX=Centered;
        Item.EnableShadow(FLinearColor(0,0,0,.7f),FVector2D(0,1));
        Canvas.DrawItem(Item);
    }
    void Line(float X, float Y, float EX, float EY, FLinearColor Color, float Weight = 1.f) const
    {
        HUD.DrawLine(X*S, Y*S, EX*S, EY*S, Color, FMath::Max(1.f, Weight*S));
    }
    void Fill(float X, float Y, float Width, float Height, FLinearColor Color) const
    {
        if (Width > 0 && Height > 0) HUD.DrawRect(Color,X*S,Y*S,Width*S,Height*S);
    }
    void Diamond(float X, float Y, float R, FLinearColor Color) const
    {
        Line(X-R,Y,X,Y-R,Color); Line(X,Y-R,X+R,Y,Color);
        Line(X+R,Y,X,Y+R,Color); Line(X,Y+R,X-R,Y,Color);
    }
    void Panel(float X, float Y, float W, float H, FLinearColor Accent = HudBrass) const
    {
        // Cut stone corners; a short gilded engraving marks the leading edge.
        const float Cut = 7.f;
        const FVector2D P[] = {{X+Cut,Y},{X+W,Y},{X+W,Y+H-Cut},{X+W-Cut,Y+H},{X,Y+H},{X,Y+Cut}};
        TArray<FCanvasUVTri> Tris;
        Tris.Reserve(4);
        for (int32 I=1; I<5; ++I)
        {
            auto& T = Tris.AddDefaulted_GetRef();
            T.V0_Pos=P[0]*S; T.V1_Pos=P[I]*S; T.V2_Pos=P[I+1]*S;
            const auto Stone = [&](int32 Index)
            {
                const float Taper=(P[Index].X-X)/W;
                return FMath::Lerp(FLinearColor(.035f,.055f,.056f),HudInk,Taper);
            };
            T.V0_Color=Stone(0); T.V1_Color=Stone(I); T.V2_Color=Stone(I+1);
        }
        Canvas.K2_DrawTriangle(nullptr, MoveTemp(Tris));
        Line(X,Y+Cut,X+Cut,Y,Accent);
        Line(X+Cut,Y,X+W,Y,HudEdge); Line(X+Cut,Y,X+FMath::Min(46.f,W*.30f),Y,Accent,1.5f);
        Line(X+W,Y+H-Cut,X+W-Cut,Y+H,HudEdge);
        Line(X,Y+H,X+W-Cut,Y+H,HudEdge);
    }
    void Banner(const FString& Msg, float CenterX, float Y, FLinearColor Color, bool WithKey = false) const
    {
        const float W = Width(Msg,13,true) + (WithKey ? 64.f : 32.f);
        const float X = CenterX-W*.5f;
        Panel(X,Y,W,36,Color);
        if (WithKey)
        {
            Fill(X+8,Y+6,25,23,HudBrass);
            Text(TEXT("E"), X+20.5f,Y+5,13,HudInk,true,true);
        }
        Text(Msg, X+(WithKey ? 44 : 16), Y+5,13,Color,true);
    }
};

void DrawCompass(const FSurveyDisplay& D, float Center, float Yaw)
{
    constexpr float Span = 300.f, PixelPerDegree = 2.5f;
    D.Panel(Center-Span*.5f,22,Span,34);
    static const TCHAR* Points[] = {TEXT("北"),TEXT("东北"),TEXT("东"),TEXT("东南"),TEXT("南"),TEXT("西南"),TEXT("西"),TEXT("西北")};
    const int32 CenterTick = FMath::FloorToInt(Yaw / 5.f);
    for (int32 Tick=CenterTick-12; Tick<=CenterTick+12; ++Tick)
    {
        const float Offset=(Tick*5.f-Yaw)*PixelPerDegree;
        if (FMath::Abs(Offset)>Span*.5f-13) continue;
        const float X=Center+Offset;
        if (Tick % 9 == 0)
        {
            D.Text(Points[((Tick/9)%8+8)%8],X,23,11,HudIvory,true,true);
            D.Line(X,45,X,50,HudBrass,1.5f);
        }
        else
        {
            const bool Long = Tick % 3 == 0;
            D.Line(X,Long?40:45,X,50,Long?HudMuted:HudEdge);
        }
    }
    D.Line(Center-4,55,Center,51,HudBrass,2); D.Line(Center,51,Center+4,55,HudBrass,2);
}

void DrawVitals(const FSurveyDisplay& D, float X, float Y, const ARuinsMapCharacter& Player, float Health, float Trail, bool bInCombat)
{
    constexpr float W=251.f;
    // 战斗态（develop）：被怪发现时整块生命读数转红，和"危机"共用同一套配色，
    // 这样"我正在被打"和"我快死了"在视觉上是同一族，不需要额外美术资产。
    const bool Danger=Health<=.25f || bInCombat;
    const FLinearColor Accent = Danger ? HudEmber : HudBrass;
    D.Panel(X,Y,285,96,Accent);
    // 生命圆圈（develop 的 FCanvasNGonItem 观感）：外圈=当前血量，内圈挖暗做圆环图标
    {
        const float CX=X+23.f, CY=Y+18.f, R=6.f;
        FCanvasNGonItem Ring(FVector2D(CX*D.S,CY*D.S),FVector2D(R*D.S,R*D.S),24,Accent);
        D.Canvas.DrawItem(Ring);
        FCanvasNGonItem Hole(FVector2D(CX*D.S,CY*D.S),FVector2D(R*.58f*D.S,R*.58f*D.S),24,FLinearColor(0.f,0.f,0.f,.75f));
        D.Canvas.DrawItem(Hole);
    }
    D.Text(Danger?TEXT("生命危急"):TEXT("生命"),X+34,Y+12,11,Danger?HudEmber:HudIvory,true);
    const FString Value=FString::FromInt(FMath::Max(0,FMath::RoundToInt(Player.Health)));
    const FString Max=FString::Printf(TEXT("/ %d"), FMath::RoundToInt(Player.MaxHealth));
    const float MaxX=X+268-D.Width(Max,12);
    D.Text(Max,MaxX,Y+12,12,HudMuted);
    D.Text(Value,MaxX-D.Width(Value,19,true)-5,Y+3,19,HudIvory,true);
    D.Fill(X+17,Y+40,W,10,FLinearColor(.13,.055,.044));
    D.Fill(X+17,Y+40,W*Trail,10,HudBrass);
    D.Fill(X+17,Y+40,W*Health,10,Danger?HudEmber:FLinearColor(.73,.18,.11));
    D.Fill(X+17,Y+40,W*Health,2,FLinearColor(1,.48,.31));
    for (int32 I=1; I<4; ++I) D.Fill(X+17+W*I/4,Y+40,2,10,HudInk);

    D.Text(TEXT("体力"),X+17,Y+61,11,HudMuted);
    D.Fill(X+58,Y+70,W-41,5,FLinearColor(.07,.13,.13));
    D.Fill(X+58,Y+70,(W-41)*FMath::Clamp(Player.GetStaminaFraction(),0.f,1.f),5,HudJade);
}

void DrawQuest(const FSurveyDisplay& D, const FString& Task)
{
    constexpr float W=326.f, BodyW=W-34;
    FString Title, Body;
    if (!Task.Split(TEXT("  |  "), &Title, &Body)) Title=Task;
    TArray<FString> Lines;
    while (!Body.IsEmpty())
    {
        int32 N=Body.Len();
        if (D.Width(Body,12)>BodyW)
        {
            int32 Low=1,High=N;
            while(Low<High)
            {
                const int32 Mid=(Low+High+1)/2;
                if(D.Width(Body.Left(Mid),12)<=BodyW) Low=Mid;
                else High=Mid-1;
            }
            N=Low;
        }
        Lines.Add(Body.Left(N));
        Body.RightChopInline(N);
    }
    constexpr float X=22, Top=108;
    D.Panel(X,Top,W,62+22*Lines.Num());
    D.Text(TEXT("追踪委托"),X+17,Top+5,10,HudBrass,true);
    D.Text(Title,X+17,Top+23,14,HudIvory,true);
    float Y=Top+55;
    for (const FString& L : Lines) { D.Text(L,X+17,Y,12,HudMuted); Y+=22; }
}
}

ARuinsMapHUD::ARuinsMapHUD()
{
    static ConstructorHelpers::FObjectFinder<UTexture2D> Seal(TEXT("/Game/界面/遗迹样式/T_日轮徽记.T_日轮徽记"));
    SunSeal=Seal.Object;
}

void ARuinsMapHUD::DrawHUD()
{
    const FHudDrawScope PerfScope;
    Super::DrawHUD();
    if (!Canvas || !PlayerOwner || !GEngine) return;
    const auto* Mode=GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    auto* Player=Cast<ARuinsMapCharacter>(PlayerOwner->GetPawn());
    if (!Mode && !Player && GetNetMode() != NM_Client) return;
    const float S=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
    if (S<=0) return;
    const float W=Canvas->SizeX/S, H=Canvas->SizeY/S, Mid=W*.5f;
    const FSurveyDisplay D{*this,*Canvas,S,GEngine->GetSmallFont()};

    // 联机客户端在出生区域与服务端开局完成前显示真实加载进度。
    if (GetNetMode() != NM_Standalone && (!Player || !Player->HasNetworkRaidStatus()))
    {
        const auto* LoadState = GetWorld()->GetSubsystem<URuinsEncounterState>();
        const int32 Loaded = LoadState ? LoadState->SpawnPreloadLoaded : 0;
        const int32 Total = LoadState ? LoadState->SpawnPreloadTotal : 0;
        D.Fill(0,0,W,H,FLinearColor(.006f,.011f,.014f,.97f));
        const float X=Mid-240.f, Y=H*.5f-92.f;
        D.Panel(X,Y,480.f,184.f,HudBrass);
        D.Text(TEXT("正在进入遗迹"),Mid,Y+10,13,HudBrass,true,true);
        D.Text(Total>0?FString::Printf(TEXT("出生区域  %d / %d"),Loaded,Total):FString(TEXT("正在加载出生区域")),
            Mid,Y+36,20,HudIvory,true,true);
        const float BarW=420.f;
        D.Fill(X+30,Y+78,BarW,6,HudEdge);
        D.Fill(X+30,Y+78,BarW*(Total>0?FMath::Clamp(float(Loaded)/float(Total),0.f,1.f):0.f),6,HudJade);
        if (Total>0 && Loaded>=Total)
        {
            const int32 Expected = Player ? Player->GetNetworkRaidPlayerCount() : 0;
            if (Expected == 1)
                D.Text(TEXT("准备完成，即将开始"),Mid,Y+96,13,HudBrass,true,true);
            else if (Expected > 1)
                D.Text(TEXT("等待其他玩家准备完成"),Mid,Y+96,13,HudBrass,true,true);
            else
                D.Text(TEXT("出生区域加载完成，等待服务器开始"),Mid,Y+96,13,HudBrass,true,true);
        }
        else
            D.Text(TEXT("出生点及相邻网格加载完成后自动开始"),Mid,Y+96,11,HudMuted,false,true);
        return;
    }

    const bool bNetworkRaid = Player && Player->HasNetworkRaidStatus();
    const auto RaidOutcome = bNetworkRaid ? static_cast<EExtractionResult>(Player->GetNetworkRaidOutcome())
        : Mode ? Mode->Result : EExtractionResult::Waiting;
    if (RaidOutcome != EExtractionResult::Playing && RaidOutcome != EExtractionResult::Waiting)
    {
        const bool Success=RaidOutcome==EExtractionResult::Extracted;
        const TCHAR* Outcome=RaidOutcome==EExtractionResult::Settling?TEXT("正在保存探索结果"):Success?TEXT("撤离成功"):RaidOutcome==EExtractionResult::Dead?TEXT("探索者阵亡"):TEXT("探索超时");
        const auto Accent=Success?HudJade:HudEmber;
        D.Fill(0,0,W,H,FLinearColor(.007,.012,.015,.63));
        const float X=Mid-218, Y=H*.5f-96;
        D.Panel(X,Y,436,192,Accent);
        D.Text(TEXT("本次探索"),Mid,Y+10,11,HudBrass,true,true);
        D.Text(Outcome,Mid,Y+29,26,Accent,true,true);
        if (bNetworkRaid)
        {
            if (RaidOutcome == EExtractionResult::Settling) return;
            D.Text(TEXT("R   返回营地"),Mid,Y+103,13,HudIvory,true,true);
            return;
        }
        D.Line(X+25,Y+83,X+411,Y+83,HudEdge);
        const TCHAR* Labels[]={TEXT("得分"),TEXT("金币"),TEXT("撤出价值")};
        const int32 Values[]={Mode->Score,Mode->Gold,Mode->ExtractedValue};
        for(int32 I=0;I<3;++I)
        {
            const float CX=X+75+143*I;
            D.Text(FString::FromInt(Values[I]),CX,Y+90,17,HudIvory,true,true);
            D.Text(Labels[I],CX,Y+121,11,HudMuted,false,true);
        }
        D.Text(TEXT("R   返回营地"),Mid,Y+157,13,HudIvory,true,true);
        return;
    }
    if (!Player || Player->bInventoryOpen || Player->IsTacticalMapOpen()) return;

    if (Player->ShowsRangedReticle())
    {
        const float Y = H * .5f;
        const FLinearColor Shadow(.015f,.025f,.022f,.88f);
        for (float Sign : {-1.f, 1.f})
        {
            D.Line(Mid+Sign*5,Y,Mid+Sign*11,Y,Shadow,3.f);
            D.Line(Mid,Y+Sign*5,Mid,Y+Sign*11,Shadow,3.f);
            D.Line(Mid+Sign*5,Y,Mid+Sign*11,Y,HudBrass);
            D.Line(Mid,Y+Sign*5,Mid,Y+Sign*11,HudBrass);
        }
        D.Fill(Mid-1,Y-1,2,2,HudIvory);
    }

    float AppliedDamage = 0.f;
    const float HitLife = Player->GetHitFeedback(AppliedDamage);
    if (HitLife > 0.f)
    {
        const float Y = H * .5f;
        const float Fade = FMath::Min(1.f, HitLife * 3.f);
        FLinearColor Ink = HudIvory;
        Ink.A = Fade;
        const FLinearColor Outline(.02f, .026f, .024f, Fade);
        for (const float XSign : {-1.f, 1.f})
        {
            for (const float YSign : {-1.f, 1.f})
            {
                D.Line(Mid+XSign*8, Y+YSign*8, Mid+XSign*14, Y+YSign*14, Outline, 4.f);
                D.Line(Mid+XSign*8, Y+YSign*8, Mid+XSign*14, Y+YSign*14, Ink, 2.f);
            }
        }
        const FString Label = AppliedDamage < 1.f ? TEXT("命中") :
            FString::Printf(TEXT("命中  %d"), FMath::RoundToInt(AppliedDamage));
        D.Text(Label, Mid, Y-42.f-(1.f-HitLife)*8.f, 13, Ink, true, true);
    }

    const float Now=GetWorld()->GetTimeSeconds();
    const float Health=FMath::Clamp(Player->Health/FMath::Max(1.f,Player->MaxHealth),0.f,1.f);
    if(LastExplorer.Get()!=Player)
    {
        LastExplorer=Player;
        TrailingHealth=LastHealthFraction=Health;
    }
    if(Health<LastHealthFraction) HoldDamageUntil=Now+.38f;
    if(Now>=HoldDamageUntil) TrailingHealth=FMath::FInterpConstantTo(TrailingHealth,Health,GetWorld()->GetDeltaSeconds(),.65f);
    TrailingHealth=FMath::Max(Health,TrailingHealth);
    LastHealthFraction=Health;
    DrawVitals(D,22,H-118,*Player,Health,TrailingHealth,Player->IsInCombat());

    if (bNetworkRaid || !Mode)
    {
        const float Remaining = bNetworkRaid ? Player->GetNetworkRaidSeconds() : 0.f;
        D.Panel(22,22,208,72,HudBrass);
        D.Text(bNetworkRaid ? TEXT("探索倒计时") : TEXT("等待队友"),37,28,12,HudBrass,true);
        if (bNetworkRaid)
        {
            D.Text(ClockTime(Remaining),37,48,21,HudIvory,true);
            if (Player->GetNetworkExtraction() > 0.f)
            {
                D.Text(TEXT("正在撤离"),Mid,H*.71f,14,HudJade,true,true);
                D.Fill(Mid-90,H*.75f,180*Player->GetNetworkExtraction(),4,HudJade);
            }
            else if (Player->IsNetworkExitAvailable())
                D.Text(TEXT("撤离点已开放"),Mid,H*.71f,13,HudJade,true,true);
            D.Text(Player->InteractionPrompt,Mid,H*.83f,13,HudIvory,true,true);
            D.Text(Player->Notice,Mid,H*.79f,12,HudJade,true,true);
        }
        return;
    }

    const bool IsLate=Mode->Remaining<=60.f;
    D.Panel(22,22,208,72,IsLate?HudEmber:HudBrass);
    if (SunSeal) DrawTexture(SunSeal,32*S,32*S,50*S,50*S,0,0,1,1);
    D.Line(92,35,92,81,HudEdge);
    D.Text(TEXT("探索倒计时"),105,27,10,IsLate?HudEmber:HudBrass,true);
    D.Text(ClockTime(Mode->Remaining),103,44,23,IsLate?HudEmber:HudIvory,true);
    const float Yaw=PlayerOwner->PlayerCameraManager?PlayerOwner->PlayerCameraManager->GetCameraRotation().Yaw:PlayerOwner->GetControlRotation().Yaw;
    DrawCompass(D, Mid, Yaw);

    const float X=W-260, Y=H-118;
    const FLinearColor ExitColor=Mode->bExitOpen?HudJade:HudBrass;
    D.Panel(X,Y,238,96,ExitColor);
    D.Diamond(X+23,Y+23,6,ExitColor);
    D.Text(Mode->bExitOpen?TEXT("撤离门已开放"):TEXT("距撤离门开放"),X+39,Y+10,12,ExitColor,true);
    if (!Mode->bExitOpen)
    {
        const FString Unlock=ClockTime(Mode->GetExitOpenTime()-Mode->Elapsed);
        D.Text(Unlock,X+221-D.Width(Unlock,13,true),Y+9,13,HudIvory,true);
    }
    D.Line(X+16,Y+44,X+221,Y+44,HudEdge);
    D.Text(TEXT("金币"),X+16,Y+56,11,HudMuted); D.Text(FString::FromInt(Mode->Gold),X+56,Y+52,15,HudIvory,true);
    D.Text(TEXT("钥匙"),X+124,Y+56,11,HudMuted); D.Text(FString::FromInt(Player->GetKeyCount()),X+164,Y+52,15,HudIvory,true);

    auto Marker=[&](FVector At,const TCHAR* Name,FLinearColor Color)
    {
        const FVector ToMarker=At-Player->GetActorLocation();
        const float RelativeYaw=FMath::FindDeltaAngleDegrees(Yaw,static_cast<float>(ToMarker.Rotation().Yaw));
        if(FMath::Abs(RelativeYaw)<55.f) D.Diamond(Mid+RelativeYaw*2.5f,54,3,Color);
        FVector2D P;
        if (!PlayerOwner->ProjectWorldLocationToScreen(At,P,true)) return;
        P/=S;
        if(P.X<100 || P.X>W-100 || P.Y<125 || P.Y>H-140) return;
        D.Diamond(P.X,P.Y,8,HudInk); D.Diamond(P.X,P.Y,6,Color);
        D.Text(FString::Printf(TEXT("%s  %.0f m"),Name,FVector::Dist(Player->GetActorLocation(),At)*.01),P.X,P.Y+9,11,Color,true,true);
    };
    if (Now>=NextMarkerScan)
    {
        ExitMarkers.Reset();
        for(TActorIterator<AExtractionZone> It(GetWorld());It;++It)
            if(!It->IsA<AExtractionFogZone>()) ExitMarkers.Add(*It);
        NextMarkerScan=Now+1.f;
    }
    for (const auto& WeakZone:ExitMarkers)
        if(const auto* Zone=WeakZone.Get()) Marker(Zone->GetActorLocation()+FVector(0,0,250),TEXT("撤离门"),ExitColor);
    if(auto* Quests=GetGameInstance()->GetSubsystem<URuinsQuests>())
    {
        const FString Task=Quests->Track(Player->InventoryComponent);
        if(!Task.IsEmpty()) DrawQuest(D,Task);
        if(Quests->SitePending()) Marker(Quests->Active()->Site,TEXT("调查点"),HudBrass);
        if(!Quests->Error.IsEmpty()) D.Banner(Quests->Error,Mid,H*.23f,HudEmber);
    }
    if(Mode->ExitProgress>0.f)
    {
        const float EY=H-114;
        D.Panel(Mid-128,EY,256,53,HudJade);
        D.Text(FString::Printf(TEXT("正在撤离    %.1f 秒"),FMath::Max(0.f,Mode->GetExtractionDuration()-Mode->ExitProgress)),Mid,EY+4,14,HudIvory,true,true);
        D.Fill(Mid-110,EY+36,220,5,HudEdge);
        D.Fill(Mid-110,EY+36,220*FMath::Clamp(Mode->ExitProgress/FMath::Max(.01f,Mode->GetExtractionDuration()),0.f,1.f),5,HudJade);
    }
    if(!Player->InteractionPrompt.IsEmpty())
    {
        FString Prompt=Player->InteractionPrompt;
        const bool WithKey=Prompt.RemoveFromStart(TEXT("E  "));
        D.Banner(Prompt,Mid,H*.70f,HudIvory,WithKey);
    }
    if(!Player->Notice.IsEmpty()) D.Banner(Player->Notice,Mid,H*.16f,HudJade);
}
