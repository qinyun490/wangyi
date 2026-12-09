#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemTypes.h"
#include "RaidInventoryTypes.generated.h"

class AExtractionChest;
class ARaidGroundLoot;

/** 服务器可解析的容器类型；客户端只能提交这个标识，不能提交组件指针。 */
UENUM(BlueprintType)
enum class ERaidContainerKind : uint8
{
    None UMETA(DisplayName="无"),
    Self UMETA(DisplayName="自身背包"),
    Chest UMETA(DisplayName="授权宝箱"),
    Ground UMETA(DisplayName="可拾取地面物")
};

USTRUCT(BlueprintType)
struct FRaidContainerRef
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) ERaidContainerKind Kind = ERaidContainerKind::None;
    /** Chest/Ground 使用 PointID；Self 留空。 */
    UPROPERTY(BlueprintReadOnly) FName Id;

    bool IsSelf() const { return Kind == ERaidContainerKind::Self; }
    bool IsValid() const { return Kind != ERaidContainerKind::None; }
};

USTRUCT(BlueprintType)
struct FRaidItemTransferRequest
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() FRaidContainerRef From;
    UPROPERTY() FRaidContainerRef To;
    UPROPERTY() int32 UID = 0;
    UPROPERTY() bool bRotated = false;
    UPROPERTY() FIntPoint Cell = FIntPoint::ZeroValue;
    UPROPERTY() int32 Slot = INDEX_NONE;
    UPROPERTY() int32 FromVersion = 0;
    UPROPERTY() int32 ToVersion = 0;
};

USTRUCT(BlueprintType)
struct FRaidItemTransferResult
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() bool bSuccess = false;
    UPROPERTY() FString Reason;
    UPROPERTY() FRaidContainerRef From;
    UPROPERTY() FRaidContainerRef To;
    UPROPERTY() int32 FromVersion = 0;
    UPROPERTY() int32 ToVersion = 0;
    UPROPERTY() TArray<FInventoryItem> FromItems;
    UPROPERTY() TArray<FInventoryItem> ToItems;
    UPROPERTY() TArray<FInventoryItem> SelfItems;
    UPROPERTY() int32 SelfVersion = 0;
    UPROPERTY() TObjectPtr<AExtractionChest> Chest = nullptr;
    UPROPERTY() TObjectPtr<ARaidGroundLoot> Ground = nullptr;
};

USTRUCT(BlueprintType)
struct FRaidDropRequest
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() FRaidContainerRef From;
    UPROPERTY() int32 UID = 0;
    UPROPERTY() int32 FromVersion = 0;
};

USTRUCT(BlueprintType)
struct FRaidDropResult
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() bool bSuccess = false;
    UPROPERTY() FString Reason;
    UPROPERTY() TArray<FInventoryItem> SelfItems;
    UPROPERTY() int32 SelfVersion = 0;
};

/** 单个复制属性同时携带版本和物品数组，避免版本属性先到导致旧数组配新版本。 */
USTRUCT()
struct FRaidInventorySnapshot
{
    GENERATED_BODY()

    UPROPERTY() int32 Version = 0;
    UPROPERTY() TArray<FInventoryItem> Items;
};
