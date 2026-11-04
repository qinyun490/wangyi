// 系统：UI / 职责：房间页面基类，布局由WidgetBlueprint提供，每个页面使用自己的子集 / 信号：无 / 方法：SetMenu, NativeOnInitialized, ViewRooms, OpenCreate, ConfirmCreate, Refresh, Back, Demo, Ready, Start, Leave / 依赖：UUserWidget, URoomMenuWidget, UButton, UTextBlock, UPanelWidget, UEditableTextBox, UComboBoxString
// 挂载场景：大厅页面UI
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

UCLASS(Blueprintable)
class WANGYI_API URoomPageWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetMenu(URoomMenuWidget* InMenu) { Menu = InMenu; }

    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> ViewRoomsButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> CreateRoomButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> ConfirmCreateButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> RefreshButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> BackButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> DemoRoomsButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> ReadyButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> StartGameButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UButton> LeaveRoomButton;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UPanelWidget> RoomList;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UEditableTextBox> NameInput;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UComboBoxString> ModeInput;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UComboBoxString> CapacityInput;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> StatusText;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> ErrorText;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> RoomNameText;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> RoomDetailsText;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> PlayersText;
    UPROPERTY(BlueprintReadOnly, meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> ReadyText;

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
