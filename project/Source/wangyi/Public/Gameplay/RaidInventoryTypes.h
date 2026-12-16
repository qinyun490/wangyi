// 系统：物品 / 职责：联机背包传输用数据类型（搬运请求与结果） / 信号：无 / 方法：无（纯类型） / 依赖：CoreMinimal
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
    Ground UMETA(DisplayName="可拾取地面物"),
    Safe UMETA(DisplayName="服务端保险箱")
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
    /** 服务端分配的请求会话；重连/新对局会变化，旧会话请求不得执行。 */
    UPROPERTY() int32 SessionId = 0;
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
    UPROPERTY() int32 SessionId = 0;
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
    UPROPERTY() TArray<FInventoryItem> SafeItems;
    UPROPERTY() int32 SafeVersion = 0;
    UPROPERTY() TObjectPtr<AExtractionChest> Chest = nullptr;
    UPROPERTY() TObjectPtr<ARaidGroundLoot> Ground = nullptr;
};

USTRUCT(BlueprintType)
struct FRaidDropRequest
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() int32 SessionId = 0;
    UPROPERTY() FRaidContainerRef From;
    UPROPERTY() int32 UID = 0;
    UPROPERTY() int32 FromVersion = 0;
};

USTRUCT(BlueprintType)
struct FRaidDropResult
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() int32 SessionId = 0;
    UPROPERTY() bool bSuccess = false;
    UPROPERTY() FString Reason;
    UPROPERTY() TArray<FInventoryItem> SelfItems;
    UPROPERTY() int32 SelfVersion = 0;
};

/** 按物品 ID 的数量净增量计算战利品；不依赖会被 Transfer 重分配的 UID。 */
inline TArray<FInventoryItem> ComputeRaidLootDelta(const TMap<FName, int32>& Initial,
    const TMap<FName, int32>& Final)
{
    TArray<FInventoryItem> Delta;
    for (const auto& Pair : Final)
    {
        const int32 Before = Initial.FindRef(Pair.Key);
        const int32 Gained = Pair.Value - Before;
        if (Gained <= 0) continue;
        FInventoryItem Item;
        Item.ItemID = Pair.Key;
        Item.StackCount = Gained;
        Item.UID = 0;
        Item.SlotIndex = INDEX_NONE;
        Delta.Add(Item);
    }
    return Delta;
}

/** 单个复制属性同时携带版本和物品数组，避免版本属性先到导致旧数组配新版本。 */
USTRUCT()
struct FRaidInventorySnapshot
{
    GENERATED_BODY()
    UPROPERTY() FIntPoint Size=FIntPoint(6,6);

    UPROPERTY() int32 Version = 0;
    UPROPERTY() TArray<FInventoryItem> Items;
};

/** 请求结果缓存；按 RequestId 保存成功和失败，重复请求不会再次执行业务。 */
USTRUCT()
struct FRaidRequestCache
{
    GENERATED_BODY()

    UPROPERTY() TMap<int32, FRaidItemTransferResult> TransferResults;
    UPROPERTY() TArray<int32> TransferOrder;
    UPROPERTY() int32 LastTransferId = 0;
    UPROPERTY() TMap<int32, FRaidDropResult> DropResults;
    UPROPERTY() TArray<int32> DropOrder;
    UPROPERTY() int32 LastDropId = 0;

    void Reset()
    {
        TransferResults.Reset();
        TransferOrder.Reset();
        LastTransferId = 0;
        DropResults.Reset();
        DropOrder.Reset();
        LastDropId = 0;
    }

    bool FindTransfer(int32 RequestId, FRaidItemTransferResult& Out) const
    {
        if (const FRaidItemTransferResult* Found = TransferResults.Find(RequestId))
        {
            Out = *Found;
            return true;
        }
        return false;
    }

    void StoreTransfer(const FRaidItemTransferResult& Result)
    {
        if (Result.RequestId <= 0 || TransferResults.Contains(Result.RequestId)) return;
        TransferResults.Add(Result.RequestId, Result);
        TransferOrder.Add(Result.RequestId);
        LastTransferId = FMath::Max(LastTransferId, Result.RequestId);
        while (TransferOrder.Num() > 32)
        {
            TransferResults.Remove(TransferOrder[0]);
            TransferOrder.RemoveAt(0);
        }
    }

    bool FindDrop(int32 RequestId, FRaidDropResult& Out) const
    {
        if (const FRaidDropResult* Found = DropResults.Find(RequestId))
        {
            Out = *Found;
            return true;
        }
        return false;
    }

    void StoreDrop(const FRaidDropResult& Result)
    {
        if (Result.RequestId <= 0 || DropResults.Contains(Result.RequestId)) return;
        DropResults.Add(Result.RequestId, Result);
        DropOrder.Add(Result.RequestId);
        LastDropId = FMath::Max(LastDropId, Result.RequestId);
        while (DropOrder.Num() > 32)
        {
            DropResults.Remove(DropOrder[0]);
            DropOrder.RemoveAt(0);
        }
    }
};
