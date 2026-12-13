#pragma once

#include "GameFramework/SaveGame.h"
#include "Inventory/ItemTypes.h"
#include "RaidAccountSave.generated.h"

USTRUCT()
struct FRaidCampSnapshot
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
    UPROPERTY() TSet<FName> CompletedQuests;
    UPROPERTY() FString Issue;
};

// 大厅是唯一写入方。密码凭据只用于定位自己的账号档案。
UCLASS()
class URaidAccountSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() FGuid AccountId;
    UPROPERTY() TMap<FName, int32> RaidMaterials;
    UPROPERTY() TArray<FInventoryItem> PendingWarehouseLoot;
    UPROPERTY() TSet<FString> AppliedResults;

    UPROPERTY() int32 CampRevision = 0;
    UPROPERTY() TArray<uint8> CampData;
    UPROPERTY() FGuid LockedRaid;
    UPROPERTY() int32 LockedSeat = INDEX_NONE;
    UPROPERTY() FString LockedTicket;
    UPROPERTY() FDateTime LockedAtUtc;
    UPROPERTY() TArray<FInventoryItem> LockedPack;
    UPROPERTY() TArray<FInventoryItem> LockedSafe;
    UPROPERTY() bool bHasLockedSafe = false;
    /** 已开局但子服崩溃且无结算凭据：保留锁定，等待人工/后续凭据，不自动复制或清空资产。 */
    UPROPERTY() bool bRecoveryPending = false;
    UPROPERTY() FString RecoveryIssue;

    bool LockPack(const FGuid& Credential, UGameInstance* Instance, const FGuid& Raid, int32 Seat,
        const FString& Ticket, FRaidCampSnapshot& Snapshot);
    bool RecoverPack(const FGuid& Credential, bool bRoomManaged, bool bRoomExited = false);
    bool RefundPack(const FGuid& Credential, const FGuid& Raid);

    bool RunCampCommand(const FGuid& Credential, UGameInstance* Instance, TConstArrayView<FString> Command,
        FRaidCampSnapshot& Snapshot);

    static URaidAccountSave* Create(FGuid& Credential);
    static URaidAccountSave* Load(const FGuid& Credential);
    bool ApplyResult(const FGuid& Credential, const class URaidExtractionReceipt& Receipt);
private:
    friend class FRaidPackRecoveryTest;
    bool Save(const FGuid& Credential, bool bReplace);
    void ClearPackLock();
};
