#include "Systems/MJFogSystem.h"

AMJFogSystem::AMJFogSystem()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMJFogSystem::UpdateFog(float DeltaSeconds, float ElapsedTime)
{
	LastElapsedTime = ElapsedTime;

	// 用序号比较，避免对 enum class 直接比大小
	// 0 Safe / 1 Eroding / 2 Dangerous / 3 Final（与 EFogStage 声明顺序一致）
	int32 Highest = 0;
	for (const FFogZoneConfig& Zone : ZoneConfigs)
	{
		if (ElapsedTime < Zone.ActivateAt)
		{
			continue;
		}
		Highest = FMath::Max(Highest, Zone.bHighValueTreasure ? 2 : 1);
	}

	// 5 分钟之后进入最终警告期
	if (ElapsedTime >= 300.f)
	{
		Highest = FMath::Max(Highest, 3);
	}

	const EFogStage NewStage = static_cast<EFogStage>(Highest);
	if (NewStage != CurrentStage)
	{
		CurrentStage = NewStage;
		OnFogZoneChanged.Broadcast();
	}
}

TArray<FName> AMJFogSystem::GetActiveZones() const
{
	TArray<FName> Result;
	for (const FFogZoneConfig& Zone : ZoneConfigs)
	{
		if (!Zone.ZoneName.IsNone() && LastElapsedTime >= Zone.ActivateAt)
		{
			Result.Add(Zone.ZoneName);
		}
	}
	return Result;
}

bool AMJFogSystem::IsInFogZone(FName ZoneName) const
{
	if (ZoneName.IsNone())
	{
		return false;
	}
	return GetActiveZones().Contains(ZoneName);
}
