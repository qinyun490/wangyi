#include "Characters/RuinsMapCharacter.h"
#include "UI/RuinsTacticalMap.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

void ARuinsMapCharacter::AttachMinimap()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* Local=PC?PC->GetLocalPlayer():nullptr;
    if(!Local || !Local->ViewportClient || MinimapPanel)return;

    ChartOwner=Local;
    MinimapPanel=SNew(SRuinsTacticalMap)
        .Player(this).SurfaceMap(SurfaceChart.Get()).UndergroundMap(DungeonChart.Get())
        .Expanded(false).Visibility(bInventoryOpen?EVisibility::Collapsed:EVisibility::HitTestInvisible);
    Local->ViewportClient->AddViewportWidgetForPlayer(Local,MinimapPanel.ToSharedRef(),5);
}

bool ARuinsMapCharacter::IsMinimapVisible() const
{
    return MinimapPanel && MinimapPanel->GetVisibility().IsVisible();
}

bool ARuinsMapCharacter::IsOnUndergroundMap() const
{
    const double FeetZ=GetActorLocation().Z-GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return RuinsMapProjection::IsUnderground(FeetZ,LastMapUnderground);
}

void ARuinsMapCharacter::ToggleTacticalMap()
{
    if(TacticalMapPanel)
    {
        CloseTacticalMap();
        return;
    }
    if(IsPasswordPanelOpen())return;
    if(!CanControl())return;
    AttachMinimap();
    auto* Local=ChartOwner.Get();
    auto* PC=Cast<APlayerController>(GetController());
    if(!Local || !Local->ViewportClient || !PC)return;
    if(StoragePanel)CloseStorage();

    ChartController=PC;
    bCursorBeforeMap=PC->bShowMouseCursor;
    CancelItemUse();
    FireReleased();
    StopSprint();
    StopJumping();
    ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    PC->SetIgnoreMoveInput(true);
    PC->SetIgnoreLookInput(true);
    TacticalMapPanel=SNew(SRuinsTacticalMap)
        .Player(this).SurfaceMap(SurfaceChart.Get()).UndergroundMap(DungeonChart.Get()).Expanded(true)
        .OnDismiss(FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::CloseTacticalMap));
    MinimapPanel->SetVisibility(EVisibility::Collapsed);
    Local->ViewportClient->AddViewportWidgetForPlayer(Local,TacticalMapPanel.ToSharedRef(),75);
    FInputModeUIOnly Input;
    Input.SetWidgetToFocus(TacticalMapPanel);
    PC->SetInputMode(Input);
    PC->bShowMouseCursor=true;
}

void ARuinsMapCharacter::CloseTacticalMap()
{
    if(!TacticalMapPanel)return;
    if(auto* Local=ChartOwner.Get(); Local && Local->ViewportClient)
        Local->ViewportClient->RemoveViewportWidgetForPlayer(Local,TacticalMapPanel.ToSharedRef());
    TacticalMapPanel.Reset();
    if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
    if(auto* PC=ChartController.Get())
    {
        PC->SetIgnoreMoveInput(false);
        PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor=bCursorBeforeMap;
    }
    ChartController.Reset();
}

void ARuinsMapCharacter::RemoveMapWidgets()
{
    CloseTacticalMap();
    if(MinimapPanel)
    {
        if(auto* Local=ChartOwner.Get(); Local && Local->ViewportClient)
            Local->ViewportClient->RemoveViewportWidgetForPlayer(Local,MinimapPanel.ToSharedRef());
        MinimapPanel.Reset();
    }
    ChartOwner.Reset();
}