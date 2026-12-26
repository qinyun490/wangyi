// 系统：游戏 / 职责：搜打撤演员，撤离区判定、宝箱、金币、迷雾区域 / 信号：OnOpened, OnUnlocked, OnFogChanged / 方法：ContainsPlayer, Open, Collect, Tick / 依赖：AActor, UBoxComponent, ACombatCharacter, IInteractableInterface
// 挂载场景：关卡中放置撤离点、宝箱、金币、迷雾区
#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interaction/IInteractableInterface.h"
#include "Gameplay/RuinsReward.h"
#include "ExtractionActors.generated.h"
class UBoxComponent;
class ACombatCharacter;
class ARuinsMapCharacter;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

UCLASS(meta=(DisplayName="撤离区域"))
class WANGYI_API AExtractionZone : public AActor
{
 GENERATED_BODY()
public:
 AExtractionZone();
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="撤离区域", meta=(DisplayName="区域范围")) UBoxComponent* Bounds;
 bool ContainsPlayer(const AActor* Player) const;
};

UCLASS(meta=(DisplayName="搜刮容器"))
class WANGYI_API AExtractionChest : public AActor, public IInteractableInterface
{
 GENERATED_BODY()
public:
 AExtractionChest();
 // 旧地图里有与家具合并的宝箱，未指定独立模型时继续使用原场景外观。
 UPROPERTY(VisibleAnywhere, Category="搜刮", meta=(DisplayName="容器主体")) TObjectPtr<UStaticMeshComponent> BodyMesh;
 UPROPERTY(VisibleAnywhere, Category="搜刮", meta=(DisplayName="活动盖板或柜门")) TObjectPtr<UStaticMeshComponent> LidMesh;
 UPROPERTY(EditAnywhere, Category="搜刮", meta=(DisplayName="开启转轴（局部坐标）")) FVector OpenPivot=FVector::ZeroVector;
 UPROPERTY(EditAnywhere, Category="搜刮", meta=(DisplayName="开启角度")) FRotator OpenRotation=FRotator::ZeroRotator;
 UPROPERTY(EditAnywhere, Category="搜刮", meta=(DisplayName="开启位移")) FVector OpenOffset=FVector::ZeroVector;
 virtual void BeginPlay() override;
 virtual void Tick(float DeltaSeconds) override;
 virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
 virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
 UPROPERTY(EditAnywhere,Category="搜刮", meta=(DisplayName="物品池标识")) FName LootPool;
 UPROPERTY(EditAnywhere,Category="搜刮", meta=(DisplayName="刷新点标识")) FString PointID;
 UPROPERTY(EditAnywhere,Category="搜刮", meta=(DisplayName="生成地面拾取点")) bool bPlaceGroundPoint=true;
 UPROPERTY(EditAnywhere,Category="搜刮", meta=(DisplayName="地面拾取点偏移")) FVector GroundOffset=FVector(140,0,45);
 UPROPERTY(VisibleAnywhere,Category="搜刮", meta=(DisplayName="容器物品")) TObjectPtr<class UInventoryComponent> Loot;
 bool CanSearch(const AActor* Player)const;
 void SyncLoot();
 bool UnlockLinkedChests();
 FString LootLabel()const;
 /** 容器内容版本；观察者请求用它拒绝过期转移。 */
 UPROPERTY(Replicated, BlueprintReadOnly, Category="容器", meta=(DisplayName="容器版本")) int32 LootVersion=0;
 /** 客户端最近一次收到的完整快照版本；请求使用它而不是可能先到的复制属性。 */
 int32 SnapshotVersion=0;
 bool AddObserver(ARuinsMapCharacter* Player);
 void RemoveObserver(ARuinsMapCharacter* Player);
 bool IsObserver(const ARuinsMapCharacter* Player) const;
 void NotifyObservers();
 int32 GetAccessGeneration() const { return AccessGeneration; }
private:
 UFUNCTION() void OnRep_Opened();
 void ApplyOpening(float Alpha);
 float OpeningTime=0.f;
 float OpeningDuration=.55f;
 TSet<TWeakObjectPtr<ARuinsMapCharacter>> Searching;
 void FinishSearch(ARuinsMapCharacter* Player);
 TSet<TWeakObjectPtr<ARuinsMapCharacter>> Observers;
 /** 容器打开/关闭的访问代数；客户端用它拒绝关闭后迟到的旧打开消息。 */
 int32 AccessGeneration = 0;
public:
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="容器", meta=(DisplayName="金币奖励")) int32 GoldReward=20;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="容器", meta=(DisplayName="联动组标识")) FName ChainGroup;
 UPROPERTY(Replicated, EditAnywhere, BlueprintReadWrite, Category="容器", meta=(DisplayName="已上锁")) bool bLocked=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="容器", meta=(DisplayName="触发联动解锁")) bool bTriggersChain=false;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="容器", meta=(DisplayName="遗物标识")) FName RelicID;
 UPROPERTY(ReplicatedUsing=OnRep_Opened, BlueprintReadOnly, Category="容器", meta=(DisplayName="已开启")) bool bOpened=false;
 UFUNCTION(BlueprintCallable, Category="容器", meta=(DisplayName="开启容器")) bool Open(UPARAM(DisplayName="玩家") ACombatCharacter* Player);
 /** 固定奖励容器（密码箱等）：不掷物品池，按清单顺序装入奖励后沿用同一套观察/搜刮/转移流程。 */
 bool OpenWithReward(ACombatCharacter* Player, const TArray<FRuinsRewardStack>& Rewards, int32 Width, int32 Height);
 UFUNCTION(BlueprintImplementableEvent, Category="容器", meta=(DisplayName="容器开启时")) void OnOpened();
 UFUNCTION(BlueprintImplementableEvent, Category="容器", meta=(DisplayName="容器解锁时")) void OnUnlocked();
 // IInteractableInterface
 virtual bool CanInteract_Implementation(AActor* Interactor) const override;
 virtual FText GetPrompt_Implementation() const override;
 virtual void Interact_Implementation(AActor* Interactor) override;
};

UCLASS(meta=(DisplayName="可拾取金币"))
class WANGYI_API AExtractionGold : public AActor, public IInteractableInterface
{
 GENERATED_BODY()
public:
 AExtractionGold();
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="搜刮", meta=(DisplayName="数量")) int32 Amount=10;
 UFUNCTION(BlueprintCallable, Category="搜刮", meta=(DisplayName="拾取")) bool Collect(UPARAM(DisplayName="玩家") ACombatCharacter* Player);
 // IInteractableInterface
 virtual bool CanInteract_Implementation(AActor* Interactor) const override;
 virtual FText GetPrompt_Implementation() const override;
 virtual void Interact_Implementation(AActor* Interactor) override;
private:
 bool bCollected=false;
};

UCLASS(meta=(DisplayName="毒雾区域"))
class WANGYI_API AExtractionFogZone : public AExtractionZone
{
 GENERATED_BODY()
public:
 AExtractionFogZone();
 virtual void Tick(float DeltaSeconds) override;
 virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾", meta=(DisplayName="启动时间")) float ActivateAt=180.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾", meta=(DisplayName="预警时长（秒）")) float WarningSeconds=15.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾", meta=(DisplayName="每秒伤害")) float DamagePerSecond=3.f;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾", meta=(DisplayName="宝物类")) TSubclassOf<AExtractionChest> TreasureClass;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾", meta=(DisplayName="宝物出现时间")) float TreasureAt=240.f;
 UPROPERTY(ReplicatedUsing=OnRep_FogState, BlueprintReadOnly, Category="毒雾", meta=(DisplayName="已激活")) bool bActive=false;
 UPROPERTY(ReplicatedUsing=OnRep_FogState, BlueprintReadOnly, Category="毒雾", meta=(DisplayName="正在预警")) bool bWarning=false;
 /** 服务端对局时间；客户端用它显示真实倒计时，不用本地时间伪造。 */
 UPROPERTY(Replicated, BlueprintReadOnly, Category="毒雾", meta=(DisplayName="对局已进行时间")) float FogElapsed=0.f;
 // 视觉：自动跟随区域范围尺寸的半透明体积盒（无碰撞、不投影、不影响导航）
 UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="毒雾|视觉", meta=(DisplayName="雾体积")) UStaticMeshComponent* FogVolume;
 UPROPERTY(BlueprintReadOnly, Category="毒雾|视觉", meta=(DisplayName="雾材质实例")) UMaterialInstanceDynamic* FogMID;
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾|视觉", meta=(DisplayName="预警颜色")) FLinearColor WarningColor = FLinearColor(1.0f, 0.55f, 0.05f, 0.35f);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾|视觉", meta=(DisplayName="激活颜色")) FLinearColor ActiveColor = FLinearColor(0.35f, 0.0f, 0.50f, 0.55f);
 UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="毒雾|视觉", meta=(DisplayName="编辑器预览颜色")) FLinearColor EditorPreviewColor = FLinearColor(0.20f, 0.55f, 1.0f, 0.25f);
 UFUNCTION(BlueprintImplementableEvent, Category="毒雾", meta=(DisplayName="毒雾状态变化时")) void OnFogChanged();
 UFUNCTION(BlueprintCallable, Category="毒雾|视觉", meta=(DisplayName="刷新雾体积表现")) void UpdateFogVisual();
protected:
 virtual void BeginPlay() override;
 virtual void OnConstruction(const FTransform& Transform) override;
private:
 void EnsureFogMID();
 UFUNCTION() void OnRep_FogState();
 bool bTreasureSpawned=false;
};
