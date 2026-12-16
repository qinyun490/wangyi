// 系统：背包 / 职责：物品与背包基础类型定义，EItemType、EContainerType、FItemDefinition、FInventoryItem、FInventorySlot，仅声明数据不含逻辑 / 信号：无 / 方法：FInventoryItem::IsEmpty / 依赖：UDataTable, UTexture2D
// 挂载场景：被InventoryComponent和UI组件包含
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"

class UTexture2D;

#include "ItemTypes.generated.h"

// 物品类别
UENUM(BlueprintType, meta=(DisplayName="物品类型"))
enum class EItemType : uint8
{
	Weapon UMETA(DisplayName="武器"),
	Relic UMETA(DisplayName="遗物"),
	Ammo UMETA(DisplayName="弹药"),
	Medical UMETA(DisplayName="医疗品"),
	Equipment UMETA(DisplayName="装备"),
	Other UMETA(DisplayName="其他")
};

// 物品所在的容器：主网格 或 专用槽位
UENUM(BlueprintType, meta=(DisplayName="容器类型"))
enum class EContainerType : uint8
{
	Grid UMETA(DisplayName="网格"),
	Slot UMETA(DisplayName="专用槽位")
};

// 物品定义：一类物品长什么样（DataTable 的一行）
USTRUCT(BlueprintType, meta=(DisplayName="物品定义"))
struct FItemDefinition : public FTableRowBase
{
	GENERATED_BODY()

	// 唯一标识（DataTable 里用这个字段匹配，而不是行名）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="物品标识"))
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="显示名称"))
	FText DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品说明", meta=(DisplayName="展示类别"))
    FText DisplayCategory;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品说明", meta=(DisplayName="用途说明", MultiLine=true))
    FText UsageDescription;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品说明", meta=(DisplayName="背景短文", MultiLine=true))
    FText FlavorText;

    FString Describe() const
    {
        TArray<FString> Lines;
        for (const FText* Field : {&DisplayCategory, &UsageDescription, &FlavorText})
            if (!Field->IsEmpty()) Lines.Add(Field->ToString());
        return FString::Join(Lines, TEXT("\n"));
    }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="物品图标"))
	UTexture2D* Icon = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品|搜刮", meta=(DisplayName="地面模型"))
    TSoftObjectPtr<UStaticMesh> GroundMesh;

	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="装备", meta=(DisplayName="所需装备槽", ToolTip="填写装备槽位标识，需要与槽位配置一致。"))
	FName RequiredSlot;
	UPROPERTY(EditAnywhere,BlueprintReadOnly,Category="装备",meta=(DisplayName="承伤倍率", ToolTip="装备后承受的伤害倍率。1 表示原伤害，0.85 表示承受 85%。", ClampMin="0",ClampMax="1"))
	float DamageTakenScale=1.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="使用效果", meta=(DisplayName="恢复生命", ClampMin="0"))
    float HealAmount = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="使用效果", meta=(DisplayName="恢复体力", ClampMin="0"))
    float StaminaAmount = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="使用效果", meta=(DisplayName="使用时长（秒）", ClampMin="0"))
    float UseSeconds = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="装备", meta=(DisplayName="体力每秒恢复修正"))
    float StaminaRegenBonus = 0.f;

    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="品质（白绿蓝紫金红）",ClampMin="0",ClampMax="5")) int32 Quality=0;
    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="允许旋转")) bool AllowRotate=true;
    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="允许放入保险箱")) bool AllowSafe=true;
    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="允许丢弃")) bool AllowDrop=true;
    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="允许带入遗迹")) bool AllowRaid=true;
    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="补充装备能量",ClampMin="0")) int32 Recharge=0;
    UPROPERTY(EditAnywhere,Category="物品",meta=(DisplayName="装备配置")) TSoftObjectPtr<class URaidGear> Gear;
    bool IsUsable() const { return Recharge>0 || HealAmount > 0.f || StaminaAmount > 0.f; }

	// 占格尺寸（宽 x 高）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="占格宽度", ToolTip="物品未旋转时横向占用的格数。"))
	int32 SizeX = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="占格高度", ToolTip="物品未旋转时纵向占用的格数。"))
	int32 SizeY = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="物品类型"))
	EItemType Type = EItemType::Other;

	// >1 表示可堆叠（如弹药）
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="堆叠上限"))
	int32 MaxStackSize = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta = (DisplayName="撤离价值", ClampMin = "0"))
	int32 ExtractionValue = 0;

	/** 单件重量（kg）；背包总负重按该值乘以堆叠数量计算。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="物品", meta=(DisplayName="单件重量（kg）", ClampMin="0"))
	float Weight = 1.f;
};

// 背包里的一个具体物品实例：记录"它在哪、有几个"
USTRUCT(BlueprintType, meta=(DisplayName="背包物品实例"))
struct FInventoryItem
{
	GENERATED_BODY()

	// 实例唯一 ID（组件内部生成，用于拖拽/交换时定位）
	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="实例编号"))
	int32 UID = 0;

	// 指向物品定义
	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="物品标识"))
	FName ItemID = NAME_None;

	// 所在容器
	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="所在容器"))
	EContainerType Container = EContainerType::Grid;

	// 主网格里的左上角坐标（仅在 Grid 容器下有意义）
	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="所在列"))
	int32 GridX = 0;

	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="所在行"))
	int32 GridY = 0;

	// 专用槽位索引（仅在 Slot 容器下有意义）
	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="槽位序号"))
	int32 SlotIndex = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="堆叠数量"))
	int32 StackCount = 1;

	// 是否旋转（宽高互换）
	UPROPERTY(BlueprintReadOnly, Category="物品", meta=(DisplayName="已旋转"))
	bool bRotated = false;

	UPROPERTY() FGuid InstanceId;
    UPROPERTY() int32 Energy=-1;
    UPROPERTY() int32 Durability=-1;

    bool IsEmpty() const { return ItemID == NAME_None; }
};

// 专用槽位定义：武器槽 / 装备槽
USTRUCT(BlueprintType, meta=(DisplayName="背包专用槽位"))
struct FInventorySlot
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="槽位", meta=(DisplayName="槽位名称"))
	FName SlotName = NAME_None;

	// 该槽只接受哪种类型
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="槽位", meta=(DisplayName="可放入的物品类型"))
	EItemType AcceptedType = EItemType::Other;

	// 该槽固定尺寸
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="槽位", meta=(DisplayName="占格宽度"))
	int32 SizeX = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="槽位", meta=(DisplayName="占格高度"))
	int32 SizeY = 1;

	// 当前放的物品（ItemID == NAME_None 表示空）
	UPROPERTY(BlueprintReadOnly, Category="槽位", meta=(DisplayName="已装备物品"))
	FInventoryItem Item;
};