#include "Quests/RuinsQuests.h"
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
    // 2026-11-24 合并后修的判空：原写法只判了 Bag->ItemTable，没判 Warehouse->ItemTable，
    // 仓库还没配表时下面 `Warehouse->ItemTable->AddRow(...)` 直接解引用空指针崩。
    // 实测崩点：Automation 跑 Wangyi.Inventory.GridAndDrag 时 FGridStorageTest 调 BeginRun，
    // 整个编辑器进程 EXCEPTION_ACCESS_VIOLATION 挂掉，后面 9 条测试一条都没轮到。
    // 只补"仓库表为空"这一种情况，不改原有语义：背包没表时仍然照旧往下走（第 76 行会让它采用营地表）。
    if(!Warehouse)return false;
    if(Bag->ItemTable&&!Warehouse->ItemTable)Warehouse->ItemTable=Bag->ItemTable;
    if(Bag->ItemTable&&Warehouse->ItemTable&&Bag->ItemTable!=Warehouse->ItemTable)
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
    Bag->ItemTable=Warehouse->ItemTable;
    if(!Loadout.IsEmpty()) Bag->LoadContents(Loadout);
    if(auto* P=Cast<ARuinsMapCharacter>(Bag->GetOwner()))P->ApplyTraining(State->Milestones);
    CampPack->LoadContents({});RunBag=Bag;bRun=true;bSurveyed=false;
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
    if(!Hub())return false;
    const auto Before=CampPack->Contents(),Other=Warehouse->Contents();
    for(const auto& I:Before) if(I.Container==EContainerType::Grid) Warehouse->AutoTransfer(CampPack,I.UID);
    if(SaveStorage())return true;
    CampPack->LoadContents(Before);Warehouse->LoadContents(Other);return false;
}


