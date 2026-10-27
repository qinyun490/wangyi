// 系统: B 局内搜集与结算数据
// 职责: 定义金币、遗物快照和最终对局收益结果的数据结构。
// 信号: 仅作为事件参数，不直接持有委托。
// 方法: 数据结构无业务方法，规则由 URunLootComponent 承担。
// 依赖: Inventory/ItemTypes.h 的物品实例与定义。

#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemTypes.h"
#include "RunLootTypes.generated.h"

// 结算结果只允许成功或失败进入终态；None 表示本局尚未结束。
UENUM(BlueprintType)
enum class ERunLootOutcome : uint8
{
	None UMETA(DisplayName = "In Progress"),
	Extracted UMETA(DisplayName = "Extracted"),
	Failed UMETA(DisplayName = "Failed")
};

// 相同 ItemID 的遗物在快照中聚合，便于纯 UI 层直接显示总数量和价值。
USTRUCT(BlueprintType)
struct FRelicLootEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	FName ItemID = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	int32 Quantity = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	int32 UnitValue = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	int32 TotalValue = 0;
};

// 只读收益快照。撤离时生成，失败或重开时不得继续引用旧快照。
USTRUCT(BlueprintType)
struct FRunLootSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	int32 Gold = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	TArray<FRelicLootEntry> Relics;

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	int32 TotalRelicValue = 0;
};

USTRUCT(BlueprintType)
struct FRunLootResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	ERunLootOutcome Outcome = ERunLootOutcome::None;

	UPROPERTY(BlueprintReadOnly, Category = "Run Loot")
	FRunLootSnapshot Snapshot;
};
