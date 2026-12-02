// 系统：游戏 / 职责：基础GameMode，定义玩家重启和死亡处理接口 / 信号：无 / 方法：PlayerCanRestart_Implementation, HandleDeath / 依赖：AGameModeBase
// 挂载场景：作为SurvivalGameMode和TeamMatchGameMode的基类
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "MatchGameMode.generated.h"

UCLASS(meta=(DisplayName="对局模式"))
class WANGYI_API AMatchGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
    AMatchGameMode();
    virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;

	virtual void HandleDeath(AController* DeadController, AController* AttackController);
};
