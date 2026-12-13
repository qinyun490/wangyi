#pragma once

#include "CoreMinimal.h"
#include "Inventory/ItemTypes.h"
#include "CampNetworkTypes.generated.h"

/**
 * 营地网络协议。
 *
 * 客户端只提交"操作 + 参数 + 期望版本"，不提交账号、位置或设施授权状态；
 * 服务器根据 RPC 所属连接上的账号和已记录的设施交互状态重新校验。
 * 所有结构体只包含 UE 网络序列化支持的属性类型：
 * FRaidCampSnapshot 里的 TSet 在这里转换为 TArray。
 */

UENUM(meta=(DisplayName="营地网络操作"))
enum class ECampCommandType : uint8
{
    View            UMETA(DisplayName="读取营地快照"),
    OpenStation     UMETA(DisplayName="打开设施"),
    CloseStation    UMETA(DisplayName="关闭设施"),
    MoveItem        UMETA(DisplayName="移动物品"),
    DepositAll      UMETA(DisplayName="全部入库"),
    UpgradeFacility UMETA(DisplayName="升级设施"),
    CampOrder       UMETA(DisplayName="合成或交易"),
    AcceptQuest     UMETA(DisplayName="接取委托"),
    AbandonQuest    UMETA(DisplayName="放弃委托"),
    DeliverQuest    UMETA(DisplayName="交付委托"),
    ClaimRaidResult UMETA(DisplayName="领取对局结算")
};

/** 营地容器顺序必须与 URuinsQuests 的 Warehouse / CampPack / Safe 一致。 */
UENUM(meta=(DisplayName="营地容器"))
enum class ECampContainer : uint8
{
    Warehouse UMETA(DisplayName="仓库"),
    CampPack  UMETA(DisplayName="营地背包"),
    Safe      UMETA(DisplayName="保险箱")
};

USTRUCT(meta=(DisplayName="营地命令请求"))
struct FCampCommandRequest
{
    GENERATED_BODY()

    /** 客户端递增的请求序号，用于关联回包和服务器去重。 */
    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() ECampCommandType Operation = ECampCommandType::View;
    /** 客户端缓存的营地版本；服务器用现有 RunCampCommand 的版本校验规则再次比较。 */
    UPROPERTY() int32 ExpectedRevision = INDEX_NONE;
    /** 客户端声明的当前设施，仅用于诊断；服务器以 ConnectedCampPlayers 的记录为准。 */
    UPROPERTY() uint8 Station = MAX_uint8;

    // 移动物品
    UPROPERTY() uint8 FromContainer = 0;
    UPROPERTY() uint8 ToContainer = 0;
    UPROPERTY() int32 ItemUID = INDEX_NONE;
    UPROPERTY() FIntPoint Cell = FIntPoint::ZeroValue;
    UPROPERTY() int32 SlotIndex = INDEX_NONE;
    UPROPERTY() bool bRotated = false;

    // 合成、交易与升级
    UPROPERTY() uint8 OrderAction = 0;
    UPROPERTY() int32 CatalogIndex = INDEX_NONE;
    UPROPERTY() int32 Quantity = 1;
    UPROPERTY() uint8 Facility = 0;

    // 委托与结算
    UPROPERTY() FName TargetId;
    UPROPERTY() FString Claim;
};

USTRUCT(meta=(DisplayName="营地网络快照"))
struct FCampNetworkSnapshot
{
    GENERATED_BODY()

    UPROPERTY() int32 Revision = 0;
    UPROPERTY() int32 DeltaBaseRevision = INDEX_NONE;
    UPROPERTY() int32 Credits = 0;
    UPROPERTY() int32 WarehouseRows = 32;
    UPROPERTY() TArray<FName> Milestones;
    UPROPERTY() int32 ShopLevel = 1;
    UPROPERTY() int32 CraftLevel = 1;
    UPROPERTY() int32 StorageLevel = 1;
    UPROPERTY() TArray<FInventoryItem> Warehouse;
    UPROPERTY() TArray<FInventoryItem> Pack;
    UPROPERTY() TArray<FInventoryItem> Safe;
    UPROPERTY() TArray<int32> RemovedWarehouse;
    UPROPERTY() TArray<int32> RemovedPack;
    UPROPERTY() TArray<int32> RemovedSafe;
    UPROPERTY() FName ActiveQuest;
    UPROPERTY() int32 QuestProgress = 0;
    UPROPERTY() TArray<FName> CompletedQuests;
    UPROPERTY() FString Issue;
};

USTRUCT(meta=(DisplayName="营地命令响应"))
struct FCampCommandResponse
{
    GENERATED_BODY()

    UPROPERTY() int32 RequestId = 0;
    UPROPERTY() ECampCommandType Operation = ECampCommandType::View;
    UPROPERTY() bool bSuccess = false;
    UPROPERTY() uint8 Station = MAX_uint8;
    UPROPERTY() FString Error;

    /** 只有携带快照的响应才置位；Revision 0 本身也是有效版本，不能用它判断有无数据。 */
    UPROPERTY() bool bHasSnapshot = false;
    UPROPERTY() FCampNetworkSnapshot Snapshot;

    /** 大快照分页：客户端收齐 ChunkCount 块后再合并应用。 */
    UPROPERTY() int32 ChunkIndex = 0;
    UPROPERTY() int32 ChunkCount = 1;

    /** 对局结算结果。 */
    UPROPERTY() bool bSettled = false;
    UPROPERTY() FString Claim;
    UPROPERTY() TArray<FName> ClaimItems;
    UPROPERTY() TArray<int32> ClaimCounts;
};

/** FRaidCampSnapshot（服务端存档结构）与网络结构互转。 */
WANGYI_API void CampSnapshotToNetwork(const struct FRaidCampSnapshot& Source, FCampNetworkSnapshot& Target);
WANGYI_API void CampSnapshotFromNetwork(const FCampNetworkSnapshot& Source, struct FRaidCampSnapshot& Target);

/** 该操作的回包是否携带营地快照。 */
WANGYI_API bool CampCommandCarriesSnapshot(ECampCommandType Operation);

/**
 * 客户端旧接口适配：把 RequestRemoteCamp 的命令字符串转换为强类型请求。
 * 这是迁移期的兼容层，UI 仍可调用原有入口。
 */
WANGYI_API bool CampCommandFromLegacy(const FString& Command, int32 RequestId,
    FCampCommandRequest& OutRequest, FString& OutError);

/**
 * 服务端适配：把强类型请求转换回 URaidAccountSave::RunCampCommand 需要的参数。
 * 底层存档、交易和背包算法在本阶段保持不变。
 */
WANGYI_API bool CampCommandToLegacyArgs(const FCampCommandRequest& Request,
    TArray<FString>& OutArgs, FString& OutError);
