#pragma once
#include "Engine/StaticMeshActor.h"
#include "Gameplay/Interactable.h"
#include "CampStation.generated.h"

class UBoxComponent;

UENUM(BlueprintType, meta=(DisplayName="营地设施类型"))
enum class ECampStationType : uint8 { Board UMETA(DisplayName="委托板"), Craft UMETA(DisplayName="合成台"), Shop UMETA(DisplayName="商店"), Storage UMETA(DisplayName="仓库"), Departure UMETA(DisplayName="出发入口") };

/**
 * 营地交互设施。
 *
 * 通过 IInteractable 统一接入玩家交互组件：玩家角色只面对"可交互对象"，
 * 不再 Cast 到 ACampStation 或按枚举分发。设施本身只负责把权威业务转交给
 * AQuestHubMode，仓库、交易和存档算法仍留在原有业务类中。
 */
UCLASS(meta=(DisplayName="营地交互设施"))
class WANGYI_API ACampStation : public AStaticMeshActor, public IInteractable
{
    GENERATED_BODY()
public:
    ACampStation();
    UPROPERTY(EditAnywhere, Category="营地", meta=(DisplayName="设施类型")) ECampStationType StationType = ECampStationType::Board;
    /** 视线交互查询体：不同设施模型的碰撞覆盖不一致，用它保证准星能稳定命中。 */
    UPROPERTY(VisibleAnywhere, Category="营地", meta=(DisplayName="交互碰撞")) TObjectPtr<UBoxComponent> InteractionBounds;
    FString DisplayName() const;

    // ==== IInteractable ====
    virtual bool CanInteract_Implementation(AActor* Interactor) override;
    virtual FString GetInteractionText_Implementation(AActor* Interactor) override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual float GetInteractionRadius_Implementation() override;
    virtual FVector GetInteractionLocation_Implementation() override;
};
