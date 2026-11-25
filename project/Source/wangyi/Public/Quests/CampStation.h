// 系统：营地 / 职责：营地设施点——公告板/合成台/商店/仓库/出发口，供玩家走近交互 / 信号：无 / 方法：DisplayName / 依赖：AStaticMeshActor
// 挂载场景：营地地图里每个设施摆一个
#pragma once
#include "Engine/StaticMeshActor.h"
#include "CampStation.generated.h"

UENUM(BlueprintType)
enum class ECampStationType : uint8 { Board, Craft, Shop, Storage, Departure };

UCLASS()
class WANGYI_API ACampStation : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Camp") ECampStationType StationType = ECampStationType::Board;
    FString DisplayName() const;
};

