#include "UI/QuestBoardScreen.h"
#include "Quests/CampResident.h"
#include "Quests/RuinsQuests.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Kismet/GameplayStatics.h"

void UQuestBoardRow::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SelectButton->OnClicked.AddDynamic(this,&UQuestBoardRow::Select);
}
void UQuestBoardScreen::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    SetIsFocusable(true);
    if(CloseBoardButton)CloseBoardButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::ReturnToCamp);
    StorageButton->SetVisibility(ESlateVisibility::Collapsed);
    CraftButton->SetVisibility(ESlateVisibility::Collapsed);
    ShopButton->SetVisibility(ESlateVisibility::Collapsed);
    RaidButton->SetVisibility(ESlateVisibility::Collapsed);
    Detail->AcceptButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Accept);
    Detail->ClaimButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Claim);
    Detail->AbandonButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Abandon);
    Detail->KeepButton->OnClicked.AddDynamic(this,&UQuestBoardScreen::Keep);
}
void UQuestBoardScreen::Open(URuinsQuests* InProfile,AQuestHubMode* InHub,const FString& Message)
{
    Profile=InProfile;
    Profile->OnRemoteCampChanged.AddWeakLambda(this, [this]
    {
        if (!IsInViewport()) return;
        Notice = Profile->Error;
        Refresh();
    });Hub=InHub;Selected=Profile->State->Active;Notice=Message;Refresh();
}
FString UQuestBoardScreen::Status(const FRuinsQuest& D)const
{
    if(Profile->State->Completed.Contains(D.ID))return TEXT("已交付");
    if(Profile->State->Active==D.ID)return Profile->Score(D)>=D.Count?TEXT("可交付"):TEXT("执行中");
    if(!D.Unlocked(Profile->State->Completed))return TEXT("未解锁");
    return Profile->State->Active.IsNone()?TEXT("可接取"):TEXT("已有其他委托");
}
void UQuestBoardScreen::Refresh()
{
    QuestList->ClearChildren();
    Wallet->SetText(FText::FromString(FString::Printf(TEXT("委托币  %d"),Profile->State->Credits)));
    NoticeText->SetText(FText::FromString(Profile->Error.IsEmpty()?Notice:Profile->Error));
    TArray<const FRuinsQuest*> Visible;
    if(Profile->List)for(const auto& D:Profile->List->Quests){
        if(D.bHidden && !D.Unlocked(Profile->State->Completed) && !Profile->State->Completed.Contains(D.ID) && Profile->State->Active!=D.ID)continue;
        Visible.Add(&D);
    }
    if(!Visible.ContainsByPredicate([this](auto D){return D->ID==Selected;}))Selected=Visible.IsEmpty()?NAME_None:Visible[0]->ID;
    for(auto D:Visible){
        auto* Row=CreateWidget<UQuestBoardRow>(this,RowClass);
        if(!Row)continue;
        Row->QuestName->SetText(D->Title);
        if(D->ID==Selected)
        {
            FButtonStyle Style=Row->SelectButton->GetStyle();
            Style.SetNormal(Style.Hovered);
            Row->SelectButton->SetStyle(Style);
        }
        Row->RowStatus->SetText(FText::FromString(FString::Printf(TEXT("%s · %s"),D->bMain?TEXT("主线"):TEXT("支线"),*Status(*D))));
        const bool Locked=!D->Unlocked(Profile->State->Completed) && !Profile->State->Completed.Contains(D->ID);
        if(Locked)Row->RowStatus->SetColorAndOpacity(FSlateColor(FLinearColor(.53f,.55f,.51f)));
        Row->SelectAction=FSimpleDelegate::CreateUObject(this,&UQuestBoardScreen::Select,D->ID);

        QuestList->AddChildToVerticalBox(Row);
    }
    ShowDetail();
}
void UQuestBoardScreen::Select(FName ID)
{
    Selected=ID;ConfirmAbandon=false;Refresh();
}
void UQuestBoardScreen::ShowDetail()
{
    const auto* D=Profile->List?Profile->List->Find(Selected):nullptr;
    Detail->SetVisibility(D?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    if(!D)return;
    bool Done=Profile->State->Completed.Contains(D->ID),Active=Profile->State->Active==D->ID;
    Detail->QuestTitle->SetText(FText::FromString(D->Chapter.ToString()+TEXT(" · ")+D->Title.ToString()));
    Detail->Instruction->SetText(D->Instruction);
    Detail->Progress->SetText(FText::FromString(Active?
        FString::Printf(TEXT("当前进度  %d / %d"),Profile->Score(*D),D->Count):FString::Printf(TEXT("目标数量  %d"),D->Count)));
    Detail->Reward->SetText(FText::FromString(FString::Printf(TEXT("%d 委托币"),D->Reward)));
    TArray<FString> Groups;
    for(const auto& Group:D->Requires){
        TArray<FString> Names;
        for(FName ID:Group.IDs){
            auto* Parent=Profile->List->Find(ID);
            Names.Add((Profile->State->Completed.Contains(ID)?FString(TEXT("✓ ")):FString(TEXT("○ ")))+(Parent?Parent->Title.ToString():ID.ToString()));
        }
        Groups.Add((Group.bAny?FString(TEXT("任选一项：")):FString(TEXT("全部完成：")))+FString::Join(Names,TEXT("、")));
    }
    Detail->Conditions->SetText(FText::FromString(Groups.IsEmpty()?TEXT("无前置委托"):FString::Join(Groups,TEXT("\n"))));
    Detail->AcceptButton->SetIsEnabled(!Done && D->Unlocked(Profile->State->Completed) && Profile->State->Active.IsNone());
    Detail->ClaimButton->SetIsEnabled(Active && Profile->Score(*D)>=D->Count);
    Detail->AbandonButton->SetVisibility(Active?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Detail->KeepButton->SetVisibility(Active && ConfirmAbandon?ESlateVisibility::Visible:ESlateVisibility::Collapsed);
    Detail->AbandonText->SetText(FText::FromString(ConfirmAbandon?TEXT("确认放弃并清除进度"):TEXT("放弃委托")));
}
void UQuestBoardScreen::Accept()
{
    Notice.Reset();ConfirmAbandon=false;
    if(Profile->Accept(Selected))Notice=TEXT("已接取委托");
    Refresh();
}
void UQuestBoardScreen::Claim()
{
    if(Selected!=Profile->State->Active || Selected.IsNone() || !Profile->List)return;
    TArray<FName> Locked;
    for(const auto& D:Profile->List->Quests)if(!D.Unlocked(Profile->State->Completed))Locked.Add(D.ID);
    if(Profile->Claim()){
        TArray<FString> New;
        for(auto ID:Locked){auto D=Profile->List->Find(ID);if(D && D->Unlocked(Profile->State->Completed))New.Add(D->Title.ToString());}
        Notice=New.IsEmpty()?TEXT("委托已交付"):TEXT("新委托已解锁：")+FString::Join(New,TEXT("、"));
    }
    ConfirmAbandon=false;Refresh();
}
void UQuestBoardScreen::Abandon()
{
    if(Selected.IsNone() || Selected!=Profile->State->Active)return;
    if(!ConfirmAbandon){ConfirmAbandon=true;ShowDetail();return;}
    ConfirmAbandon=false;Notice.Reset();Profile->Abandon();Refresh();
}
void UQuestBoardScreen::Keep(){ConfirmAbandon=false;ShowDetail();}
void UQuestBoardScreen::OpenForHUD(URuinsQuests* InProfile,ACampHouseHUD* InHUD,const FString& Message)
{
    CampHUD = InHUD;
    StorageButton->SetVisibility(ESlateVisibility::Collapsed);
    CraftButton->SetVisibility(ESlateVisibility::Collapsed);
    ShopButton->SetVisibility(ESlateVisibility::Collapsed);
    Open(InProfile, nullptr, Message);
}
void UQuestBoardScreen::Storage(){if(Hub.IsValid())Hub->OpenStorage();}
void UQuestBoardScreen::Craft(){if(Hub.IsValid())Hub->OpenCommerce(ECampAction::Craft);}
void UQuestBoardScreen::Shop(){if(Hub.IsValid())Hub->OpenCommerce(ECampAction::Buy);}
void UQuestBoardScreen::ReturnToCamp(){if(CampHUD.IsValid())CampHUD->ReturnToHouse();else if(Hub.IsValid())Hub->ReturnToHouse();}



FReply UQuestBoardScreen::NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)
{
    if((Key.GetKey()==EKeys::Escape || Key.GetKey()==EKeys::Tab) && (Hub.IsValid() || CampHUD.IsValid())){
        if(!Key.IsRepeat())ReturnToCamp();
        return FReply::Handled();
    }
    return Super::NativeOnPreviewKeyDown(Geometry,Key);
}


