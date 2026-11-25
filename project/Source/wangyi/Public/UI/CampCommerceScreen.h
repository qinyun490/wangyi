// 系统：UI / 职责：营地交易界面——合成/购买/售卖条目与数量选择 / 信号：无 / 方法：Open, NameFor, Display, Choose, NativeOnInitialized / 依赖：UUserWidget, URuinsQuests
// 挂载场景：营地商店/合成台打开时创建的 Widget
#pragma once
#include "Blueprint/UserWidget.h"
#include "Quests/CampCommerce.h"
#include "CampCommerceScreen.generated.h"

class UButton;
class UTextBlock;
class UGridPanel;
class UVerticalBox;
class USpinBox;
class URuinsQuests;

UCLASS(Abstract,Blueprintable)
class WANGYI_API UCampCommerceEntry : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> EntryButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> EntryText;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UWidget> AddedMark;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UWidget> SpentMark;
    FSimpleDelegate SelectAction;
    void Display(const FString& Label,int32 Delta=0);
protected:
    virtual void NativeOnInitialized() override;
    UFUNCTION() void Choose(){SelectAction.ExecuteIfBound();}
};

UCLASS(Abstract,Blueprintable)
class WANGYI_API UCampCommerceScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="Commerce Layout") TSubclassOf<UCampCommerceEntry> ListEntryClass;
    UPROPERTY(EditDefaultsOnly,Category="Commerce Layout") TSubclassOf<UCampCommerceEntry> WarehouseItemClass;
    UPROPERTY(EditDefaultsOnly,Category="Commerce Layout") TSubclassOf<UUserWidget> EmptyCellClass;
    void Open(URuinsQuests* InProfile,ECampAction Action,FSimpleDelegate Return);
protected:
    virtual void NativeOnInitialized() override;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UVerticalBox> CatalogList;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UGridPanel> WarehouseGrid;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> WalletText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> DetailText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> StatusText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> NoticeText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> LayoutText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> ConfirmText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> SmallerText;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> ModeText;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<USpinBox> QuantityInput;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> CloseButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> ConfirmButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> PreviewButton;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> SmallerButton;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UButton> ModeButton;
private:
    UPROPERTY() TObjectPtr<URuinsQuests> Profile;
    FSimpleDelegate ReturnAction;
    FCampOrder Order;
    FCampQuote Quote;
    bool After=false;
    int32 Available=0;
    TArray<TWeakObjectPtr<UWidget>> ItemWidgets;
    FIntPoint GridSize=FIntPoint::ZeroValue;
    FString NameFor(FName ID) const;
    void ChangeMode(ECampAction Action);
    void Select(int32 Index,int32 UID);
    void UpdateQuote();
    void PaintGrid(bool Preview);
    UFUNCTION() void Back(){ReturnAction.ExecuteIfBound();}
    UFUNCTION() void Upgrade();
    UFUNCTION() void Confirm();
    UFUNCTION() void PreviewLayout();
    UFUNCTION() void UseSmaller();
    UFUNCTION() void SwitchMode();
    UFUNCTION() void ChangeQuantity(float Value);
};
