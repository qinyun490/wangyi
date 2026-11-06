// 系统：测试 / 职责：验证资源点——驻军按配置刷出并受上限约束、奖励只发一次、打光后补刷 / 信号：无 / 方法：RunTest / 依赖：AMJResourcePoint, AMJEnemy_Basic
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/MJEnemy_Basic.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Gameplay/MJResourcePoint.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJResourcePointTest, "Wangyi.AI.ResourcePoint",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJResourcePointTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AMJResourcePoint* Point = World->SpawnActor<AMJResourcePoint>(FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Resource point"), Point)) { World->DestroyWorld(false); return false; }

	// 配置：3 只基础型，上限 5
	FMJGarrisonEntry Entry;
	Entry.EnemyClass = AMJEnemy_Basic::StaticClass();
	Entry.Count = 3;
	Point->Garrison.Add(Entry);
	Point->MaxAlive = 5;
	Point->SpawnRadius = 500.f;
	Point->GoldReward = 250;

	// BeginPlay 会自动刷一轮
	Point->DispatchBeginPlay();
	TestEqual(TEXT("Garrison spawned on begin play"), Point->GetGarrisonAliveCount(), 3);

	// 驻军应该落在配置的半径内
	int32 InRadius = 0;
	for (TActorIterator<AMJEnemy_Basic> It(World); It; ++It)
	{
		if (FVector::Dist(It->GetActorLocation(), Point->GetActorLocation()) <= Point->SpawnRadius + 1.f)
		{
			++InRadius;
		}
	}
	TestEqual(TEXT("All garrison members spawn inside the configured radius"), InRadius, 3);

	// 奖励只能领一次
	AStaticMeshActor* Claimer = World->SpawnActor<AStaticMeshActor>(FVector(100.f, 0.f, 0.f), FRotator::ZeroRotator);
	TestNotNull(TEXT("Claimer"), Claimer);
	TestEqual(TEXT("First claim pays out"), Point->ClaimReward(Claimer), 250);
	TestTrue(TEXT("Reward is marked claimed"), Point->bRewardClaimed);
	TestEqual(TEXT("Second claim pays nothing"), Point->ClaimReward(Claimer), 0);

	// 打光后存活数归零
	for (TActorIterator<AMJEnemy_Basic> It(World); It; ++It)
	{
		It->Health = 0.f;
	}
	TestEqual(TEXT("No garrison alive after wiping them"), Point->GetGarrisonAliveCount(), 0);

	// 补刷受 MaxAlive 约束：单次刷不超过上限
	Point->MaxAlive = 2;
	const int32 Respawned = Point->SpawnGarrison();
	TestTrue(TEXT("Respawn respects MaxAlive"), Respawned <= 2);
	TestTrue(TEXT("Respawn produces at least one"), Respawned >= 1);

	World->DestroyWorld(false);
	return true;
}

#endif
