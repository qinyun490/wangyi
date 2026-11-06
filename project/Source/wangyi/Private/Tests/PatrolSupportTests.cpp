// 系统：测试 / 职责：验证巡逻队的支援型——固定刷在队尾、队伍减员会触发吹号 / 信号：无 / 方法：RunTest / 依赖：AMJPatrolSquadSpawner, AMJEnemy_Support, AMJPatrolRoute
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Support.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/MJPatrolRoute.h"
#include "Systems/MJPatrolSquadSpawner.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJPatrolSupportTest, "Wangyi.AI.PatrolSupport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJPatrolSupportTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	// 路线：入口 (0,0,0) → 出口 (5000,0,0)，队伍朝 +X 前进
	AMJPatrolRoute* Route = World->SpawnActor<AMJPatrolRoute>();
	if (!TestNotNull(TEXT("Route"), Route)) { World->DestroyWorld(false); return false; }
	Route->Path->ClearSplinePoints(false);
	Route->Path->AddSplinePoint(FVector::ZeroVector, ESplineCoordinateSpace::World, false);
	Route->Path->AddSplinePoint(FVector(5000.f, 0.f, 0.f), ESplineCoordinateSpace::World, true);

	AMJPatrolSquadSpawner* Spawner = World->SpawnActor<AMJPatrolSquadSpawner>();
	if (!TestNotNull(TEXT("Spawner"), Spawner)) { World->DestroyWorld(false); return false; }

	Spawner->Routes.Add(Route);
	Spawner->EnemyClass = AMJEnemy_Basic::StaticClass();
	Spawner->SupportClass = AMJEnemy_Support::StaticClass();
	Spawner->SupportTailOffset = 500.f;
	Spawner->MinSquadSize = 2;
	Spawner->MaxSquadSize = 2;
	Spawner->MinSpawnDistanceFromPlayer = 0.f;

	TestTrue(TEXT("Squad with a support spawns"), Spawner->SpawnSquad());

	// ==== 队尾：支援型应该在队伍后方（-X 方向），而不是和队员挤在一起 ====
	AMJEnemy_Support* Support = nullptr;
	int32 BasicCount = 0;
	for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
	{
		if (AMJEnemy_Support* AsSupport = Cast<AMJEnemy_Support>(*It))
		{
			Support = AsSupport;
		}
		else
		{
			++BasicCount;
		}
	}
	if (!TestNotNull(TEXT("Support spawned with the squad"), Support)) { World->DestroyWorld(false); return false; }
	TestEqual(TEXT("Two regular members plus one support"), BasicCount, 2);

	TestTrue(TEXT("Support spawns behind the squad entry (tail position)"),
		Support->GetActorLocation().X < -1.f);
	TestTrue(TEXT("Support is behind the regular members"),
		Support->GetActorLocation().X < 0.f);

	// ==== 减员触发吹号：打死一名队员，支援型应该开始吹号 ====
	TestFalse(TEXT("Horn has not sounded before any casualty"), Support->HasSoundedHorn());

	for (TActorIterator<AMJEnemy_Basic> It(World); It; ++It)
	{
		It->Health = 0.f;
		break;   // 只打死一名队员
	}
	Spawner->UpdateSquads();

	// 推进到延迟之后：吹号是被减员触发出来的
	Support->Tick(Support->HornDelay + 0.1f);
	TestTrue(TEXT("A squad casualty makes the support sound the horn"), Support->HasSoundedHorn());

	World->DestroyWorld(false);
	return true;
}

#endif
