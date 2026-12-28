// 系统：测试 / 职责：验证边缘过境新 L0 的地图边界取样纯几何——出生边取离玩家最近的边界、目的地在正对侧边界、
//         端点内缩 2~5 米、中间 3~5 点、路径横穿地图；旧"玩家圆环 30~80m"断言已按 2026-12-29 L0 删除 / 信号：无 / 方法：RunTest / 依赖：FRuinsSquadTransit
// 挂载场景：Automation RunTests Wangyi.AI.SquadBoundary（纯几何，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadTransit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJSquadBoundaryTest, "Wangyi.AI.SquadBoundary",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJSquadBoundaryTest::RunTest(const FString& Parameters)
{
    const FBox Bounds(FVector(0.f, 0.f, -500.f), FVector(20000.f, 12000.f, 500.f));
    const FVector Size = Bounds.GetSize();

    struct FCase
    {
        FVector Player;
        int32 ExpectedEdge;
    };
    const FCase Cases[] =
    {
        { FVector(500.f, 6000.f, 0.f), FRuinsSquadTransit::West },
        { FVector(19500.f, 6000.f, 0.f), FRuinsSquadTransit::East },
        { FVector(10000.f, 500.f, 0.f), FRuinsSquadTransit::South },
        { FVector(10000.f, 11500.f, 0.f), FRuinsSquadTransit::North },
    };

    FRandomStream Stream(20261229);
    bool bAllOk = true;
    FString FailReason;

    auto Fail = [&bAllOk, &FailReason](const FString& Why)
    {
        if (bAllOk)
        {
            bAllOk = false;
            FailReason = Why;
        }
    };

    auto DistanceToEdge = [&Bounds](const FVector& Point, int32 Edge) -> float
    {
        switch (Edge)
        {
        case FRuinsSquadTransit::West:  return FMath::Abs(Point.X - Bounds.Min.X);
        case FRuinsSquadTransit::East:  return FMath::Abs(Bounds.Max.X - Point.X);
        case FRuinsSquadTransit::South: return FMath::Abs(Point.Y - Bounds.Min.Y);
        default:                        return FMath::Abs(Bounds.Max.Y - Point.Y);
        }
    };

    for (const FCase& Case : Cases)
    {
        const int32 Opposite = (Case.ExpectedEdge == FRuinsSquadTransit::West) ? FRuinsSquadTransit::East
            : (Case.ExpectedEdge == FRuinsSquadTransit::East) ? FRuinsSquadTransit::West
            : (Case.ExpectedEdge == FRuinsSquadTransit::South) ? FRuinsSquadTransit::North
            : FRuinsSquadTransit::South;

        for (int32 Trial = 0; Trial < 100; ++Trial)
        {
            TArray<FVector> Path;
            int32 StartEdge = -1;
            int32 DestEdge = -1;
            if (!FRuinsSquadTransit::BuildBoundaryPath(Bounds, Case.Player, Stream, Path, StartEdge, DestEdge))
            {
                Fail(FString::Printf(TEXT("BuildBoundaryPath 返回 false（边 %d，第 %d 次）"), Case.ExpectedEdge, Trial));
                break;
            }
            if (FRuinsSquadTransit::NearestEdge(Bounds, Case.Player) != Case.ExpectedEdge)
            {
                Fail(TEXT("NearestEdge 没选到玩家最近的边"));
            }
            if (StartEdge != Case.ExpectedEdge)
            {
                Fail(FString::Printf(TEXT("出生边错误：期望 %d，实际 %d"), Case.ExpectedEdge, StartEdge));
            }
            if (DestEdge != Opposite)
            {
                Fail(FString::Printf(TEXT("目的地不是对侧边：期望 %d，实际 %d"), Opposite, DestEdge));
            }
            if (Path.Num() < 5 || Path.Num() > 7)
            {
                Fail(FString::Printf(TEXT("路径点数应在 5~7：实际 %d"), Path.Num()));
                break;
            }

            // 端点贴边内侧 2~5 米（内缩被短边 1/4 夹住，本图尺寸足够大不会夹）
            const float StartInset = DistanceToEdge(Path[0], StartEdge);
            const float EndInset = DistanceToEdge(Path.Last(), DestEdge);
            if (StartInset < 199.f || StartInset > 501.f)
            {
                Fail(FString::Printf(TEXT("出生点离边界 %.1fcm，不在 2~5 米内"), StartInset));
            }
            if (EndInset < 199.f || EndInset > 501.f)
            {
                Fail(FString::Printf(TEXT("目的地离边界 %.1fcm，不在 2~5 米内"), EndInset));
            }

            // 路径必须横穿地图：出生边与对侧边的距离 ≥ 边长 - 两侧内缩上限
            const bool bHorizontal = (StartEdge == FRuinsSquadTransit::West || StartEdge == FRuinsSquadTransit::East);
            const float AxisSpan = bHorizontal ? FMath::Abs(Path.Last().X - Path[0].X) : FMath::Abs(Path.Last().Y - Path[0].Y);
            const float MinSpan = (bHorizontal ? Size.X : Size.Y) - 1000.f;
            if (AxisSpan < MinSpan - 1.f)
            {
                Fail(FString::Printf(TEXT("横穿距离不足：%.0f < %.0f"), AxisSpan, MinSpan));
            }

            const float MidZ = (Bounds.Min.Z + Bounds.Max.Z) * 0.5f;
            for (const FVector& Point : Path)
            {
                if (Point.X < Bounds.Min.X - 1.f || Point.X > Bounds.Max.X + 1.f
                    || Point.Y < Bounds.Min.Y - 1.f || Point.Y > Bounds.Max.Y + 1.f)
                {
                    Fail(TEXT("路径点跑出地图包围盒"));
                }
                if (!FMath::IsNearlyEqual(Point.Z, MidZ, 0.01f))
                {
                    Fail(TEXT("路径点 Z 不是包围盒中心（纯几何阶段未贴地）"));
                }
            }
            if (!bAllOk) break;
        }
        if (!bAllOk) break;
    }

    TestTrue(*FString::Printf(TEXT("400 次边界取样全部满足最近边/对侧/内缩/横穿（%s）"), *FailReason), bAllOk);

    // 退化包围盒保护
    TArray<FVector> Degenerate;
    int32 EdgeA = -1;
    int32 EdgeB = -1;
    TestFalse(TEXT("无效包围盒返回 false"),
        FRuinsSquadTransit::BuildBoundaryPath(FBox(ForceInit), FVector::ZeroVector, Stream, Degenerate, EdgeA, EdgeB));
    TestFalse(TEXT("退化小包围盒返回 false"),
        FRuinsSquadTransit::BuildBoundaryPath(FBox(FVector(0.f), FVector(100.f, 100.f, 0.f)), FVector::ZeroVector,
            Stream, Degenerate, EdgeA, EdgeB));

    return true;
}

#endif
