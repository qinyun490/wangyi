// 系统：游戏 / 职责：巡逻路线定义（样条）的实现 / 信号：无 / 方法：GetRouteLength, GetEntryLocation, GetExitLocation, GetDistanceAlongRoute, GetLocationAtDistance, IsAtOrPastExit / 依赖：AActor, USplineComponent
// 挂载场景：关卡里从一侧地图边缘拉到另一侧边缘摆一条

#include "Gameplay/MJPatrolRoute.h"

#include "Components/SplineComponent.h"

AMJPatrolRoute::AMJPatrolRoute()
{
	PrimaryActorTick.bCanEverTick = false;

	Path = CreateDefaultSubobject<USplineComponent>(TEXT("Path"));
	SetRootComponent(Path);

	// 默认给两个点，摆进关卡就能直接拖；不设的话样条是空的、拿不到任何坐标
	Path->ClearSplinePoints(false);
	Path->AddSplinePoint(FVector::ZeroVector, ESplineCoordinateSpace::Local, false);
	Path->AddSplinePoint(FVector(5000.f, 0.f, 0.f), ESplineCoordinateSpace::Local, true);
}

float AMJPatrolRoute::GetRouteLength() const
{
	return Path ? Path->GetSplineLength() : 0.f;
}

FVector AMJPatrolRoute::GetEntryLocation() const
{
	return Path ? Path->GetLocationAtDistanceAlongSpline(0.f, ESplineCoordinateSpace::World) : GetActorLocation();
}

FVector AMJPatrolRoute::GetExitLocation() const
{
	return Path ? Path->GetLocationAtDistanceAlongSpline(GetRouteLength(), ESplineCoordinateSpace::World) : GetActorLocation();
}

FRotator AMJPatrolRoute::GetEntryRotation() const
{
	if (!Path)
	{
		return GetActorRotation();
	}

	const float Length = GetRouteLength();
	const FVector Entry = GetEntryLocation();
	const FVector Ahead = Path->GetLocationAtDistanceAlongSpline(FMath::Min(200.f, Length), ESplineCoordinateSpace::World);
	const FVector Direction = (Ahead - Entry).GetSafeNormal();
	return Direction.IsNearlyZero() ? GetActorRotation() : Direction.Rotation();
}

float AMJPatrolRoute::GetDistanceAlongRoute(const FVector& WorldLocation) const
{
	if (!Path)
	{
		return 0.f;
	}

	const float Length = GetRouteLength();
	const float Distance = Path->GetDistanceAlongSplineAtLocation(WorldLocation, ESplineCoordinateSpace::World);

	// 样条会把范围外的点夹到端点，这里再做一次保护，避免出现负数或超长
	return FMath::Clamp(Distance, 0.f, Length);
}

FVector AMJPatrolRoute::GetLocationAtDistance(float Distance) const
{
	if (!Path)
	{
		return GetActorLocation();
	}

	const float Clamped = FMath::Clamp(Distance, 0.f, GetRouteLength());
	return Path->GetLocationAtDistanceAlongSpline(Clamped, ESplineCoordinateSpace::World);
}

bool AMJPatrolRoute::IsAtOrPastExit(const FVector& WorldLocation) const
{
	if (!Path)
	{
		return false;
	}

	// 用"离出口的直线距离"判断，比行进距离更宽容：队伍走偏一点也算到了
	return FVector::Dist2D(WorldLocation, GetExitLocation()) <= ExitAcceptanceRadius;
}
