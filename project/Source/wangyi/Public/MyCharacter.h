// 系统：角色 / 职责：玩家角色，第三人称相机+Enhanced Input操作定义+背包组件，战斗/交互玩法用蓝图事件钩子 / 信号：OnFire, OnAimStart, OnAimEnd, OnReload, OnInteract, OnInventoryOpened, OnInventoryClosed / 方法：Move, Look, StartSprint, StopSprint, FirePressed, FireReleased, AimPressed, AimReleased, ReloadPressed, InteractPressed, ToggleInventoryPressed / 依赖：ACombatCharacter, UInventoryComponent, UInputAction, UInputMappingContext, USpringArmComponent, UCameraComponent
// 挂载场景：玩家Pawn蓝图
#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "MyCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInventoryComponent;
class UMJGameConfigData;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class WANGYI_API AMyCharacter : public ACombatCharacter
{
	GENERATED_BODY()

public:
	AMyCharacter();

	// ==== 相机 ====
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	USpringArmComponent* CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	UCameraComponent* FollowCamera;

	// ==== 背包 ====
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	UInventoryComponent* InventoryComponent;

	UPROPERTY(BlueprintReadOnly, Category = "Inventory")
	bool bInventoryOpen = false;

	// ==== 移动参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float SprintSpeed = 950.f;

	// ==== 配置数据 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Config")
	TSoftObjectPtr<UMJGameConfigData> GameConfigData;

	// ==== Enhanced Input 资产（在角色蓝图/编辑器里赋值） ====
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* MoveAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* LookAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* JumpAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* SprintAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* FireAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* AimAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* ReloadAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* InteractAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputAction* ToggleInventoryAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input")
	UInputMappingContext* InventoryMappingContext = nullptr;

	// 是否启用 Enhanced Input 这一路输入。
	// ARuinsMapCharacter 走"自包含原生按键"（见其头文件说明），必须把它关掉：
	// 否则两套输入会同时驱动同一个动作——鼠标灵敏度翻倍、Tab 开了立刻又关、
	// 开火与交互各触发两次。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	bool bUseEnhancedInput = true;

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

	// ==== 蓝图事件钩子：具体玩法后续在蓝图接 ====
	UFUNCTION(BlueprintImplementableEvent, Category = "Combat")
	void OnFire();

	UFUNCTION(BlueprintImplementableEvent, Category = "Combat")
	void OnAimStart();

	UFUNCTION(BlueprintImplementableEvent, Category = "Combat")
	void OnAimEnd();

	UFUNCTION(BlueprintImplementableEvent, Category = "Combat")
	void OnReload();

	UFUNCTION(BlueprintImplementableEvent, Category = "Interaction")
	void OnInteract();

	UFUNCTION(BlueprintImplementableEvent, Category = "Inventory")
	void OnInventoryOpened();

	UFUNCTION(BlueprintImplementableEvent, Category = "Inventory")
	void OnInventoryClosed();
};

