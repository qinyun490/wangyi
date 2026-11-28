#include "GameFramework/PlayerController.h"
#include "Quests/RuinsQuests.h"
#include "UI/CampCommerceScreen.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "UI/RuinsMenuFrame.h"

void AQuestHubMode::OpenCommerce(ECampAction Action)
{
    auto* View=GetWorld()->GetGameViewport();
    if(!View)return;
    const TCHAR* Path=Action==ECampAction::Craft?TEXT("/Game/界面/营地/WBP_合成台.WBP_合成台_C"):TEXT("/Game/界面/营地/WBP_商店.WBP_商店_C");
    auto* Screen=CreateWidget<UCampCommerceScreen>(GetGameInstance(),LoadClass<UCampCommerceScreen>(nullptr,Path));
    if(!Screen){Notice=TEXT("营地界面加载失败");ReturnToHouse();return;}
    auto Body=Screen->TakeWidget();
    Screen->Open(GetGameInstance()->GetSubsystem<URuinsQuests>(),Action,FSimpleDelegate::CreateUObject(this,&AQuestHubMode::ReturnToHouse));
    if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board=SNew(SRuinsMenuFrame)[Body];
    View->AddViewportWidgetContent(Board.ToSharedRef(),30);
    if (auto* PC=GetWorld()->GetFirstPlayerController()){
        FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);PC->bShowMouseCursor=true;
    }
}

