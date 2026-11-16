#include "Quests/CampCommerce.h"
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
    const auto* Catalog=GetDefault<UCampCommerceSettings>();
    Q.Credits=State->Credits;
    Q.Items=Warehouse->GetGridItems();
    FName Product;
    int64 Output=Order.Quantity;
    if(Order.Action==ECampAction::Craft)
    {
        if(!Catalog->Recipes.IsValidIndex(Order.Index)) return Fail(TEXT("请选择配方"));
        const auto& Recipe=Catalog->Recipes[Order.Index];
        Product=Recipe.Product;
        if(Recipe.Yield<1 || Recipe.Materials.IsEmpty()) return Fail(TEXT("配方缺少有效的产量或材料"));
        Output*=Recipe.Yield;
        for(const auto& Cost:Recipe.Materials)
        {
            if(Cost.Count<1 || !Warehouse->GetDefinition(Cost.Item)) return Fail(TEXT("配方材料配置无效"));
            int64 Need=int64(Cost.Count)*Order.Quantity;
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
            if(Need) return Fail(FString::Printf(TEXT("材料不足：%s 还差 %lld"),*Cost.Item.ToString(),Need));
        }
    }
    else
    {
        if(!Catalog->Prices.IsValidIndex(Order.Index)) return Fail(TEXT("请选择商品"));
        const auto& Price=Catalog->Prices[Order.Index];
        Product=Price.Item;
        if(Price.Buy<1 || Price.Sell<1 || !Warehouse->GetDefinition(Product)) return Fail(TEXT("商品配置无效"));
        if(Order.Action==ECampAction::Sell)
        {
            auto* Stack=Q.Items.FindByPredicate([&](const auto& I){return I.UID==Order.UID && I.ItemID==Product;});
            if(!Stack || Stack->StackCount<Order.Quantity) return Fail(TEXT("选中堆叠的数量不足"));
            const int64 Balance=int64(Q.Credits)+int64(Price.Sell)*Order.Quantity;
            if(Balance>MAX_int32) return Fail(TEXT("余额达到上限"));
            Q.Credits=Balance;
            Stack->StackCount-=Order.Quantity;
            Q.Consumed.Add(Order.UID,Order.Quantity);
            Output=0;
        }
        else
        {
            const int64 Total=int64(Price.Buy)*Order.Quantity;
            if(Total>Q.Credits) return Fail(TEXT("委托币不足"));
            Q.Credits-=Total;
        }
    }
    Q.Items.RemoveAll([](const auto& I){return I.StackCount==0;});
    if(!Output) return Q;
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
    const FCampQuote Actual=QuoteCamp(Order);
    if(!Actual.Issue.IsEmpty()){Error=Actual.Issue;return false;}
    if(!Displayed.Issue.IsEmpty() || Actual.Credits!=Displayed.Credits || !SameItems(Actual.Items,Displayed.Items)
       || !Actual.Consumed.OrderIndependentCompareEqual(Displayed.Consumed) || !Actual.Added.OrderIndependentCompareEqual(Displayed.Added))
    {Error=TEXT("仓库或报价已变化，请查看新预览再确认");return false;}
    auto* Next=DuplicateObject(State.Get(),this);
    Next->Credits=Actual.Credits;
    Next->WarehouseItems=Actual.Items;
    if(!Commit(Next)) return false;
    Warehouse->LoadContents(Actual.Items);
    return true;
}

