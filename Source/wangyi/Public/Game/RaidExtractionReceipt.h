#pragma once

#include "GameFramework/SaveGame.h"
#include "Inventory/ItemTypes.h"
#include "RaidExtractionReceipt.generated.h"

// 子服只写一次的撤离凭据。由账号服务消费时，以对局和席位为幂等键。
UCLASS()
class WANGYI_API URaidExtractionReceipt : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() FGuid RaidId;
    UPROPERTY() FGuid AccountId;
    UPROPERTY() int32 Seat = INDEX_NONE;
    UPROPERTY() uint8 Outcome = 0;
    UPROPERTY() TArray<FInventoryItem> ExtractedItems;
    /** true 表示 FinalPack/FinalSafe 是完整布局，即使为空也有效；旧凭据为 false。 */
    UPROPERTY() bool bHasFinalSnapshot = false;
    /** 撤离/死亡时的最终携带布局；保留 UID、坐标、旋转、装备槽。 */
    UPROPERTY() TArray<FInventoryItem> FinalPack;
    /** 最终保险箱布局；死亡时也保留。 */
    UPROPERTY() TArray<FInventoryItem> FinalSafe;

    UPROPERTY() TMap<FName,int32> Kills;
    UPROPERTY() FString ClaimTicket;

    bool SaveOnce();
    static const URaidExtractionReceipt* Load(const FGuid& Raid, int32 Seat);
};
