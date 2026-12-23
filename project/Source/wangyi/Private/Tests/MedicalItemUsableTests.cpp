// 系统：测试 / 职责：锁定"医疗品可用"——运行时物品表（URaidLootSettings::ItemDefinitions）里绷带/急救包/醒神剂必须有真实使用效果，并走通"掉血 → 使用 → 引导结束回血 → 消耗 1 个"整条链 / 信号：无 / 方法：RunTest / 依赖：URaidLootSettings, UInventoryComponent, ARuinsMapCharacter::UseInventoryStack, URuinsResourceEffect
// 挂载场景：自动化测试（纯数据 + PIE 试玩世界）；2026-12-23 补，针对"合入 main 新物品表后医疗字段全为 0 → 按 3/4/5 提示当前无法使用该物品"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "Gameplay/RaidLoot.h"
#include "Characters/RuinsMapCharacter.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Inventory/InventoryComponent.h"

namespace
{
    const FItemDefinition* FindMedicalDefinition(const UDataTable* Table, FName ItemID)
    {
        if (!Table)
        {
            return nullptr;
        }
        for (const auto& Pair : Table->GetRowMap())
        {
            const auto* Row = reinterpret_cast<const FItemDefinition*>(Pair.Value);
            if (Row && Row->ItemID == ItemID)
            {
                return Row;
            }
        }
        return nullptr;
    }
}

// ---- 纯数据：运行时物品表里的医疗字段（改前 HealAmount/StaminaAmount/UseSeconds 全 0，必挂） ----
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMedicalDataTest, "Wangyi.Inventory.MedicalData",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMedicalDataTest::RunTest(const FString& Parameters)
{
    const UDataTable* Table = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    if (!TestNotNull(TEXT("运行时物品定义表"), Table))
    {
        return false;
    }
    const FItemDefinition* Wrap = FindMedicalDefinition(Table, "FieldWrap");
    const FItemDefinition* Kit = FindMedicalDefinition(Table, "FieldKit");
    const FItemDefinition* Tonic = FindMedicalDefinition(Table, "FocusTonic");
    if (!TestNotNull(TEXT("绷带定义"), Wrap) || !TestNotNull(TEXT("急救包定义"), Kit)
        || !TestNotNull(TEXT("醒神剂定义"), Tonic))
    {
        return false;
    }
    // 数值按 docs/秘境迷踪-Demo全物品与掉落清单.md：绷带 2s/20，急救包 4s/55，醒神剂 即时/35 体力
    TestTrue(TEXT("绷带回复 20 生命"), FMath::IsNearlyEqual(Wrap->HealAmount, 20.f, 0.01f));
    TestTrue(TEXT("绷带引导 2 秒"), FMath::IsNearlyEqual(Wrap->UseSeconds, 2.f, 0.01f));
    TestTrue(TEXT("急救包回复 55 生命"), FMath::IsNearlyEqual(Kit->HealAmount, 55.f, 0.01f));
    TestTrue(TEXT("急救包引导 4 秒"), FMath::IsNearlyEqual(Kit->UseSeconds, 4.f, 0.01f));
    TestTrue(TEXT("醒神剂回复 35 体力"), FMath::IsNearlyEqual(Tonic->StaminaAmount, 35.f, 0.01f));
    TestTrue(TEXT("醒神剂即时生效"), Tonic->UseSeconds <= 0.f);
    TestTrue(TEXT("绷带判定为可使用"), Wrap->IsUsable());
    TestTrue(TEXT("急救包判定为可使用"), Kit->IsUsable());
    TestTrue(TEXT("醒神剂判定为可使用"), Tonic->IsUsable());
    return true;
}

// ---- 真路径：PIE 世界里掉血 → UseInventoryStack（3/4/5 键最终调用的同一入口）→ 等引导 → 回血 + 消耗 ----
namespace
{
    class FExerciseHealItem : public IAutomationLatentCommand
    {
    public:
        explicit FExerciseHealItem(FAutomationTestBase* InTest) : Test(InTest) {}
        bool Update() override
        {
            UWorld* World = GEditor->PlayWorld;
            auto* PC = World ? World->GetFirstPlayerController() : nullptr;
            if (!PC)
            {
                if (GetCurrentRunTime() < 35.)
                {
                    return false;
                }
                Test->AddError(TEXT("试玩世界未生成玩家控制器"));
                return true;
            }
            if (!Player.IsValid())
            {
                auto* Pawn = World->SpawnActor<ARuinsMapCharacter>(FVector(0, 0, 500), FRotator::ZeroRotator);
                if (!Test->TestNotNull(TEXT("探索者"), Pawn))
                {
                    return true;
                }
                Player = Pawn;
                PC->Possess(Pawn);
                Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
                auto* Bag = Pawn->InventoryComponent;
                Bag->LoadContents({});
                // 用运行时真正加载的表（DefaultGame.ini → URaidLootSettings::ItemDefinitions），不再用旧表
                Bag->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
                if (!Test->TestNotNull(TEXT("运行时物品表"), Bag->ItemTable))
                {
                    return true;
                }
                UID = Bag->AddItemAuto("FieldWrap", 1);
                Test->TestTrue(TEXT("背包里拿到绷带"), UID != INDEX_NONE);
                URuinsResourceEffect::Apply(*Pawn->GetAbilitySystemComponent(), -30.f, 0.f);
                Test->TestTrue(TEXT("掉血后生命 70"), FMath::IsNearlyEqual(Pawn->Health, 70.f, 0.01f));
                // 键 3 的 Bandage() → UseFirstStack("FieldWrap") → 最终就是 UseInventoryStack 这一入口
                Test->TestTrue(TEXT("掉血时绷带可用（改前数据为 0 时这里返回 false）"), Pawn->UseInventoryStack(UID));
                Deadline = World->GetTimeSeconds() + 2.4;
                return false;
            }
            if (World->GetTimeSeconds() < Deadline)
            {
                return false;
            }
            Test->TestTrue(TEXT("引导结束回血 20（70 → 90）"), FMath::IsNearlyEqual(Player->Health, 90.f, 0.01f));
            FInventoryItem Item;
            Test->TestEqual(TEXT("绷带被消耗 1 个"),
                Player->InventoryComponent->FindItem(UID, Item) ? Item.StackCount : 0, 0);
            return true;
        }

    private:
        FAutomationTestBase* Test;
        TWeakObjectPtr<ARuinsMapCharacter> Player;
        int32 UID = INDEX_NONE;
        double Deadline = 0.0;
    };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHealItemUsableTest, "Wangyi.Inventory.HealItemUsable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHealItemUsableTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Engine/Maps/Entry")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FExerciseHealItem(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
