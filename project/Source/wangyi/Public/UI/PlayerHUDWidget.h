// 系统：UI / 职责：玩家 HUD，显示生命条、弹药、击杀数与死亡数 / 信号：无 / 方法：UpdateHealth, UpdateAmmo, UpdateKills, UpdateDeath / 依赖：UUserWidget, UProgressBar, UTextBlock
// 挂载场景：玩家 HUD Widget（WBP 子类里放同名控件）
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PlayerHUDWidget.generated.h"

class UProgressBar;
class UTextBlock;

/**
 * 
 */
UCLASS()
class WANGYI_API UPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()
	
	UPROPERTY(meta = (BindWidget))
	UProgressBar* Health;

	UPROPERTY(meta = (BindWidget))
	UTextBlock* AmmoText;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* Kills;
	
	UPROPERTY(meta = (BindWidget))
	UTextBlock* Death;
	
public:

	void UpdateHealth(float Current, float Max);
	void UpdateAmmo(int32 Current, int32 Max);
	void UpdateKills(int32 Current);
	void UpdateDeath(int32 Current);
};
