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

UCLASS(Abstract,Blueprintable, meta=(DisplayName="委托板任务条目"))
class WANGYI_API UQuestBoardRow : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(DisplayName="选择按钮", BindWidget)) TObjectPtr<UButton> SelectButton;
    UPROPERTY(meta=(DisplayName="任务名称", BindWidget)) TObjectPtr<UTextBlock> QuestName;
    UPROPERTY(meta=(DisplayName="条目状态", BindWidget)) TObjectPtr<UTextBlock> RowStatus;
    FSimpleDelegate SelectAction;
protected:
    virtual void NativeOnInitialized() override;
    UFUNCTION() void Select(){SelectAction.ExecuteIfBound();}
};

UCLASS(Abstract,Blueprintable, meta=(DisplayName="委托详情"))
class WANGYI_API UQuestBoardDetail : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(DisplayName="任务标题", BindWidget)) TObjectPtr<UTextBlock> QuestTitle;
    UPROPERTY(meta=(DisplayName="任务说明", BindWidget)) TObjectPtr<UTextBlock> Instruction;
    UPROPERTY(meta=(DisplayName="任务进度", BindWidget)) TObjectPtr<UTextBlock> Progress;
    UPROPERTY(meta=(DisplayName="解锁条件", BindWidget)) TObjectPtr<UTextBlock> Conditions;
    UPROPERTY(meta=(DisplayName="奖励委托币", BindWidget)) TObjectPtr<UTextBlock> Reward;
    UPROPERTY(meta=(DisplayName="接取按钮", BindWidget)) TObjectPtr<UButton> AcceptButton;
    UPROPERTY(meta=(DisplayName="交付按钮", BindWidget)) TObjectPtr<UButton> ClaimButton;
    UPROPERTY(meta=(DisplayName="放弃按钮", BindWidget)) TObjectPtr<UButton> AbandonButton;
    UPROPERTY(meta=(DisplayName="放弃按钮文字", BindWidget)) TObjectPtr<UTextBlock> AbandonText;
    UPROPERTY(meta=(DisplayName="保留任务按钮", BindWidget)) TObjectPtr<UButton> KeepButton;
};

UCLASS(Abstract,Blueprintable, meta=(DisplayName="营地委托板"))
class WANGYI_API UQuestBoardScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="委托板布局", meta=(DisplayName="任务条目控件类")) TSubclassOf<UQuestBoardRow> RowClass;
    UPROPERTY(meta=(DisplayName="任务列表", BindWidget)) TObjectPtr<UVerticalBox> QuestList;
    UPROPERTY(meta=(DisplayName="任务详情", BindWidget)) TObjectPtr<UQuestBoardDetail> Detail;
    UPROPERTY(meta=(DisplayName="委托币余额", BindWidget)) TObjectPtr<UTextBlock> Wallet;
    UPROPERTY(meta=(DisplayName="提示文字", BindWidget)) TObjectPtr<UTextBlock> NoticeText;
    UPROPERTY(meta=(DisplayName="仓库按钮", BindWidget)) TObjectPtr<UButton> StorageButton;
    UPROPERTY(meta=(DisplayName="合成台按钮", BindWidget)) TObjectPtr<UButton> CraftButton;
    UPROPERTY(meta=(DisplayName="商店按钮", BindWidget)) TObjectPtr<UButton> ShopButton;
    UPROPERTY(meta=(DisplayName="出发按钮", BindWidget)) TObjectPtr<UButton> RaidButton;
    UPROPERTY(meta=(DisplayName="返回营地按钮", BindWidgetOptional)) TObjectPtr<UButton> CloseBoardButton;
    void Open(URuinsQuests* InProfile,AQuestHubMode* InHub,const FString& Message);
    void OpenForHUD(URuinsQuests* InProfile,class ACampHouseHUD* InHUD,const FString& Message);
protected:
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Key)override;
    virtual void NativeOnInitialized() override;
private:
    UPROPERTY() TObjectPtr<URuinsQuests> Profile;
    TWeakObjectPtr<AQuestHubMode> Hub;
    TWeakObjectPtr<class ACampHouseHUD> CampHUD;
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
    UFUNCTION() void ReturnToCamp();

};
