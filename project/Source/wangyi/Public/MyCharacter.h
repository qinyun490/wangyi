// 系统：角色 / 职责：玩家角色，第三人称相机+Enhanced Input操作定义+背包组件，战斗/交互玩法用蓝图事件钩子；按住右键进入瞄准状态（仅手持远程武器） / 信号：OnFire, OnAimStart, OnAimEnd, OnReload, OnInteract, OnInventoryOpened, OnInventoryClosed / 方法：Move, Look, StartSprint, StopSprint, FirePressed, FireReleased, AimPressed, AimReleased, ReloadPressed, InteractPressed, ToggleInventoryPressed, SetAiming, CanAim, IsAiming / 依赖：ACombatCharacter, UInventoryComponent, UInputAction, UInputMappingContext, USpringArmComponent, UCameraComponent
// 挂载场景：玩家Pawn蓝图
#pragma once

#include "CoreMinimal.h"
#include "Characters/CombatCharacter.h"
#include "MyCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UInventoryComponent;
class URuinsEncumbranceComponent;
class UMJGameConfigData;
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

	// 负重与 GAS 效果管理（自 main 并入）：把背包总重同步到 GAS 属性，再由倍率影响移速/体力。
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="负重", meta=(DisplayName="负重组件"))
	URuinsEncumbranceComponent* Encumbrance;

	// 冲刺状态（自 main 并入）：按住冲刺时置位，Tick 里据此在 WalkSpeed/SprintSpeed 之间取。
	// 本工程是单机流程，不做复制，只保留状态本身。
	UPROPERTY(BlueprintReadOnly, Category="移动", meta=(DisplayName="正在冲刺"))
	bool bWantsToSprint = false;

	UFUNCTION(BlueprintPure, Category="移动", meta=(DisplayName="是否正在冲刺"))
	bool IsSprinting() const { return bWantsToSprint; }

	// 统一切换冲刺状态（自 main 并入）：按布尔值走 Start/StopSprint，避免调用方各自散写。
	void SetSprinting(bool bSprint);

	UPROPERTY(BlueprintReadOnly, Category="背包", meta=(DisplayName="背包已打开"))
	bool bInventoryOpen = false;

	// ==== 移动参数 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="移动", meta=(DisplayName="行走速度"))
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="移动", meta=(DisplayName="冲刺速度"))
	float SprintSpeed = 950.f;

	// ==== 配置数据 ====
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Config")
	TSoftObjectPtr<UMJGameConfigData> GameConfigData;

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

	// 是否启用 Enhanced Input 这一路输入。
	// ARuinsMapCharacter 走"自包含原生按键"（见其头文件说明），必须把它关掉：
	// 否则两套输入会同时驱动同一个动作——鼠标灵敏度翻倍、Tab 开了立刻又关、
	// 开火与交互各触发两次。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Input")
	bool bUseEnhancedInput = true;

	// ==== 瞄准（ADS）====
	// 按住右键 → 进入瞄准状态：弹簧臂拉近 + FOV 收窄（数值在 UMJGameConfigData），
	// 并且只有"手持远程武器"才允许（判据是 AWeapon_Base::IsRangedWeapon）。
	// 两条输入路径都汇到 SetAiming()：Enhanced Input 走 AimPressed/AimReleased；
	// 原生按键路径（ARuinsMapCharacter）自己绑右键、再调这两个回调。
	UPROPERTY(BlueprintReadOnly, Category = "Combat|Aim")
	bool bIsAiming = false;

	// 现在能不能"进入"瞄准：背包开着 / 已死 / 手里不是远程武器 都不行
	UFUNCTION(BlueprintPure, Category = "Combat|Aim")
	virtual bool CanAim() const;

	// 进入/退出瞄准状态的唯一入口。退出永远放行（否则松开右键后可能卡在瞄准里）。
	UFUNCTION(BlueprintCallable, Category = "Combat|Aim")
	virtual void SetAiming(bool bNewAiming);

	UFUNCTION(BlueprintPure, Category = "Combat|Aim")
	bool IsAiming() const { return bIsAiming; }

	// Tick 保持 public（与 AActor::Tick 一致）：瞄准期间的"条件失效自动退出"在这里，
	// 自动化测试要能直接驱一帧来验证这条兜底。
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 按 bIsAiming 把相机切到瞄准/常规档位（数值取自配置资产，取不到就用兜底默认）
	void ApplyAimCamera();

	// "非瞄准"档的相机基准值，BeginPlay 里缓存；退出瞄准要还原回去
	float DefaultArmLength = 300.f;
	float DefaultFOV = 90.f;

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