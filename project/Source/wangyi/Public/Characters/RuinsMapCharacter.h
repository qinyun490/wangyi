// 系统：角色 / 职责：秘境地图探索角色，自包含控制（含按住右键瞄准），无需外部输入资产 / 信号：无 / 方法：GrantKey, HasKey, GetKeyCount, ShowNotice, SetupPlayerInputComponent, BuySpeed, BuyHealth, 以及私有输入回调 / 依赖：AMyCharacter, UStaticMeshComponent
// 挂载场景：秘境地图探索模式
#pragma once

#include "CoreMinimal.h"
#include "MyCharacter.h"
#include "GameplayEffectTypes.h"
#include "GameplayAbilitySpecHandle.h"
#include "RuinsMapCharacter.generated.h"

struct FInventoryItem;

class UStaticMeshComponent;
class UTexture2D;
class ULocalPlayer;

UCLASS(meta=(DisplayName="遗迹探索角色"))
class WANGYI_API ARuinsMapCharacter : public AMyCharacter
{
    GENERATED_BODY()

public:
    ARuinsMapCharacter();
    float GetStaminaFraction() const;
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
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="地图|操作", meta=(DisplayName="鼠标灵敏度")) float MouseSensitivity = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="地图|交互", meta=(DisplayName="交互提示")) FString InteractionPrompt;
    UPROPERTY(BlueprintReadOnly, Category="地图|交互", meta=(DisplayName="提示信息")) FString Notice;

    UFUNCTION(BlueprintCallable, Category="地图|钥匙", meta=(DisplayName="授予钥匙")) void GrantKey(UPARAM(DisplayName="钥匙标识") FName KeyId);
    UFUNCTION(BlueprintPure, Category="地图|钥匙", meta=(DisplayName="持有钥匙")) bool HasKey(UPARAM(DisplayName="钥匙标识") FName KeyId) const;
    UFUNCTION(BlueprintPure, Category="地图|钥匙", meta=(DisplayName="获取钥匙数量")) int32 GetKeyCount() const { return Keys.Num(); }
    UFUNCTION(BlueprintCallable, Category="地图|交互", meta=(DisplayName="显示提示")) void ShowNotice(UPARAM(DisplayName="提示文字") const FString& Text);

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
    TWeakObjectPtr<AActor> InteractionTarget;
    float NoticeRemaining = 0.f;
    float InteractionRefresh = 0.f;
    UPROPERTY() TObjectPtr<class AWeapon_Melee> Blade;
    TSharedPtr<SWidget> StoragePanel;
    TWeakObjectPtr<APlayerController> StorageController;
    TArray<TWeakObjectPtr<AActor>> HiddenForStorage;
    bool CanControl() const;
    bool CanExplore() const;
    void MouseYaw(float Value);
    void MousePitch(float Value);
    void MapJump();
    void MapStopJump();
    void MapInteract();

    friend class URuinsUseItemAbility;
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
    void MapStopFire();
    void MapReload();
    // 按住右键进入瞄准（只有手持远程武器时生效，判据在 AMyCharacter::SetAiming → CanAim）
    void MapAimStart();
    void MapAimStop();
    void BuySpeed();
    void BuyHealth();
    void RefreshInteraction();
};

