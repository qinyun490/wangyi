// 系统：测试 / 职责：验证行进碰撞的纯函数（位移投影到命中法线切平面 = 沿表面滑动；路径点累计弧长用于跳点） / 信号：无 / 方法：RunTest / 依赖：ARuinsSquadDirector::SlideAlongNormal / DistanceToPoint
// 挂载场景：自动化测试，无场景（纯函数，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadDirector.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadMarchCollisionTest, "Wangyi.AI.SquadMarchCollision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadMarchCollisionTest::RunTest(const FString& Parameters)
{
    // ① 正面顶墙：位移 (100,30) 被法线 (-1,0,0) 去掉 X 分量，只沿墙 Y 滑 → (0,30)
    const FVector HeadOn = ARuinsSquadDirector::SlideAlongNormal(FVector(100.f, 30.f, 0.f), FVector(-1.f, 0.f, 0.f));
    TestTrue(TEXT("正面撞墙只保留沿墙分量"), HeadOn.Equals(FVector(0.f, 30.f, 0.f), 0.01f));

    // ② 45° 斜墙：位移 (100,0)，法线 (-1,1,0)/√2 → 投影后沿墙面 (50,50)
    const FVector Diagonal = ARuinsSquadDirector::SlideAlongNormal(FVector(100.f, 0.f, 0.f),
        FVector(-1.f, 1.f, 0.f).GetSafeNormal());
    TestTrue(TEXT("45° 斜墙沿墙滑出 (50,50)"), Diagonal.Equals(FVector(50.f, 50.f, 0.f), 0.01f));

    // ③ 法线为零 / 位移本身就贴着切平面：原样返回（不能把位移清空导致原地不动）
    TestTrue(TEXT("零法线时位移不变"),
        ARuinsSquadDirector::SlideAlongNormal(FVector(10.f, 20.f, 0.f), FVector::ZeroVector).Equals(FVector(10.f, 20.f, 0.f), 0.001f));
    TestTrue(TEXT("位移沿切平面时不被削减"),
        ARuinsSquadDirector::SlideAlongNormal(FVector(0.f, 80.f, 0.f), FVector(-1.f, 0.f, 0.f)).Equals(FVector(0.f, 80.f, 0.f), 0.001f));

    // ④ 路径点累计弧长：折线 100 + 100cm，第 0/1/2 点分别是 0/100/200；越界夹到端点
    TArray<FVector> Path;
    Path.Add(FVector(0.f, 0.f, 0.f));
    Path.Add(FVector(100.f, 0.f, 0.f));
    Path.Add(FVector(100.f, 100.f, 0.f));
    TestTrue(TEXT("起点弧长 0"), FMath::IsNearlyEqual(ARuinsSquadDirector::DistanceToPoint(Path, 0), 0.f, 0.01f));
    TestTrue(TEXT("第 1 点弧长 100"), FMath::IsNearlyEqual(ARuinsSquadDirector::DistanceToPoint(Path, 1), 100.f, 0.01f));
    TestTrue(TEXT("第 2 点弧长 200"), FMath::IsNearlyEqual(ARuinsSquadDirector::DistanceToPoint(Path, 2), 200.f, 0.01f));
    TestTrue(TEXT("越界点夹到终点"), FMath::IsNearlyEqual(ARuinsSquadDirector::DistanceToPoint(Path, 99), 200.f, 0.01f));

    return true;
}

#endif
