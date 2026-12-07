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

    UPROPERTY() FString ClaimTicket;

    bool SaveOnce();
    static const URaidExtractionReceipt* Load(const FGuid& Raid, int32 Seat);
};
