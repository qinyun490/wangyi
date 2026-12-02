// 系统：营地 / 职责：营地设施点——公告板/合成台/商店/仓库/出发口，供玩家走近交互 / 信号：无 / 方法：DisplayName / 依赖：AStaticMeshActor
// 挂载场景：营地地图里每个设施摆一个
#pragma once
#include "Engine/StaticMeshActor.h"
#include "CampStation.generated.h"

UENUM(BlueprintType, meta=(DisplayName="营地设施类型"))
enum class ECampStationType : uint8 { Board UMETA(DisplayName="委托板"), Craft UMETA(DisplayName="合成台"), Shop UMETA(DisplayName="商店"), Storage UMETA(DisplayName="仓库"), Departure UMETA(DisplayName="出发入口") };

UCLASS(meta=(DisplayName="营地交互设施"))
class WANGYI_API ACampStation : public AStaticMeshActor
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="营地", meta=(DisplayName="设施类型")) ECampStationType StationType = ECampStationType::Board;
    FString DisplayName() const;
};