// 玩家角色：第三人称相机 + Enhanced Input 操作定义 + 背包组件
// 战斗/交互的具体玩法用蓝图事件钩子接入，这里只定义操作与状态。

#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "MyCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInventoryComponent;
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
