// 系统：UI / 职责：秘境地图HUD，绘制HUD元素 / 信号：无 / 方法：DrawHUD / 依赖：AHUD
// 挂载场景：秘境地图
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "RuinsMapHUD.generated.h"

class AExtractionZone;
class ARuinsMapCharacter;
class UTexture2D;

UCLASS(meta=(DisplayName="遗迹探索界面"))
class WANGYI_API ARuinsMapHUD : public AHUD
{
    GENERATED_BODY()
public:
    ARuinsMapHUD();
    virtual void DrawHUD() override;

private:
    UPROPERTY() TObjectPtr<UTexture2D> SunSeal;
    TWeakObjectPtr<ARuinsMapCharacter> LastExplorer;
    TArray<TWeakObjectPtr<AExtractionZone>> ExitMarkers;
    float NextMarkerScan = 0.f;
    float LastHealthFraction = 1.f;
    float TrailingHealth = 1.f;
    float HoldDamageUntil = 0.f;
};