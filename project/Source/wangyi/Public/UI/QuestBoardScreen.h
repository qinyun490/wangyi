// 系统：UI / 职责：委托板界面——任务行、详情、接取与交付 / 信号：无 / 方法：Open, Refresh, Select, NativeOnInitialized / 依赖：UUserWidget, URuinsQuests, AQuestHubMode
// 挂载场景：营地公告板打开时创建的 Widget
#pragma once
#include "Blueprint/UserWidget.h"
#include "QuestBoardScreen.generated.h"

class UTextBlock;
class UButton;
class UVerticalBox;
class URuinsQuests;
class AQuestHubMode;
struct FRuinsQuest;

UCLASS(Abstract,Blueprintable)
class WANGYI_API UQuestBoardRow : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> SelectButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> QuestName;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> RowStatus;
    FSimpleDelegate SelectAction;
protected:
    virtual void NativeOnInitialized() override;
    UFUNCTION() void Select(){SelectAction.ExecuteIfBound();}
};

UCLASS(Abstract,Blueprintable)
class WANGYI_API UQuestBoardDetail : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> QuestTitle;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> Instruction;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> Progress;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> Conditions;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> Reward;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> AcceptButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ClaimButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> AbandonButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> AbandonText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> KeepButton;
};

UCLASS(Abstract,Blueprintable)
class WANGYI_API UQuestBoardScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="Quest Layout") TSubclassOf<UQuestBoardRow> RowClass;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> QuestList;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UQuestBoardDetail> Detail;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> Wallet;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> NoticeText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> StorageButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> CraftButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ShopButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> RaidButton;
    void Open(URuinsQuests* InProfile,AQuestHubMode* InHub,const FString& Message);
protected:
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)override;
    virtual void NativeOnInitialized() override;
private:
    UPROPERTY() TObjectPtr<URuinsQuests> Profile;
    TWeakObjectPtr<AQuestHubMode> Hub;
    FName Selected;
    bool ConfirmAbandon=false;
    FString Notice;
    void Refresh();
    void Select(FName ID);
    void ShowDetail();
    FString Status(const FRuinsQuest& Def)const;
    UFUNCTION() void Accept();
    UFUNCTION() void Claim();
    UFUNCTION() void Abandon();
    UFUNCTION() void Keep();
    UFUNCTION() void Storage();
    UFUNCTION() void Craft();
    UFUNCTION() void Shop();

};


