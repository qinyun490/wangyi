#include "Systems/MJEventSystem.h"

#include "GameFramework/Actor.h"

UMJEventSystem::UMJEventSystem()
{
}

void UMJEventSystem::RegisterChest(AActor* ChestActor, FName ChainGroupID)
{
	if (!IsValid(ChestActor) || ChainGroupID.IsNone())
	{
		return;
	}

	for (FChainGroupInfo& Group : ChainGroups)
	{
		if (Group.GroupID == ChainGroupID)
		{
			Group.MemberChests.AddUnique(ChestActor);
			return;
		}
	}

	FChainGroupInfo NewGroup;
	NewGroup.GroupID = ChainGroupID;
	NewGroup.MemberChests.Add(ChestActor);
	NewGroup.bTriggered = false;
	ChainGroups.Add(NewGroup);
}

void UMJEventSystem::TriggerChain(FName ChainGroupID, AActor* TriggerChest)
{
	if (ChainGroupID.IsNone())
	{
		return;
	}

	for (FChainGroupInfo& Group : ChainGroups)
	{
		if (Group.GroupID != ChainGroupID)
		{
			continue;
		}

		// 连锁只执行一次：已触发过就直接返回，杜绝循环触发
		if (Group.bTriggered)
		{
			return;
		}

		Group.bTriggered = true;
		OnChainTriggered.Broadcast();
		return;
	}
}

bool UMJEventSystem::IsChainTriggered(FName ChainGroupID) const
{
	for (const FChainGroupInfo& Group : ChainGroups)
	{
		if (Group.GroupID == ChainGroupID)
		{
			return Group.bTriggered;
		}
	}
	return false;
}
