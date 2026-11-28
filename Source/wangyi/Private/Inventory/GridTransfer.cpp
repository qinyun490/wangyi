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
    {
        if(GridItems[Index].GridX!=Cell.X || GridItems[Index].GridY!=Cell.Y)return false;
        if(CanStack(I,GridItems[Index]))return true;
        // A stack that overflows its per-cell cap is still transferable when
        // the remainder can stay in the source cell or fit another destination cell.
        const int32 Limit=FMath::Max(1,GetItemMaxStack(I.ItemID));
        if(I.ItemID!=GridItems[Index].ItemID || Limit<=1
            || I.StackCount+GridItems[Index].StackCount<=Limit)return false;
        if(Source==this)return GridItems[Index].StackCount<Limit;
        FInventoryItem Remainder=I;
        Remainder.bRotated=Rotated;
        Remainder.StackCount=I.StackCount+GridItems[Index].StackCount-Limit;
        int32 X=0,Y=0;
        return FindFirstFit(Remainder,X,Y);
    }
    return FitsGrid(I.ItemID,Rotated,Cell.X,Cell.Y,Ignore);
}
bool UInventoryComponent::Transfer(UInventoryComponent* Source,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot)
{
    // Handle an over-cap stack as one atomic operation: fill the target to its
    // cap, then keep the remainder in the source cell (same container) or put
    // it in the first free destination cell (cross-container transfer).
    if(Source && Slot==INDEX_NONE)
    {
        FInventoryItem Held;
        const int32 TargetIndex=FindGridItemAtPoint(Cell.X,Cell.Y);
        if(Source->FindItem(UID,Held) && GridItems.IsValidIndex(TargetIndex)
            && (Source!=this || GridItems[TargetIndex].UID!=UID)
            && GridItems[TargetIndex].GridX==Cell.X && GridItems[TargetIndex].GridY==Cell.Y
            && GridItems[TargetIndex].ItemID==Held.ItemID)
        {
            const int32 Limit=FMath::Max(1,GetItemMaxStack(Held.ItemID));
            const int32 Total=Held.StackCount+GridItems[TargetIndex].StackCount;
            if(Limit>1 && Total>Limit)
            {
                const int32 RemainderCount=Total-Limit;
                int32 RemainderX=INDEX_NONE,RemainderY=INDEX_NONE;
                if(Source!=this)
                {
                    FInventoryItem Probe=Held;Probe.StackCount=RemainderCount;Probe.bRotated=Rotated;
                    if(!FindFirstFit(Probe,RemainderX,RemainderY))return false;
                }
                if(!CanTransfer(Source,UID,Rotated,Cell,Slot))return false;
                if(Source==this)
                {
                    const int32 SourceGridIndex=FindGridItemIndex(UID);
                    GridItems[TargetIndex].StackCount=Limit;
                    if(SourceGridIndex!=INDEX_NONE)
                    {
                        GridItems[SourceGridIndex].StackCount=RemainderCount;
                    }
                    else
                    {
                        for(FInventorySlot& Entry:Slots)
                            if(!Entry.Item.IsEmpty() && Entry.Item.UID==UID){Entry.Item.StackCount=RemainderCount;break;}
                    }
                }
                else
                {
                    FInventoryItem Removed;
                    if(!Source->RemoveItemByUID(UID,Removed))return false;
                    GridItems[TargetIndex].StackCount=Limit;
                    Removed.UID=NextUID++;
                    Removed.StackCount=RemainderCount;
                    Removed.bRotated=Rotated;
                    Removed.Container=EContainerType::Grid;
                    Removed.SlotIndex=INDEX_NONE;
                    Removed.GridX=RemainderX;Removed.GridY=RemainderY;
                    RestoreItem(Removed);
                }
                OnInventoryChanged.Broadcast();
                if(Source!=this)Source->OnInventoryChanged.Broadcast();
                return true;
            }
        }
    }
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
        if(Other.ItemID==I.ItemID && GetItemMaxStack(I.ItemID)>1
            && CanTransfer(Source,UID,I.bRotated,{Other.GridX,Other.GridY},INDEX_NONE))
            return Transfer(Source,UID,I.bRotated,{Other.GridX,Other.GridY},INDEX_NONE);
    int X,Y;
    if(!FindFirstFit(I,X,Y))
    {
        I.bRotated=!I.bRotated;
        if(!FindFirstFit(I,X,Y))return false;
    }
    return Transfer(Source,UID,I.bRotated,{X,Y},INDEX_NONE);
}
bool UInventoryComponent::ConsumeOne(FName ID, int32 StackUID)
{
    int32 Index=GridItems.IndexOfByPredicate([ID, StackUID](const auto& I){return I.ItemID==ID && I.StackCount>0 && (StackUID == INDEX_NONE || I.UID == StackUID);});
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
    if (!From || !From->FindItem(UID,Held) || Held.Container != EContainerType::Grid || !GridItems.IsValidIndex(Index)) return 0;
    const auto& Dest=GridItems[Index];
    if (From == this && Dest.UID == UID) return 0;
    if(Dest.ItemID!=Held.ItemID || Dest.GridX!=Cell.X || Dest.GridY!=Cell.Y)return 0;
    return FMath::Clamp(GetItemMaxStack(Held.ItemID)-Dest.StackCount,0,Held.StackCount);
}
bool UInventoryComponent::MoveDraggedItem(UInventoryComponent* From,int32 UID,bool Rotated,FIntPoint Cell,int32 Slot)
{
    if(Transfer(From,UID,Rotated,Cell,Slot))return true;
    const int32 Count=Slot==INDEX_NONE?StackRoom(From,UID,Cell):0;
    if(Count<=0)return false;
    int32 I=From->FindGridItemIndex(UID);
    if(I==INDEX_NONE)return false;
    GridItems[FindGridItemAtPoint(Cell.X,Cell.Y)].StackCount+=Count;
    From->GridItems[I].StackCount-=Count;
    if(!From->GridItems[I].StackCount)From->GridItems.RemoveAt(I);
    OnInventoryChanged.Broadcast();
    if (From != this) From->OnInventoryChanged.Broadcast();
    return true;
}

