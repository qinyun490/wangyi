// 系统：测试 / 职责：验证边缘过境刷新时钟与场上队伍上限的纯判定——默认间隔 15s、上限 4 队、时钟只减不增且停在 0、
//         名额 0~3 可刷 / 4 及以上不刷 / 上限 <=0 不刷 / 信号：无 / 方法：RunTest / 依赖：FRuinsSquadTransit
// 挂载场景：Automation RunTests Wangyi.AI.SquadRefresh（纯逻辑，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadTransit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJSquadRefreshTest, "Wangyi.AI.SquadRefresh",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJSquadRefreshTest::RunTest(const FString& Parameters)
{
    // ---- 默认口径（L0 2026-12-29）：15 秒一队、最多 4 队 ----
    TestEqual(TEXT("默认刷新间隔 15 秒"), GRuinsSquadSpawnInterval, 15.f);
    TestEqual(TEXT("默认场上最多 4 队"), GRuinsSquadMaxCount, 4);

    // ---- 时钟推进：只减不增，最多减到 0（满员时停在 0 等名额）----
    TestEqual(TEXT("10 - 3 = 7"), FRuinsSquadTransit::AdvanceSpawnClock(10.f, 3.f), 7.f);
    TestEqual(TEXT("1 - 6 夹到 0"), FRuinsSquadTransit::AdvanceSpawnClock(1.f, 6.f), 0.f);
    TestEqual(TEXT("0 - 5 仍为 0"), FRuinsSquadTransit::AdvanceSpawnClock(0.f, 5.f), 0.f);
    TestEqual(TEXT("负步长不增加计时"), FRuinsSquadTransit::AdvanceSpawnClock(4.f, -9.f), 4.f);
    TestEqual(TEXT("负计时归零"), FRuinsSquadTransit::AdvanceSpawnClock(-3.f, 1.f), 0.f);

    // ---- 上限判定：< 上限才允许生成；4/4 满员、上限 <=0 均不允许 ----
    TestTrue(TEXT("0/4 可刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(0, 4));
    TestTrue(TEXT("3/4 可刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(3, 4));
    TestFalse(TEXT("4/4 满员不刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(4, 4));
    TestFalse(TEXT("5/4 超员不刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(5, 4));
    TestFalse(TEXT("上限 0 不刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(0, 0));
    TestFalse(TEXT("负上限不刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(0, -1));
    TestTrue(TEXT("上限可调：1/2 可刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(1, 2));
    TestFalse(TEXT("上限可调：2/2 不刷"), FRuinsSquadTransit::CanSpawnEdgeSquad(2, 2));

    return true;
}

#endif
