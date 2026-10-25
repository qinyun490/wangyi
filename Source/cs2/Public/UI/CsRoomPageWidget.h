#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "CsRoomPageWidget.generated.h"

class UCsRoomMenuWidget;
class UButton;
class UTextBlock;
class UPanelWidget;
class UEditableTextBox;
class UComboBoxString;

// Layout is supplied exclusively by a Widget Blueprint. Each page uses its own subset.
UCLASS(Blueprintable)
class CS2_API UCsRoomPageWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetMenu(UCsRoomMenuWidget* InMenu) { Menu = InMenu; }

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
    UPROPERTY(Transient) TWeakObjectPtr<UCsRoomMenuWidget> Menu;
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
