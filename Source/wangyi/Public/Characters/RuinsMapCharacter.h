#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GameplayEffectTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "Inventory/ItemTypes.h"
#include "Gameplay/RaidInventoryTypes.h"
#include "RuinsMapCharacter.generated.h"

class URuinsAttributes;
struct FOnAttributeChangeData;

class AWeapon_Base;
class UAIPerceptionStimuliSourceComponent;
class AController;

/**
 * AI 与玩家共有的角色基类:血量、受伤、死亡、武器、移动参数、感知刺激源。
 * AI 独有部分见 AEnemyCharacter。
 */
UCLASS(meta=(DisplayName="战斗角色"))
class WANGYI_API ACombatCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="感知刺激源", AllowPrivateAccess = "true"))
	UAIPerceptionStimuliSourceComponent* PerceptionSource;

public:

	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="主武器"))
	AWeapon_Base* PrimaryWeapon;

	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="副武器"))
	AWeapon_Base* SecondaryWeapon;

	UPROPERTY(EditAnywhere, Category="武器", ReplicatedUsing = OnRep_CurrentWeapon, meta=(DisplayName="当前武器"))
	AWeapon_Base* CurrentWeapon;
	
	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="携带武器"))
	TArray<AWeapon_Base*> Weapons;

	UPROPERTY(EditAnywhere, Category="武器", meta=(DisplayName="武器类"))
	TSubclassOf<AWeapon_Base> WeaponClass;

	UPROPERTY(EditAnywhere, Category="数值", ReplicatedUsing = OnRep_Health, meta=(DisplayName="当前生命值"))
	float Health = 100.0f;

	UPROPERTY(EditAnywhere, Category="数值", ReplicatedUsing=OnRep_Health, meta=(DisplayName="生命上限"))
	float MaxHealth = 100.0f;

 	UPROPERTY()
	AController* LastAttacker = nullptr;
	
	UPROPERTY()
	float RespawnDelay = 2.0f; 

public:
    ACombatCharacter();
    UAbilitySystemComponent* GetAbilitySystemComponent() const override { return AbilitySystem; }
    const URuinsAttributes* GetVitals() const { return Vitals; }
    void ChangeHealthCapacity(float MaxDelta, float HealthDelta);
protected:
    virtual void PostInitializeComponents() override;
private:
    UPROPERTY(VisibleAnywhere, Category="技能系统") TObjectPtr<UAbilitySystemComponent> AbilitySystem;
    UPROPERTY() TObjectPtr<URuinsAttributes> Vitals;
    bool bVitalsInitialized = false;
    void InitializeVitals();
    void OnLifeChanged(const FOnAttributeChangeData& Change);
    void OnMaxLifeChanged(const FOnAttributeChangeData& Change);

protected:
	virtual void BeginPlay() override;
    virtual void FinishDeath();

public:
	virtual void Tick(float DeltaTime) override;
	
	virtual void Died();

	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;
	
	virtual void RefreshHUD();
	
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps ) const override;
	
	UFUNCTION()
	void OnRep_Health();
	
	UFUNCTION()
	void OnRep_CurrentWeapon();
};

// 玩家角色：第三人称相机 + Enhanced Input 操作定义 + 背包组件
// 战斗/交互的具体玩法用蓝图事件钩子接入，这里只定义操作与状态。



class USpringArmComponent;
class UCameraComponent;
class UInventoryComponent;
class UInteractionComponent;
class URuinsEncumbranceComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS(meta=(DisplayName="探索角色"))
class WANGYI_API AMyCharacter : public ACombatCharacter
{
	GENERATED_BODY()

public:
	AMyCharacter();

	// ==== 相机 ====
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="相机", meta=(DisplayName="镜头摇臂"))
	USpringArmComponent* CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="相机", meta=(DisplayName="跟随相机"))
	UCameraComponent* FollowCamera;

	// ==== 背包 ====
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="背包", meta=(DisplayName="背包组件"))
	UInventoryComponent* InventoryComponent;

	/** 负重与 GAS 效果管理；服务器权威，客户端读取复制属性。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="负重", meta=(DisplayName="负重组件"))
	URuinsEncumbranceComponent* Encumbrance;

	bool IsSprinting() const { return bWantsToSprint; }
	void SetSprinting(bool bSprint);
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(BlueprintReadOnly, Category="背包", meta=(DisplayName="背包已打开"))
	bool bInventoryOpen = false;

	// ==== 移动参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="移动", meta=(DisplayName="行走速度"))
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="移动", meta=(DisplayName="冲刺速度"))
	float SprintSpeed = 950.f;

	// ==== Enhanced Input 资产（在角色蓝图/编辑器里赋值） ====
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="移动输入"))
	UInputAction* MoveAction = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="视角输入"))
	UInputAction* LookAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="跳跃输入"))
	UInputAction* JumpAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="冲刺输入"))
	UInputAction* SprintAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="开火输入"))
	UInputAction* FireAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="瞄准输入"))
	UInputAction* AimAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="换弹输入"))
	UInputAction* ReloadAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="交互输入"))
	UInputAction* InteractAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="背包开关输入"))
	UInputAction* ToggleInventoryAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="输入", meta=(DisplayName="背包输入映射"))
	UInputMappingContext* InventoryMappingContext = nullptr;

protected:
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 输入回调
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartSprint();
	void StopSprint();
	void FirePressed();
	void FireReleased();
	void AimPressed();
	void AimReleased();
	void ReloadPressed();
	void InteractPressed();
	void ToggleInventoryPressed();

	/** 设置冲刺意图；本地立即生效，非服务器时发给服务器，CMC 两侧取同一状态。 */
	UFUNCTION(Server, Reliable)
	void ServerSetSprinting(bool bSprint);
	UFUNCTION()
	void OnRep_Sprinting();

	UPROPERTY(ReplicatedUsing=OnRep_Sprinting)
	bool bWantsToSprint = false;

	// ==== 蓝图事件钩子：具体玩法后续在蓝图接 ====
	UFUNCTION(BlueprintImplementableEvent, Category="战斗", meta=(DisplayName="开火时"))
	void OnFire();

	UFUNCTION(BlueprintImplementableEvent, Category="战斗", meta=(DisplayName="开始瞄准时"))
	void OnAimStart();

	UFUNCTION(BlueprintImplementableEvent, Category="战斗", meta=(DisplayName="结束瞄准时"))
	void OnAimEnd();

	UFUNCTION(BlueprintImplementableEvent, Category="战斗", meta=(DisplayName="换弹时"))
	void OnReload();

	UFUNCTION(BlueprintImplementableEvent, Category="交互", meta=(DisplayName="交互时"))
	void OnInteract();

	UFUNCTION(BlueprintImplementableEvent, Category="背包", meta=(DisplayName="打开背包时"))
	void OnInventoryOpened();

	UFUNCTION(BlueprintImplementableEvent, Category="背包", meta=(DisplayName="关闭背包时"))
	void OnInventoryClosed();
};

struct FInventoryItem;

class UStaticMeshComponent;
class UTexture2D;
class ULocalPlayer;

// 遗迹地图使用的角色，内置移动、交互和背包操作。
UCLASS(meta=(DisplayName="遗迹探索角色"))
class WANGYI_API ARuinsMapCharacter : public AMyCharacter
{
    GENERATED_BODY()

public:
    ARuinsMapCharacter();
    float GetStaminaFraction() const;
    bool ShowsRangedReticle() const;
    void SetNetworkRaidStatus(float Seconds, float Extraction, bool bExitAvailable, uint8 Outcome);
    UFUNCTION(Server, Reliable) void ServerTransferItem(FRaidItemTransferRequest Request);
    UFUNCTION(Server, Reliable) void ServerDropRaidItem(FRaidDropRequest Request);
    UFUNCTION(Server, Reliable) void ServerCloseRaidContainer(AExtractionChest* Chest);
    UFUNCTION(Server, Reliable) void ServerSetRaidInventoryOpen(bool bOpen);
    UFUNCTION(Client, Reliable) void ClientRaidTransferResult(FRaidItemTransferResult Result);
    UFUNCTION(Client, Reliable) void ClientRaidDropResult(FRaidDropResult Result);
    UFUNCTION(Client, Reliable) void ClientCloseRaidContainer(AExtractionChest* Chest);
    bool HasNetworkRaidStatus() const { return NetworkRaidOutcome != 0; }
    uint8 GetNetworkRaidOutcome() const { return NetworkRaidOutcome; }
    int32 GetNetworkRaidPlayerCount() const { return NetworkRaidPlayerCount; }
    void SetNetworkRaidPlayerCount(int32 Count) { if (HasAuthority()) NetworkRaidPlayerCount = FMath::Clamp(Count, 1, 3); }
    float GetNetworkRaidSeconds() const { return NetworkRaidSeconds; }
    float GetNetworkExtraction() const { return NetworkExtraction; }
    bool IsNetworkExitAvailable() const { return bNetworkExitAvailable; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    float GetHitFeedback(float& OutDamage) const;
    static constexpr float HitFeedbackDuration = .42f;
    UFUNCTION(BlueprintCallable, Category="背包", meta=(DisplayName="使用背包中的物品")) bool UseInventoryStack(int32 UID);
    UFUNCTION(BlueprintCallable,Category="背包", meta=(DisplayName="切换背包")) void ToggleStorage();
    UFUNCTION(BlueprintCallable,Category="背包", meta=(DisplayName="关闭背包")) void CloseStorage();
    UFUNCTION(BlueprintCallable,Category="地图|测绘",meta=(DisplayName="开关遗迹地图")) void ToggleTacticalMap();
    UFUNCTION(BlueprintPure,Category="地图|测绘",meta=(DisplayName="大地图是否已打开")) bool IsTacticalMapOpen() const { return TacticalMapPanel.IsValid(); }
    UFUNCTION(BlueprintPure,Category="地图|测绘",meta=(DisplayName="小地图是否可见")) bool IsMinimapVisible() const;
    UFUNCTION(BlueprintPure,Category="地图|测绘",meta=(DisplayName="当前位于地下图层")) bool IsOnUndergroundMap() const;
    TWeakObjectPtr<class AExtractionChest> SearchedChest;
    bool CanUseLoot(class UInventoryComponent* Container)const;
    bool DropAtFeet(UInventoryComponent* From,int32 UID);
    void PickupGround(class ARaidGroundLoot* Ground);
    /** 客户端填写 RequestId/版本后提交统一转移请求。 */
    void RequestRaidTransfer(const FRaidContainerRef& From, const FRaidContainerRef& To,
        int32 UID, bool bRotated, FIntPoint Cell, int32 Slot);
    void RequestRaidDrop(const FRaidContainerRef& From, int32 UID);
    /** 把本地组件映射成服务器可验证的容器标识；非法容器返回 None。 */
    FRaidContainerRef MakeRaidContainerRef(UInventoryComponent* Container) const;
    bool CanPerformAuthorityAction() const;
    float SearchBonus=0, HealBonus=0, CarryBonus=0;
    TMap<FName,int32> RaidKills;
    void ApplyTraining(const TArray<FName>& Marks);
    bool ChargeGear(int32 Amount);
    void GearSkill();
    void ArmorSkill();
    UFUNCTION(Server,Reliable) void ServerGearSkill(bool Armor);
    bool ExecuteGearSkill(bool Armor, bool bBeamRelease = false);
    float GearReady=0, ArmorReady=0;
    bool CanContinueItemUse() const;
    void CloseRaidContainerAuthority(AExtractionChest* Chest = nullptr);
    void SetRaidInventoryOpenAuthority(bool bOpen);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="地图|操作", meta=(DisplayName="鼠标灵敏度")) float MouseSensitivity = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="地图|交互", meta=(DisplayName="交互提示")) FString InteractionPrompt;
    UPROPERTY(BlueprintReadOnly, Category="地图|交互", meta=(DisplayName="提示信息")) FString Notice;

    UFUNCTION(BlueprintCallable, Category="地图|钥匙", meta=(DisplayName="授予钥匙")) void GrantKey(UPARAM(DisplayName="钥匙标识") FName KeyId);
    UFUNCTION(BlueprintPure, Category="地图|钥匙", meta=(DisplayName="持有钥匙")) bool HasKey(UPARAM(DisplayName="钥匙标识") FName KeyId) const;
    UFUNCTION(BlueprintPure, Category="地图|钥匙", meta=(DisplayName="获取钥匙数量")) int32 GetKeyCount() const { return Keys.Num(); }
    UFUNCTION(BlueprintCallable, Category="地图|交互", meta=(DisplayName="显示提示")) void ShowNotice(UPARAM(DisplayName="提示文字") const FString& Text);

    /** 交互结果提示：服务器调用时走 Client RPC，本地权威直接显示。 */
    void NotifyRaidInteraction(const FString& Text);
    /** 服务器批准的容器搜索：把“打开搜刮界面”和容器内容定向发给所属客户端。 */
    UFUNCTION(Client, Reliable) void ClientOpenRaidContainer(class AExtractionChest* Chest,
        const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version, int32 AccessToken);
    /** 本地/监听服直接应用容器快照；远程客户端由 ClientOpenRaidContainer 调用。 */
    void ApplyRaidContainerSnapshot(class AExtractionChest* Chest,
        const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version, int32 AccessToken);

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="地图|交互", meta=(DisplayName="交互组件"))
    TObjectPtr<UInteractionComponent> Interaction;

protected:
    virtual void PostInitializeComponents() override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void UnPossessed() override;

private:
    UPROPERTY(EditDefaultsOnly, Category="地图|测绘", meta=(DisplayName="地表底图")) TObjectPtr<UTexture2D> SurfaceChart;
    UPROPERTY(EditDefaultsOnly, Category="地图|测绘", meta=(DisplayName="地下底图")) TObjectPtr<UTexture2D> DungeonChart;
    TSharedPtr<SWidget> MinimapPanel;
    TSharedPtr<SWidget> TacticalMapPanel;
    TWeakObjectPtr<ULocalPlayer> ChartOwner;
    TWeakObjectPtr<APlayerController> ChartController;
    bool bCursorBeforeMap = false;
    TOptional<bool> LastMapUnderground;
    void AttachMinimap();
    void CloseTacticalMap();
    void RemoveMapWidgets();
    UPROPERTY() TSet<FName> Keys;
    float NoticeRemaining = 0.f;
    TSharedPtr<SWidget> StoragePanel;
    TWeakObjectPtr<APlayerController> StorageController;
    TArray<TWeakObjectPtr<AActor>> HiddenForStorage;
    bool CanControl() const;
    bool CanExplore() const;
    bool ResolveRaidContainer(const FRaidContainerRef& Ref, UInventoryComponent*& OutInventory,
        int32& OutVersion, AExtractionChest*& OutChest, ARaidGroundLoot*& OutGround, FString& OutError) const;
    FRaidItemTransferResult BuildTransferResult(const FRaidItemTransferRequest& Request, bool bSuccess,
        const FString& Reason, UInventoryComponent* FromInventory, UInventoryComponent* ToInventory,
        int32 FromVersion, int32 ToVersion, AExtractionChest* Chest, ARaidGroundLoot* Ground) const;
    void SendTransferResult(const FRaidItemTransferResult& Result);
    void SendDropResult(const FRaidDropResult& Result);
    void CloseStorageLocal(bool bNotifyServer);
    void MouseYaw(float Value);
    void MousePitch(float Value);
    void MapJump();
    void MapStopJump();
    void MapInteract();

    friend class URuinsUseItemAbility;
    friend class FRuinsMuzzleTest;
    UPROPERTY() TObjectPtr<class UExplorerLocomotion> Locomotion;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HandWeapon;
    UPROPERTY() TObjectPtr<class UAnimSequence> SwordSlash;
    UPROPERTY() TObjectPtr<class UAnimSequence> CrossbowShot;
    UPROPERTY() TObjectPtr<class UStaticMesh> SwordModel;
    UPROPERTY() TObjectPtr<class UStaticMesh> CrossbowModel;
    FName HeldItem;
    UFUNCTION() void RefreshHandWeapon();
    FName EquippedAttackItem() const;
    FVector WeaponMuzzle(bool bBow) const;
    bool TraceWeaponShot(bool bBow, float Range, FVector& Start, FVector& End, FHitResult& Hit) const;
    UFUNCTION(NetMulticast, Unreliable)
    void MulticastCasterShot(FVector_NetQuantize10 Start, FVector_NetQuantize10 End, FLinearColor Tint, bool bPower, bool bHit);
    void ReleaseAttack(FName Item);
    void ApplyWeaponDamage(AActor* Target, float Damage);
    float HitFeedbackUntil = 0.f;
    float LastHitDamage = 0.f;
    void SetWeaponGrip();
    void SweepMeleeWindow(float From, float To);
    TSet<TWeakObjectPtr<AActor>> SwingHits;
    UPROPERTY() TObjectPtr<class UStaticMesh> HammerModel;
    bool bPowerHit=false;
    bool bTrained=false;
    float ShotReady=0.f;
    FGameplayAbilitySpecHandle UseAbility;
    int32 RequestedStackUID = INDEX_NONE;
    struct FEquippedEffect
    {
        FName ItemID;
        FActiveGameplayEffectHandle Handle;
    };
    TMap<int32, FEquippedEffect> EquippedEffects;
    UFUNCTION() void RefreshArmorEffects();
    void UseFirstStack(FName ID);
    bool CanUseStack(int32 UID, FInventoryItem& Stack) const;
    void CancelItemUse();
    void Bandage(); void FirstAid(); void Tonic();

    void MapFire();
    void StartAuthorityAttack();
    bool CanResolveAttack() const;
    UFUNCTION(Server, Reliable) void ServerRequestAttack();
    UFUNCTION(Server, Reliable) void ServerUseRaidItem(int32 UID);
    virtual void Died() override;
    UFUNCTION(Client, Reliable) void ClientRaidInteractionNotice(const FString& NoticeText);
    UFUNCTION(NetMulticast, Unreliable) void MulticastAttackMotion(bool bBow, float Rate);
    UFUNCTION(Client, Unreliable) void ClientHitFeedback(float Damage);
    UFUNCTION() void OnRep_VisibleWeapon();
    UFUNCTION(BlueprintPure, Category="背包", meta=(DisplayName="服务端背包版本")) int32 GetRaidInventoryVersion() const { return RaidInventoryVersion; }
    UPROPERTY() int32 RaidInventoryVersion = 0;
    UPROPERTY(ReplicatedUsing=OnRep_RaidSnapshot) FRaidInventorySnapshot RaidSnapshot;
    UFUNCTION() void OnRep_RaidSnapshot();
    /** 遗迹内服务端权威保险箱（3×3）。 */
    UPROPERTY() TObjectPtr<UInventoryComponent> RaidSafe;
    UPROPERTY(ReplicatedUsing=OnRep_RaidSafeSnapshot) FRaidInventorySnapshot RaidSafeSnapshot;
    UFUNCTION() void OnRep_RaidSafeSnapshot();
    int32 RaidSafeVersion = 0;
public:
    void InitializeRaidSafe(const TArray<FInventoryItem>& Items, UDataTable* Table);
    void RefreshRaidSafeSnapshot();
    UInventoryComponent* GetRaidSafe() const { return RaidSafe; }
private:
    bool bServerRaidInventoryOpen = false;
    int32 NextTransferRequestId = 1;
    int32 NextDropRequestId = 1;
    int32 ClientRaidInventoryVersion = 0;
    int32 LastAppliedTransferRequestId = 0;
    int32 LastAppliedDropRequestId = 0;
    UPROPERTY() FRaidRequestCache RequestCache;
    /** 服务端分配的请求会话；SetNetworkRaidStatus 不再清空缓存。 */
    UPROPERTY(ReplicatedUsing=OnRep_RequestSession) int32 RaidRequestSessionId = 0;
    UFUNCTION() void OnRep_RequestSession();
public:
    void BeginRaidRequestSession(int32 SessionId);
    int32 GetRaidRequestSessionId() const { return RaidRequestSessionId; }
    bool HasCachedTransferResult(int32 RequestId) const
    {
        FRaidItemTransferResult Ignored;
        return RequestCache.FindTransfer(RequestId, Ignored);
    }
private:
    UPROPERTY() TArray<FInventoryItem> RaidItems;
    UPROPERTY(ReplicatedUsing=OnRep_VisibleWeapon) FName VisibleWeapon;
    /** 防止迟到的容器刷新重新打开刚关闭的 UI。 */
    TWeakObjectPtr<class AExtractionChest> LastClosedChest;
    int32 LastClosedChestToken = 0;
    int32 CurrentChestAccessToken = 0;
    UPROPERTY(Replicated) int32 NetworkRaidPlayerCount = 1;
    UPROPERTY(Replicated) uint8 NetworkRaidOutcome = 0;
    UPROPERTY(Replicated) float NetworkRaidSeconds = 0.f;
    UPROPERTY(Replicated) float NetworkExtraction = 0.f;
    UPROPERTY(Replicated) bool bNetworkExitAvailable = false;
    void ApplyHeldWeapon(FName Weapon);
    void MapStopFire();
    void MapReload();
    void BuySpeed();
    void BuyHealth();
    void RefreshInteraction();
};
