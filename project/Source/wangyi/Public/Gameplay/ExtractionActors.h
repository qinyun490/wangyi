// 系统：游戏 / 职责：搜打撤演员，撤离区判定、宝箱、金币、迷雾区域 / 信号：OnOpened, OnUnlocked, OnFogChanged / 方法：ContainsPlayer, Open, Collect, Tick / 依赖：AActor, UBoxComponent, ACombatCharacter, IInteractableInterface
// 挂载场景：关卡中放置撤离点、宝箱、金币、迷雾区
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/IInteractableInterface.h"
#include "ExtractionActors.generated.h"
class UBoxComponent;
class ACombatCharacter;

UCLASS()
class WANGYI_API AExtractionZone : public AActor
{
 GENERATED_BODY()
public:
 AExtractionZone();
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly) UBoxComponent* Bounds;
 bool ContainsPlayer(const AActor* Player) const;
};

UCLASS()
class WANGYI_API AExtractionChest : public AActor, public IInteractableInterface
{
 GENERATED_BODY()
public:
 AExtractionChest();
 virtual void BeginPlay() override;
 UPROPERTY(EditAnywhere,Category="Loot") FName LootPool;
 UPROPERTY(EditAnywhere,Category="Loot") FString PointID;
 UPROPERTY(EditAnywhere,Category="Loot") bool bPlaceGroundPoint=true;
 UPROPERTY(EditAnywhere,Category="Loot") FVector GroundOffset=FVector(140,0,45);
 UPROPERTY(VisibleAnywhere,Category="Loot") TObjectPtr<class UInventoryComponent> Loot;
 bool CanSearch(const AActor* Player)const;
 void SyncLoot();
 FString LootLabel()const;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") int32 GoldReward=20;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") FName ChainGroup;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") bool bLocked=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") bool bTriggersChain=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chest") FName RelicID;
 UPROPERTY(BlueprintReadOnly, Category="Chest") bool bOpened=false;
 UFUNCTION(BlueprintCallable, Category="Chest") bool Open(ACombatCharacter* Player);
 UFUNCTION(BlueprintImplementableEvent, Category="Chest") void OnOpened();
 UFUNCTION(BlueprintImplementableEvent, Category="Chest") void OnUnlocked();
 // IInteractableInterface
 virtual bool CanInteract_Implementation(AActor* Interactor) const override;
 virtual FText GetPrompt_Implementation() const override;
 virtual void Interact_Implementation(AActor* Interactor) override;
};

UCLASS()
class WANGYI_API AExtractionGold : public AActor, public IInteractableInterface
{
 GENERATED_BODY()
public:
 AExtractionGold();
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Loot") int32 Amount=10;
 UFUNCTION(BlueprintCallable, Category="Loot") bool Collect(ACombatCharacter* Player);
 // IInteractableInterface
 virtual bool CanInteract_Implementation(AActor* Interactor) const override;
 virtual FText GetPrompt_Implementation() const override;
 virtual void Interact_Implementation(AActor* Interactor) override;
private:
 bool bCollected=false;
};

UCLASS()
class WANGYI_API AExtractionFogZone : public AExtractionZone
{
 GENERATED_BODY()
public:
 AExtractionFogZone();
 virtual void Tick(float DeltaSeconds) override;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float ActivateAt=180.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float WarningSeconds=15.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float DamagePerSecond=3.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") TSubclassOf<AExtractionChest> TreasureClass;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Fog") float TreasureAt=240.f;
 UPROPERTY(BlueprintReadOnly, Category="Fog") bool bActive=false;
 UPROPERTY(BlueprintReadOnly, Category="Fog") bool bWarning=false;
 UFUNCTION(BlueprintImplementableEvent, Category="Fog") void OnFogChanged();
private:
 bool bTreasureSpawned=false;
};

