// 系统：UI / 职责：战斗态回归测试——被怪发现置位、多只怪只算一次、全部失去目标后按宽限退出 / 信号：无 / 方法：RunTest / 依赖：ACombatCharacter, AGameModeBase
// 挂载场景：Automation RunTests Wangyi.UI.CombatState
//
// 为什么要有这条：HUD 血条"被怪物发现后变红"依赖的就是这个状态。它有几个很容易写错的地方，
// 而且写错了在真机上看不出（血条颜色不对你只会觉得"怪烦"）：
//   ①  用计数器而不是集合 → 同一只怪重复报告会把玩家永久钉在战斗态；
//   ②  一只怪失去目标就立刻脱战 → 身后还有另一只怪盯着，血条却变回绿了；
//   ③  宽限逻辑挂 timer → 测试没法推时间，这段就永远没人验。
// 所以宽限写成 Tick 倒数，这里直接 Tick(10.f) 把时间推过去。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/EngineBaseTypes.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Characters/CombatCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJCombatStateTest, "Wangyi.UI.CombatState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJCombatStateTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
        .ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Test world"), World)) return false;

    // 裸世界没有 GameMode；NotifyDetectedBy 走的是 HasAuthority 分支，需要一个 authority GameMode
    UGameInstance* GameInstance = NewObject<UGameInstance>(World);
    World->SetGameInstance(GameInstance);
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestTrue(TEXT("Authority GameMode installed"), World->SetGameMode(FURL())))
    {
        World->DestroyWorld(false);
        return false;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    ACombatCharacter* Player = World->SpawnActor<ACombatCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    AActor* MonsterA = World->SpawnActor<AActor>(FVector(300.f, 0.f, 0.f), FRotator::ZeroRotator, SpawnParams);
    AActor* MonsterB = World->SpawnActor<AActor>(FVector(600.f, 0.f, 0.f), FRotator::ZeroRotator, SpawnParams);
    if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("MonsterA"), MonsterA) || !TestNotNull(TEXT("MonsterB"), MonsterB))
    {
        World->DestroyWorld(false);
        return false;
    }

    TestFalse(TEXT("初始不在战斗（血条应为绿色）"), Player->IsInCombat());

    // 一只怪发现我 → 进战斗
    Player->NotifyDetectedBy(MonsterA, true);
    TestTrue(TEXT("被怪发现 → 进入战斗（血条应变红）"), Player->IsInCombat());

    // 第二只也发现，然后第一只失去我 → 仍有怪盯着，不能脱战
    Player->NotifyDetectedBy(MonsterB, true);
    Player->NotifyDetectedBy(MonsterA, false);
    TestTrue(TEXT("还有另一只怪盯着 → 仍在战斗"), Player->IsInCombat());

    // 最后一只也失去 → 宽限期内仍算战斗（避免怪眨眼导致血条闪）
    Player->NotifyDetectedBy(MonsterB, false);
    TestTrue(TEXT("刚失去全部目标 → 宽限期内仍算战斗"), Player->IsInCombat());

    // 把宽限时间推过去
    Player->Tick(10.f);
    TestFalse(TEXT("宽限走完 → 脱战（血条变回绿色）"), Player->IsInCombat());

    // 同一只怪重复报告不会累加（集合语义，不是计数器）
    Player->NotifyDetectedBy(MonsterA, true);
    Player->NotifyDetectedBy(MonsterA, true);
    Player->NotifyDetectedBy(MonsterA, false);
    Player->Tick(10.f);
    TestFalse(TEXT("同一只怪重复报告不会把玩家钉在战斗态"), Player->IsInCombat());

    World->DestroyWorld(false);
    return true;
}
#endif
