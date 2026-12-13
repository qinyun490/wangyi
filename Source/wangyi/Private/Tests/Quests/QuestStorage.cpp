#include "Gameplay/RaidDesign.h"
#include "Quests/RuinsQuests.h"
#include "Quests/CampNetworkComponent.h"
#include "Game/RaidAccountSave.h"
#include "Quests/CampResident.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"

void URuinsQuests::InitStorage()
{
    Warehouse=NewObject<UInventoryComponent>(this);
    Safe=NewObject<UInventoryComponent>(this);
    CampPack=NewObject<UInventoryComponent>(this);
    Warehouse->Slots.Reset();Safe->Slots.Reset();
    Warehouse->GridWidth=8;Warehouse->GridHeight=State->WarehouseRows;
    Safe->GridWidth=3;Safe->GridHeight=3;
    URaidDesign::Capacity(State->Milestones,CampPack,Safe);
    if(State->GridVersion==0)if(auto* D=URaidDesign::Get())Warehouse->GridHeight=FMath::Clamp(D->Rows,4,128);
    auto* Table=NewObject<UDataTable>(this);
    Table->RowStruct=FItemDefinition::StaticStruct();
    Warehouse->ItemTable=Safe->ItemTable=CampPack->ItemTable=Table;
    for(const auto& D:State->ItemCatalog) Table->AddRow(D.ItemID,D);
    if(auto* Definitions=GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();Definitions && Definitions->GetRowStruct()==FItemDefinition::StaticStruct()){
        for(const auto& Row:Definitions->GetRowMap()){
            const auto* D=reinterpret_cast<const FItemDefinition*>(Row.Value);Table->AddRow(D->ItemID,*D);
        }
    }
    if(State->GridVersion==0)
    {
        auto* N=DuplicateObject(State.Get(),this);
        for(const auto& Pair:State->Stash)
        {
            if(!Warehouse->GetDefinition(Pair.Key))
            {
                FItemDefinition D;D.ItemID=Pair.Key;D.DisplayName=FText::FromName(Pair.Key);
                Table->AddRow(D.ItemID,D);N->ItemCatalog.Add(D);
            }
            int Remaining=Pair.Value;
            while(Remaining>0)
            {
                const int Stack=FMath::Min(Remaining,FMath::Max(1,Warehouse->GetItemMaxStack(Pair.Key)));
                if(Warehouse->AddItemAuto(Pair.Key,Stack)==INDEX_NONE){Warehouse->GridHeight++;continue;}
                Remaining-=Stack;
            }
        }
        CampPack->AddItemToSlot(TEXT("SurveyBlade"),0);
        N->PackItems=CampPack->Contents();
        Warehouse->AddItemAuto(TEXT("StoneVest"));
        N->WarehouseRows=Warehouse->GridHeight;N->WarehouseItems=Warehouse->Contents();N->SafeItems=Safe->Contents();
        N->Stash.Reset();N->GridVersion=2;
        if(!Commit(N)) {Error=TEXT("旧仓库尚未迁移，请检查存档写入权限");bWritable=false;}
    }
    // 旧版物品尺寸变化后重新排布，无法放回原容器的物品移至仓库。
    if(State->GridVersion==1 && !UsesRemoteCamp()){
        auto* N=DuplicateObject(State.Get(),this);
        TArray<FInventoryItem> Overflow;
        auto Repack=[&](UInventoryComponent* B,TArray<FInventoryItem>& Items,bool Expand){
            TArray<FInventoryItem> Kept;
            for(auto I:Items){
                if(I.Container==EContainerType::Slot){Kept.Add(I);continue;}
                int W=1,H=1;B->GetItemSize(I.ItemID,W,H);
                if(!B->GetDefinition(I.ItemID) || FMath::Min(W,H)>8){Kept.Add(I);continue;}
                bool Fit=false;
                do {
                    for(int R=0;R<2 && !Fit;++R)
                    for(int Y=0;Y<B->GridHeight && !Fit;++Y)
                    for(int X=0;X<B->GridWidth && !Fit;++X)
                        if(B->CanPlaceInGrid(I.ItemID,R!=0,X,Y)){
                            Fit=true;I.GridX=X;I.GridY=Y;I.bRotated=R!=0;
                        }
                    if(!Fit && Expand)++B->GridHeight;
                }while(!Fit && Expand && B->GridHeight<512);
                if(Fit || Expand){Kept.Add(I);B->LoadContents(Kept);}
                else Overflow.Add(I);
            }
            Items=Kept;
        };
        Repack(Safe,N->SafeItems,false);Repack(CampPack,N->PackItems,false);
        int32 Id=0;for(auto& I:N->WarehouseItems)Id=FMath::Max(Id,I.UID);
        for(auto I:Overflow){I.UID=++Id;N->WarehouseItems.Add(I);}
        Repack(Warehouse,N->WarehouseItems,true);N->WarehouseRows=Warehouse->GridHeight;N->GridVersion=2;
        if(!Commit(N))bWritable=false;
    }
    Warehouse->LoadContents(State->WarehouseItems);
    Safe->LoadContents(State->SafeItems);
    CampPack->LoadContents(State->PackItems);
}
bool URuinsQuests::BeginRun(UInventoryComponent* Bag)
{
    if(!Bag) return false;
    auto* N=DuplicateObject(State.Get(),this);
    // Move ownership out of the durable camp pack before the raid; quitting cannot duplicate a loadout.
    N->PackItems.Reset();
    if(Bag->ItemTable && Bag->ItemTable!=Warehouse->ItemTable)
        for(auto& Pair:Bag->ItemTable->GetRowMap())
        {
            auto* D=reinterpret_cast<const FItemDefinition*>(Pair.Value);
            if(!D || D->ItemID.IsNone())continue;
            Warehouse->ItemTable->AddRow(D->ItemID,*D);
            N->ItemCatalog.RemoveAll([D](const FItemDefinition& Old){return Old.ItemID==D->ItemID;});
            N->ItemCatalog.Add(*D);
        }
    for(const auto* Group:{&State->PackItems,&State->SafeItems})
        for(auto& Item:*Group)if(auto* D=Warehouse->GetDefinition(Item.ItemID);D && !D->AllowRaid){Error=TEXT("请先存入禁止带入遗迹的物品");return false;}
    const auto Loadout=State->PackItems;
    if(!Commit(N))return false;
    URaidDesign::Capacity(State->Milestones,Bag,Safe);
    Bag->ItemTable=Warehouse->ItemTable;
    if(!Loadout.IsEmpty()) Bag->LoadContents(Loadout);
    if(auto* P=Cast<ARuinsMapCharacter>(Bag->GetOwner()))P->ApplyTraining(State->Milestones);
    CampPack->LoadContents({});RunBag=Bag;bRun=true;bSurveyed=false;
    return true;
}
bool URuinsQuests::UsesRemoteCamp() const
{
    if (bServerCampTransaction || !Hub() || FParse::Param(FCommandLine::Get(), TEXT("SoloRaid"))) return false;
    // 只有真实的客户端连接才具备服务器 RPC 通道。单进程模式下 -ServerCamp /
    // -RaidMatchUrl 曾用于直接访问 HTTP 营地服务；改为 RPC 后这两个参数只用于
    // 注册端点，不能再静默退化为本地权威，因此明确告警而不是假装联机。
    if (GetWorld() && GetWorld()->GetNetMode() == NM_Client) return true;
    bool bLegacy = FParse::Param(FCommandLine::Get(), TEXT("ServerCamp"));
    FString Endpoint;
    if (!bLegacy) bLegacy = FParse::Value(FCommandLine::Get(), TEXT("RaidMatchUrl="), Endpoint);
    if (bLegacy && !bLegacyCampWarningLogged)
    {
        bLegacyCampWarningLogged = true;
        UE_LOG(LogTemp, Warning, TEXT("旧参数 -ServerCamp/-RaidMatchUrl 仅用于账号注册；营地业务已改为 UE RPC，请使用真实客户端连接专用服务器。"));
    }
    return false;
}

void URuinsQuests::BindCampNetwork(UCampNetworkComponent* Network)
{
    if (CampNetwork.Get() == Network) return;
    CancelCampNetworkRequests(TEXT("营地会话已更换"));
    CampNetwork = Network;
    // 新的 Pawn 可能来自另一次登录，旧版本缓存不能作为增量基线。
    RemoteCampRevision = INDEX_NONE;
}

void URuinsQuests::UnbindCampNetwork(UCampNetworkComponent* Network)
{
    if (CampNetwork.Get() != Network) return;
    CampNetwork.Reset();
    RemoteCampRevision = INDEX_NONE;
    // 地图切换期间不触发界面回调，只清空等待状态，避免访问已经销毁的界面。
    CampRequests.Reset();
    bRemotePending = false;
    Error = TEXT("营地连接已断开");
}

void URuinsQuests::CancelCampNetworkRequests(const FString& Reason)
{
    if (CampRequests.IsEmpty() && !bRemotePending) return;
    CampRequests.Reset();
    bRemotePending = false;
    Error = Reason;
    OnRemoteCampChanged.Broadcast();
}

void URuinsQuests::ResetCampNetworkState()
{
    CampRequests.Reset();
    bRemotePending = false;
    RemoteCampRevision = INDEX_NONE;
}

static void ApplyCampInventory(UInventoryComponent& Bag, const TArray<FInventoryItem>& Items,
    const TArray<int32>& Removed, bool bDelta)
{
    if (!bDelta)
    {
        Bag.LoadContents(Items);
        return;
    }
    if (Items.IsEmpty() && Removed.IsEmpty()) return;

    auto Current = Bag.Contents();
    TSet<int32> Replaced;
    for (const auto& Item : Items) Replaced.Add(Item.UID);
    for (const int32 Uid : Removed) Replaced.Add(Uid);
    Current.RemoveAll([&Replaced](const FInventoryItem& Item) { return Replaced.Contains(Item.UID); });
    Current.Append(Items);
    Bag.LoadContents(Current);
}

bool URuinsQuests::ApplyCampSnapshot(const FCampCommandResponse& Response)
{
    FRaidCampSnapshot Remote;
    CampSnapshotFromNetwork(Response.Snapshot, Remote);
    const bool bDelta = Remote.DeltaBaseRevision != INDEX_NONE;
    if (bDelta && Remote.DeltaBaseRevision != RemoteCampRevision)
    {
        // 客户端基线落后：服务端已发送的是相对其他版本的增量，不能直接合并。
        // 丢弃本次数据，由调用方立即请求完整快照。
        RemoteCampRevision = INDEX_NONE;
        return false;
    }

    RemoteCampRevision = Remote.Revision;
    State->Milestones=Remote.Milestones;
    URaidDesign::Capacity(State->Milestones,CampPack,Safe);
    State->Credits = Remote.Credits;
    State->WarehouseRows = Remote.WarehouseRows;
    State->ShopLevel = Remote.ShopLevel;
    State->CraftLevel = Remote.CraftLevel;
    State->StorageLevel = Remote.StorageLevel;
    State->Active = Remote.ActiveQuest;
    State->Progress = Remote.QuestProgress;
    State->Completed = MoveTemp(Remote.CompletedQuests);
    Warehouse->GridHeight = Remote.WarehouseRows;
    ApplyCampInventory(*Warehouse, Remote.Warehouse, Remote.RemovedWarehouse, bDelta);
    ApplyCampInventory(*CampPack, Remote.Pack, Remote.RemovedPack, bDelta);
    ApplyCampInventory(*Safe, Remote.Safe, Remote.RemovedSafe, bDelta);
    return true;
}

bool URuinsQuests::RequestRemoteCamp(const FString& Command, FSimpleDelegate Complete)
{
    if (!UsesRemoteCamp() || !State) return false;

    FCampCommandRequest Request;
    FString ParseError;
    if (!CampCommandFromLegacy(Command, 0, Request, ParseError))
    {
        Error = ParseError;
        return false;
    }
    // 与迁移前一致：同一时间只允许一个营地业务请求，避免同一批 UI 操作并发提交。
    if (bRemotePending) return false;
    auto* Network = CampNetwork.Get();
    if (!Network)
    {
        Error = TEXT("尚未连接营地服务器");
        return false;
    }
    if (Request.Operation == ECampCommandType::View && RemoteCampRevision != INDEX_NONE)
        Request.ExpectedRevision = RemoteCampRevision;

    Request.RequestId = Network->AllocateRequestId();
    FPendingCampRequest Pending;
    Pending.Complete = Complete;
    CampRequests.Add(Request.RequestId, MoveTemp(Pending));

    if (!Network->SubmitCommand(Request))
    {
        CampRequests.Remove(Request.RequestId);
        Error = TEXT("无法提交营地请求");
        return false;
    }
    bRemotePending = true;
    Error = TEXT("正在等待营地服务器");
    return true;
}

bool URuinsQuests::HandleCampNetworkResponse(const FCampCommandResponse& Response)
{
    if (!UsesRemoteCamp() || !State) return false;

    // 只有营地业务命令才占用"同一时间一个请求"的闸门；设施打开、结算领取不占。
    if (CampRequests.Contains(Response.RequestId)) bRemotePending = false;
    const bool bCarriesSnapshot = Response.bHasSnapshot && CampCommandCarriesSnapshot(Response.Operation);
    const bool bApplied = bCarriesSnapshot && ApplyCampSnapshot(Response);

    // 结算领取没有营地快照，错误文本由领取方自己解释，不覆盖仓库/交易界面提示。
    // 其他响应无论成功失败都以服务器返回为准，成功后清空旧的“正在等待”提示。
    if (Response.Operation != ECampCommandType::ClaimRaidResult) Error = Response.Error;

    const bool bNeedsFullSnapshot = bCarriesSnapshot && !bApplied;
    FPendingCampRequest Pending;
    if (CampRequests.RemoveAndCopyValue(Response.RequestId, Pending))
    {
        FSimpleDelegate Done = Pending.Complete;
        Done.ExecuteIfBound();
    }
    if (bNeedsFullSnapshot) RequestRemoteCamp(TEXT("view"));
    OnRemoteCampChanged.Broadcast();
    return bCarriesSnapshot ? bApplied : Response.bSuccess;
}

bool URuinsQuests::RememberRaidAccount(const FGuid& Credential, bool bAllowSwitch)
{
    if (!State || !Credential.IsValid()) return false;
    if (State->RaidAccountCredential == Credential) return true;
    if (State->RaidAccountCredential.IsValid() && !bAllowSwitch) return false;
    auto* Next = DuplicateObject(State.Get(), this);
    Next->RaidAccountCredential = Credential;
    Next->LatestRaidClaim.Reset();
    Next->LatestRaidReconnect.Reset();
    if (!Commit(Next)) return false;
    // 换了账号，旧账号的营地版本不能作为新会话的增量基线。
    RemoteCampRevision = INDEX_NONE;
    return true;
}

bool URuinsQuests::RememberRaidClaim(const FString& Claim, const FString& Reconnect)
{
    if (!Hub() || !State || State->PendingRaidClaims.Num() >= 64) return false;
    if (State->PendingRaidClaims.Contains(Claim)) return true;
    auto* Next = DuplicateObject(State.Get(), this);
    Next->PendingRaidClaims.Add(Claim);
    Next->LatestRaidClaim = Claim;
    Next->LatestRaidReconnect = Reconnect;
    return Commit(Next);
}

bool URuinsQuests::ImportRaidClaim(const FString& Claim, const TArray<TPair<FName, int32>>& Loot)
{
    if (!Hub() || !State || !Warehouse || !State->PendingRaidClaims.Contains(Claim)) return false;
    if (UsesRemoteCamp())
    {
        auto* Next = DuplicateObject(State.Get(), this);
        Next->PendingRaidClaims.Remove(Claim);
        if (Next->LatestRaidClaim == Claim)
        {
            Next->LatestRaidClaim.Reset();
            Next->LatestRaidReconnect.Reset();
        }
        if (!Commit(Next)) return false;
        RequestRemoteCamp(TEXT("view"));
        return true;
    }
    auto* Next = DuplicateObject(State.Get(), this);
    auto* Trial = NewObject<UInventoryComponent>(this);
    Trial->Slots.Reset();
    Trial->GridWidth = Warehouse->GridWidth;
    Trial->GridHeight = Warehouse->GridHeight;
    Trial->ItemTable = Warehouse->ItemTable;
    Trial->LoadContents(Warehouse->Contents());
    for (const auto& Pair : Loot)
    {
        if (!Trial->GetDefinition(Pair.Key) || Pair.Value <= 0 ||
            Pair.Value > Trial->GetItemMaxStack(Pair.Key) ||
            Trial->AddItemAuto(Pair.Key, Pair.Value) == INDEX_NONE) return false;
    }

    Next->WarehouseItems = Trial->Contents();
    Next->PendingRaidClaims.Remove(Claim);
    if (Next->LatestRaidClaim == Claim)
    {
        Next->LatestRaidClaim.Reset();
        Next->LatestRaidReconnect.Reset();
    }
    if (!Commit(Next)) return false;
    Warehouse->LoadContents(Next->WarehouseItems);
    return true;
}

bool URuinsQuests::SaveStorage()
{
    auto* N=DuplicateObject(State.Get(),this);
    N->SafeItems=Safe->Contents();
    if(Hub()){N->PackItems=CampPack->Contents();N->WarehouseItems=Warehouse->Contents();}
    return Commit(N);
}
bool URuinsQuests::TransferItem(UInventoryComponent* From,int32 UID,UInventoryComponent* To,bool Rotated,FIntPoint Cell,int32 Slot)
{
    if (UsesRemoteCamp())
    {
        const TArray<UInventoryComponent*> Bags = {Warehouse, CampPack, Safe};
        const int32 FromIndex = Bags.IndexOfByKey(From), ToIndex = Bags.IndexOfByKey(To);
        if (FromIndex == INDEX_NONE || ToIndex == INDEX_NONE) return false;
        if (Slot != INDEX_NONE) Cell = FIntPoint::ZeroValue;
        RequestRemoteCamp(FString::Printf(TEXT("move|%d|%d|%d|%d|%d|%d|%d|%d"),
            RemoteCampRevision, FromIndex, ToIndex, UID, Rotated ? 1 : 0, Cell.X, Cell.Y, Slot));
        return false;
    }
    auto* Player=RunBag.IsValid()?Cast<ARuinsMapCharacter>(RunBag->GetOwner()):nullptr;
    auto Allowed=[this,Player](UInventoryComponent* C)
    {
        return C && (Hub() ? C==Safe || C==Warehouse || C==CampPack : bRun && (C==RunBag.Get() || C==Safe || (Player && Player->CanUseLoot(C))));
    };
    if(!Allowed(From) || !Allowed(To))return false;
    FInventoryItem Held;
    if(To==Safe && From->FindItem(UID,Held))if(auto* D=From->GetDefinition(Held.ItemID);D && !D->AllowSafe)return false;
    const auto Before=From->Contents(),Other=To->Contents();
    if(Cast<ARaidGroundLoot>(To->GetOwner()))return false;
    if (!To->MoveDraggedItem(From,UID,Rotated,Cell,Slot)) return false;
    if((Hub() || From==Safe || To==Safe) && !SaveStorage()){
        From->LoadContents(Before);if(From!=To)To->LoadContents(Other);return false;
    }
    for(auto* Bag:{From,To}){
        if(auto* Chest=Cast<AExtractionChest>(Bag->GetOwner()))Chest->SyncLoot();
        if(auto* Ground=Cast<ARaidGroundLoot>(Bag->GetOwner()))Ground->Sync();
    }
    return true;
}
bool URuinsQuests::DepositAll()
{
    if (UsesRemoteCamp())
    {
        RequestRemoteCamp(FString::Printf(TEXT("deposit|%d"), RemoteCampRevision));
        return false;
    }
    if(!Hub())return false;
    const auto Before=CampPack->Contents(),Other=Warehouse->Contents();
    for(const auto& I:Before) if(I.Container==EContainerType::Grid) Warehouse->AutoTransfer(CampPack,I.UID);
    if(SaveStorage())return true;
    CampPack->LoadContents(Before);Warehouse->LoadContents(Other);return false;
}





