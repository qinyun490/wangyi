// 物品/背包相关的基础类型定义
// 结构体只声明数据，不包含逻辑；逻辑在 UInventoryComponent。

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"

class UTexture2D;

#include "ItemTypes.generated.h"

// 物品类别
UENUM(BlueprintType)
enum class EItemType : uint8
{
	Weapon   UMETA(DisplayName = "Weapon"),
	Relic    UMETA(DisplayName = "Relic"),
	Ammo     UMETA(DisplayName = "Ammo"),
	Medical  UMETA(DisplayName = "Medical"),
	Equipment UMETA(DisplayName = "Equipment"),
	Other    UMETA(DisplayName = "Other")
};

// 物品所在的容器：主网格 或 专用槽位
UENUM(BlueprintType)
enum class EContainerType : uint8
{
	Grid UMETA(DisplayName = "Grid"),
	Slot UMETA(DisplayName = "Slot")
};

// 物品定义：一类物品长什么样（DataTable 的一行）
USTRUCT(BlueprintType)
struct FItemDefinition : public FTableRowBase
{
	GENERATED_BODY()

	// 唯一标识（DataTable 里用这个字段匹配，而不是行名）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FText DisplayName;

	// 用于商店定价和局外结算的基础价值
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "0"))
	int32 Value = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	UTexture2D* Icon = nullptr;

	// 占格尺寸（宽 x 高）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 SizeX = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	int32 SizeY = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	EItemType Type = EItemType::Other;

	// >1 表示可堆叠（如弹药）；1 表示每个物品独占一个实例
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "1"))
	int32 MaxStackSize = 1;

	// 消耗品每单位提供的效果量。医疗类表示回复生命，弹药类表示补充弹药。
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "0"))
	int32 EffectValue = 0;
};

// 一次成功使用消耗品后广播的只读参数，供 HUD、生命和武器系统消费。
USTRUCT(BlueprintType)
struct FItemUseEffect
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	FName ItemID = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	EItemType ItemType = EItemType::Other;

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 Quantity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 EffectValue = 0;
};

// 批量赠予/拾取请求；用于开箱前的全量容量检查。
USTRUCT(BlueprintType)
struct FItemGrant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item", meta = (ClampMin = "1"))
	int32 Quantity = 1;
};

// 背包里的一个具体物品实例：记录"它在哪、有几个"
USTRUCT(BlueprintType)
struct FInventoryItem
{
	GENERATED_BODY()

	// 实例唯一 ID（组件内部生成，用于拖拽/交换时定位）
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 UID = 0;

	// 指向物品定义
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	FName ItemID = NAME_None;

	// 所在容器
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	EContainerType Container = EContainerType::Grid;

	// 主网格里的左上角坐标（仅在 Grid 容器下有意义）
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 GridX = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 GridY = 0;

	// 专用槽位索引（仅在 Slot 容器下有意义）
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	int32 StackCount = 1;

	// 是否旋转（宽高互换）
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	bool bRotated = false;

	bool IsEmpty() const { return ItemID == NAME_None; }
};

// 专用槽位定义：武器槽 / 装备槽
USTRUCT(BlueprintType)
struct FInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	FName SlotName = NAME_None;

	// 该槽只接受哪种类型
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	EItemType AcceptedType = EItemType::Other;

	// 该槽固定尺寸
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	int32 SizeX = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Slot")
	int32 SizeY = 1;

	// 当前放的物品（ItemID == NAME_None 表示空）
	UPROPERTY(BlueprintReadOnly, Category = "Slot")
	FInventoryItem Item;
};
