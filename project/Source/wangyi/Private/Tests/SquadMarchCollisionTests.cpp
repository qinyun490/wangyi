// 系统：测试 / 职责：验证行进碰撞纯函数（滑动投影/弧长/候选偏角选择/弧长提交/起点脱出） / 信号：无 / 方法：RunTest / 依赖：ARuinsSquadDirector::SlideAlongNormal, DistanceToPoint, GetMarchSteerAngles, PickMarchSteerAngle, CommitMarchAdvance, ComputeMarchEscapeLocation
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

    // ⑤ 候选偏角表（2026-12-24 白名单式行进碰撞）：12 个，0° 在首位，其次 ±30°
    const TArray<float>& Angles = ARuinsSquadDirector::GetMarchSteerAngles();
    TestEqual(TEXT("候选方向 12 个"), Angles.Num(), 12);
    TestTrue(TEXT("首选 0°"), FMath::IsNearlyEqual(Angles[0], 0.f, 0.01f));
    TestTrue(TEXT("第二/三为 ±30°"), FMath::IsNearlyEqual(Angles[1], 30.f, 0.01f) && FMath::IsNearlyEqual(Angles[2], -30.f, 0.01f));

    // ⑥ 方向选择：0° 可走永远走直线（即便上次偏好 60°）；否则先用仍可走的偏好；再按表序
    float Picked = 0.f;
    bool Flags[12] = { true, true, true, true, true, true, true, true, true, true, true, true };
    TestTrue(TEXT("0° 可走直接选 0°"), ARuinsSquadDirector::PickMarchSteerAngle(60.f, Flags, 12, Picked) && FMath::IsNearlyEqual(Picked, 0.f, 0.01f));
    for (int32 i = 0; i < 12; ++i) Flags[i] = false;
    Flags[1] = true; Flags[4] = true;   // 30° 与 -60° 可走
    TestTrue(TEXT("偏好 -60° 可走时优先沿用"), ARuinsSquadDirector::PickMarchSteerAngle(-60.f, Flags, 12, Picked) && FMath::IsNearlyEqual(Picked, -60.f, 0.01f));
    TestTrue(TEXT("无偏好时按表序选 30°"), ARuinsSquadDirector::PickMarchSteerAngle(0.f, Flags, 12, Picked) && FMath::IsNearlyEqual(Picked, 30.f, 0.01f));
    bool NoneClear[12] = {};
    TestFalse(TEXT("全被挡返回 false（原地不动）"), ARuinsSquadDirector::PickMarchSteerAngle(0.f, NoneClear, 12, Picked));
    TestFalse(TEXT("空输入返回 false"), ARuinsSquadDirector::PickMarchSteerAngle(0.f, nullptr, 0, Picked));

    // ⑦ 弧长提交（2026-12-24 修）：按实际位移沿路径方向投影，夹在 [0, 本次应走]；
    //    0° 被挡靠绕行斜走也按前向投影算进度（否则目标卡在墙里同一点、队伍围着转圈永远过不去）
    const FVector PathDir(1.f, 0.f, 0.f);
    TestTrue(TEXT("正向前进按实际提交"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector(20.f, 0.f, 0.f), PathDir, 25.f), 20.f, 0.01f));
    TestTrue(TEXT("提交不超过本次应走"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector(40.f, 0.f, 0.f), PathDir, 25.f), 25.f, 0.01f));
    TestTrue(TEXT("绕行 60° 斜走按前向投影提交"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector(12.5f, 21.65f, 0.f), PathDir, 25.f), 12.5f, 0.01f));
    TestTrue(TEXT("横向位移不提交"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector(0.f, 25.f, 0.f), PathDir, 25.f), 0.f, 0.01f));
    TestTrue(TEXT("后退位移不提交"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector(-5.f, 0.f, 0.f), PathDir, 25.f), 0.f, 0.01f));
    TestTrue(TEXT("原地不动不提交"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector::ZeroVector, PathDir, 25.f), 0.f, 0.01f));
    TestTrue(TEXT("应走 0 不提交"), FMath::IsNearlyEqual(ARuinsSquadDirector::CommitMarchAdvance(FVector(20.f, 0.f, 0.f), PathDir, 0.f), 0.f, 0.01f));

    // ⑧ 起点嵌进几何（bStartPenetrating）：只沿脱出法线挪 PenetrationDepth + 2cm 余量，绝不传送到目标点
    const FVector Escaped = ARuinsSquadDirector::ComputeMarchEscapeLocation(FVector(100.f, 0.f, 0.f), FVector(1.f, 0.f, 0.f), 10.f);
    TestTrue(TEXT("沿脱出法线挪 深度+2cm"), Escaped.Equals(FVector(112.f, 0.f, 0.f), 0.01f));
    TestTrue(TEXT("零法线原地不动"), ARuinsSquadDirector::ComputeMarchEscapeLocation(FVector(100.f, 0.f, 0.f), FVector::ZeroVector, 10.f).Equals(FVector(100.f, 0.f, 0.f), 0.01f));

    return true;
}

#endif
