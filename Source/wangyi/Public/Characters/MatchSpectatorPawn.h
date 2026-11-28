#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SpectatorPawn.h"
#include "MatchSpectatorPawn.generated.h"

// 使用引擎默认的飞行观战移动与输入。
UCLASS(meta=(DisplayName="对局观战角色"))
class WANGYI_API AMatchSpectatorPawn : public ASpectatorPawn
{
    GENERATED_BODY()
};