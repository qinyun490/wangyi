// 网格背包组件：主网格(可调尺寸) + 专用槽位(武器/装备)
// 只负责"能不能放、怎么放"的数据与算法，不负责 UI 显示。
// 移动/交换对"主网格 ↔ 专用槽位"任意方向通用，失败回滚。

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemTypes.h"
#include "InventoryComponent.generated.h"

class UDataTable;
class AItemPickup;
class AActor;

// 背包任何变化后广播，供 UI 刷新
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryChanged);

// 某类物品的持有数量发生变化时广播；Delta 为正表示获得，为负表示失去
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnItemQuantityChanged, FName, ItemID, int32, Delta);

// 消耗品成功扣除后广播；监听者据此应用治疗或补充弹药。
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnItemUsed, const FItemUseEffect&, Effect);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInventoryComponent();

	// ==== 配置 ====
	// 主网格尺寸（可调，改这里即可换大小）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Grid")
	int32 GridWidth = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Grid")
	int32 GridHeight = 6;

	// 物品定义表（在编辑器里创建 DataTable 后赋值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Data")
	UDataTable* ItemTable = nullptr;

	// 丢弃物品时生成的世界掉落物蓝图；为空时使用 AItemPickup。
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Drop")
	TSubclassOf<AItemPickup> DroppedItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Drop", meta = (ClampMin = "50.0"))
	float DropDistance = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Drop")
	float DropHeight = 40.f;

	// 专用槽位列表（默认：主武器 3x3 / 副武器 2x3 / 护甲 2x2 / 头盔 2x2）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Slots")
	TArray<FInventorySlot> Slots;

	// ==== 事件 ====
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnInventoryChanged OnInventoryChanged;

	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnItemQuantityChanged OnItemQuantityChanged;

	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnItemUsed OnItemUsed;

	// ==== 查询 ====
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void GetItemSize(FName ItemID, int32& OutSizeX, int32& OutSizeY) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	EItemType GetItemType(FName ItemID) const;

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetItemMaxStack(FName ItemID) const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	TArray<FInventoryItem> GetGridItems() const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	TArray<FInventorySlot> GetSlots() const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool FindItem(int32 UID, FInventoryItem& OutItem) const;

	// 统计主网格和专用槽位里所有同类物品的数量
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetTotalItemQuantity(FName ItemID) const;

	// 兼容撤离流程的只读查询：汇总所有遗物的定义价值。
	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetRelicValue() const;

	// ==== 放置判定 ====
	// 是否能把整批物品放入主网格；用于拾取/开箱前的原子预检
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool CanAddItemQuantity(FName ItemID, int32 Quantity) const;

	// 多类物品一起预检，避免分别判断都通过、实际却互相争格。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool CanAddItems(const TArray<FItemGrant>& Grants) const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool CanPlaceInGrid(FName ItemID, bool bRotated, int32 X, int32 Y) const;

	// 能否放进槽位（要求槽位当前为空）
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool CanPlaceInSlot(FName ItemID, bool bRotated, int32 SlotIndex) const;

	// 物品的尺寸/类型是否匹配槽位（不要求槽位为空，用于拖拽高亮）
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool DoesFitSlot(FName ItemID, bool bRotated, int32 SlotIndex) const;

	// ==== 操作 ====
	// 放入主网格指定位置，成功返回新 UID，失败返回 -1
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItemToGrid(FName ItemID, int32 X, int32 Y, int32 StackCount = 1, bool bRotated = false);

	// 放入专用槽位
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItemToSlot(FName ItemID, int32 SlotIndex, int32 StackCount = 1);

	// 自动合并已有堆叠并寻找空位（拾取用）。整批放不下时返回 -1 且不修改背包。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 AddItemAuto(FName ItemID, int32 StackCount = 1);

	// 把物品放到网格 (X,Y)。来源可以是网格或槽位。
	// 空位=移动；同类型可堆叠=合并；被占=交换（双向验证尺寸+剩余空间）。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool PlaceItem(int32 UID, int32 X, int32 Y);

	// 把物品放进专用槽位。来源可以是网格或槽位。
	// 空槽=放入；被占=交换。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool PlaceItemInSlot(int32 UID, int32 SlotIndex);

	// 旋转（宽高互换），旋转后放不下则回滚
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool RotateItem(int32 UID);

	// 移除并返回该物品（用于丢弃后生成世界掉落物）；未找到返回空物品
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	FInventoryItem DropItem(int32 UID);

	// 清空背包，供死亡或超时流程清理本局携带物。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ClearInventory();

	// 从背包移除并生成可再次拾取的世界物品。生成失败时背包保持不变。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	AItemPickup* DropItemToWorld(int32 UID, AActor* User);

	// 使用一件医疗或弹药类物品，并广播包含效果量的 OnItemUsed。
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UseItem(int32 UID, int32 Quantity = 1);

	UFUNCTION(BlueprintPure, Category = "Inventory")
	FItemUseEffect GetLastItemUsed() const { return LastItemUsed; }

	// C++ 内部用：按 ItemID 找定义（不依赖 DataTable 行名）
	const FItemDefinition* GetDefinition(FName ItemID) const;

protected:
	// 当前在主网格里的物品
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TArray<FInventoryItem> GridItems;

	int32 NextUID = 1;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Inventory")
	FItemUseEffect LastItemUsed;

	// 计算物品实际占格（考虑旋转）
	void GetEffectiveSize(const FInventoryItem& Item, int32& OutW, int32& OutH) const;

	// 两矩形是否重叠
	bool RectOverlap(int32 X1, int32 Y1, int32 W1, int32 H1, int32 X2, int32 Y2, int32 W2, int32 H2) const;

	int32 FindGridItemIndex(int32 UID) const;

	// 找"覆盖 (X,Y) 这个格子"的物品索引（用于判断落点是否被占）
	int32 FindGridItemAtPoint(int32 X, int32 Y) const;

	bool CanStack(const FInventoryItem& A, const FInventoryItem& B) const;

	bool FindFirstFit(const FInventoryItem& Item, int32& OutX, int32& OutY) const;

	// 从任意容器（网格或槽位）移除并返回
	bool RemoveItemByUID(int32 UID, FInventoryItem& OutItem);

	// 尝试放入网格（校验通过才加入，失败不改状态）
	bool TryAddToGrid(const FInventoryItem& Item, int32 X, int32 Y);

	// 尝试放入槽位（校验通过才加入，失败不改状态）
	bool TryAddToSlot(const FInventoryItem& Item, int32 SlotIndex);

	// 把物品恢复到它原来记录的容器/位置（回滚用，不再校验）
	void RestoreItem(const FInventoryItem& Item);
};
