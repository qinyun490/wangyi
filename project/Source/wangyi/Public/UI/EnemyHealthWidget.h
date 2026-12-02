// 系统：UI / 职责：敌人血条UI，显示敌人当前生命值 / 信号：无 / 方法：UpdateHealth / 依赖：UUserWidget, UProgressBar
// 挂载场景：敌人头顶血条
#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EnemyHealthWidget.generated.h"

class UProgressBar;

UCLASS(meta=(DisplayName="敌人血条"))
class WANGYI_API UEnemyHealthWidget : public UUserWidget
{
	GENERATED_BODY()

	UPROPERTY(meta = (DisplayName="生命进度条", BindWidget))
	UProgressBar* HealthBar;

public:
	void UpdateHealth(float Current, float Max);
};
