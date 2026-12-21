// 系统：测试 / 职责：验证调度器直驱行进的路径弧长推进纯函数（沿折线路径前进、换段方向、到终点返回已到达、队形弧长回退/路径前退位）/ 信号：无 / 方法：RunTest / 依赖：ARuinsSquadDirector::AdvanceAlongPath / SamplePathAtDistance
// 挂载场景：自动化测试，无场景（纯函数，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadDirector.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJSquadMarchTest, "Wangyi.AI.SquadMarch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJSquadMarchTest::RunTest(const FString& Parameters)
{
    // 折线：先沿 +X 100cm，再折向 +Y 100cm，总长 200cm
    TArray<FVector> Path;
    Path.Add(FVector(0.f, 0.f, 0.f));
    Path.Add(FVector(100.f, 0.f, 0.f));
    Path.Add(FVector(100.f, 100.f, 0.f));

    float Distance = 0.f;
    FVector Location = FVector::ZeroVector;
    FVector Direction = FVector::ZeroVector;
    int32 Segment = -1;

    // ① 第一段推进 50cm：位置 (50,0)，方向 +X，段 0，未到终点
    bool bReached = ARuinsSquadDirector::AdvanceAlongPath(Path, 50.f, Distance, Location, Direction, Segment);
    TestFalse(TEXT("推进 50cm 尚未到终点"), bReached);
    TestTrue(TEXT("累计弧长为 50"), FMath::IsNearlyEqual(Distance, 50.f, 0.01f));
    TestTrue(TEXT("位置落在 (50,0,0)"), Location.Equals(FVector(50.f, 0.f, 0.f), 0.01f));
    TestTrue(TEXT("方向为 +X"), Direction.X > 0.99f && FMath::Abs(Direction.Y) < 0.01f);
    TestEqual(TEXT("所在段为 0"), Segment, 0);

    // ② 再推 80cm（跨过拐点 50cm 后进入第二段）：弧长 130，位置 (100,30)，方向 +Y，段 1
    bReached = ARuinsSquadDirector::AdvanceAlongPath(Path, 80.f, Distance, Location, Direction, Segment);
    TestFalse(TEXT("推进到 130cm 尚未到终点"), bReached);
    TestTrue(TEXT("累计弧长为 130"), FMath::IsNearlyEqual(Distance, 130.f, 0.01f));
    TestTrue(TEXT("位置落在拐点后的 (100,30,0)"), Location.Equals(FVector(100.f, 30.f, 0.f), 0.01f));
    TestTrue(TEXT("方向切换为 +Y"), Direction.Y > 0.99f && FMath::Abs(Direction.X) < 0.01f);
    TestEqual(TEXT("所在段切换为 1"), Segment, 1);

    // ③ 大步推进超过剩余长度：夹到终点，位置=末点，返回"已到达"
    bReached = ARuinsSquadDirector::AdvanceAlongPath(Path, 500.f, Distance, Location, Direction, Segment);
    TestTrue(TEXT("超过总长时返回已到达"), bReached);
    TestTrue(TEXT("弧长夹到总长 200"), FMath::IsNearlyEqual(Distance, 200.f, 0.01f));
    TestTrue(TEXT("位置夹到终点 (100,100,0)"), Location.Equals(FVector(100.f, 100.f, 0.f), 0.01f));
    TestTrue(TEXT("终点方向仍是最后一段 +Y"), Direction.Y > 0.99f);

    // ④ 已到终点再推进：保持终点并仍返回已到达（幂等，不绕回起点）
    bReached = ARuinsSquadDirector::AdvanceAlongPath(Path, 50.f, Distance, Location, Direction, Segment);
    TestTrue(TEXT("到终点后继续推进仍为已到达"), bReached);
    TestTrue(TEXT("弧长仍钳在 200"), FMath::IsNearlyEqual(Distance, 200.f, 0.01f));
    TestTrue(TEXT("位置仍是终点"), Location.Equals(FVector(100.f, 100.f, 0.f), 0.01f));

    // ⑤ 队形退位：弧长回退到起点之前（-40）沿首段反向延伸成纵队，不叠在起点
    int32 BackSegment = -1;
    FVector BackDirection = FVector::ZeroVector;
    const FVector BackLocation = ARuinsSquadDirector::SamplePathAtDistance(
        Path, -40.f, BackDirection, BackSegment);
    TestTrue(TEXT("起点之后（负弧长）沿首段反方向延伸"), BackLocation.Equals(FVector(-40.f, 0.f, 0.f), 0.01f));
    TestTrue(TEXT("退位方向仍取首段 +X"), BackDirection.X > 0.99f);
    TestEqual(TEXT("退位段为首段 0"), BackSegment, 0);

    // ⑥ 零长度段（重复点）不产生除零/卡死：跳过重复点继续沿有效段推进
    TArray<FVector> DuplicatePath;
    DuplicatePath.Add(FVector(0.f, 0.f, 0.f));
    DuplicatePath.Add(FVector(0.f, 0.f, 0.f));
    DuplicatePath.Add(FVector(0.f, 100.f, 0.f));
    float DupDistance = 0.f;
    FVector DupLocation = FVector::ZeroVector;
    FVector DupDirection = FVector::ZeroVector;
    int32 DupSegment = -1;
    bReached = ARuinsSquadDirector::AdvanceAlongPath(DuplicatePath, 50.f, DupDistance, DupLocation, DupDirection, DupSegment);
    TestFalse(TEXT("重复点路径推进 50cm 未到终点"), bReached);
    TestTrue(TEXT("位置沿有效段到 (0,50,0)"), DupLocation.Equals(FVector(0.f, 50.f, 0.f), 0.01f));
    TestTrue(TEXT("方向 +Y"), DupDirection.Y > 0.99f);

    // ⑦ 退化路径（不足两点/总长为 0）：直接返回已到达，不崩
    TArray<FVector> ShortPath;
    ShortPath.Add(FVector(1.f, 2.f, 3.f));
    float ShortDistance = 42.f;
    bReached = ARuinsSquadDirector::AdvanceAlongPath(ShortPath, 10.f, ShortDistance, DupLocation, DupDirection, DupSegment);
    TestTrue(TEXT("不足两点的路径直接算已到达"), bReached);

    return true;
}

#endif
