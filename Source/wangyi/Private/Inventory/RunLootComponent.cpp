// 系统: B 局内经济与带出收益
// 职责: 实现金币增减、遗物快照和单次结算规则。
// 信号: RunGoldChanged / RunLootFinalized / RunLootReset。
// 方法: 对 UI 暴露只读查询与意图方法，终态由内部 Finalize 唯一修改。
// 依赖: UInventoryComponent 的物品定义及当前物品实例。

#include "Inventory/RunLootComponent.h"

#include "Inventory/InventoryComponent.h"

URunLootComponent::URunLootComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool URunLootComponent::AddGold(int32 Amount)
{
	if (bFinalized || Amount <= 0)
	{
		return false;
	}

	Gold += Amount;
	RunGoldChanged.Broadcast(Gold, Amount);
	return true;
}

bool URunLootComponent::TrySpendGold(int32 Amount)
{
	if (bFinalized || Amount <= 0 || Gold < Amount)
	{
		return false;
	}

	Gold -= Amount;
	RunGoldChanged.Broadcast(Gold, -Amount);
	return true;
}

FRunLootSnapshot URunLootComponent::CaptureSnapshot(
	const UInventoryComponent* Inventory) const
{
	FRunLootSnapshot Snapshot;
	Snapshot.Gold = Gold;
	if (!Inventory)
	{
		return Snapshot;
	}

	TMap<FName, FRelicLootEntry> RelicsByItem;
	auto AddRelic = [Inventory, &RelicsByItem](const FInventoryItem& Item)
	{
		if (Item.IsEmpty())
		{
			return;
		}

		const FItemDefinition* Definition = Inventory->GetDefinition(Item.ItemID);
		if (!Definition || Definition->Type != EItemType::Relic)
		{
			return;
		}

		FRelicLootEntry& Entry = RelicsByItem.FindOrAdd(Item.ItemID);
		Entry.ItemID = Item.ItemID;
		Entry.UnitValue = Definition->Value;
		Entry.Quantity += Item.StackCount;
		Entry.TotalValue = Entry.Quantity * Entry.UnitValue;
	};

	for (const FInventoryItem& Item : Inventory->GetGridItems())
	{
		AddRelic(Item);
	}
	for (const FInventorySlot& Slot : Inventory->GetSlots())
	{
		AddRelic(Slot.Item);
	}

	Snapshot.Relics.Reserve(RelicsByItem.Num());
	for (const TPair<FName, FRelicLootEntry>& Pair : RelicsByItem)
	{
		Snapshot.Relics.Add(Pair.Value);
		Snapshot.TotalRelicValue += Pair.Value.TotalValue;
	}
	Snapshot.Relics.Sort(
		[](const FRelicLootEntry& A, const FRelicLootEntry& B)
		{
			return A.ItemID.ToString() < B.ItemID.ToString();
		});
	return Snapshot;
}

bool URunLootComponent::FinalizeExtraction(const UInventoryComponent* Inventory)
{
	if (bFinalized)
	{
		return false;
	}
	return Finalize(ERunLootOutcome::Extracted, CaptureSnapshot(Inventory));
}

bool URunLootComponent::FinalizeFailure()
{
	if (bFinalized)
	{
		return false;
	}

	const int32 LostGold = Gold;
	Gold = 0;
	if (LostGold != 0)
	{
		RunGoldChanged.Broadcast(Gold, -LostGold);
	}
	return Finalize(ERunLootOutcome::Failed, FRunLootSnapshot());
}

void URunLootComponent::ResetForNewRun()
{
	const int32 PreviousGold = Gold;
	Gold = 0;
	bFinalized = false;
	LastResult = FRunLootResult();

	if (PreviousGold != 0)
	{
		RunGoldChanged.Broadcast(Gold, -PreviousGold);
	}
	RunLootReset.Broadcast();
}

bool URunLootComponent::Finalize(
	ERunLootOutcome Outcome,
	const FRunLootSnapshot& Snapshot)
{
	if (bFinalized)
	{
		return false;
	}

	bFinalized = true;
	LastResult.Outcome = Outcome;
	LastResult.Snapshot = Snapshot;
	RunLootFinalized.Broadcast(Outcome, LastResult.Snapshot);
	return true;
}
