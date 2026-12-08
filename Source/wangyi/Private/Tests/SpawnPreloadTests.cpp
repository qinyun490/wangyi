#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Game/RuinsGridMap.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSpawnPreloadGridTest,
    "Wangyi.MapIntegration.SpawnPreloadGrids",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSpawnPreloadGridTest::RunTest(const FString&)
{
    auto JoinCells = [](TArray<FName> Cells)
    {
        TArray<FString> Names;
        for (const FName& Cell : Cells) Names.Add(Cell.ToString());
        Names.Sort();
        return FString::Join(Names, TEXT(","));
    };
    auto CheckArea = [this, &JoinCells](const TCHAR* Center, std::initializer_list<const TCHAR*> Expected)
    {
        TArray<FName> Want;
        for (const TCHAR* Name : Expected) Want.Add(FName(Name));
        const TArray<FName> Actual = RuinsGridMap::AreaCells(FName(Center), 1);
        TestEqual(FString::Printf(TEXT("%s 的 3×3 网格"), Center),
            JoinCells(Actual), JoinCells(Want));
    };

    // 三人出生中心的有效网格（地图边缘只保留真实存在的格子）。
    CheckArea(TEXT("L_地表_A01"), {TEXT("L_地表_A01"), TEXT("L_地表_A02"), TEXT("L_地表_B01"), TEXT("L_地表_B02")});
    CheckArea(TEXT("L_地表_A04"), {TEXT("L_地表_A03"), TEXT("L_地表_A04"), TEXT("L_地表_B03"), TEXT("L_地表_B04")});
    CheckArea(TEXT("L_地表_D01"), {TEXT("L_地表_C01"), TEXT("L_地表_C02"), TEXT("L_地表_D01"), TEXT("L_地表_D02")});

    TestEqual(TEXT("半径 0 只包含中心格"), RuinsGridMap::AreaCells(FName(TEXT("L_地表_A01")), 0).Num(), 1);
    TestTrue(TEXT("不存在的中心返回空"), RuinsGridMap::AreaCells(FName(TEXT("L_地表_Z99")), 1).IsEmpty());
    TestTrue(TEXT("同一楼层才会被选中"),
        !RuinsGridMap::AreaCells(FName(TEXT("L_地表_A01")), 3).Contains(FName(TEXT("L_地下_A01"))));
    return true;
}
#endif
