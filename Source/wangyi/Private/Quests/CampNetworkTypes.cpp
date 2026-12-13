#include "Quests/CampNetworkTypes.h"
#include "Game/RaidAccountSave.h"
#include "Quests/CampCommerce.h"

void CampSnapshotToNetwork(const FRaidCampSnapshot& Source, FCampNetworkSnapshot& Target)
{
    Target.Revision = Source.Revision;
    Target.DeltaBaseRevision = Source.DeltaBaseRevision;
    Target.Credits = Source.Credits;
    Target.WarehouseRows = Source.WarehouseRows;
    Target.Milestones=Source.Milestones;
    Target.ShopLevel = Source.ShopLevel;
    Target.CraftLevel = Source.CraftLevel;
    Target.StorageLevel = Source.StorageLevel;
    Target.Warehouse = Source.Warehouse;
    Target.Pack = Source.Pack;
    Target.Safe = Source.Safe;
    Target.RemovedWarehouse = Source.RemovedWarehouse;
    Target.RemovedPack = Source.RemovedPack;
    Target.RemovedSafe = Source.RemovedSafe;
    Target.ActiveQuest = Source.ActiveQuest;
    Target.QuestProgress = Source.QuestProgress;
    // TSet 不能直接作为 RPC 字段，转为数组后由客户端还原。
    Target.CompletedQuests = Source.CompletedQuests.Array();
    Target.Issue = Source.Issue;
}

void CampSnapshotFromNetwork(const FCampNetworkSnapshot& Source, FRaidCampSnapshot& Target)
{
    Target.Revision = Source.Revision;
    Target.DeltaBaseRevision = Source.DeltaBaseRevision;
    Target.Credits = Source.Credits;
    Target.WarehouseRows = Source.WarehouseRows;
    Target.Milestones=Source.Milestones;
    Target.ShopLevel = Source.ShopLevel;
    Target.CraftLevel = Source.CraftLevel;
    Target.StorageLevel = Source.StorageLevel;
    Target.Warehouse = Source.Warehouse;
    Target.Pack = Source.Pack;
    Target.Safe = Source.Safe;
    Target.RemovedWarehouse = Source.RemovedWarehouse;
    Target.RemovedPack = Source.RemovedPack;
    Target.RemovedSafe = Source.RemovedSafe;
    Target.ActiveQuest = Source.ActiveQuest;
    Target.QuestProgress = Source.QuestProgress;
    Target.CompletedQuests.Reset();
    Target.CompletedQuests.Reserve(Source.CompletedQuests.Num());
    for (const FName& Quest : Source.CompletedQuests) Target.CompletedQuests.Add(Quest);
    Target.Issue = Source.Issue;
}

bool CampCommandCarriesSnapshot(ECampCommandType Operation)
{
    switch (Operation)
    {
    case ECampCommandType::View:
    case ECampCommandType::OpenStation:
    case ECampCommandType::MoveItem:
    case ECampCommandType::DepositAll:
    case ECampCommandType::UpgradeFacility:
    case ECampCommandType::CampOrder:
    case ECampCommandType::AcceptQuest:
    case ECampCommandType::AbandonQuest:
    case ECampCommandType::DeliverQuest:
        return true;
    default:
        return false;
    }
}

bool CampCommandFromLegacy(const FString& Command, int32 RequestId,
    FCampCommandRequest& OutRequest, FString& OutError)
{
    OutRequest = FCampCommandRequest();
    OutRequest.RequestId = RequestId;
    OutError.Reset();

    TArray<FString> Parts;
    Command.ParseIntoArray(Parts, TEXT("|"), false);
    if (Parts.IsEmpty())
    {
        OutError = TEXT("营地命令为空");
        return false;
    }

    auto ParseInt = [&Parts](int32 Index, int32& Value)
    {
        return Parts.IsValidIndex(Index) && LexTryParseString(Value, *Parts[Index]);
    };
    auto Fail = [&OutError](const TCHAR* Reason)
    {
        OutError = Reason;
        return false;
    };

    const FString& Operation = Parts[0];
    if (Operation == TEXT("view"))
    {
        OutRequest.Operation = ECampCommandType::View;
        if (Parts.Num() > 1 && !ParseInt(1, OutRequest.ExpectedRevision))
            return Fail(TEXT("营地版本参数无效"));
        return true;
    }

    if (Operation == TEXT("move") && Parts.Num() == 9)
    {
        OutRequest.Operation = ECampCommandType::MoveItem;
        int32 From = 0, To = 0, Rotated = 0, CellX = 0, CellY = 0;
        if (!ParseInt(1, OutRequest.ExpectedRevision) || !ParseInt(2, From) || !ParseInt(3, To) ||
            !ParseInt(4, OutRequest.ItemUID) || !ParseInt(5, Rotated) || !ParseInt(6, CellX) ||
            !ParseInt(7, CellY) || !ParseInt(8, OutRequest.SlotIndex))
            return Fail(TEXT("移动物品参数无效"));
        if (From < 0 || From > 2 || To < 0 || To > 2 || Rotated < 0 || Rotated > 1)
            return Fail(TEXT("移动物品参数越界"));
        OutRequest.FromContainer = uint8(From);
        OutRequest.ToContainer = uint8(To);
        OutRequest.bRotated = Rotated != 0;
        OutRequest.Cell = FIntPoint(CellX, CellY);
        return true;
    }

    if (Operation == TEXT("deposit") && Parts.Num() == 2)
    {
        OutRequest.Operation = ECampCommandType::DepositAll;
        return ParseInt(1, OutRequest.ExpectedRevision) ? true : Fail(TEXT("入库参数无效"));
    }

    if (Operation == TEXT("order") && Parts.Num() == 6)
    {
        OutRequest.Operation = ECampCommandType::CampOrder;
        int32 Action = 0;
        if (!ParseInt(1, OutRequest.ExpectedRevision) || !ParseInt(2, Action) ||
            !ParseInt(3, OutRequest.CatalogIndex) || !ParseInt(4, OutRequest.ItemUID) ||
            !ParseInt(5, OutRequest.Quantity))
            return Fail(TEXT("交易参数无效"));
        if (Action < 0 || Action > 2)
            return Fail(TEXT("交易操作无效"));
        OutRequest.OrderAction = uint8(Action);
        return true;
    }

    if (Operation == TEXT("upgrade") && Parts.Num() == 3)
    {
        OutRequest.Operation = ECampCommandType::UpgradeFacility;
        int32 Facility = 0;
        if (!ParseInt(1, OutRequest.ExpectedRevision) || !ParseInt(2, Facility))
            return Fail(TEXT("升级参数无效"));
        if (Facility < 0 || Facility > 2)
            return Fail(TEXT("升级设施无效"));
        OutRequest.Facility = uint8(Facility);
        return true;
    }

    if (Operation == TEXT("accept") && Parts.Num() == 3)
    {
        OutRequest.Operation = ECampCommandType::AcceptQuest;
        if (!ParseInt(1, OutRequest.ExpectedRevision) || Parts[2].IsEmpty())
            return Fail(TEXT("接取委托参数无效"));
        OutRequest.TargetId = FName(*Parts[2]);
        return true;
    }

    if ((Operation == TEXT("abandon") || Operation == TEXT("deliver")) && Parts.Num() == 2)
    {
        OutRequest.Operation = Operation == TEXT("abandon") ? ECampCommandType::AbandonQuest : ECampCommandType::DeliverQuest;
        return ParseInt(1, OutRequest.ExpectedRevision) ? true : Fail(TEXT("委托参数无效"));
    }

    return Fail(TEXT("未知或不完整的营地命令"));
}

bool CampCommandToLegacyArgs(const FCampCommandRequest& Request,
    TArray<FString>& OutArgs, FString& OutError)
{
    OutArgs.Reset();
    OutError.Reset();

    const auto Number = [](int32 Value) { return FString::FromInt(Value); };
    const bool bValidRevision = Request.ExpectedRevision >= 0;

    switch (Request.Operation)
    {
    case ECampCommandType::View:
        OutArgs.Add(TEXT("view"));
        if (Request.ExpectedRevision >= 0) OutArgs.Add(Number(Request.ExpectedRevision));
        return true;

    case ECampCommandType::MoveItem:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        if (Request.FromContainer > uint8(ECampContainer::Safe) ||
            Request.ToContainer > uint8(ECampContainer::Safe) ||
            Request.ItemUID < 0 || Request.Cell.X < 0 || Request.Cell.Y < 0 ||
            Request.SlotIndex < INDEX_NONE)
        {
            OutError = TEXT("移动物品参数越界");
            return false;
        }
        OutArgs = {TEXT("move"), Number(Request.ExpectedRevision), Number(Request.FromContainer),
            Number(Request.ToContainer), Number(Request.ItemUID), Request.bRotated ? TEXT("1") : TEXT("0"),
            Number(Request.Cell.X), Number(Request.Cell.Y), Number(Request.SlotIndex)};
        return true;

    case ECampCommandType::DepositAll:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        OutArgs = {TEXT("deposit"), Number(Request.ExpectedRevision)};
        return true;

    case ECampCommandType::UpgradeFacility:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        if (Request.Facility > uint8(ECampFacility::Storage)) { OutError = TEXT("升级设施无效"); return false; }
        OutArgs = {TEXT("upgrade"), Number(Request.ExpectedRevision), Number(Request.Facility)};
        return true;

    case ECampCommandType::CampOrder:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        if (Request.OrderAction > uint8(ECampAction::Sell) || Request.CatalogIndex < 0 ||
            Request.Quantity < 1 || Request.Quantity > 999)
        {
            OutError = TEXT("交易参数越界");
            return false;
        }
        OutArgs = {TEXT("order"), Number(Request.ExpectedRevision), Number(Request.OrderAction),
            Number(Request.CatalogIndex), Number(Request.ItemUID), Number(Request.Quantity)};
        return true;

    case ECampCommandType::AcceptQuest:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        if (Request.TargetId.IsNone() || Request.TargetId.ToString().Len() > 64)
        {
            OutError = TEXT("委托标识无效");
            return false;
        }
        OutArgs = {TEXT("accept"), Number(Request.ExpectedRevision), Request.TargetId.ToString()};
        return true;

    case ECampCommandType::AbandonQuest:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        OutArgs = {TEXT("abandon"), Number(Request.ExpectedRevision)};
        return true;

    case ECampCommandType::DeliverQuest:
        if (!bValidRevision) { OutError = TEXT("缺少营地版本"); return false; }
        OutArgs = {TEXT("deliver"), Number(Request.ExpectedRevision)};
        return true;

    default:
        // OpenStation / CloseStation / ClaimRaidResult 由 AQuestHubMode 单独处理，不复用 RunCampCommand。
        OutError = TEXT("该操作不经过营地命令适配器");
        return false;
    }
}
