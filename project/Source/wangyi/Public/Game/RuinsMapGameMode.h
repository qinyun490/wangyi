// 系统：游戏 / 职责：秘境地图专用GameMode，继承SurvivalGameMode，覆盖Tick和重启逻辑 / 信号：无 / 方法：Tick, PlayerCanRestart_Implementation / 依赖：ASurvivalGameMode
// 挂载场景：秘境地图
#pragma once

#include "CoreMinimal.h"
#include "Game/SurvivalGameMode.h"
#include "RuinsMapGameMode.generated.h"

UCLASS()
class WANGYI_API ARuinsMapGameMode : public ASurvivalGameMode
{
    GENERATED_BODY()
public:
    ARuinsMapGameMode();
    virtual void Tick(float DeltaSeconds) override;
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
};
