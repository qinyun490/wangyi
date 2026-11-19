#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Widget.h"
#include "StorageScreen.generated.h"

class UNativeWidgetHost;
class UButton;
class UTextBlock;

UCLASS()
class WANGYI_API UStorageRegion : public UWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere,Category="Designer Preview",meta=(ClampMin="1",ClampMax="32")) int32 PreviewColumns=6;
    UPROPERTY(EditAnywhere,Category="Designer Preview",meta=(ClampMin="1",ClampMax="32")) int32 PreviewRows=6;
protected:
    virtual TSharedRef<SWidget> RebuildWidget()override;
};

UCLASS(Abstract,Blueprintable)
class WANGYI_API UStorageScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style") FLinearColor CellColor=FLinearColor(.071,.102,.11,1);
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style") FLinearColor ItemColor=FLinearColor(.16,.23,.25,1);
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style") FLinearColor ValidColor=FLinearColor(.09,.42,.27,.92);
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style") FLinearColor InvalidColor=FLinearColor(.52,.12,.11,.92);
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style") FLinearColor ItemTextColor=FLinearColor(.93,.88,.74);
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style") FLinearColor IconColor=FLinearColor(.71,.64,.39);
    UPROPERTY(EditDefaultsOnly,Category="Inventory Style",meta=(ClampMin="6",ClampMax="32")) int32 ItemFontSize=9;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UNativeWidgetHost> InteractionSurface;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UStorageRegion> PackRegion;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UStorageRegion> SafeRegion;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UStorageRegion> SourceRegion;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> CloseButton;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UButton> DepositButton;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UWidget> DropZone;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> SourceTitle;
    UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> HintText;
    FSimpleDelegate CloseAction,DepositAction,UpgradeAction;
    UFUNCTION() void UpgradeClicked(){UpgradeAction.ExecuteIfBound();}
    virtual void NativeOnInitialized()override;
private:
    UFUNCTION() void CloseClicked(){CloseAction.ExecuteIfBound();}
    UFUNCTION() void DepositClicked(){DepositAction.ExecuteIfBound();}
};
