#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "MatchPlayerController.generated.h"

class UInputMappingContext;
class UPlayerHUDWidget;

// 接收本地输入并向大厅发起遗迹匹配请求。
UCLASS(meta=(DisplayName="对局玩家控制器"))
class WANGYI_API AMatchPlayerController : public APlayerController
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="默认输入映射"))
	UInputMappingContext* DefaultMappingContext;
	
	UPROPERTY(EditAnywhere, Category="界面", meta=(DisplayName="玩家状态界面类"))
	TSubclassOf<UPlayerHUDWidget> HUDWidgetClass;
	
public:
    UPlayerHUDWidget* GetHUDWidget() const { return HUDWidget; }

protected:
	UPROPERTY()
	UPlayerHUDWidget* HUDWidget = nullptr;

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
};
