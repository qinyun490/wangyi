// 系统：关卡·战斗 / 职责：供奉台仪式（点亮、召唤首领、光效） / 信号：无 / 方法：见 ARuinsRitual 声明 / 依赖：AActor, UPointLightComponent, UStaticMesh
#pragma once
#include "GameFramework/Actor.h"
#include "Gameplay/Interactable.h"
#include "RuinsRitual.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;
class UStaticMesh;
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
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    UFUNCTION() void OnRep_BoltColor();
    UPROPERTY(ReplicatedUsing=OnRep_BoltColor) FLinearColor ReplicatedColor = FLinearColor::White;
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
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    UFUNCTION() void OnRep_Flash();
    UPROPERTY(ReplicatedUsing=OnRep_Flash) FLinearColor ReplicatedColor = FLinearColor::White;
    UPROPERTY(ReplicatedUsing=OnRep_Flash) float ReplicatedSize = 1.f;
    UPROPERTY(Replicated) bool bReplicatedIgnited = false;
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
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    void Configure(bool Dungeon, bool Lit);
    UFUNCTION() void OnRep_Configure();
    bool IsDungeon() const { return bDungeon; }
    FString Prompt() const;
    void Offer(class ARuinsMapCharacter* Player);
    bool OfferDropped(class ARuinsMapCharacter* Player, class ARaidGroundLoot* Ground);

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
    UPROPERTY(ReplicatedUsing=OnRep_Configure) bool bDungeon = false;
    UPROPERTY(ReplicatedUsing=OnRep_Configure) bool bLit = false;
};

