// 系统：UI / 职责：营地交易界面——合成/购买/售卖条目与数量选择 / 信号：无 / 方法：Open, NameFor, Display, Choose, NativeOnInitialized / 依赖：UUserWidget, URuinsQuests
// 挂载场景：营地商店/合成台打开时创建的 Widget
#pragma once
#include "Blueprint/UserWidget.h"
#include "Quests/CampCommerce.h"
#include "CampCommerceScreen.generated.h"

class UButton;
class UImage;
class UTexture2D;
class UTextBlock;
class UGridPanel;
class UVerticalBox;
class USpinBox;
class URuinsQuests;
class UInventoryComponent;
class UStorageScreen;
class UScrollBox;

UCLASS(Abstract,Blueprintable, meta=(DisplayName="交易条目控件"))
class WANGYI_API UCampCommerceEntry : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(meta=(DisplayName="条目按钮", BindWidget)) TObjectPtr<UButton> EntryButton;
    UPROPERTY(meta=(DisplayName="条目文字", BindWidget)) TObjectPtr<UTextBlock> EntryText;
    UPROPERTY(meta=(DisplayName="物品图标", BindWidgetOptional)) TObjectPtr<UImage> EntryIcon;
    UPROPERTY(meta=(DisplayName="新增标记", BindWidgetOptional)) TObjectPtr<UWidget> AddedMark;
    UPROPERTY(meta=(DisplayName="消耗标记", BindWidgetOptional)) TObjectPtr<UWidget> SpentMark;
    FSimpleDelegate SelectAction;
    void Display(const FString& Label,UTexture2D* Icon,int32 Delta=0);
    void MarkSelected(bool bSelected);
    void DisplayStack(UInventoryComponent* Bag, UStorageScreen* Style, const FInventoryItem& Item, int32 Delta);
    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
        FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& WidgetStyle, bool bEnabled) const override;
    int32 CatalogIndex=INDEX_NONE;
    int32 StackUID=INDEX_NONE;
protected:
    virtual void NativeOnInitialized() override;
    UFUNCTION() void Choose(){SelectAction.ExecuteIfBound();}
private:
    TWeakObjectPtr<UInventoryComponent> StackBag;
    TWeakObjectPtr<UStorageScreen> StackStyle;
    FInventoryItem Stack;
    int32 StackDelta = 0;
    FSlateBrush IdleBrush;
    bool bMarked=false;
};

UCLASS(Abstract,Blueprintable, meta=(DisplayName="营地交易界面"))
class WANGYI_API UCampCommerceScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="交易界面布局", meta=(DisplayName="列表条目控件类")) TSubclassOf<UCampCommerceEntry> ListEntryClass;
    UPROPERTY(EditDefaultsOnly,Category="交易界面布局", meta=(DisplayName="仓库物品控件类")) TSubclassOf<UCampCommerceEntry> WarehouseItemClass;
    UPROPERTY(EditDefaultsOnly,Category="交易界面布局", meta=(DisplayName="空格控件类")) TSubclassOf<UUserWidget> EmptyCellClass;
    void Open(URuinsQuests* InProfile,ECampAction Action,FSimpleDelegate Return);
protected:
    virtual void NativeOnInitialized() override;
    virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry,const FKeyEvent& Key) override;
    UPROPERTY(meta=(DisplayName="商品与配方列表", BindWidget)) TObjectPtr<UVerticalBox> CatalogList;
    UPROPERTY(meta=(DisplayName="仓库网格", BindWidget)) TObjectPtr<UGridPanel> WarehouseGrid;
    UPROPERTY(meta=(DisplayName="余额文字", BindWidget)) TObjectPtr<UTextBlock> WalletText;
    UPROPERTY(meta=(DisplayName="详情文字", BindWidget)) TObjectPtr<UTextBlock> DetailText;
    UPROPERTY(meta=(DisplayName="当前物品大图", BindWidgetOptional)) TObjectPtr<UImage> DetailIcon;
    UPROPERTY(meta=(DisplayName="状态文字", BindWidget)) TObjectPtr<UTextBlock> StatusText;
    UPROPERTY(meta=(DisplayName="提示文字", BindWidget)) TObjectPtr<UTextBlock> NoticeText;
    UPROPERTY(meta=(DisplayName="放置预览文字", BindWidget)) TObjectPtr<UTextBlock> LayoutText;
    UPROPERTY(meta=(DisplayName="确认按钮文字", BindWidget)) TObjectPtr<UTextBlock> ConfirmText;
    UPROPERTY(meta=(DisplayName="数量调整按钮文字", BindWidget)) TObjectPtr<UTextBlock> SmallerText;
    UPROPERTY(meta=(DisplayName="交易模式文字", BindWidgetOptional)) TObjectPtr<UTextBlock> ModeText;
    UPROPERTY(meta=(DisplayName="数量输入框", BindWidget)) TObjectPtr<USpinBox> QuantityInput;
    UPROPERTY(meta=(DisplayName="关闭按钮", BindWidget)) TObjectPtr<UButton> CloseButton;
    UPROPERTY(meta=(DisplayName="确认按钮", BindWidget)) TObjectPtr<UButton> ConfirmButton;
    UPROPERTY(meta=(DisplayName="预览按钮", BindWidget)) TObjectPtr<UButton> PreviewButton;
    UPROPERTY(meta=(DisplayName="数量调整按钮", BindWidget)) TObjectPtr<UButton> SmallerButton;
    UPROPERTY(meta=(DisplayName="切换买卖按钮", BindWidgetOptional)) TObjectPtr<UButton> ModeButton;
private:
    UPROPERTY() TObjectPtr<URuinsQuests> Profile;
    UPROPERTY(Transient) TObjectPtr<UStorageScreen> WarehouseStyle;
    UPROPERTY(meta=(DisplayName="仓库滚动框", BindWidget)) TObjectPtr<UScrollBox> WarehouseScroll;
    UFUNCTION() void UpdateWarehouseCaption(float Offset);
    bool bShowingPreview = false;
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