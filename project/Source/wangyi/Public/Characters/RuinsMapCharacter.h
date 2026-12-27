// 系统：角色 / 职责：秘境地图探索角色，自包含控制（含按住右键瞄准），无需外部输入资产 / 信号：无 / 方法：GrantKey, HasKey, GetKeyCount, ShowNotice, SetupPlayerInputComponent, BuySpeed, BuyHealth, 以及私有输入回调 / 依赖：AMyCharacter, UStaticMeshComponent
// 挂载场景：秘境地图探索模式
#pragma once

#include "CoreMinimal.h"
#include "MyCharacter.h"
#include "GameplayEffectTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "Inventory/ItemTypes.h"
#include "Gameplay/RaidInventoryTypes.h"
#include "RuinsMapCharacter.generated.h"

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


struct FInventoryItem;

class UStaticMeshComponent;
class UTexture2D;
class ULocalPlayer;
class ARuinsCryptexChest;

UCLASS(meta=(DisplayName="遗迹探索角色"))
class WANGYI_API ARuinsMapCharacter : public AMyCharacter
{
    GENERATED_BODY()

public:
    ARuinsMapCharacter();
    float GetStaminaFraction() const;
    bool ShowsRangedReticle() const;
    void SetNetworkRaidStatus(float Seconds, float Extraction, bool bExitAvailable, uint8 Outcome);
    UFUNCTION(Server, Reliable) void ServerMoveRaidItem(int32 UID, bool bRotated, FIntPoint Cell, int32 Slot);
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
    /** 关卡解密：打开/关闭密码箱输入面板（仅单机/主机本地权威；取消不消耗尝试次数）。 */
    bool OpenPasswordPanel(ARuinsCryptexChest* Chest);
    void ClosePasswordPanel(bool bCancelled = true);
    UFUNCTION(BlueprintPure,Category="地图|解密",meta=(DisplayName="密码面板是否已打开")) bool IsPasswordPanelOpen() const { return PasswordPanel.IsValid(); }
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
    bool ExecuteGearSkill(bool Armor);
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
        const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version);
    /** 本地/监听服直接应用容器快照；远程客户端由 ClientOpenRaidContainer 调用。 */
    void ApplyRaidContainerSnapshot(class AExtractionChest* Chest,
        const TArray<FInventoryItem>& Items, int32 GridWidth, int32 GridHeight, int32 Version);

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
    // 关卡解密密码面板：Slate 控件、控制它的本地 PC、当前密码箱；取消/关闭不消耗尝试次数。
    TSharedPtr<SWidget> PasswordPanel;
    TWeakObjectPtr<APlayerController> PasswordController;
    TWeakObjectPtr<ARuinsCryptexChest> PasswordChest;
    bool bCursorBeforePassword = false;
    void SubmitPasswordFromPanel(const FString& Code);
    /** 背包里的密码纸条物品自动计入线索并消耗（仅权威端调用）。 */
    void ConsumePuzzleNoteItems();
    bool CanControl() const;
    bool CanExplore() const;
    bool ResolveRaidContainer(const FRaidContainerRef& Ref, UInventoryComponent*& OutInventory,
        int32& OutVersion, AExtractionChest*& OutChest, ARaidGroundLoot*& OutGround, FString& OutError) const;
    FRaidItemTransferResult BuildTransferResult(const FRaidItemTransferRequest& Request, bool bSuccess,
        const FString& Reason, UInventoryComponent* FromInventory, UInventoryComponent* ToInventory,
        int32 FromVersion, int32 ToVersion, AExtractionChest* Chest, ARaidGroundLoot* Ground) const;
    void SendTransferResult(const FRaidItemTransferResult& Result);
    void CloseStorageLocal(bool bNotifyServer);
    void MouseYaw(float Value);
    void MousePitch(float Value);
    void MapJump();
    void MapStopJump();
    void MapInteract();

    friend class URuinsUseItemAbility;
    UPROPERTY() TObjectPtr<class UExplorerLocomotion> Locomotion;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HandWeapon;
    UPROPERTY() TObjectPtr<class UAnimSequence> SwordSlash;
    UPROPERTY() TObjectPtr<class UAnimSequence> CrossbowShot;
    UPROPERTY() TObjectPtr<class UStaticMesh> SwordModel;
    UPROPERTY() TObjectPtr<class UStaticMesh> CrossbowModel;
    FName HeldItem;
    UFUNCTION() void RefreshHandWeapon();
    FName EquippedAttackItem() const;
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
    UFUNCTION(NetMulticast, Unreliable) void MulticastAttackMotion(bool bBow);
    UFUNCTION(Client, Unreliable) void ClientHitFeedback(float Damage);
    UFUNCTION() void OnRep_RaidItems();
    UFUNCTION() void OnRep_VisibleWeapon();
    UFUNCTION(BlueprintPure, Category="背包", meta=(DisplayName="服务端背包版本")) int32 GetRaidInventoryVersion() const { return RaidInventoryVersion; }
    UPROPERTY(ReplicatedUsing=OnRep_RaidInventoryVersion) int32 RaidInventoryVersion = 0;
    UFUNCTION() void OnRep_RaidInventoryVersion();
    bool bServerRaidInventoryOpen = false;
    int32 NextTransferRequestId = 1;
    int32 NextDropRequestId = 1;
    int32 ClientRaidInventoryVersion = 0;
    int32 LastTransferRequestId = 0;
    UPROPERTY() FRaidItemTransferResult LastTransferResult;
    int32 LastDropRequestId = 0;
    UPROPERTY() FRaidDropResult LastDropResult;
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
    UPROPERTY(ReplicatedUsing=OnRep_RaidItems) TArray<FInventoryItem> RaidItems;
    UPROPERTY(ReplicatedUsing=OnRep_VisibleWeapon) FName VisibleWeapon;
    UPROPERTY(Replicated) int32 NetworkRaidPlayerCount = 1;
    UPROPERTY(Replicated) uint8 NetworkRaidOutcome = 0;
    UPROPERTY(Replicated) float NetworkRaidSeconds = 0.f;
    UPROPERTY(Replicated) float NetworkExtraction = 0.f;
    UPROPERTY(Replicated) bool bNetworkExitAvailable = false;
    void ApplyHeldWeapon(FName Weapon);
    void MapStopFire();
    void MapReload();
    // 按住右键进入瞄准（只有手持远程武器时生效，判据在 AMyCharacter::SetAiming → CanAim）
    void MapAimStart();
    void MapAimStop();
    void BuySpeed();
    void BuyHealth();
    void RefreshInteraction();
};
