#include "Quests/CampCommerce.h"
#include "Gameplay/RaidDesign.h"
#include "Quests/RuinsQuests.h"
#include "Inventory/InventoryComponent.h"

namespace
{
bool SameItems(const TArray<FInventoryItem>& A,const TArray<FInventoryItem>& B)
{
    if(A.Num()!=B.Num()) return false;
    for(int32 Index=0;Index<A.Num();++Index)
        if(!FInventoryItem::StaticStruct()->CompareScriptStruct(&A[Index],&B[Index],0)) return false;
    return true;
}
}

FCampQuote URuinsQuests::QuoteCamp(const FCampOrder& Order) const
{
    FCampQuote Q;
    auto Fail=[&](FString Reason){Q.Issue=MoveTemp(Reason);return Q;};
    if(!Hub() || !Warehouse || !State) return Fail(TEXT("请返回营地"));
    if(Order.Quantity<1 || Order.Quantity>99) return Fail(TEXT("每次可选 1 至 99 份"));
    const auto* Catalog=URaidDesign::Catalog();
    Q.Credits=State->Credits;
    Q.Items=Warehouse->GetGridItems();
    FName Product;
    int64 Output=Order.Quantity;
    if(Order.Action==ECampAction::Craft)
    {
        if(!Catalog->Recipes.IsValidIndex(Order.Index)) return Fail(TEXT("请选择配方"));
        const auto& Recipe=Catalog->Recipes[Order.Index];
        Product=Recipe.Product;
        if(auto Reason=Recipe.Gate.Check(State);!Reason.IsEmpty())return Fail(Reason);
        if(Recipe.Product=="ServiceGear"){
            if(Order.Quantity!=1)return Fail(TEXT("每次维护一件"));
            auto* Worn=Q.Items.FindByPredicate([&](auto& I){
                auto* V=Warehouse->GetDefinition(I.ItemID);
                auto* G=V?V->Gear.LoadSynchronous():nullptr;
                return G && ((I.Energy>=0 && I.Energy<G->MaxEnergy) || (I.Durability>=0 && I.Durability<G->Life));
            });
            if(!Worn)return Fail(TEXT("请先将需要维护的装备存入仓库"));
            auto* Gear=Warehouse->GetDefinition(Worn->ItemID)->Gear.LoadSynchronous();
            if(Gear->Fee<0 || Q.Credits<Gear->Fee)return Fail(TEXT("维护费用不足"));
            auto* Fuel=Q.Items.FindByPredicate([&](auto& I){return I.ItemID==Gear->Fuel && I.StackCount>0 && I.UID!=Worn->UID;});
            if(!Fuel)return Fail(TEXT("缺少充能材料"));
            Worn->Energy=Gear->MaxEnergy;Worn->Durability=Gear->Life;
            Q.Added.Add(Worn->UID,0);Q.Consumed.Add(Fuel->UID,1);
            --Fuel->StackCount; Q.Credits-=Gear->Fee;
            Q.Items.RemoveAll([](const auto& I){return I.StackCount<=0;});
            return Q;
        }
        if(auto* L=URaidDesign::Lesson(Order.Index)){
            if(L->Stat.IsNone() || L->Rank!=URaidDesign::Level(State->Milestones,L->Stat)+1 || Order.Quantity!=1)
                return Fail(TEXT("仅能逐级训练，一次一级"));
            Q.Training=L->Stat;Q.Rank=L->Rank;
        }
        const int64 Fee=int64(Recipe.Fee)*Order.Quantity;
        if(Fee<0 || Fee>Q.Credits)return Fail(TEXT("委托币不足"));
        Q.Credits-=Fee;
        if(Recipe.Yield<1 || Recipe.Materials.IsEmpty()) return Fail(TEXT("配方缺少有效的产量或材料"));
        Output*=Recipe.Yield;
        for(const auto& Cost:Recipe.Materials)
        {
            const auto* Material=Warehouse->GetDefinition(Cost.Item);
            if(Cost.Count<1 || !Material) return Fail(TEXT("配方材料配置无效"));
            int64 Need=int64(Q.Training.IsNone()?IngredientCount(Cost.Count):Cost.Count)*Order.Quantity;
            TArray<int32> Candidates;
            for(int32 I=0;I<Q.Items.Num();++I)
                if(Q.Items[I].ItemID==Cost.Item && Q.Items[I].StackCount>0) Candidates.Add(I);
            Candidates.Sort([&](int32 A,int32 B){
                const auto& L=Q.Items[A];const auto& R=Q.Items[B];
                if(L.StackCount!=R.StackCount) return L.StackCount<R.StackCount;
                return L.GridY!=R.GridY ? L.GridY<R.GridY : L.GridX<R.GridX;
            });
            for(int32 I:Candidates)
            {
                auto& Stack=Q.Items[I];
                const int32 Take=FMath::Min<int64>(Need,Stack.StackCount);
                Q.Consumed.FindOrAdd(Stack.UID)+=Take;
                Stack.StackCount-=Take;
                Need-=Take;
                if(!Need) break;
            }
            if(Need) return Fail(FString::Printf(TEXT("%s 还差 %lld 个"),*Material->DisplayName.ToString(),Need));
        }
    }
    else
    {
        if(!Catalog->Prices.IsValidIndex(Order.Index)) return Fail(TEXT("请选择商品"));
        const auto& Price=Catalog->Prices[Order.Index];
        if(Price.bSellOnly && Order.Action==ECampAction::Buy)return Fail(TEXT("仅回收"));
        Product=Price.Item;
        if(auto Reason=(Order.Action==ECampAction::Sell?Price.SellGate:Price.BuyGate).Check(State);!Reason.IsEmpty())return Fail(Reason);
        if((Order.Action==ECampAction::Buy && Price.Buy<1) || Price.Sell<1 || !Warehouse->GetDefinition(Product)) return Fail(TEXT("商品配置无效"));
        if(Order.Action==ECampAction::Sell)
        {
            int32 Remaining = Order.Quantity;
            for (auto& Stack : Q.Items)
            {
                if (Stack.ItemID != Product || Stack.StackCount <= 0) continue;
                const int32 Take = FMath::Min(Remaining, Stack.StackCount);
                Stack.StackCount -= Take;
                Q.Consumed.Add(Stack.UID, Take);
                Remaining -= Take;
                if (!Remaining) break;
            }
            if (Remaining) return Fail(FString::Printf(TEXT("仓库同类物品还差 %d 个"), Remaining));
            const int64 Balance=int64(Q.Credits)+int64(UnitSalePrice(Price.Sell))*Order.Quantity;
            if(Balance>MAX_int32) return Fail(TEXT("余额达到上限"));
            Q.Credits=Balance;
            Output=0;
        }
        else
        {
            const int64 Total=int64(Price.Buy)*Order.Quantity;
            if(Total>Q.Credits) return Fail(FString::Printf(TEXT("余额不足，还差 %lld 委托币"),Total-Q.Credits));
            Q.Credits-=Total;
        }
    }
    Q.Items.RemoveAll([](const auto& I){return I.StackCount==0;});
    if(!Output) return Q;
    if(!Q.Training.IsNone())return Q;
    if(!Warehouse->GetDefinition(Product)) return Fail(TEXT("找不到产物的物品定义"));
    const int32 Limit=FMath::Max(1,Warehouse->GetItemMaxStack(Product));
    for(auto& Stack:Q.Items)
    {
        if(Stack.ItemID!=Product || Stack.StackCount>=Limit) continue;
        const int32 Add=FMath::Min<int64>(Output,Limit-Stack.StackCount);
        Q.Added.Add(Stack.UID,Add);
        Stack.StackCount+=Add;
        Output-=Add;
        if(!Output) return Q;
    }
    auto* Grid=NewObject<UInventoryComponent>();
    Grid->ItemTable=Warehouse->ItemTable;
    Grid->GridWidth=Warehouse->GridWidth;
    Grid->GridHeight=Warehouse->GridHeight;
    Grid->ReserveItemUIDsBelow(Warehouse->GetNextItemUID());
    Grid->LoadContents(Q.Items);
    while(Output>0)
    {
        const int32 Stack=FMath::Min<int64>(Limit,Output);
        const int32 UID=Grid->AddItemAuto(Product,Stack);
        if(UID==INDEX_NONE) {
            int W,H;Warehouse->GetItemSize(Product,W,H);
            return Fail(FString::Printf(TEXT("仓库空间不足，需要连续 %d×%d 格，可旋转"),W,H));
        }
        Q.Added.Add(UID,Stack);
        Output-=Stack;
    }
    Q.Items=Grid->GetGridItems();
    return Q;
}

bool URuinsQuests::ConfirmCamp(const FCampOrder& Order,const FCampQuote& Displayed)
{
    if (UsesRemoteCamp())
    {
        RequestRemoteCamp(FString::Printf(TEXT("order|%d|%d|%d|%d|%d"), RemoteCampRevision,
            int32(Order.Action), Order.Index, Order.UID, Order.Quantity));
        return false;
    }
    const FCampQuote Actual=QuoteCamp(Order);
    if(!Actual.Issue.IsEmpty()){Error=Actual.Issue;return false;}
    if(Displayed.Training!=Actual.Training || Displayed.Rank!=Actual.Rank || !Displayed.Issue.IsEmpty() || Actual.Credits!=Displayed.Credits || !SameItems(Actual.Items,Displayed.Items)
       || !Actual.Consumed.OrderIndependentCompareEqual(Displayed.Consumed) || !Actual.Added.OrderIndependentCompareEqual(Displayed.Added))
    {Error=TEXT("仓库或报价已变化，请查看新预览再确认");return false;}
    auto* Next=DuplicateObject(State.Get(),this);
    if(!Actual.Training.IsNone())URaidDesign::Award(Next->Milestones,Actual.Training);
    if(Order.Action==ECampAction::Sell)URaidDesign::Award(Next->Milestones,"Reputation",Actual.Credits-State->Credits);
    if(Order.Action==ECampAction::Craft)for(auto& I:Warehouse->GetGridItems())
        if(int32 Count=Actual.Consumed.FindRef(I.UID))URaidDesign::Award(Next->Milestones,FName(*(TEXT("Give.")+I.ItemID.ToString())),Count);
    Next->Credits=Actual.Credits;
    Next->WarehouseItems=Actual.Items;
    if(!Commit(Next)) return false;
    URaidDesign::Capacity(State->Milestones,CampPack,Safe);
    Warehouse->LoadContents(Actual.Items);
    return true;
}


int32 URuinsQuests::FacilityLevel(ECampFacility Facility) const
{
    if (Facility == ECampFacility::Craft) return State->CraftLevel;
    if (Facility == ECampFacility::Shop) return State->ShopLevel;
    return State->StorageLevel;
}

static int32 FacilityBonus(ECampFacility F,int32 Level,int32 Fallback){
    int32 Sum=0;
    for(int32 L=1;L<FMath::Clamp(Level,1,3);++L){
        const auto* U=URaidDesign::Upgrade(F,L);
        Sum+=U?FMath::Clamp(U->Bonus,0,100):Fallback;
    }
    return Sum;
}
int32 URuinsQuests::UnitSalePrice(int32 Base) const
{
    // Round the upgraded price up so low-value salvage also benefits.
    return FMath::Min<int64>(MAX_int32, (int64(Base)*(100+FacilityBonus(ECampFacility::Shop,State->ShopLevel,10))+99)/100);
}

int32 URuinsQuests::IngredientCount(int32 Base) const
{
    return FMath::Max(1, Base-FacilityBonus(ECampFacility::Craft,State->CraftLevel,1));
}

FString URuinsQuests::UpgradeLabel(ECampFacility Facility) const
{
    const int32 Level=FacilityLevel(Facility);
    const auto* Rule=URaidDesign::Upgrade(Facility,Level);
    const TCHAR* Effect=Facility==ECampFacility::Shop?TEXT("回收加成 %"):Facility==ECampFacility::Craft?TEXT("材料减免"):TEXT("增加行数");
    if (Level>=3) return FString::Printf(TEXT("Lv.%d · 已满级"),Level);
    return FString::Printf(TEXT("Lv.%d → %d · %d 币 · %s +%d"),Level,Level+1,Rule?Rule->Fee:100*Level,Effect,Rule?Rule->Bonus:1);
}

FString URuinsQuests::UpgradeRequirements(ECampFacility Facility) const
{
    const int32 Level=FacilityLevel(Facility);
    if(Level>=3)return UpgradeLabel(Facility);
    auto* Rule=URaidDesign::Upgrade(Facility,Level);
    const auto& Costs=Rule?Rule->Costs:URaidDesign::Catalog()->UpgradeMaterials(Facility,Level);
    TArray<FString> Lines{UpgradeLabel(Facility),TEXT("仓库材料（持有 / 需要）")};
    TArray<FName> Keys;
    Costs.GetKeys(Keys);
    Keys.Sort(FNameLexicalLess());
    for(FName ID:Keys){
        const auto* Def=Warehouse->GetDefinition(ID);
        const FString Name=Def && !Def->DisplayName.IsEmpty()?Def->DisplayName.ToString():ID.ToString();
        int64 Have=0;
        for(const auto& Stack:Warehouse->Contents())if(Stack.ItemID==ID)Have+=Stack.StackCount;
        Lines.Add(FString::Printf(TEXT("%s  %lld / %d"),*Name,Have,Costs[ID]));
    }
    if(Costs.IsEmpty())Lines.Add(TEXT("尚未配置升级材料"));
    return FString::Join(Lines,TEXT("\n"));
}

bool URuinsQuests::UpgradeFacility(ECampFacility Facility)
{
    if (UsesRemoteCamp())
    {
        RequestRemoteCamp(FString::Printf(TEXT("upgrade|%d|%d"), RemoteCampRevision, int32(Facility)));
        return false;
    }
    if (!Hub() || !State || !Warehouse) { Error=TEXT("请返回营地"); return false; }
    const int32 Level=FacilityLevel(Facility);
    if (Level>=3) { Error=TEXT("设施已满级"); return false; }
    auto* Upgrade=URaidDesign::Upgrade(Facility,Level);
    const int32 Fee=Upgrade?Upgrade->Fee:100*Level;
    if (Fee<0 || State->Credits<Fee) { Error=TEXT("委托币不足"); return false; }
    auto* Rule=URaidDesign::Upgrade(Facility,Level);
    const auto& Costs=Rule?Rule->Costs:URaidDesign::Catalog()->UpgradeMaterials(Facility,Level);
    if(Costs.IsEmpty()){Error=TEXT("尚未配置升级材料");return false;}
    auto Items=Warehouse->Contents();
    for(const auto& Cost:Costs){
        const auto* Def=Warehouse->GetDefinition(Cost.Key);
        if(Cost.Key.IsNone() || Cost.Value<=0 || !Def){Error=TEXT("升级材料配置无效");return false;}
        int32 Need=Cost.Value;
        for(auto& Stack:Items){
            if(Stack.ItemID!=Cost.Key || Stack.StackCount<=0)continue;
            const int32 Take=FMath::Min(Need,Stack.StackCount);
            Stack.StackCount-=Take;
            Need-=Take;
            if(!Need)break;
        }
        if(Need){Error=FString::Printf(TEXT("仓库材料不足：%s 还差 %d 个"),*Def->DisplayName.ToString(),Need);return false;}
    }
    Items.RemoveAll([](const FInventoryItem& Stack){return Stack.StackCount==0;});
    auto* Next=DuplicateObject(State.Get(),this);
    Next->WarehouseItems=Items;
    Next->Credits-=Fee;
    switch (Facility)
    {
    case ECampFacility::Shop: ++Next->ShopLevel; break;
    case ECampFacility::Craft: ++Next->CraftLevel; break;
    case ECampFacility::Storage: ++Next->StorageLevel; Next->WarehouseRows+=Rule?FMath::Clamp(Rule->Bonus,0,100):8; break;
    }
    if (!Commit(Next)) return false;
    Warehouse->GridHeight=Next->WarehouseRows;
    Warehouse->LoadContents(Items);
    return true;
}
