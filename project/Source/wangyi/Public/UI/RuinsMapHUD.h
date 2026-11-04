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
