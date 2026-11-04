// 系统：UI / 职责：秘境地图HUD，绘制HUD元素 / 信号：无 / 方法：DrawHUD / 依赖：AHUD
// 挂载场景：秘境地图
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RuinsMapHUD.generated.h"

UCLASS()
class WANGYI_API ARuinsMapHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
