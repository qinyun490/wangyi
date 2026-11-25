// 系统：背包 / 职责：网格背包组件，主网格+专用槽位，物品移动/交换/堆叠/丢弃算法，只负责数据与算法不负责UI / 信号：OnInventoryChanged / 方法：AddItemToGrid, AddItemToSlot, AddItemAuto, PlaceItem, PlaceItemInSlot, RotateItem, DropItem, CanPlaceInGrid, CanPlaceInSlot, DoesFitSlot, GetItemSize, GetItemType, GetItemMaxStack, GetGridItems, GetSlots, FindItem, GetDefinition / 依赖：UActorComponent, UDataTable, FItemDefinition, FInventoryItem, FInventorySlot
// 挂载场景：角色蓝图中作为组件
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemTypes.h"
#include "InventoryComponent.generated.h"

class UDataTable;
class UMJGameConfigData;

// 背包任何变化后广播，供 UI 刷新
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnInventoryChanged);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class WANGYI_API UInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInventoryComponent();

	UFUNCTION(BlueprintPure, Category = "Inventory")
	int32 GetRelicValue() const;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ClearInventory();

	// ==== 配置 ====
	// 主网格尺寸（可调，改这里即可换大小）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Grid")
	int32 GridWidth = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Grid")
	int32 GridHeight = 6;

	// 配置数据（由 MJGameConfigData 提供）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Config")
	TSoftObjectPtr<UMJGameConfigData> GameConfigData;

	// 物品定义表（在编辑器里创建 DataTable 后赋值）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Data")
	mutable UDataTable* ItemTable = nullptr;

	// 专用槽位列表（默认：主武器 3x3 / 副武器 2x3 / 护甲 2x2 / 头盔 2x2）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Slots")
	TArray<FInventorySlot> Slots;

	// ==== 事件 ====
	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FOnInventoryChanged OnInventoryChanged;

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

	// ==== 放置判定 ====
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

	// 自动找第一个空位（拾取用）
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

	// C++ 内部用：按 ItemID 找定义（不依赖 DataTable 行名）
	const FItemDefinition* GetDefinition(FName ItemID) const;

	// 如果 ItemTable 为空，自动创建并填充默认数据表（9 行基础物品）
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void EnsureDefaultItemTable() const;

	// ==== 营地枢纽 / 格子仓库 / 容器搬运（自 main 并入，实现见 Private/Inventory/GridTransfer.cpp） ====
    // Addresses use a grid coordinate or one equipment slot. INDEX_NONE selects the grid.
    bool ConsumeOne(FName ID);
    int32 ReceiveLoot(FName ID,int32 Requested);
    bool MoveLootStack(UInventoryComponent* From,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot);
    int32 StackRoom(UInventoryComponent* From,int32 UID,FIntPoint Cell)const;
    int32 GetNextItemUID() const { return NextUID; }
    void ReserveItemUIDsBelow(int32 FirstFree) { NextUID=FMath::Max(NextUID,FirstFree); }
    bool CanTransfer(const UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot) const;
    bool Transfer(UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot);
    bool AutoTransfer(UInventoryComponent* Source,int32 UID);
    TArray<FInventoryItem> Contents() const;
    void LoadContents(const TArray<FInventoryItem>& Items);
protected:
    bool FitsGrid(FName ID,bool Rotated,int32 X,int32 Y,int32 IgnoreUID) const;
	// 当前在主网格里的物品
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TArray<FInventoryItem> GridItems;

	int32 NextUID = 1;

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


