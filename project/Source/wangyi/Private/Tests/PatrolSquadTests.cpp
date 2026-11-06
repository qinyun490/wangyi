// 系统：测试 / 职责：验证巡逻队机制——入口离玩家太近不刷、刷出的队员带路线、走到出口会被清理 / 信号：无 / 方法：RunTest / 依赖：AMJPatrolSquadSpawner, AMJPatrolRoute, AEnemyCharacter
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/EnemyCharacter.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/MJPatrolRoute.h"
#include "Systems/MJPatrolSquadSpawner.h"

namespace
{
	/** 建一条入口 (0,0,0) → 出口 (5000,0,0) 的直线路线 */
	AMJPatrolRoute* MakeTestRoute(UWorld* World)
	{
		AMJPatrolRoute* Route = World->SpawnActor<AMJPatrolRoute>();
		if (!Route || !Route->Path)
		{
			return Route;
		}

		Route->Path->ClearSplinePoints(false);
		Route->Path->AddSplinePoint(FVector::ZeroVector, ESplineCoordinateSpace::World, false);
		Route->Path->AddSplinePoint(FVector(5000.f, 0.f, 0.f), ESplineCoordinateSpace::World, true);
		return Route;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJPatrolSquadTest, "Wangyi.AI.PatrolSquad",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJPatrolSquadTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AMJPatrolRoute* Route = MakeTestRoute(World);
	if (!TestNotNull(TEXT("Route"), Route)) { World->DestroyWorld(false); return false; }

	// 路线几何本身要能用：长度 5000，入口/出口对得上
	TestTrue(TEXT("Route length is 5000"), FMath::IsNearlyEqual(Route->GetRouteLength(), 5000.f, 1.f));
	TestTrue(TEXT("Entry is at the first spline point"), Route->GetEntryLocation().Equals(FVector::ZeroVector, 1.f));
	TestTrue(TEXT("Exit is at the last spline point"), Route->GetExitLocation().Equals(FVector(5000.f, 0.f, 0.f), 1.f));
	TestTrue(TEXT("Midpoint distance reads back"), FMath::IsNearlyEqual(Route->GetDistanceAlongRoute(FVector(2500.f, 0.f, 0.f)), 2500.f, 50.f));
	TestFalse(TEXT("Entry is not past the exit"), Route->IsAtOrPastExit(FVector::ZeroVector));
	TestTrue(TEXT("Exit location counts as past the exit"), Route->IsAtOrPastExit(FVector(5000.f, 0.f, 0.f)));

	AMJPatrolSquadSpawner* Spawner = World->SpawnActor<AMJPatrolSquadSpawner>();
	if (!TestNotNull(TEXT("Spawner"), Spawner)) { World->DestroyWorld(false); return false; }

	Spawner->Routes.Add(Route);
	Spawner->EnemyClass = AEnemyCharacter::StaticClass();
	Spawner->MinSquadSize = 2;
	Spawner->MaxSquadSize = 3;
	Spawner->SquadSpread = 150.f;
	Spawner->MinSpawnDistanceFromPlayer = 3000.f;

	// --- 约束 1：入口离玩家太近就不该选这条路 ---
	// 注意必须用"有根组件"的 Actor 当玩家替身：裸 AActor 没有根组件，
	// 出生变换会被丢弃，GetActorLocation() 永远是原点，距离判定就全废了。
	AStaticMeshActor* NearPlayer = World->SpawnActor<AStaticMeshActor>(FVector(500.f, 0.f, 0.f), FRotator::ZeroRotator);
	TestNotNull(TEXT("Near player"), NearPlayer);
	TestTrue(TEXT("Near player really sits where we put it"), NearPlayer->GetActorLocation().Equals(FVector(500.f, 0.f, 0.f), 1.f));
	TestNull(TEXT("Route rejected when the entry is too close to the player"), Spawner->PickRouteForPlayer(NearPlayer));

	// --- 玩家离得够远时才允许 ---
	AStaticMeshActor* FarPlayer = World->SpawnActor<AStaticMeshActor>(FVector(20000.f, 0.f, 0.f), FRotator::ZeroRotator);
	TestNotNull(TEXT("Far player"), FarPlayer);
	TestTrue(TEXT("Route accepted when the entry is far enough"), Spawner->PickRouteForPlayer(FarPlayer) == Route);

	// --- 刷一队：成员应带上这条路线 ---
	TestTrue(TEXT("Squad spawns"), Spawner->SpawnSquad());
	TestEqual(TEXT("One squad active"), Spawner->GetActiveSquadCount(), 1);
	TestEqual(TEXT("Spawn counter advanced"), Spawner->TotalSquadsSpawned, 1);

	TArray<AActor*> Members;
	for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
	{
		Members.Add(*It);
		TestTrue(TEXT("Spawned enemy carries the patrol route"), It->GetPatrolRoute() == Route);
	}
	TestTrue(TEXT("Squad has 2-3 members"), Members.Num() >= 2 && Members.Num() <= 3);

	// --- 约束 2：同一条路线同时只跑一队 ---
	TestFalse(TEXT("Same route is not reused while a squad is on it"), Spawner->SpawnSquad());

	// --- 走到出口就该被清掉 ---
	if (Members.Num() > 0)
	{
		Members[0]->SetActorLocation(Route->GetExitLocation());
	}
	Spawner->UpdateSquads();

	int32 Remaining = 0;
	for (TActorIterator<AEnemyCharacter> It(World); It; ++It) { ++Remaining; }
	TestTrue(TEXT("Arrived member was removed"), Remaining < Members.Num());

	// 剩下的队员也挪到出口，整队应该清空
	for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
	{
		It->SetActorLocation(Route->GetExitLocation());
	}
	Spawner->UpdateSquads();
	TestEqual(TEXT("Squad is cleared once everyone exits"), Spawner->GetActiveSquadCount(), 0);

	World->DestroyWorld(false);
	return true;
}

#endif
