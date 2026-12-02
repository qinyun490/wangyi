// 系统：UI / 职责：仓库界面——承载 Slate 仓库视图，并提供升级/存入/关闭按钮 / 信号：无 / 方法：RebuildWidget, UpgradeClicked, DepositClicked, CloseClicked, NativeOnInitialized / 依赖：UWidget, UNativeWidgetHost
// 挂载场景：营地仓库设施打开时创建的 Widget
#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "Sound/SlateSound.h"
#include "StorageScreen.generated.h"

class UNativeWidgetHost;
class UButton;
class UTextBlock;

UCLASS(meta=(DisplayName="仓储网格区域"))
class WANGYI_API UStorageRegion : public UWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,Category="设计器预览",meta=(DisplayName="预览列数", ClampMin="1",ClampMax="32")) int32 PreviewColumns=6;
    UPROPERTY(EditAnywhere,Category="设计器预览",meta=(DisplayName="预览行数", ClampMin="1",ClampMax="32")) int32 PreviewRows=6;
protected:
    virtual TSharedRef<SWidget> RebuildWidget()override;
};

UCLASS(Abstract,Blueprintable, meta=(DisplayName="仓储与搜刮界面"))
class WANGYI_API UStorageScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="背包样式", meta=(DisplayName="格子底色")) FLinearColor CellColor=FLinearColor(.071,.102,.11,1);
    UPROPERTY(EditDefaultsOnly,Category="背包样式", meta=(DisplayName="物品底色")) FLinearColor ItemColor=FLinearColor(.16,.23,.25,1);
    UPROPERTY(EditDefaultsOnly,Category="背包样式", meta=(DisplayName="可放置高亮色")) FLinearColor ValidColor=FLinearColor(.09,.42,.27,.92);
    UPROPERTY(EditDefaultsOnly,Category="背包样式", meta=(DisplayName="无法放置高亮色")) FLinearColor InvalidColor=FLinearColor(.52,.12,.11,.92);
    UPROPERTY(EditDefaultsOnly,Category="背包样式", meta=(DisplayName="物品文字颜色")) FLinearColor ItemTextColor=FLinearColor(.93,.88,.74);
    UPROPERTY(EditDefaultsOnly,Category="背包样式", meta=(DisplayName="图标着色")) FLinearColor IconColor=FLinearColor(.71,.64,.39);
    UPROPERTY(EditDefaultsOnly,Category="背包样式",meta=(DisplayName="物品字号", ClampMin="6",ClampMax="32")) int32 ItemFontSize=9;
    UPROPERTY(EditDefaultsOnly,Category="背包音效",meta=(DisplayName="放置成功音效")) FSlateSound DropAcceptedSound;
    UPROPERTY(EditDefaultsOnly,Category="背包音效",meta=(DisplayName="放置失败音效")) FSlateSound DropRejectedSound;
    UPROPERTY(meta=(DisplayName="拖拽交互层", BindWidget)) TObjectPtr<UNativeWidgetHost> InteractionSurface;
    UPROPERTY(meta=(DisplayName="背包区域", BindWidget)) TObjectPtr<UStorageRegion> PackRegion;
    UPROPERTY(meta=(DisplayName="保险箱区域", BindWidget)) TObjectPtr<UStorageRegion> SafeRegion;
    UPROPERTY(meta=(DisplayName="周围物品或容器区域", BindWidget)) TObjectPtr<UStorageRegion> SourceRegion;
    UPROPERTY(meta=(DisplayName="关闭按钮", BindWidget)) TObjectPtr<UButton> CloseButton;
    UPROPERTY(meta=(DisplayName="一键入库按钮", BindWidgetOptional)) TObjectPtr<UButton> DepositButton;
    UPROPERTY(meta=(DisplayName="丢弃区域", BindWidgetOptional)) TObjectPtr<UWidget> DropZone;
    UPROPERTY(meta=(DisplayName="来源区域标题", BindWidget)) TObjectPtr<UTextBlock> SourceTitle;
    UPROPERTY(meta=(DisplayName="操作提示文字", BindWidget)) TObjectPtr<UTextBlock> HintText;
    FSimpleDelegate CloseAction,DepositAction,UpgradeAction;
    UFUNCTION() void UpgradeClicked(){UpgradeAction.ExecuteIfBound();}
    virtual void NativeOnInitialized()override;
private:
    UFUNCTION() void CloseClicked(){CloseAction.ExecuteIfBound();}
    UFUNCTION() void DepositClicked(){DepositAction.ExecuteIfBound();}
};