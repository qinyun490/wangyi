// 系统：测试 / 职责：巡逻编队构型的回归测试——队伍总人数与各型数量必须落在需求方区间内 / 信号：无 / 方法：RunTest / 依赖：FRuinsSquadBuilder
// 挂载场景：Automation RunTests Wangyi
//
// 为什么要有这条：编队构成是"策划口径"，很容易在调参时被悄悄改坏（比如把侦察上限从 3 改成 4、
// 或支援变成 0 只）。它纯逻辑、不依赖世界，跑起来极快，适合当守门员。
// 需求方口径（2026-12-02）：侦察 1~3、支援固定 1、基础 3~5、远程 1~5；先定总人数再按比例分型。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AI/RuinsSquadBuilder.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJSquadCompositionTest, "Wangyi.AI.SquadComposition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJSquadCompositionTest::RunTest(const FString& Parameters)
{
    // ---- 三档总人数的期望构型（先定总人数再按比例分型）----
    struct FExpect { int32 Total; int32 Scout; int32 Support; int32 Basic; int32 Ranged; };
    const FExpect Expected[] =
    {
        { FRuinsSquadBuilder::SquadSizeSmall,  1, 1, 3, 1 },   // 6  人
        { FRuinsSquadBuilder::SquadSizeMedium, 2, 1, 3, 3 },   // 9  人
        { FRuinsSquadBuilder::SquadSizeLarge,  3, 1, 4, 4 },   // 12 人
    };

    for (const FExpect& E : Expected)
    {
        const FRuinsSquadBuilder::FSquadRoster R = FRuinsSquadBuilder::ComposeSquad(E.Total);
        const FString Tag = FString::Printf(TEXT("%d 人队"), E.Total);
        TestEqual(*FString::Printf(TEXT("%s 侦察数"), *Tag), R.Scout, E.Scout);
        TestEqual(*FString::Printf(TEXT("%s 支援数"), *Tag), R.Support, E.Support);
        TestEqual(*FString::Printf(TEXT("%s 基础数"), *Tag), R.Basic, E.Basic);
        TestEqual(*FString::Printf(TEXT("%s 远程数"), *Tag), R.Ranged, E.Ranged);
        TestEqual(*FString::Printf(TEXT("%s 总人数"), *Tag), R.Total(), E.Total);
    }

    // ---- 扫一遍各种总人数：任何输入都不能突破需求方给的区间 ----
    for (int32 Total = 4; Total <= 20; ++Total)
    {
        const FRuinsSquadBuilder::FSquadRoster R = FRuinsSquadBuilder::ComposeSquad(Total);
        TestTrue(*FString::Printf(TEXT("%d 人：侦察在 1~3"), Total), R.Scout >= 1 && R.Scout <= 3);
        TestTrue(*FString::Printf(TEXT("%d 人：支援固定 1"), Total), R.Support == 1);
        TestTrue(*FString::Printf(TEXT("%d 人：基础在 3~5"), Total), R.Basic >= 3 && R.Basic <= 5);
        TestTrue(*FString::Printf(TEXT("%d 人：远程在 1~5"), Total), R.Ranged >= 1 && R.Ranged <= 5);
    }

    // ---- 强度档位换算 ----
    TestEqual(TEXT("强度 1 → 6 人"), FRuinsSquadBuilder::SquadSizeForStrength(1), FRuinsSquadBuilder::SquadSizeSmall);
    TestEqual(TEXT("强度 2 → 9 人"), FRuinsSquadBuilder::SquadSizeForStrength(2), FRuinsSquadBuilder::SquadSizeMedium);
    TestEqual(TEXT("强度 3 → 12 人"), FRuinsSquadBuilder::SquadSizeForStrength(3), FRuinsSquadBuilder::SquadSizeLarge);
    TestEqual(TEXT("强度越界按 3 算"), FRuinsSquadBuilder::SquadSizeForStrength(99), FRuinsSquadBuilder::SquadSizeLarge);

    // ---- 上限常量本身也要守住（改小了会发现）----
    TestEqual(TEXT("地表上限 30"), FRuinsSquadBuilder::SurfaceEnemyCap, 30);
    TestEqual(TEXT("地下上限 12"), FRuinsSquadBuilder::DungeonEnemyCap, 12);

    return true;
}
#endif
