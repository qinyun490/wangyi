#include "Inventory/InventoryComponent.h"

TArray<FInventoryItem> UInventoryComponent::Contents() const
{
    TArray<FInventoryItem> Out=GridItems;
    for(const auto& S:Slots) if(!S.Item.IsEmpty()) Out.Add(S.Item);
    return Out;
}
void UInventoryComponent::LoadContents(const TArray<FInventoryItem>& Items)
{
    GridItems.Reset();
    for(auto& S:Slots) S.Item={};
    for(const auto& I:Items)
    {
        RestoreItem(I);
        NextUID=FMath::Max(NextUID,I.UID+1);
    }
    OnInventoryChanged.Broadcast();
}
bool UInventoryComponent::CanTransfer(const UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot) const
{
    FInventoryItem I;
    if(!Source || !Source->FindItem(UID,I) || !GetDefinition(I.ItemID)) return false;
    int32 Ignore=Source==this ? UID : INDEX_NONE;
    if(Slot!=INDEX_NONE)
        return DoesFitSlot(I.ItemID,Rotated,Slot) && (Slots[Slot].Item.IsEmpty() || Slots[Slot].Item.UID==Ignore);
    int32 Index=FindGridItemAtPoint(Cell.X,Cell.Y);
    if(GridItems.IsValidIndex(Index) && GridItems[Index].UID!=Ignore)
        return GridItems[Index].GridX==Cell.X && GridItems[Index].GridY==Cell.Y && CanStack(I,GridItems[Index]);
    return FitsGrid(I.ItemID,Rotated,Cell.X,Cell.Y,Ignore);
}
bool UInventoryComponent::Transfer(UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot)
{
    if(!CanTransfer(Source,UID,Rotated,Cell,Slot)) return false;
    FInventoryItem I;
    if(!Source->RemoveItemByUID(UID,I)) return false;
    const int32 Index=Slot==INDEX_NONE ? FindGridItemAtPoint(Cell.X,Cell.Y) : INDEX_NONE;
    if(Index!=INDEX_NONE) GridItems[Index].StackCount+=I.StackCount;
    else
    {
        if(Source!=this) I.UID=NextUID++;
        I.bRotated=Rotated;I.SlotIndex=Slot;I.GridX=Cell.X;I.GridY=Cell.Y;
        I.Container=Slot==INDEX_NONE ? EContainerType::Grid : EContainerType::Slot;
        RestoreItem(I);
    }
    OnInventoryChanged.Broadcast();
    if(Source!=this) Source->OnInventoryChanged.Broadcast();
    return true;
}
bool UInventoryComponent::AutoTransfer(UInventoryComponent* Source,int32 UID)
{
    FInventoryItem I;
    if(!Source || Source==this || !Source->FindItem(UID,I)) return false;
    for(const auto& Other:GridItems)
        if(CanStack(I,Other)) return Transfer(Source,UID,I.bRotated,{Other.GridX,Other.GridY},INDEX_NONE);
    int X,Y;
    if(!FindFirstFit(I,X,Y))
    {
        I.bRotated=!I.bRotated;
        if(!FindFirstFit(I,X,Y))return false;
    }
    return Transfer(Source,UID,I.bRotated,{X,Y},INDEX_NONE);
}
bool UInventoryComponent::ConsumeOne(FName ID)
{
    int32 Index=GridItems.IndexOfByPredicate([ID](const auto& I){return I.ItemID==ID && I.StackCount>0;});
    if(Index==INDEX_NONE)return false;
    if(--GridItems[Index].StackCount==0)GridItems.RemoveAt(Index);
    OnInventoryChanged.Broadcast();return true;
}
int32 UInventoryComponent::ReceiveLoot(FName ID,int32 Requested)
{
    if(!GetDefinition(ID)||Requested<=0)return 0;
    int32 Left=Requested,Limit=FMath::Max(1,GetItemMaxStack(ID));
    for(auto& Stack:GridItems)if(Stack.ItemID==ID && Stack.StackCount<Limit){
        int32 Count=FMath::Min(Left,Limit-Stack.StackCount);Stack.StackCount+=Count;Left-=Count;
    }
    while(Left>0){
        int32 Count=FMath::Min(Left,Limit);
        if(AddItemAuto(ID,Count)==INDEX_NONE)break;
        Left-=Count;
    }
    if(Left<Requested)OnInventoryChanged.Broadcast();
    return Requested-Left;
}
int32 UInventoryComponent::StackRoom(UInventoryComponent* From,int32 UID,FIntPoint Cell)const
{
    FInventoryItem Held;int32 Index=FindGridItemAtPoint(Cell.X,Cell.Y);
    if(!From||From==this||!From->FindItem(UID,Held)||!GridItems.IsValidIndex(Index))return 0;
    const auto& Dest=GridItems[Index];
    if(Dest.ItemID!=Held.ItemID || Dest.GridX!=Cell.X || Dest.GridY!=Cell.Y)return 0;
    return FMath::Clamp(GetItemMaxStack(Held.ItemID)-Dest.StackCount,0,Held.StackCount);
}
bool UInventoryComponent::MoveLootStack(UInventoryComponent* From,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot)
{
    if(Transfer(From,UID,Rotated,Cell,Slot))return true;
    const int32 Count=Slot==INDEX_NONE?StackRoom(From,UID,Cell):0;
    if(Count<=0)return false;
    int32 I=From->FindGridItemIndex(UID);
    if(I==INDEX_NONE)return false;
    GridItems[FindGridItemAtPoint(Cell.X,Cell.Y)].StackCount+=Count;
    From->GridItems[I].StackCount-=Count;
    if(!From->GridItems[I].StackCount)From->GridItems.RemoveAt(I);
    From->OnInventoryChanged.Broadcast();OnInventoryChanged.Broadcast();
    return true;
}

