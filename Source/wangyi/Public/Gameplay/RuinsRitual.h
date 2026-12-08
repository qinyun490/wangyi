#pragma once
#include "GameFramework/Actor.h"
#include "Gameplay/Interactable.h"
#include "RuinsRitual.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UBoxComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class ACombatCharacter;

// 移动时检测沿途碰撞，法术弹命中首个阻挡面后消失。
UCLASS(meta=(DisplayName="遗迹法术弹"))
class WANGYI_API ARuinsSpellBolt : public AActor
{
    GENERATED_BODY()
public:
    ARuinsSpellBolt();
    void Launch(AActor* Caster, ACombatCharacter* Victim, FVector Direction, float InDamage, FLinearColor Tint);
    virtual void Tick(float Dt) override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Orb;
    UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
    TWeakObjectPtr<ACombatCharacter> Target;
    FVector Velocity;
    float Damage = 0;
    FLinearColor Color;
};

UCLASS(meta=(DisplayName="遗迹法术闪光"))
class WANGYI_API ARuinsMagicFlash : public AActor
{
    GENERATED_BODY()
public:
    ARuinsMagicFlash();
    void Ignite(FLinearColor Tint, float Size);
    virtual void Tick(float Dt) override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Ring;
    UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
    float Radius = 1;
    float Age = 0;
};

UCLASS(meta=(DisplayName="首领核心祭坛"))
class WANGYI_API ARuinsCoreAltar : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    ARuinsCoreAltar();
    void Configure(bool Dungeon, bool Lit);
    bool IsDungeon() const { return bDungeon; }
    FString Prompt() const;
    void Offer(class ARuinsMapCharacter* Player);
    bool OfferDropped(class ARuinsMapCharacter* Player, class ARaidGroundLoot* Ground);
    /** 视线交互查询体：祭坛模型不参与碰撞，只阻挡 Visibility 的查询体负责命中。 */
    UPROPERTY(VisibleAnywhere, Category="祭坛", meta=(DisplayName="交互碰撞")) TObjectPtr<UBoxComponent> InteractionBounds;

    // ==== IInteractable ====
    virtual bool CanInteract_Implementation(AActor* Interactor) override;
    virtual FString GetInteractionText_Implementation(AActor* Interactor) override;
    virtual void Interact_Implementation(AActor* Interactor) override;
    virtual float GetInteractionRadius_Implementation() override;
    virtual FVector GetInteractionLocation_Implementation() override;
private:
    void Activate(class ARuinsMapCharacter* Player);
    UPROPERTY() TObjectPtr<UStaticMeshComponent> OfferingStone;
    UPROPERTY() TObjectPtr<UStaticMesh> PedestalMeshes[2];
    UPROPERTY() TObjectPtr<UStaticMesh> CoreMeshes[2];
    UPROPERTY() TObjectPtr<UMaterialInterface> CrystalMaterial;
    UPROPERTY() TMap<FName,TObjectPtr<UMaterialInterface>> CoreSurfaceMaterials;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CrystalFinish;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> InlayFinish;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Crystal;
    UPROPERTY() TObjectPtr<UPointLightComponent> Glow;
    bool bDungeon = false;
    bool bLit = false;
};
