// 系统：AI / 职责：回归测试——敌人刷出来后必须真的拿到 AI 控制器 / 信号：无 / 方法：RunTest / 依赖：AMJEnemy_Basic, AEnemyAIController, AGameModeBase
// 挂载场景：Automation RunTests Wangyi.AI.EnemyController
//
// 为什么要有这条：2026-11-16 实测发现敌人"只会原地踏步、不攻击也没反应"。
// 根因是 AEnemyCharacter 从来没设过 AIControllerClass，而引擎 APawn::SpawnDefaultController()
// 的写法是 `if (AIControllerClass != nullptr) { ... }` —— 为空时它**什么都不做**：
//   · MJPatrolSquadSpawner / MJTideSystem / MJResourcePoint 里那几处 SpawnDefaultController() 全是空转
//   · MJDemoShowcase 连调都没调
//   · AutoPossessAI 默认是 PlacedInWorld，只管关卡里预先摆的、不管运行时刷的
// 三重叠加 → 怪能刷出来、能播行走动画，但没有控制器 = 没有行为树 = 不动、不打。
// 这类缺陷有个很坏的特点：**它不报错**，代码看起来全都在，测试也全是绿的。
// 所以这里用两条断言把它钉死：类默认值必须配好，实际刷出来必须真的持有。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/EngineBaseTypes.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "AI/EnemyCharacter.h"
#include "AI/EnemyAIController.h"
#include "Characters/MJEnemy_Basic.h"
#include "Characters/MJEnemy_Heavy.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJEnemyControllerTest, "Wangyi.AI.EnemyController",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJEnemyControllerTest::RunTest(const FString& Parameters)
{
    // SpawnDefaultController 里要建 AAIController，所以这里必须把 AI 系统打开
    const UWorld::InitializationValues Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(true)
        .ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Test world"), World)) return false;

    // 和 MatchFlowTests 一样：裸世界没有 GameMode，先装一个最简 authority GameMode
    // （APawn::ShouldTakeDamage 与自动持有都要求世界有 authority GameMode）
    UGameInstance* GameInstance = NewObject<UGameInstance>(World);
    World->SetGameInstance(GameInstance);
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestTrue(TEXT("Authority GameMode installed"), World->SetGameMode(FURL())))
    {
        World->DestroyWorld(false);
        return false;
    }

    // 1) 类的默认值：AIControllerClass 必须非空。
    //    这是本测试真正要锁死的那一条 —— 它为空时，下面所有 SpawnDefaultController() 都是空转。
    for (UClass* Class : { AMJEnemy_Basic::StaticClass(), AMJEnemy_Heavy::StaticClass() })
    {
        const AEnemyCharacter* CDO = Cast<AEnemyCharacter>(Class->GetDefaultObject());
        if (!TestNotNull(*FString::Printf(TEXT("%s CDO"), *Class->GetName()), CDO)) continue;

        TestNotNull(*FString::Printf(TEXT("%s 配了 AIControllerClass"), *Class->GetName()),
            CDO->AIControllerClass.Get());
        // 用 TestTrue 而不是 TestEqual：UClass* 走 TestEqual 的模板重载容易缺 ToString 支持
        TestTrue(*FString::Printf(TEXT("%s 的 AIControllerClass 是 AEnemyAIController"), *Class->GetName()),
            CDO->AIControllerClass.Get() == AEnemyAIController::StaticClass());
        TestTrue(*FString::Printf(TEXT("%s 的 AutoPossessAI 覆盖了运行时刷怪"), *Class->GetName()),
            CDO->AutoPossessAI == EAutoPossessAI::PlacedInWorldOrSpawned);
    }

    // 2) 真刷一只，并显式触发一次持有一点。
    //    为什么显式调 SpawnDefaultController()：三个真实刷怪点
    //    （MJPatrolSquadSpawner / MJTideSystem / MJResourcePoint）就是这么写的，
    //    所以这条路径就是线上真正走的那条，测它最有意义。
    //    （引擎的"自动持有"在裸测试世界里不会触发——已实测：同一个类在 -game 真世界会话里
    //      5 只全部自动拿到 EnemyAIController，在 CreateWorld 的裸世界里则不会。
    //      自动持有那一半由上面第 1 条断言 AutoPossessAI == PlacedInWorldOrSpawned 来锁。）
    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AMJEnemy_Basic* Enemy = World->SpawnActor<AMJEnemy_Basic>(FVector(0.f, 0.f, 200.f), FRotator::ZeroRotator, SpawnParams);
    if (TestNotNull(TEXT("Spawned enemy"), Enemy))
    {
        if (!Enemy->GetController())
        {
            Enemy->SpawnDefaultController();
        }

        TestNotNull(TEXT("敌人拿到了控制器"), Enemy->GetController());
        TestNotNull(TEXT("控制器是 AEnemyAIController"),
            Cast<AEnemyAIController>(Enemy->GetController()));
    }

    World->DestroyWorld(false);
    return true;
}
#endif
