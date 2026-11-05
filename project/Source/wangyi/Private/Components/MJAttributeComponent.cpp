#include "Components/MJAttributeComponent.h"

UMJAttributeComponent::UMJAttributeComponent()
{
	// 增益倒计时由拥有者显式调 TickAttributes 驱动，组件本身不参与 Tick
	PrimaryComponentTick.bCanEverTick = false;
}

void UMJAttributeComponent::ApplyBoon(FName AttributeName, float Value, float DurationSeconds)
{
	if (AttributeName.IsNone())
	{
		return;
	}

	FBoonEntry Entry;
	Entry.AttributeName = AttributeName;
	Entry.Value = Value;
	Entry.DurationSeconds = DurationSeconds;
	Entry.ElapsedSeconds = 0.f;
	ActiveBoons.Add(Entry);

	OnAttributeChanged.Broadcast(AttributeName);
}

void UMJAttributeComponent::RemoveBoon(FName AttributeName)
{
	const int32 Removed = ActiveBoons.RemoveAll([AttributeName](const FBoonEntry& Entry)
	{
		return Entry.AttributeName == AttributeName;
	});

	if (Removed > 0)
	{
		OnAttributeChanged.Broadcast(AttributeName);
	}
}

float UMJAttributeComponent::GetModifiedValue(FName AttributeName, float BaseValue) const
{
	float Result = BaseValue;
	for (const FBoonEntry& Entry : ActiveBoons)
	{
		if (Entry.AttributeName == AttributeName)
		{
			Result += Entry.Value;
		}
	}
	return Result;
}

void UMJAttributeComponent::TickAttributes(float DeltaSeconds)
{
	if (ActiveBoons.Num() == 0 || DeltaSeconds <= 0.f)
	{
		return;
	}

	// 倒序遍历，RemoveAt 不会打乱尚未处理的索引
	for (int32 Index = ActiveBoons.Num() - 1; Index >= 0; --Index)
	{
		FBoonEntry& Entry = ActiveBoons[Index];

		// DurationSeconds <= 0 表示本局永久，不参与倒计时
		if (Entry.DurationSeconds <= 0.f)
		{
			continue;
		}

		Entry.ElapsedSeconds += DeltaSeconds;
		if (Entry.ElapsedSeconds >= Entry.DurationSeconds)
		{
			const FName Expired = Entry.AttributeName;
			ActiveBoons.RemoveAt(Index);
			OnAttributeChanged.Broadcast(Expired);
		}
	}
}

void UMJAttributeComponent::ResetAllBoons()
{
	if (ActiveBoons.Num() == 0)
	{
		return;
	}

	ActiveBoons.Empty();
	OnAttributeChanged.Broadcast(NAME_None);
}
