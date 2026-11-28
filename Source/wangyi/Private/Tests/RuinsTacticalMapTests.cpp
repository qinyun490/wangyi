#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolPoint.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Containers/Ticker.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LevelStreaming.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/RuinsMapGameMode.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UI/RuinsTacticalMap.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTacticalProjectionTest, "Wangyi.MapIntegration.TacticalProjection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTacticalProjectionTest::RunTest(const FString&)
{
    using namespace RuinsMapProjection;
    const FVector2D Center=ToUV(FVector::ZeroVector);
    TestTrue(TEXT("Origin is at atlas center"), Center.Equals({.5,.5}));
    const FVector2D North=ToUV(FVector(1000,0,0))-Center;
    const FVector2D East=ToUV(FVector(0,1000,0))-Center;
    TestTrue(TEXT("UE north is up and east is right"),
        North.GetSafeNormal().Equals({0,-1}) && East.GetSafeNormal().Equals({1,0}));
    TestTrue(TEXT("Player arrow agrees with map displacement"),
        Heading(0).Equals(North.GetSafeNormal()) && Heading(90).Equals(East.GetSafeNormal()));
    TestTrue(TEXT("Both floors share the same XY calibration"),
        ToUV(FVector(3200,1100,-1390)).Equals(ToUV(FVector(3200,1100,10))));
    TestFalse(TEXT("Surface patrol point"), IsUnderground(10));
    TestTrue(TEXT("Dungeon patrol point"), IsUnderground(-1390));
    TestTrue(TEXT("Stair landing retains the incoming floor"),
        IsUnderground(-700,true) && !IsUnderground(-700,false));
    const FBox2D Full=VisibleUV(Center,true);
    TestTrue(TEXT("Expanded map contains entire atlas"), Full.Min.Equals({0,0}) && Full.Max.Equals({1,1}));
    const FBox2D Middle=VisibleUV(Center,false);
    TestTrue(TEXT("Minimap uses local coverage centered on the player"),
        Middle.GetCenter().Equals(Center) && Middle.GetSize().X>0 && Middle.GetSize().X<1);
    const FBox2D Corner=VisibleUV(FVector2D(.99,.01),false);
    TestTrue(TEXT("Corner crop preserves zoom and clamps texture sampling"),
        Corner.GetSize().Equals(Middle.GetSize()) && Corner.Max.X<=1.000001 && Corner.Min.Y>=-.000001);
    return true;
}

namespace
{
void CaptureMap(const TCHAR* Name, ARuinsMapCharacter* Player)
{
    const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("Saved/遗迹地图实机"));
    IFileManager::Get().MakeDirectory(*Folder,true);
    FScreenshotRequest::RequestScreenshot(Folder/(FString(Name)+TEXT(".png")),true,false);
    UE_LOG(LogTemp,Display,TEXT("TacticalMapQA %s world=%s uv=%s yaw=%.1f"),
        Name,*Player->GetActorLocation().ToString(),*RuinsMapProjection::ToUV(Player->GetActorLocation()).ToString(),
        Player->GetActorRotation().Yaw);
}

bool MoveToPatrolPoint(UWorld* World, ARuinsMapCharacter* Player, FName Route, int32 Index, float Yaw)
{
    for(TActorIterator<ARuinsPatrolPoint> It(World);It;++It)
    {
        if(It->Route!=Route || It->Order!=Index)continue;
        FVector At=It->GetActorLocation();
        At.Z+=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2;
        const FRotator Facing(0,Yaw,0);
        Player->GetController()->SetControlRotation(Facing);
        return Player->SetActorLocationAndRotation(At,Facing,false,nullptr,ETeleportType::TeleportPhysics);
    }
    return false;
}

bool PressPawnKey(const ARuinsMapCharacter* Player,FKey Key)
{
    if(!Player->InputComponent)return false;
    for(const FInputKeyBinding& Binding:Player->InputComponent->KeyBindings)
    {
        if(Binding.Chord.Key!=Key || Binding.KeyEvent!=IE_Pressed)continue;
        Binding.KeyDelegate.Execute(Key);
        return true;
    }
    return false;
}

void PressFocusedKey(FKey Key)
{
    auto& Slate=FSlateApplication::Get();
    const FKeyEvent Event(Key,FModifierKeysState(),0,false,0,0);
    Slate.ProcessKeyDownEvent(Event);
    Slate.ProcessKeyUpEvent(Event);
}

// Opt-in editor standalone capture. Uses the production M binding and actual focused Slate events.
FAutoConsoleCommandWithWorld VerifyTacticalMap(TEXT("Ruins.VerifyTacticalMap"),TEXT("Verify map controls and capture both floors"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if(!World || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(),TEXT("RuinsMapPreview")))return;
    for(auto* Stream:World->GetStreamingLevels())if(Stream)
    {
        Stream->SetShouldBeLoaded(true);
        Stream->SetShouldBeVisible(true);
    }
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
        [WeakWorld=TWeakObjectPtr<UWorld>(World), Step=0, Deadline=FPlatformTime::Seconds()+180.](float) mutable
    {
        UWorld* W=WeakWorld.Get();
        if(!W)return false;
        auto Fail=[&](const TCHAR* Why)
        {
            UE_LOG(LogTemp,Error,TEXT("TacticalMapQA FAIL step=%d: %s"),Step,Why);
            FPlatformMisc::RequestExitWithStatus(false,1);
            return false;
        };
        if(FPlatformTime::Seconds()>Deadline)return Fail(TEXT("timed out"));
        auto* Mode=W->GetAuthGameMode<ARuinsMapGameMode>();
        auto* P=Mode?Cast<ARuinsMapCharacter>(Mode->GetRunPlayer()):nullptr;
        auto* PC=W->GetFirstPlayerController();
        if(!Mode || !Mode->IsRunning() || !PC || !P)return true;
        const bool MapMode=P->IsTacticalMapOpen() && !P->IsMinimapVisible() && !P->bInventoryOpen &&
            PC->bShowMouseCursor && PC->IsMoveInputIgnored() && PC->IsLookInputIgnored();
        const bool ExploreMode=!P->IsTacticalMapOpen() && P->IsMinimapVisible() && !P->bInventoryOpen &&
            !PC->bShowMouseCursor && !PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored();
        switch(Step)
        {
        case 0:
            P->SetCanBeDamaged(false);
            if(!MoveToPatrolPoint(W,P,TEXT("D01"),0,45))return true;
            break;
        case 1:
            if(P->IsTacticalMapOpen() || !P->IsMinimapVisible())return Fail(TEXT("missing surface minimap at spawn"));
            CaptureMap(TEXT("地表小地图"),P);break;
        case 2:
            if(!PressPawnKey(P,EKeys::M))return Fail(TEXT("M not bound"));
            break;
        case 3:
            if(!MapMode)return Fail(TEXT("M did not enter map input mode and block movement/look"));
            CaptureMap(TEXT("地表全图"),P);break;
        case 4:
            // Change location and facing while the SAME widget instance remains open.
            if(!MoveToPatrolPoint(W,P,TEXT("D03"),2,-105))return true;
            break;
        case 5:
            if(!P->IsTacticalMapOpen())return Fail(TEXT("map closed when player location changed"));
            CaptureMap(TEXT("地表移动后"),P);break;
        case 6: PressFocusedKey(EKeys::M);break;
        case 7:
            if(!ExploreMode)return Fail(TEXT("M did not restore exploration controls"));
            if(!MoveToPatrolPoint(W,P,TEXT("U05"),2,120))return true;
            break;
        case 8: CaptureMap(TEXT("地下小地图"),P);break;
        case 9:
            if(!PressPawnKey(P,EKeys::M))return Fail(TEXT("M binding missing underground"));
            break;
        case 10:
            if(!MapMode)return Fail(TEXT("underground map did not enter map input mode"));
            CaptureMap(TEXT("地下全图"),P);break;
        case 11: PressFocusedKey(EKeys::Escape);break;
        case 12:
            if(!ExploreMode)return Fail(TEXT("Escape did not restore movement/look"));
            if(!PressPawnKey(P,EKeys::Tab))return Fail(TEXT("Tab not bound"));
            break;
        case 13:
            if(!P->bInventoryOpen || P->IsMinimapVisible())return Fail(TEXT("inventory did not hide minimap"));
            PressFocusedKey(EKeys::M);break;
        case 14:
            if(!MapMode)return Fail(TEXT("M from the focused inventory did not transfer input to the map"));
            PressFocusedKey(EKeys::Escape);break;
        case 15:
            if(!ExploreMode)return Fail(TEXT("inventory to map to Escape left input captured"));
            if(!PressPawnKey(P,EKeys::Tab))return Fail(TEXT("Tab binding missing after map closed"));
            break;
        case 16:
            if(!P->bInventoryOpen || P->IsMinimapVisible())return Fail(TEXT("Tab did not reopen inventory"));
            PressFocusedKey(EKeys::Tab);break;
        default:
            if(!ExploreMode)return Fail(TEXT("closing backpack with Tab did not restore minimap and input"));
            UE_LOG(LogTemp,Display,TEXT("TacticalMapQA PASS surface, dungeon, live update, M, Escape and backpack"));
            FPlatformMisc::RequestExit(false);
            return false;
        }
        ++Step;
        return true;
    }),.75f);
}));
}
#endif
