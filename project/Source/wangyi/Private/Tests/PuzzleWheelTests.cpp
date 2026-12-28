// 系统：测试 / 职责：密码箱滚轮纯逻辑回归——初始 0000/光标第 1 位、W/S 0-9 循环增减当前位、A/D 移光标并夹住、拼成 4 位校验码 / 信号：无 / 方法：Wangyi.Puzzle.WheelInput / 依赖：FRuinsPasswordWheels
// 挂载场景：UE 自动化测试（EditorContext + EngineFilter），无头可跑；Slate 面板与按键交互由真机复核

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsPasswordWheelTest, "Wangyi.Puzzle.WheelInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRuinsPasswordWheelTest::RunTest(const FString&)
{
    FRuinsPasswordWheels Wheels;
    Wheels.Reset();
    TestEqual(TEXT("初始 4 位码串为 0000"), Wheels.ToCode(), FString(TEXT("0000")));
    TestEqual(TEXT("初始光标在第 1 位"), Wheels.GetCursor(), 0);
    for (int32 Slot = 0; Slot < FRuinsPasswordWheels::Count; ++Slot)
        TestEqual(TEXT("初始每位都是 0"), Wheels.GetDigit(Slot), 0);

    // W(+1) / S(-1) 只改当前位；0-9 循环。
    TestTrue(TEXT("W 加一"), Wheels.Adjust(1));
    TestEqual(TEXT("第 1 位 0→1"), Wheels.GetDigit(0), 1);
    TestEqual(TEXT("第 2 位不受影响"), Wheels.GetDigit(1), 0);
    TestTrue(TEXT("S 减一"), Wheels.Adjust(-1));
    TestEqual(TEXT("第 1 位 1→0"), Wheels.GetDigit(0), 0);
    TestTrue(TEXT("0 再减一"), Wheels.Adjust(-1));
    TestEqual(TEXT("0-1 循环到 9"), Wheels.GetDigit(0), 9);
    TestTrue(TEXT("9 加一"), Wheels.Adjust(1));
    TestEqual(TEXT("9+1 循环到 0"), Wheels.GetDigit(0), 0);

    // A/D 移光标；到头夹住（不循环）。
    TestFalse(TEXT("第 1 位再左移夹住"), Wheels.MoveCursor(-1));
    TestEqual(TEXT("左移后仍在第 1 位"), Wheels.GetCursor(), 0);
    TestTrue(TEXT("右移到第 2 位"), Wheels.MoveCursor(1));
    TestEqual(TEXT("光标在第 2 位"), Wheels.GetCursor(), 1);
    TestTrue(TEXT("第 2 位拨动只改第 2 位"), Wheels.Adjust(1) && Wheels.GetDigit(1) == 1 && Wheels.GetDigit(0) == 0);
    TestTrue(TEXT("右移到第 3 位"), Wheels.MoveCursor(1));
    TestTrue(TEXT("右移到第 4 位"), Wheels.MoveCursor(1));
    TestEqual(TEXT("光标在第 4 位"), Wheels.GetCursor(), 3);
    TestFalse(TEXT("第 4 位再右移夹住"), Wheels.MoveCursor(1));
    TestEqual(TEXT("右移后仍在第 4 位"), Wheels.GetCursor(), 3);
    TestTrue(TEXT("左移回第 3 位"), Wheels.MoveCursor(-1));
    TestEqual(TEXT("光标回到第 3 位"), Wheels.GetCursor(), 2);

    // 逐位拨出 "0123"：第 1 位 0、第 2 位 1、第 3 位 2、第 4 位 3。
    Wheels.Reset();
    TestTrue(TEXT("右移到第 2 位"), Wheels.MoveCursor(1));
    TestTrue(TEXT("第 2 位拨到 1"), Wheels.Adjust(1));
    TestTrue(TEXT("右移到第 3 位"), Wheels.MoveCursor(1));
    TestTrue(TEXT("第 3 位拨到 1"), Wheels.Adjust(1));
    TestTrue(TEXT("第 3 位拨到 2"), Wheels.Adjust(1));
    TestTrue(TEXT("右移到第 4 位"), Wheels.MoveCursor(1));
    TestTrue(TEXT("第 4 位拨到 1"), Wheels.Adjust(1));
    TestTrue(TEXT("第 4 位拨到 2"), Wheels.Adjust(1));
    TestTrue(TEXT("第 4 位拨到 3"), Wheels.Adjust(1));
    TestEqual(TEXT("拼成 4 位校验码 0123"), Wheels.ToCode(), FString(TEXT("0123")));
    TestEqual(TEXT("光标仍在第 4 位"), Wheels.GetCursor(), 3);

    // 非法步长/非法下标不改状态；Reset 回到 0000/光标第 1 位。
    TestFalse(TEXT("非 ±1 步长不改数字"), Wheels.Adjust(2));
    TestFalse(TEXT("非 ±1 步长不移动光标"), Wheels.MoveCursor(0));
    TestEqual(TEXT("非法步长后码串不变"), Wheels.ToCode(), FString(TEXT("0123")));
    TestEqual(TEXT("越界下标读出 0"), Wheels.GetDigit(4), 0);
    TestEqual(TEXT("负数下标读出 0"), Wheels.GetDigit(-1), 0);
    Wheels.Reset();
    TestEqual(TEXT("Reset 回到 0000"), Wheels.ToCode(), FString(TEXT("0000")));
    TestEqual(TEXT("Reset 光标回到第 1 位"), Wheels.GetCursor(), 0);
    return true;
}

#endif
