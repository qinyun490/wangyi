// 系统: A 玩家控制与 B 搜集入口
// 职责: 组合相机、输入、交互、背包和局内收益组件，不承载具体物品规则。
// 信号: OnInventoryOpened / OnInventoryClosed 蓝图事件。
// 方法: Enhanced Input 回调与组件公开查询。
// 依赖: UInventoryComponent / UInteractionComponent / URunLootComponent。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MyCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInventoryComponent;
class UInteractionComponent;
class URunLootComponent;
class UShopComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class WANGYI_API AMyCharacter : public ACharacter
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

	// 从相机准星检测 IInteractableInterface 目标
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Interaction")
	UInteractionComponent* InteractionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Run Loot")
	URunLootComponent* RunLootComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	UShopComponent* ShopComponent;

	UPROPERTY(BlueprintReadOnly, Category = "Inventory")
	bool bInventoryOpen = false;

	// ==== 移动参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement")
	float SprintSpeed = 950.f;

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

protected:
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 输入回调
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartSprint();
	void StopSprint();
	void FirePressed();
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
