// 系统：游戏 / 职责：搜打撤对局状态，可复制给所有客户端：倒计时、迷雾阶段、刷怪难度、存活状态 / 信号：无 / 方法：GetLifetimeReplicatedProps, BeginPlay / 依赖：AGameStateBase, ACombatCharacter
// 挂载场景：主地图，与ASurvivalGameMode配对
#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "GameFramework/GameStateBase.h"
#include "SurvivalGameState.generated.h"

class UInputMappingContext;

UCLASS(meta=(DisplayName="生存撤离状态"))
class WANGYI_API ASurvivalGameState : public AGameStateBase
{
	GENERATED_BODY()
	
public:

	
protected:
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
};
