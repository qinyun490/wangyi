#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RoomPageWidget.generated.h"

class URoomMenuWidget;
class UButton;
class UTextBlock;
class UPanelWidget;
class UEditableTextBox;
class UComboBoxString;

// 在控件蓝图中排版，每个房间页面绑定所需的控件。
UCLASS(Blueprintable, meta=(DisplayName="房间页面"))
class WANGYI_API URoomPageWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetMenu(URoomMenuWidget* InMenu);

    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="查看房间按钮", BindWidgetOptional)) TObjectPtr<UButton> ViewRoomsButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="创建房间按钮", BindWidgetOptional)) TObjectPtr<UButton> CreateRoomButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="确认创建按钮", BindWidgetOptional)) TObjectPtr<UButton> ConfirmCreateButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="刷新按钮", BindWidgetOptional)) TObjectPtr<UButton> RefreshButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="返回按钮", BindWidgetOptional)) TObjectPtr<UButton> BackButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="示例房间按钮", BindWidgetOptional)) TObjectPtr<UButton> DemoRoomsButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="准备按钮", BindWidgetOptional)) TObjectPtr<UButton> ReadyButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="开始游戏按钮", BindWidgetOptional)) TObjectPtr<UButton> StartGameButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="离开房间按钮", BindWidgetOptional)) TObjectPtr<UButton> LeaveRoomButton;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="房间列表", BindWidgetOptional)) TObjectPtr<UPanelWidget> RoomList;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="房间名称输入框", BindWidgetOptional)) TObjectPtr<UEditableTextBox> NameInput;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="模式输入框", BindWidgetOptional)) TObjectPtr<UComboBoxString> ModeInput;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="人数上限输入框", BindWidgetOptional)) TObjectPtr<UComboBoxString> CapacityInput;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="状态文字", BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="错误提示", BindWidgetOptional)) TObjectPtr<UTextBlock> ErrorText;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="房间名称文字", BindWidgetOptional)) TObjectPtr<UTextBlock> RoomNameText;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="房间详情文字", BindWidgetOptional)) TObjectPtr<UTextBlock> RoomDetailsText;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="玩家列表文字", BindWidgetOptional)) TObjectPtr<UTextBlock> PlayersText;
    UPROPERTY(BlueprintReadOnly, meta=(DisplayName="准备状态文字", BindWidgetOptional)) TObjectPtr<UTextBlock> ReadyText;

protected:
    virtual void NativeOnInitialized() override;
private:
    UPROPERTY(Transient) TWeakObjectPtr<URoomMenuWidget> Menu;
    UFUNCTION() void ViewRooms();
    UFUNCTION() void OpenCreate();
    UFUNCTION() void ConfirmCreate();
    UFUNCTION() void Refresh();
    UFUNCTION() void Back();
    UFUNCTION() void Demo();
    UFUNCTION() void Ready();
    UFUNCTION() void Start();
    UFUNCTION() void Leave();
};

