// 系统：角色 / 职责：观战角色，使用引擎默认飞行观战移动和输入绑定 / 信号：无 / 方法：无 / 依赖：ASpectatorPawn
// 挂载场景：观战模式
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SpectatorPawn.h"
#include "MatchSpectatorPawn.generated.h"

UCLASS(meta=(DisplayName="对局观战角色"))
class WANGYI_API AMatchSpectatorPawn : public ASpectatorPawn
{
    GENERATED_BODY()
};
