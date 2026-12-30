// 系统：测试 / 职责：验证边缘过境两种巡逻队的纯逻辑——小怪队无首领且只含 Basic(M01)/Scout(M02)、数量为默认 ±2（现默认 6 → 4~8），
//         首领队恰好 1 只且是 Ranged(B01)/Heavy(B02)/Support(H01)；首领概率 10% 与 0/1 边界 / 信号：无 / 方法：RunTest / 依赖：FRuinsSquadBuilder
// 挂载场景：Automation RunTests Wangyi.AI.SquadTypes（纯逻辑，不起世界）

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AI/RuinsSquadBuilder.h"
#include "AI/RuinsSquadTransit.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"
#include "Characters/MJEnemy_Ranged.h"
#include "Characters/MJEnemy_Scout.h"
#include "Characters/MJEnemy_Support.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJSquadTypesTest, "Wangyi.AI.SquadTypes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJSquadTypesTest::RunTest(const FString& Parameters)
{
    using ESquadKind = FRuinsSquadBuilder::ESquadKind;
    FRandomStream Stream(20261229);

    // ---- 首领概率：0/1 边界可强制；10% 的长期频率落在合理范围 ----
    TestTrue(TEXT("概率 0 永远是小怪队"), FRuinsSquadBuilder::RollEdgeSquadKind(0.f, Stream) == ESquadKind::Normal);
    TestTrue(TEXT("概率 1 永远是首领队"), FRuinsSquadBuilder::RollEdgeSquadKind(1.f, Stream) == ESquadKind::Boss);
    TestTrue(TEXT("概率 <0 夹到 0"), FRuinsSquadBuilder::RollEdgeSquadKind(-1.f, Stream) == ESquadKind::Normal);
    TestTrue(TEXT("概率 >1 夹到 1"), FRuinsSquadBuilder::RollEdgeSquadKind(2.f, Stream) == ESquadKind::Boss);

    int32 BossRolls = 0;
    const int32 Rolls = 10000;
    for (int32 i = 0; i < Rolls; ++i)
    {
        if (FRuinsSquadBuilder::RollEdgeSquadKind(GRuinsSquadBossChance, Stream) == ESquadKind::Boss)
        {
            ++BossRolls;
        }
    }
    TestTrue(*FString::Printf(TEXT("默认 10%% 首领概率实测 %d/%d（期望 800~1200）"), BossRolls, Rolls),
        BossRolls >= 800 && BossRolls <= 1200);

    // ---- 小怪队：无首领，只含 Basic/Scout，品种齐全，人数 4~8（默认 6±2）----
    bool bNormalShapeOk = true;
    bool bSawBasic = false;
    bool bSawScout = false;
    bool bSawBossClass = false;
    bool bBothTypes = true;
    for (int32 Sample = 0; Sample < 200; ++Sample)
    {
        TArray<TSubclassOf<AEnemyCharacter>> Order;
        FRuinsSquadBuilder::ComposeEdgeSquad(ESquadKind::Normal, GRuinsSquadNormalSize, Stream, Order);

        if (Order.Num() < 4 || Order.Num() > 8)
        {
            bNormalShapeOk = false;
        }
        bool bHaveBasic = false;
        bool bHaveScout = false;
        for (const TSubclassOf<AEnemyCharacter>& Class : Order)
        {
            if (Class == AMJEnemy_Basic::StaticClass())
            {
                bSawBasic = true;
                bHaveBasic = true;
            }
            else if (Class == AMJEnemy_Scout::StaticClass())
            {
                bSawScout = true;
                bHaveScout = true;
            }
            else
            {
                bSawBossClass = true;
            }
        }
        if (!bHaveBasic || !bHaveScout)
        {
            bBothTypes = false;
        }
    }
    TestTrue(TEXT("小怪队人数在 4~8（默认 6±2）"), bNormalShapeOk);
    TestTrue(TEXT("小怪队含 Basic(M01)"), bSawBasic);
    TestTrue(TEXT("小怪队含 Scout(M02)"), bSawScout);
    TestFalse(TEXT("小怪队不含首领单位（Ranged/Heavy/Support）"), bSawBossClass);
    TestTrue(TEXT("每支小怪队 Basic/Scout 都有"), bBothTypes);

    // ---- 首领队：恰好 1 只，来自 Ranged/Heavy/Support 三种之一 ----
    bool bBossSizeOk = true;
    bool bBossKindOk = true;
    int32 SeenRanged = 0;
    int32 SeenHeavy = 0;
    int32 SeenSupport = 0;
    for (int32 Sample = 0; Sample < 300; ++Sample)
    {
        TArray<TSubclassOf<AEnemyCharacter>> Order;
        FRuinsSquadBuilder::ComposeEdgeSquad(ESquadKind::Boss, GRuinsSquadNormalSize, Stream, Order);
        if (Order.Num() != 1)
        {
            bBossSizeOk = false;
            continue;
        }
        if (Order[0] == AMJEnemy_Ranged::StaticClass())
        {
            ++SeenRanged;
        }
        else if (Order[0] == AMJEnemy_Heavy::StaticClass())
        {
            ++SeenHeavy;
        }
        else if (Order[0] == AMJEnemy_Support::StaticClass())
        {
            ++SeenSupport;
        }
        else
        {
            bBossKindOk = false;
        }
    }
    TestTrue(TEXT("首领队成员数恒为 1"), bBossSizeOk);
    TestTrue(TEXT("首领队只可能是 Ranged/Heavy/Support"), bBossKindOk);
    TestTrue(TEXT("三种首领都随机出现（Ranged>0）"), SeenRanged > 0);
    TestTrue(TEXT("三种首领都随机出现（Heavy>0）"), SeenHeavy > 0);
    TestTrue(TEXT("三种首领都随机出现（Support>0）"), SeenSupport > 0);

    // ---- 人数 CVar 可调：NormalSize 变化时小怪队围绕它 ±2 ----
    bool bSizedOk = true;
    for (int32 Sample = 0; Sample < 100; ++Sample)
    {
        TArray<TSubclassOf<AEnemyCharacter>> Order;
        FRuinsSquadBuilder::ComposeEdgeSquad(ESquadKind::Normal, 10, Stream, Order);
        if (Order.Num() < 8 || Order.Num() > 12)
        {
            bSizedOk = false;
        }
    }
    TestTrue(TEXT("NormalSize=10 时人数在 8~12"), bSizedOk);

    // 默认 CVar 值本身也是口径的一部分
    TestEqual(TEXT("默认小怪队人数 6（原 12 的一半）"), GRuinsSquadNormalSize, 6);
    TestEqual(TEXT("默认首领概率 0.1"), GRuinsSquadBossChance, 0.1f);

    return true;
}

#endif
