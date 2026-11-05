#include "Systems/MJExtractionSystem.h"

AMJExtractionSystem::AMJExtractionSystem()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AMJExtractionSystem::OpenExit()
{
	if (bExitOpen)
	{
		return;
	}

	bExitOpen = true;
	OnExitOpened.Broadcast();
}

void AMJExtractionSystem::StartExtraction()
{
	// 撤离门没开就不算读秒
	if (!bExitOpen || bExtracting)
	{
		return;
	}

	bExtracting = true;
	ExitProgress = 0.f;
	OnExtractionProgress.Broadcast();
}

void AMJExtractionSystem::CancelExtraction()
{
	// 离开撤离区：读秒清零（设计：离开即清零，不保留进度）
	if (!bExtracting && ExitProgress <= 0.f)
	{
		return;
	}

	bExtracting = false;
	ExitProgress = 0.f;
	OnExtractionProgress.Broadcast();
}

void AMJExtractionSystem::TickExtraction(float DeltaSeconds)
{
	if (!bExtracting || DeltaSeconds <= 0.f)
	{
		return;
	}

	ExitProgress = FMath::Min(ExitProgress + DeltaSeconds, FMath::Max(0.1f, ExtractionDuration));
	OnExtractionProgress.Broadcast();
}
