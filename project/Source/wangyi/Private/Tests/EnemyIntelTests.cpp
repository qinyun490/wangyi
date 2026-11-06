// 系统：测试 / 职责：验证怪物情报广播——号角按半径共享玩家位置、信号箭吸引到落点、同伴发现玩家时同步仇恨 / 信号：无 / 方法：RunTest / 依赖：UMJEnemyIntelSubsystem, AMJEnemy_Basic
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemy_Basic.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Systems/MJEnemyIntelSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJEnemyIntelTest, "Wangyi.AI.EnemyIntel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJEnemyIntelTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	UMJEnemyIntelSubsystem* Intel = World->GetSubsystem<UMJEnemyIntelSubsystem>();
	if (!TestNotNull(TEXT("Intel subsystem exists"), Intel)) { World->DestroyWorld(false); return false; }

	// 玩家替身必须用有根组件的 Actor，否则出生变换会被丢弃、位置恒为原点
	AStaticMeshActor* Player = World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Player stand-in"), Player)) { World->DestroyWorld(false); return false; }

	// 近处两只（500 / 900）、远处一只（5000）
	AMJEnemy_Basic* Near1 = World->SpawnActor<AMJEnemy_Basic>(FVector(500.f, 0.f, 0.f), FRotator::ZeroRotator);
	AMJEnemy_Basic* Near2 = World->SpawnActor<AMJEnemy_Basic>(FVector(900.f, 0.f, 0.f), FRotator::ZeroRotator);
	AMJEnemy_Basic* Far1 = World->SpawnActor<AMJEnemy_Basic>(FVector(5000.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Near1"), Near1) || !TestNotNull(TEXT("Near2"), Near2) || !TestNotNull(TEXT("Far1"), Far1))
	{
		World->DestroyWorld(false);
		return false;
	}

	// ==== 号角：把玩家位置共享给半径内的怪 ====
	const int32 Affected = Intel->SharePlayerPosition(nullptr, Player, Player->GetActorLocation(), 2000.f);
	TestEqual(TEXT("Horn reaches exactly the two monsters in range"), Affected, 2);
	TestTrue(TEXT("Near1 now targets the player"), Near1->CurrentEnemy.Get() == Player);
	TestTrue(TEXT("Near2 now targets the player"), Near2->CurrentEnemy.Get() == Player);
	TestFalse(TEXT("Far1 is out of horn range and stays unaware"), Far1->CurrentEnemy.IsValid());
	TestTrue(TEXT("Near1 got the last known location too"), Near1->bHasLastLocation);

	// ==== 信号箭：只给地点、不给仇恨（"去查看"而不是"锁定玩家"）====
	AMJEnemy_Basic* Lured = World->SpawnActor<AMJEnemy_Basic>(FVector(3000.f, 0.f, 0.f), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Lured"), Lured)) { World->DestroyWorld(false); return false; }

	const FVector SignalPoint(3000.f, 500.f, 0.f);
	const int32 Lured1 = Intel->LureToLocation(nullptr, SignalPoint, 1500.f);
	TestTrue(TEXT("Signal arrow reaches the nearby monster"), Lured1 >= 1);
	TestTrue(TEXT("Lured monster heads for the signal point"), Lured->bHasLastLocation);
	TestTrue(TEXT("Lured monster got the signal location"), Lured->LastLocation.Equals(SignalPoint, 1.f));
	TestFalse(TEXT("Signal arrow does not grant aggro"), Lured->CurrentEnemy.IsValid());

	// 已经锁定玩家的怪不该被信号箭打断
	Intel->LureToLocation(nullptr, FVector::ZeroVector, 5000.f);
	TestTrue(TEXT("Already-aggroed monster keeps its target"), Near1->CurrentEnemy.Get() == Player);

	// ==== 同步仇恨：强力型靠这个才动 ====
	Far1->CurrentEnemy = nullptr;
	Far1->bHasLastLocation = false;
	const int32 Synced = Intel->SyncAggro(Near1, Player, 6000.f);
	TestTrue(TEXT("Aggro sync reaches the far monster"), Synced >= 1);
	TestTrue(TEXT("Far1 now targets the player after aggro sync"), Far1->CurrentEnemy.Get() == Player);

	World->DestroyWorld(false);
	return true;
}

#endif
