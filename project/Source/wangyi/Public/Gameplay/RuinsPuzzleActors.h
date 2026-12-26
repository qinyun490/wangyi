// 系统：关卡解密 / 职责：地图中心密码箱（交互→密码面板；解锁后复用 AExtractionChest 搜刮；锁死/已开提示）与密码纸条（拾取揭示一位线索） / 信号：无 / 方法：EnsureVault, OpenVault, CanInteract, GetInteractionText, Interact, GetInteractionRadius, GetInteractionLocation / 依赖：AActor, IInteractable, UStaticMeshComponent, AExtractionChest, URuinsPuzzleSubsystem
// 挂载场景：L_Ruins_v009 raid 运行时由 URuinsPuzzleSubsystem 生成，不在任何关卡里预摆
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Gameplay/Interactable.h"
#include "Gameplay/RuinsReward.h"
#include "RuinsPuzzleActors.generated.h"

class UStaticMeshComponent;
class AExtractionChest;
class ARuinsMapCharacter;
class URuinsPuzzleSubsystem;

/** 地图中心的密码箱：未解锁时交互打开输入面板；解锁后由内部奖励容器接管搜刮面板。 */
UCLASS(meta=(DisplayName="密码箱（关卡解密）"))
class WANGYI_API ARuinsCryptexChest : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    ARuinsCryptexChest();

    /** 固定奖励清单与容器格子（按顺序装入，大件在前；奖励由 AExtractionChest::OpenWithReward 装入）。 */
    static constexpr int32 RewardWidth = 6;
    static constexpr int32 RewardHeight = 7;
    static const TArray<FRuinsRewardStack>& GetRewardStacks();

    /** 交互距离（3D，含角色身高）：留在内部容器 CanSearch 的 220 cm 以内。 */
    static constexpr float InteractRange = 190.f;

    UPROPERTY(VisibleAnywhere, Category="密码箱", meta=(DisplayName="箱体模型")) TObjectPtr<UStaticMeshComponent> BodyMesh;
    UPROPERTY(VisibleAnywhere, Category="密码箱", meta=(DisplayName="箱盖模型")) TObjectPtr<UStaticMeshComponent> LidMesh;
    /** 解锁后接管搜刮/存储/观察者/转移的奖励容器（运行时生成，复用 AExtractionChest）。 */
    UPROPERTY(Transient) TObjectPtr<AExtractionChest> Vault;

    /** 生成内部奖励容器（幂等）。 */
    void EnsureVault();
    /** 密码已正确后打开奖励：装入固定奖励并让内部容器按既有搜刮流程打开面板。 */
    bool OpenVault(ARuinsMapCharacter* Player);

    virtual void BeginPlay() override;

    // ==== IInteractable（ARuinsMapCharacter 的 UInteractionComponent 实际使用的接口） ====
    virtual bool CanInteract_Implementation(AActor* Interactor) override;
    virtual FString GetInteractionText_Implementation(AActor* Interactor) override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual float GetInteractionRadius_Implementation() override;
    virtual FVector GetInteractionLocation_Implementation() override;
private:
    URuinsPuzzleSubsystem* GetPuzzle() const;
};

/** 密码纸条：交互拾取后由子系统记录“第 X 位 = Y”，随后消失；只由子系统在运行时生成。 */
UCLASS(meta=(DisplayName="密码纸条"))
class WANGYI_API ARuinsPasswordNote : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    ARuinsPasswordNote();

    UPROPERTY(VisibleAnywhere, Category="密码纸条", meta=(DisplayName="纸条模型")) TObjectPtr<UStaticMeshComponent> Mesh;
    /** 指向 URuinsPuzzleSubsystem::Notes 的下标，由子系统生成时写入。 */
    UPROPERTY(VisibleAnywhere, Category="密码纸条", meta=(DisplayName="纸条序号")) int32 NoteIndex = INDEX_NONE;

    static constexpr float InteractRange = 250.f;

    virtual bool CanInteract_Implementation(AActor* Interactor) override;
    virtual FString GetInteractionText_Implementation(AActor* Interactor) override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual float GetInteractionRadius_Implementation() override;
    virtual FVector GetInteractionLocation_Implementation() override;
};
