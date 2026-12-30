// 系统：测试 / 职责：验证导航路径贴地/同层连续性纯判定（2026-12-30 穿墙修复配套） / 信号：无 / 方法：RunTest / 依赖：FRuinsSquadTransit::IsFloorContinuous
// 挂载场景：Automation RunTests Wangyi.AI.SquadPathFloor（纯函数，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadTransit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSquadPathFloorTest, "Wangyi.AI.SquadPathFloor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSquadPathFloorTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("平地同层：高度差 0 连续"), FRuinsSquadTransit::IsFloorContinuous(0.f, 0.f, 300.f));
    TestTrue(TEXT("楼梯小落差 25cm 连续"), FRuinsSquadTransit::IsFloorContinuous(100.f, 125.f, 300.f));
    TestTrue(TEXT("坡道/台阶 250cm 仍在阈值内"), FRuinsSquadTransit::IsFloorContinuous(0.f, 250.f, 300.f));
    TestTrue(TEXT("向下台阶 -250cm 连续"), FRuinsSquadTransit::IsFloorContinuous(500.f, 250.f, 300.f));
    TestFalse(TEXT("跨层 +400cm 不连续"), FRuinsSquadTransit::IsFloorContinuous(0.f, 400.f, 300.f));
    TestFalse(TEXT("跨层 -400cm 不连续"), FRuinsSquadTransit::IsFloorContinuous(400.f, 0.f, 300.f));
    TestFalse(TEXT("阈值 0 时任何落差都不连续"), FRuinsSquadTransit::IsFloorContinuous(0.f, 1.f, 0.f));
    return true;
}

#endif
