#include "GameFramework/PlayerController.h"
#include "Quests/RuinsQuests.h"
#include "UI/CampCommerceScreen.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBox.h"

void AQuestHubMode::OpenCommerce(ECampAction Action)
{
    auto* View=GetWorld()->GetGameViewport();
    if(!View)return;
    const TCHAR* Path=Action==ECampAction::Craft?TEXT("/Game/UI/Inventory/WBP_CampCraft.WBP_CampCraft_C"):TEXT("/Game/UI/Inventory/WBP_CampShop.WBP_CampShop_C");
    auto* Screen=CreateWidget<UCampCommerceScreen>(GetGameInstance(),LoadClass<UCampCommerceScreen>(nullptr,Path));
    if(!Screen){Notice=TEXT("营地界面加载失败");ReturnToHouse();return;}
    auto Body=Screen->TakeWidget();
    Screen->Open(GetGameInstance()->GetSubsystem<URuinsQuests>(),Action,FSimpleDelegate::CreateUObject(this,&AQuestHubMode::ReturnToHouse));
    if(Board)View->RemoveViewportWidgetContent(Board.ToSharedRef());
    Board=SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SBox).WidthOverride(960).HeightOverride(640)[Body]];
    View->AddViewportWidgetContent(Board.ToSharedRef(),30);
    if (auto* PC=GetWorld()->GetFirstPlayerController()){
        FInputModeUIOnly Input;Input.SetWidgetToFocus(Body);PC->SetInputMode(Input);PC->bShowMouseCursor=true;
    }
}

