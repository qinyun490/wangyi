#include "Quests/RuinsQuests.h"
#include "Quests/CampResident.h"
#include "Engine/GameViewportClient.h"
#include "UI/RuinsStorageView.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "UI/QuestBoardScreen.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"

AQuestHubMode::AQuestHubMode(){DefaultPawnClass=ACampResident::StaticClass();HUDClass=ACampHouseHUD::StaticClass();bStartPlayersAsSpectators=false;}
void AQuestHubMode::BeginPlay(){Super::BeginPlay();ReturnToHouse();}
void AQuestHubMode::EndPlay(const EEndPlayReason::Type Reason)
{
 if(Board && GetWorld()->GetGameViewport()) GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Board.ToSharedRef());
 Board.Reset();Super::EndPlay(Reason);
}
void AQuestHubMode::ShowBoard()
{
 auto* View=GetWorld()->GetGameViewport();
 auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
 if(!View || !Q) return;
 auto* Screen=CreateWidget<UQuestBoardScreen>(GetGameInstance(),LoadClass<UQuestBoardScreen>(nullptr,TEXT("/Game/Quests/UI/WBP_QuestBoard.WBP_QuestBoard_C")));
 if(!ensure(Screen))return;
 auto Body=Screen->TakeWidget();
 Screen->Open(Q,this,Notice.IsEmpty()?TEXT("Esc / Tab  返回屋内"):Notice);
 if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
 Board=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960).HeightOverride(640)[Body]];
 View->AddViewportWidgetContent(Board.ToSharedRef(),30);
 if(auto* PC=GetWorld()->GetFirstPlayerController()){PC->bShowMouseCursor=true;FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);}
}

void AQuestHubMode::OpenStorage()
{
 auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
 auto* View=GetWorld()->GetGameViewport();
 if(!View || !Q)return;
 if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
 FStorageView Builder;
 Board=Builder.Make(Q,Q->CampPack,FSimpleDelegate::CreateUObject(this,&AQuestHubMode::ReturnToHouse));
 View->AddViewportWidgetContent(Board.ToSharedRef(),30);
 if(auto* PC=GetWorld()->GetFirstPlayerController()){
  FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);PC->bShowMouseCursor=true;
 }
}



void AQuestHubMode::ReturnToHouse()
{
    if(Board && GetWorld()->GetGameViewport())GetWorld()->GetGameViewport()->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board.Reset();
    if(auto* PC=GetWorld()->GetFirstPlayerController()){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
}

