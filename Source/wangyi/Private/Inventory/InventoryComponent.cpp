#include "Inventory/InventoryComponent.h"
#include "Engine/DataTable.h"

UInventoryComponent::UInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 默认专用槽位：主武器 3x3、副武器 2x3、护甲 2x2、头盔 2x2
	FInventorySlot Primary;
	Primary.SlotName = TEXT("Primary");
	Primary.AcceptedType = EItemType::Weapon;
	Primary.SizeX = 3;
	Primary.SizeY = 3;

	FInventorySlot Secondary;
	Secondary.SlotName = TEXT("Secondary");
	Secondary.AcceptedType = EItemType::Weapon;
	Secondary.SizeX = 2;
	Secondary.SizeY = 3;

	FInventorySlot Armor;
	Armor.SlotName = TEXT("Armor");
	Armor.AcceptedType = EItemType::Equipment;
	Armor.SizeX = 2;
	Armor.SizeY = 2;

	FInventorySlot Helmet;
	Helmet.SlotName = TEXT("Helmet");
	Helmet.AcceptedType = EItemType::Equipment;
	Helmet.SizeX = 2;
	Helmet.SizeY = 2;

	Slots = { Primary, Secondary, Armor, Helmet };
}

// ==== 查询 ====

const FItemDefinition* UInventoryComponent::GetDefinition(FName ItemID) const
{
	if (ItemTable)
	{
		for (const auto& Pair : ItemTable->GetRowMap())
		{
			const auto* Row = reinterpret_cast<const FItemDefinition*>(Pair.Value);
			if (Row && Row->ItemID == ItemID) return Row;
		}
	}
	static const TArray<FItemDefinition> Gear=[]{
        TArray<FItemDefinition> Entries;
        auto Add=[&](FName ID,const TCHAR* Name,int W,int H,EItemType Type){
            FItemDefinition D;D.ItemID=ID;D.DisplayName=FText::FromString(Name);D.SizeX=W;D.SizeY=H;D.Type=Type;Entries.Add(D);
        };
        Add(TEXT("SurveyBlade"),TEXT("勘探短剑"),1,3,EItemType::Weapon);
        Add(TEXT("StoneVest"),TEXT("石纹护甲"),2,2,EItemType::Equipment);
        Entries.Last().RequiredSlot=TEXT("Armor");Entries.Last().DamageTakenScale=.85f;
        Add(TEXT("SunSigil"),TEXT("日轮徽记"),1,1,EItemType::Relic);Entries.Last().ExtractionValue=20;
        Add(TEXT("AltarCrystal"),TEXT("祭坛晶核"),1,2,EItemType::Relic);Entries.Last().ExtractionValue=55;
        return Entries;
    }();
    for(const auto& D:Gear) if(D.ItemID==ItemID) return &D;
    if (ItemID == TEXT("RuinsShard"))
	{
		static const FItemDefinition Shard = [] {
			FItemDefinition Definition;
			Definition.ItemID = TEXT("RuinsShard");
			Definition.DisplayName = FText::FromString(TEXT("遗迹残片"));
			Definition.Type = EItemType::Relic;
			Definition.MaxStackSize = 10;
			Definition.ExtractionValue = 5;
			return Definition;
		}();
		return &Shard;
	}
	return nullptr;
}

void UInventoryComponent::GetItemSize(FName ItemID, int32& OutSizeX, int32& OutSizeY) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (Def)
	{
		OutSizeX = Def->SizeX;
		OutSizeY = Def->SizeY;
	}
	else
	{
		OutSizeX = 0;
		OutSizeY = 0;
	}
}

EItemType UInventoryComponent::GetItemType(FName ItemID) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	return Def ? Def->Type : EItemType::Other;
}

int32 UInventoryComponent::GetItemMaxStack(FName ItemID) const
{
	const FItemDefinition* Def = GetDefinition(ItemID);
	return Def ? Def->MaxStackSize : 1;
}

TArray<FInventoryItem> UInventoryComponent::GetGridItems() const
{
	return GridItems;
}

TArray<FInventorySlot> UInventoryComponent::GetSlots() const
{
	return Slots;
}

bool UInventoryComponent::FindItem(int32 UID, FInventoryItem& OutItem) const
{
	for (const FInventoryItem& It : GridItems)
	{
		if (It.UID == UID)
		{
			OutItem = It;
			return true;
		}
	}
	for (const FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.UID == UID)
		{
			OutItem = Slot.Item;
			return true;
		}
	}
	return false;
}

// ==== 内部工具 ====

void UInventoryComponent::GetEffectiveSize(const FInventoryItem& Item, int32& OutW, int32& OutH) const
{
	const FItemDefinition* Def = GetDefinition(Item.ItemID);
	if (!Def)
	{
		OutW = 0;
		OutH = 0;
		return;
	}
	OutW = Item.bRotated ? Def->SizeY : Def->SizeX;
	OutH = Item.bRotated ? Def->SizeX : Def->SizeY;
}

bool UInventoryComponent::RectOverlap(int32 X1, int32 Y1, int32 W1, int32 H1, int32 X2, int32 Y2, int32 W2, int32 H2) const
{
	return !(X1 + W1 <= X2 || X2 + W2 <= X1 || Y1 + H1 <= Y2 || Y2 + H2 <= Y1);
}

int32 UInventoryComponent::FindGridItemIndex(int32 UID) const
{
	for (int32 i = 0; i < GridItems.Num(); ++i)
	{
		if (GridItems[i].UID == UID)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 UInventoryComponent::FindGridItemAtPoint(int32 X, int32 Y) const
{
	for (int32 i = 0; i < GridItems.Num(); ++i)
	{
		int32 W = 0, H = 0;
		GetEffectiveSize(GridItems[i], W, H);
		if (X >= GridItems[i].GridX && X < GridItems[i].GridX + W &&
			Y >= GridItems[i].GridY && Y < GridItems[i].GridY + H)
		{
			return i;
		}
	}
	return INDEX_NONE;
}

bool UInventoryComponent::CanStack(const FInventoryItem& A, const FInventoryItem& B) const
{
	if (A.ItemID != B.ItemID)
	{
		return false;
	}
	const FItemDefinition* Def = GetDefinition(A.ItemID);
	if (!Def || Def->MaxStackSize <= 1)
	{
		return false;
	}
	return A.StackCount + B.StackCount <= Def->MaxStackSize;
}

bool UInventoryComponent::FindFirstFit(const FInventoryItem& Item, int32& OutX, int32& OutY) const
{
	int32 W = 0, H = 0;
	GetEffectiveSize(Item, W, H);
	for (int32 Y = 0; Y + H <= GridHeight; ++Y)
	{
		for (int32 X = 0; X + W <= GridWidth; ++X)
		{
			if (CanPlaceInGrid(Item.ItemID, Item.bRotated, X, Y))
			{
				OutX = X;
				OutY = Y;
				return true;
			}
		}
	}
	return false;
}

// ==== 移除 / 加入 / 恢复（内部，不做校验广播） ====

bool UInventoryComponent::RemoveItemByUID(int32 UID, FInventoryItem& OutItem)
{
	int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx != INDEX_NONE)
	{
		OutItem = GridItems[GridIdx];
		GridItems.RemoveAt(GridIdx); // 保序移除，保证后续索引稳定
		return true;
	}

	for (FInventorySlot& Slot : Slots)
	{
		if (!Slot.Item.IsEmpty() && Slot.Item.UID == UID)
		{
			OutItem = Slot.Item;
			Slot.Item = FInventoryItem();
			return true;
		}
	}
	return false;
}

bool UInventoryComponent::TryAddToGrid(const FInventoryItem& Item, int32 X, int32 Y)
{
	if (!CanPlaceInGrid(Item.ItemID, Item.bRotated, X, Y))
	{
		return false;
	}
	FInventoryItem Copy = Item;
	Copy.Container = EContainerType::Grid;
	Copy.GridX = X;
	Copy.GridY = Y;
	Copy.SlotIndex = INDEX_NONE;
	GridItems.Add(Copy);
	return true;
}

bool UInventoryComponent::TryAddToSlot(const FInventoryItem& Item, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	if (!DoesFitSlot(Item.ItemID, Item.bRotated, SlotIndex))
	{
		return false;
	}
	FInventoryItem Copy = Item;
	Copy.Container = EContainerType::Slot;
	Copy.SlotIndex = SlotIndex;
	Copy.GridX = 0;
	Copy.GridY = 0;
	Slots[SlotIndex].Item = Copy;
	return true;
}

void UInventoryComponent::RestoreItem(const FInventoryItem& Item)
{
	if (Item.Container == EContainerType::Slot)
	{
		if (Slots.IsValidIndex(Item.SlotIndex))
		{
			Slots[Item.SlotIndex].Item = Item;
		}
	}
	else
	{
		GridItems.Add(Item);
	}
}

// ==== 放置判定 ====

bool UInventoryComponent::CanPlaceInGrid(FName ItemID, bool bRotated, int32 X, int32 Y) const
{
	return FitsGrid(ItemID,bRotated,X,Y,INDEX_NONE);
}

bool UInventoryComponent::FitsGrid(FName ItemID,bool bRotated,int32 X,int32 Y,int32 IgnoreUID) const
{
    const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;

	// 边界检查
	if (bRotated && !Def->AllowRotate)return false;
    if (W <= 0 || H <= 0 || X < 0 || Y < 0 || X > GridWidth-W || Y > GridHeight-H)
	{
		return false;
	}

	// 重叠检查：与每个已放物品的矩形比对
	for (const FInventoryItem& Other : GridItems)
	{
		if(Other.UID==IgnoreUID) continue;
		int32 OW = 0, OH = 0;
		GetEffectiveSize(Other, OW, OH);
		if (RectOverlap(X, Y, W, H, Other.GridX, Other.GridY, OW, OH))
		{
			return false;
		}
	}
	return true;
}

bool UInventoryComponent::DoesFitSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}
	const FInventorySlot& Slot = Slots[SlotIndex];
	const FItemDefinition* Def = GetDefinition(ItemID);
	if (!Def)
	{
		return false;
	}
	int32 W = bRotated ? Def->SizeY : Def->SizeX;
	int32 H = bRotated ? Def->SizeX : Def->SizeY;
	return W > 0 && H > 0 && W <= Slot.SizeX && H <= Slot.SizeY && Def->Type == Slot.AcceptedType && (Def->RequiredSlot.IsNone() || Def->RequiredSlot==Slot.SlotName);
}

bool UInventoryComponent::CanPlaceInSlot(FName ItemID, bool bRotated, int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].Item.IsEmpty())
	{
		return false;
	}
	return DoesFitSlot(ItemID, bRotated, SlotIndex);
}

// ==== 操作 ====

int32 UInventoryComponent::AddItemToGrid(FName ItemID, int32 X, int32 Y, int32 StackCount, bool bRotated)
{
	if (!CanPlaceInGrid(ItemID, bRotated, X, Y))
	{
		return -1;
	}
	FInventoryItem Item;
	Item.UID = NextUID++;
	Item.ItemID = ItemID;
	Item.Container = EContainerType::Grid;
	Item.GridX = X;
	Item.GridY = Y;
	Item.StackCount = StackCount;
	Item.bRotated = bRotated;
	GridItems.Add(Item);

	OnInventoryChanged.Broadcast();
	return Item.UID;
}

int32 UInventoryComponent::AddItemToSlot(FName ItemID, int32 SlotIndex, int32 StackCount)
{
	if (!CanPlaceInSlot(ItemID, false, SlotIndex))
	{
		return -1;
	}
	FInventoryItem Item;
	Item.UID = NextUID++;
	Item.ItemID = ItemID;
	Item.Container = EContainerType::Slot;
	Item.SlotIndex = SlotIndex;
	Item.StackCount = StackCount;
	Slots[SlotIndex].Item = Item;

	OnInventoryChanged.Broadcast();
	return Item.UID;
}

int32 UInventoryComponent::AddItemAuto(FName ItemID, int32 StackCount)
{
	FInventoryItem Probe;
	Probe.ItemID = ItemID;
	Probe.StackCount = StackCount;

	int32 X = 0, Y = 0;
	if (!FindFirstFit(Probe, X, Y))
    {
        Probe.bRotated=true;
        if (!FindFirstFit(Probe,X,Y)) return INDEX_NONE;
    }
    return AddItemToGrid(ItemID,X,Y,StackCount,Probe.bRotated);
}

bool UInventoryComponent::PlaceItem(int32 UID, int32 X, int32 Y)
{
	// 先把来源从任意容器移除（之后所有判定都不再和它自己冲突）
	FInventoryItem Src;
	if (!RemoveItemByUID(UID, Src))
	{
		return false;
	}

	int32 TargetIndex = FindGridItemAtPoint(X, Y);
	if (TargetIndex == INDEX_NONE)
	{
		// 空位：直接放
		if (TryAddToGrid(Src, X, Y))
		{
			OnInventoryChanged.Broadcast();
			return true;
		}
		RestoreItem(Src);
		return false;
	}

	FInventoryItem Tgt = GridItems[TargetIndex];

	// 落在自己身上：无操作
	if (Tgt.UID == Src.UID)
	{
		RestoreItem(Src);
		return true;
	}

	// 同种可堆叠：合并
	if (CanStack(Tgt, Src))
	{
		Tgt.StackCount += Src.StackCount;
		GridItems[TargetIndex] = Tgt;
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 交换：把目标也移除，双向验证（尺寸 + 剩余空间）
	GridItems.RemoveAt(TargetIndex);

	bool bSrcPlaced = false;
	bool bTgtPlaced = false;

	if (Src.Container == EContainerType::Slot)
	{
		// 槽 → 网格：Src 去 Tgt 的格子，Tgt 去 Src 的原槽位
		int32 SrcSlot = Src.SlotIndex;
		bSrcPlaced = TryAddToGrid(Src, Tgt.GridX, Tgt.GridY);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToSlot(Tgt, SrcSlot);
		}
	}
	else
	{
		// 网格 ↔ 网格：互换左上角位置
		int32 SrcX = Src.GridX;
		int32 SrcY = Src.GridY;
		bSrcPlaced = TryAddToGrid(Src, Tgt.GridX, Tgt.GridY);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToGrid(Tgt, SrcX, SrcY);
		}
	}

	if (bSrcPlaced && bTgtPlaced)
	{
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 有一边放不下：整体回滚
	FInventoryItem Dummy;
	if (bSrcPlaced)
	{
		RemoveItemByUID(Src.UID, Dummy);
	}
	if (bTgtPlaced)
	{
		RemoveItemByUID(Tgt.UID, Dummy);
	}
	RestoreItem(Src);
	RestoreItem(Tgt);
	return false;
}

bool UInventoryComponent::PlaceItemInSlot(int32 UID, int32 SlotIndex)
{
	if (!Slots.IsValidIndex(SlotIndex))
	{
		return false;
	}

	FInventoryItem Src;
	if (!RemoveItemByUID(UID, Src))
	{
		return false;
	}

	// 尺寸/类型不匹配，直接回滚
	if (!DoesFitSlot(Src.ItemID, Src.bRotated, SlotIndex))
	{
		RestoreItem(Src);
		return false;
	}

	if (Slots[SlotIndex].Item.IsEmpty())
	{
		// 空槽：直接放
		if (TryAddToSlot(Src, SlotIndex))
		{
			OnInventoryChanged.Broadcast();
			return true;
		}
		RestoreItem(Src);
		return false;
	}

	// 槽位已被占：交换
	FInventoryItem Tgt = Slots[SlotIndex].Item;
	Slots[SlotIndex].Item = FInventoryItem();

	bool bSrcPlaced = false;
	bool bTgtPlaced = false;

	if (Src.Container == EContainerType::Slot)
	{
		// 槽 ↔ 槽：互换
		int32 SrcSlot = Src.SlotIndex;
		bSrcPlaced = TryAddToSlot(Src, SlotIndex);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToSlot(Tgt, SrcSlot);
		}
	}
	else
	{
		// 网格 → 槽：Tgt 去 Src 的原网格位置
		int32 SrcX = Src.GridX;
		int32 SrcY = Src.GridY;
		bSrcPlaced = TryAddToSlot(Src, SlotIndex);
		if (bSrcPlaced)
		{
			bTgtPlaced = TryAddToGrid(Tgt, SrcX, SrcY);
		}
	}

	if (bSrcPlaced && bTgtPlaced)
	{
		OnInventoryChanged.Broadcast();
		return true;
	}

	FInventoryItem Dummy;
	if (bSrcPlaced)
	{
		RemoveItemByUID(Src.UID, Dummy);
	}
	if (bTgtPlaced)
	{
		RemoveItemByUID(Tgt.UID, Dummy);
	}
	RestoreItem(Src);
	RestoreItem(Tgt);
	return false;
}

bool UInventoryComponent::RotateItem(int32 UID)
{
	int32 GridIdx = FindGridItemIndex(UID);
	if (GridIdx == INDEX_NONE)
	{
		return false;
	}

	FInventoryItem Item = GridItems[GridIdx];
	Item.bRotated = !Item.bRotated;

	GridItems.RemoveAt(GridIdx);
	if (CanPlaceInGrid(Item.ItemID, Item.bRotated, Item.GridX, Item.GridY))
	{
		GridItems.Add(Item);
		OnInventoryChanged.Broadcast();
		return true;
	}

	// 旋转后放不下：回滚
	Item.bRotated = !Item.bRotated;
	GridItems.Add(Item);
	return false;
}

FInventoryItem UInventoryComponent::DropItem(int32 UID)
{
	FInventoryItem Item;
	if (RemoveItemByUID(UID, Item))
	{
		OnInventoryChanged.Broadcast();
		return Item;
	}
	return FInventoryItem();
}

int32 UInventoryComponent::GetRelicValue() const
{
 int64 Value=0;
 auto Accumulate=[&](const FInventoryItem& Item)
 {
  const FItemDefinition* Definition=GetDefinition(Item.ItemID);
  if (Definition && Definition->Type==EItemType::Relic) Value+=static_cast<int64>(FMath::Max(0,Definition->ExtractionValue))*FMath::Max(0,Item.StackCount);
 };
 for (const FInventoryItem& Item: GridItems) Accumulate(Item);
 for (const FInventorySlot& Entry: Slots) Accumulate(Entry.Item);
 return static_cast<int32>(FMath::Min<int64>(Value,MAX_int32));
}

float UInventoryComponent::GetCarriedWeight() const
{
 float Total=0.f;
 auto Accumulate=[&](const FInventoryItem& Item)
 {
  if (Item.IsEmpty() || Item.StackCount<=0) return;
  const FItemDefinition* Definition=GetDefinition(Item.ItemID);
  if (Definition) Total+=FMath::Max(0.f,Definition->Weight)*Item.StackCount;
 };
 for (const FInventoryItem& Item: GridItems) Accumulate(Item);
 for (const FInventorySlot& Entry: Slots) Accumulate(Entry.Item);
 return Total;
}
void UInventoryComponent::ClearInventory()
{
 GridItems.Empty();
 for (FInventorySlot& Entry: Slots) Entry.Item=FInventoryItem();
 OnInventoryChanged.Broadcast();
}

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
    if(Rotated && !GetDefinition(I.ItemID)->AllowRotate)return false;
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
bool UInventoryComponent::PlaceItemAt(const FInventoryItem& Item,int32 X,int32 Y)
{
    if (!CanPlaceInGrid(Item.ItemID,Item.bRotated,X,Y)) return false;
    FInventoryItem Copy=Item;
    Copy.Container=EContainerType::Grid;
    Copy.GridX=X;Copy.GridY=Y;Copy.SlotIndex=INDEX_NONE;
    GridItems.Add(Copy);
    OnInventoryChanged.Broadcast();
    return true;
}

bool UInventoryComponent::CanTransferWithSlotSwap(const UInventoryComponent* Source,int32 UID,bool Rotated,int32 Slot) const
{
    if (!Source || !Slots.IsValidIndex(Slot)) return false;
    FInventoryItem Src;
    if (!Source->FindItem(UID,Src) || !DoesFitSlot(Src.ItemID,Rotated,Slot)) return false;
    if (Slots[Slot].Item.IsEmpty()) return true;
    const FInventoryItem Old=Slots[Slot].Item;
    if (Source==this) return true;
    if (Src.Container==EContainerType::Slot) return Source->DoesFitSlot(Old.ItemID,Old.bRotated,Src.SlotIndex);
    int32 X=0,Y=0;
    return Source->FindFirstFit(Old,X,Y);
}

bool UInventoryComponent::TransferWithSlotSwap(UInventoryComponent* Source,int32 UID,bool Rotated,int32 Slot)
{
    if (!Source || Source==this || !Slots.IsValidIndex(Slot)) return false;
    FInventoryItem Src;
    if (!Source->FindItem(UID,Src) || !DoesFitSlot(Src.ItemID,Rotated,Slot)) return false;
    FInventoryItem Old;
    if (Slots[Slot].Item.IsEmpty()) return Transfer(Source,UID,Rotated,FIntPoint::ZeroValue,Slot);
    Old=Slots[Slot].Item;
    if (!Source->RemoveItemByUID(UID,Src)) return false;
    Slots[Slot].Item=FInventoryItem();
    FInventoryItem NewEquip=Src;
    NewEquip.bRotated=Rotated;
    if (!TryAddToSlot(NewEquip,Slot))
    {
        Slots[Slot].Item=Old;
        Source->RestoreItem(Src);
        return false;
    }
    bool bOldPlaced=false;
    if (Src.Container==EContainerType::Slot && Source->DoesFitSlot(Old.ItemID,Old.bRotated,Src.SlotIndex))
    {
        FInventoryItem OldSlot=Old;
        OldSlot.Container=EContainerType::Slot;OldSlot.SlotIndex=Src.SlotIndex;
        OldSlot.GridX=0;OldSlot.GridY=0;
        Source->RestoreItem(OldSlot);
        bOldPlaced=Source->Slots.IsValidIndex(Src.SlotIndex) && Source->Slots[Src.SlotIndex].Item.UID==Old.UID;
    }
    else if (Src.Container==EContainerType::Grid)
    {
        bOldPlaced=Source->PlaceItemAt(Old,Src.GridX,Src.GridY);
        if (!bOldPlaced)
        {
            int32 X=0,Y=0;
            if (Source->FindFirstFit(Old,X,Y)) bOldPlaced=Source->PlaceItemAt(Old,X,Y);
        }
    }
    if (!bOldPlaced)
    {
        FInventoryItem Dummy;
        RemoveItemByUID(Src.UID,Dummy);
        Slots[Slot].Item=Old;
        Source->RestoreItem(Src);
        return false;
    }
    OnInventoryChanged.Broadcast();
    Source->OnInventoryChanged.Broadcast();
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
