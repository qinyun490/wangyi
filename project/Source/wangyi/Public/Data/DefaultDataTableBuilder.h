// 系统：数据 / 职责：在运行期构建默认物品数据表，避免编辑器手动创建 .uasset / 信号：无 / 方法：BuildDefaultItemTable, GetDefaultItemDefinition / 依赖：UDataTable, FItemDefinition
// 挂载场景：MJGameInstance 初始化时调用
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Inventory/ItemTypes.h"
#include "DefaultDataTableBuilder.generated.h"

/**
 * 默认物品数据表构建器。在运行期生成 DT_Items 等效数据，供 InventoryComponent
 * 在编辑器 DataTable 缺失时作为 fallback 查找来源。
 */
UCLASS()
class WANGYI_API UDefaultDataTableBuilder : public UObject
{
	GENERATED_BODY()

public:
	UDefaultDataTableBuilder();

	// 构建默认物品数据表（9 行，对应 07 编辑器接线清单 DT_Items）
	UFUNCTION(BlueprintCallable, Category = "DataTable")
	UDataTable* BuildDefaultItemTable();

	// 从默认表中查找物品定义
	UFUNCTION(BlueprintCallable, Category = "DataTable")
	const FItemDefinition* GetDefaultItemDefinition(FName ItemID) const;

private:
	// 内存中的默认数据表
	UPROPERTY()
	UDataTable* DefaultItemTable = nullptr;

	// 物品定义映射（ItemID -> FItemDefinition）
	TMap<FName, FItemDefinition> DefaultItemMap;

	// 初始化 9 行默认物品数据
	void InitializeDefaultItems();
};
