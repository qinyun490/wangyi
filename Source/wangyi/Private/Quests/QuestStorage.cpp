#include "Quests/RuinsQuests.h"
#include "Quests/CampResident.h"
#include "Game/RaidAccountSave.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "JsonObjectConverter.h"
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
        Safe->AddItemAuto(TEXT("SurveyBlade"));
        Warehouse->AddItemAuto(TEXT("StoneVest"));
        N->WarehouseRows=Warehouse->GridHeight;N->WarehouseItems=Warehouse->Contents();N->SafeItems=Safe->Contents();
        N->Stash.Reset();N->GridVersion=1;
        if(!Commit(N)) {Error=TEXT("旧仓库尚未迁移，请检查存档写入权限");bWritable=false;}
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
    const auto Loadout=State->PackItems;
    if(!Commit(N))return false;
    Bag->ItemTable=Warehouse->ItemTable;
    if(!Loadout.IsEmpty()) Bag->LoadContents(Loadout);
    CampPack->LoadContents({});RunBag=Bag;bRun=true;bSurveyed=false;
    return true;
}
bool URuinsQuests::UsesRemoteCamp() const
{
    if (bServerCampTransaction || !Hub() || FParse::Param(FCommandLine::Get(), TEXT("SoloRaid"))) return false;
    FString Endpoint;
    return GetWorld()->GetNetMode() == NM_Client || FParse::Param(FCommandLine::Get(), TEXT("ServerCamp")) ||
        FParse::Value(FCommandLine::Get(), TEXT("RaidMatchUrl="), Endpoint);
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

bool URuinsQuests::RequestRemoteCamp(const FString& Command, FSimpleDelegate Complete)
{
    if (!UsesRemoteCamp() || !State || bRemotePending) return false;
    auto Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(ACampResident::MatchEndpoint());
    Request->SetVerb(TEXT("POST"));
    Request->SetHeader(TEXT("Content-Type"), TEXT("text/plain"));
    Request->SetTimeout(6.f);
    const bool bRegister = !State->RaidAccountCredential.IsValid();
    const FString Payload = Command == TEXT("view") && RemoteCampRevision != INDEX_NONE ?
        FString::Printf(TEXT("view|%d"), RemoteCampRevision) : Command;
    Request->SetContentAsString(bRegister ? TEXT("register") :
        TEXT("camp|") + State->RaidAccountCredential.ToString(EGuidFormats::Digits) + TEXT("|") + Payload);
    Error = TEXT("正在等待营地服务器");
    Request->OnProcessRequestComplete().BindWeakLambda(this,
        [this, Command, Complete, bRegister](FHttpRequestPtr, FHttpResponsePtr Response, bool bSuccess)
    {
        bRemotePending = false;
        if (!UsesRemoteCamp()) return;
        const FString Body = bSuccess && Response && Response->GetResponseCode() == 200 ?
            Response->GetContentAsString() : FString();
        if (bRegister)
        {
            FGuid Credential;
            if (Body.StartsWith(TEXT("registered|")) && FGuid::ParseExact(Body.Mid(11), EGuidFormats::Digits, Credential) &&
                RememberRaidAccount(Credential))
            {
                RequestRemoteCamp(Command, Complete);
                return;
            }
        }

        FRaidCampSnapshot Remote;
        if (bRegister || !Body.StartsWith(TEXT("{")) ||
            !FJsonObjectConverter::JsonObjectStringToUStruct(Body, &Remote, 0, 0))
            Error = TEXT("营地服务器不可用，请重试");
        else
        {
            const bool bDelta = Remote.DeltaBaseRevision != INDEX_NONE;
            if (bDelta && Remote.DeltaBaseRevision != RemoteCampRevision)
            {
                RemoteCampRevision = INDEX_NONE;
                RequestRemoteCamp(TEXT("view"), Complete);
                return;
            }
            Error = Remote.Issue;
            RemoteCampRevision = Remote.Revision;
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
            Complete.ExecuteIfBound();
        }
        OnRemoteCampChanged.Broadcast();
    });
    bRemotePending = Request->ProcessRequest();
    if (!bRemotePending) Error = TEXT("营地服务器不可用，请重试");
    return bRemotePending;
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
    return Commit(Next);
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




