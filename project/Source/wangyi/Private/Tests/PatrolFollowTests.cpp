// 系统：测试 / 职责：验证"跟随方向选择"纯函数（2026-12-07 治"巡逻队原地转圈"）：速度方向优先、其次是路线方向、都拿不到就不下发指令 / 信号：无 / 方法：RunTest / 依赖：UBTTaskNode_Patrol
// 挂载场景：自动化测试，无场景（纯函数，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/BTTaskNode_Patrol.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJPatrolFollowTest, "Wangyi.AI.PatrolFollow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJPatrolFollowTest::RunTest(const FString& Parameters)
{
	const float MinSpeed = UBTTaskNode_Patrol::FollowMinLeaderSpeed;
	const float Spacing = UBTTaskNode_Patrol::FollowSpacing;
	FVector Direction(9.f, 9.f, 9.f);

	// ==== ① 领队速度方向优先（人在走的时候最稳）====
	TestTrue(TEXT("领队速度快于阈值：用速度方向"),
		UBTTaskNode_Patrol::ComputeFollowDirection(FVector(300.f, 0.f, 0.f), FVector::ZeroVector,
			FVector(0.f, 5000.f, 0.f), /*bHasNextPatrolPoint*/ true, Direction));
	TestTrue(TEXT("速度方向取 +X"), Direction.X > 0.99 && Direction.X < 1.01);
	TestTrue(TEXT("速度方向被压成 2D（Z=0）"), FMath::Abs(Direction.Z) < 0.001);

	// 速度方向与"路线方向"相反时仍以速度方向为准：人在往那边走，不该背对着走
	TestTrue(TEXT("速度方向压过路线方向"),
		UBTTaskNode_Patrol::ComputeFollowDirection(FVector(-300.f, 0.f, 0.f), FVector::ZeroVector,
			FVector(5000.f, 0.f, 0.f), true, Direction));
	TestTrue(TEXT("用的是速度方向 -X"), Direction.X < -0.99);

	// 低于阈值不算"在移动"：这时不能拿"上一帧速度的残差"当方向
	TestTrue(TEXT("速度低于阈值：改用路线方向"),
		UBTTaskNode_Patrol::ComputeFollowDirection(FVector(MinSpeed * 0.5f, 0.f, 0.f), FVector::ZeroVector,
			FVector(0.f, 5000.f, 0.f), true, Direction));
	TestTrue(TEXT("路线方向取 +Y"), Direction.Y > 0.99);

	// ==== ② 领队站着不动、但有下一路点 → 用路线方向（路点固定，不随转身变化）====
	//    这条正是"原地转圈"的根治点：原来用的是领队前向向量，领队原地转身就让目标点绕圈。
	TestTrue(TEXT("站住但有下一路点：用路线方向"),
		UBTTaskNode_Patrol::ComputeFollowDirection(FVector::ZeroVector, FVector(100.f, 100.f, 0.f),
			FVector(1000.f, 100.f, 0.f), true, Direction));
	TestTrue(TEXT("路线方向取 +X"), Direction.X > 0.99 && Direction.X < 1.01);

	// ==== ③ 两者都拿不到（站住 + 没有下一路点）→ 返回 false，调用方原地待命 ====
	TestFalse(TEXT("站住且没有下一路点：没有稳定方向"),
		UBTTaskNode_Patrol::ComputeFollowDirection(FVector::ZeroVector, FVector(100.f, 100.f, 0.f),
			FVector::ZeroVector, /*bHasNextPatrolPoint*/ false, Direction));
	TestTrue(TEXT("没有方向时输出零向量"), Direction.IsNearlyZero());

	// 领队已经站在"下一个路点"上（方向长度 0）同样算拿不到方向，别拿零向量去除
	TestFalse(TEXT("下一路点就在脚下也不算方向"),
		UBTTaskNode_Patrol::ComputeFollowDirection(FVector::ZeroVector, FVector(100.f, 100.f, 0.f),
			FVector(100.f, 100.f, 0.f), true, Direction));

	// ==== 目标点：领队身后「排位 × 间距」====
	const FVector LeaderLocation(0.f, 0.f, 100.f);
	const FVector Forward(1.f, 0.f, 0.f);
	const FVector Slot0 = UBTTaskNode_Patrol::ComputeFollowTarget(LeaderLocation, Forward, 0);
	const FVector Slot1 = UBTTaskNode_Patrol::ComputeFollowTarget(LeaderLocation, Forward, 1);
	const FVector Slot3 = UBTTaskNode_Patrol::ComputeFollowTarget(LeaderLocation, Forward, 3);

	TestTrue(TEXT("排位 0 就贴着领队"), Slot0.Equals(LeaderLocation, 0.01f));
	TestTrue(TEXT("排位 1 退一个间距"),
		FMath::IsNearlyEqual((float)FVector::Dist2D(LeaderLocation, Slot1), Spacing, 0.01f));
	TestTrue(TEXT("排位 3 退三个间距"),
		FMath::IsNearlyEqual((float)FVector::Dist2D(LeaderLocation, Slot3), Spacing * 3.f, 0.01f));
	TestTrue(TEXT("跟随点在领队身后（-X）"), Slot1.X < LeaderLocation.X - Spacing * 0.99f);

	// 排位为负当作 0：不许跑到领队前面去
	TestTrue(TEXT("排位取负也贴着领队（不会跑到前面）"),
		UBTTaskNode_Patrol::ComputeFollowTarget(LeaderLocation, Forward, -5).Equals(LeaderLocation, 0.01f));

	// 关键回归：换个方向，目标点整体跟着转，但**与领队转身无关**——
	// 只要方向来自速度/路点，领队原地转身（前向向量变了）也不会改变目标点。
	const FVector Sideways(0.f, 1.f, 0.f);
	const FVector Slot1Sideways = UBTTaskNode_Patrol::ComputeFollowTarget(LeaderLocation, Sideways, 1);
	TestTrue(TEXT("方向换成 +Y 后目标点到领队的距离仍是一个间距"),
		FMath::IsNearlyEqual((float)FVector::Dist2D(LeaderLocation, Slot1Sideways), Spacing, 0.01f));
	TestTrue(TEXT("目标点在 +Y 方向的身后（-Y）"), Slot1Sideways.Y < LeaderLocation.Y - Spacing * 0.99f);

	return true;
}

#endif
