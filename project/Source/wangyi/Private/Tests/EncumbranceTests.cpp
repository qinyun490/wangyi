#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsEncumbrance.h"
#include "AbilitySystemComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    bool NearlyEqual(float A, float B, float Tolerance = 0.01f)
    {
        return FMath::IsNearlyEqual(A, B, Tolerance);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEncumbranceBoundaryTest,
    "Wangyi.Abilities.EncumbranceBoundary",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEncumbranceBoundaryTest::RunTest(const FString&)
{
    const auto Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false)
        .CreateNavigation(false)
        .CreateAISystem(false)
        .ShouldSimulatePhysics(false)
        .SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
        ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("测试世界"), World)) return false;

    auto* Character = World->SpawnActor<AMyCharacter>(AMyCharacter::StaticClass(),
        FVector::ZeroVector, FRotator::ZeroRotator);
    auto* Encumbrance = Character ? Character->FindComponentByClass<URuinsEncumbranceComponent>() : nullptr;
    auto* ASC = Character ? Character->GetAbilitySystemComponent() : nullptr;
    const URuinsAttributes* Vitals = Character ? Character->GetVitals() : nullptr;
    if (!TestNotNull(TEXT("角色"), Character) ||
        !TestNotNull(TEXT("负重组件"), Encumbrance) ||
        !TestNotNull(TEXT("技能系统"), ASC) ||
        !TestNotNull(TEXT("属性"), Vitals))
    {
        World->DestroyWorld(false);
        return false;
    }

    // 测试世界不调用 BeginPlay；手动完成与 PostInitializeComponents 相同的属性集注册。
    if (!ASC->GetSet<URuinsAttributes>())
    {
        ASC->InitAbilityActorInfo(Character, Character);
        ASC->AddAttributeSetSubobject(const_cast<URuinsAttributes*>(Vitals));
    }

    // 让世界拥有合法的 WorldContext，World->Tick 才会驱动 GAS 的周期计时器。
    FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
    WorldContext.SetCurrentWorld(World);
    auto TickSeconds = [World](float Seconds)
    {
        for (int32 Step = 0; Step < FMath::CeilToInt(Seconds / 0.1f); ++Step)
        {
            World->Tick(ELevelTick::LEVELTICK_All, 0.1f);
            // GAS 周期计时器按帧推进；手动 tick 世界时需要同步帧号。
            GFrameCounter++;
        }
    };
    // 常驻周期效果在第一次世界 Tick 前创建，之后各状态直接由周期执行读取。
    Encumbrance->ApplyPersistentEffects();

    auto CheckState = [&](float Weight, bool bExpectEncumbered, bool bExpectHeavy)
    {
        Encumbrance->ApplyCarriedWeight(Weight);
        TestEqual(FString::Printf(TEXT("%.1fkg 负重状态"), Weight),
            Encumbrance->IsEncumbered(), bExpectEncumbered);
        TestEqual(FString::Printf(TEXT("%.1fkg 严重负重状态"), Weight),
            Encumbrance->IsHeavy(), bExpectHeavy);
        TestEqual(FString::Printf(TEXT("%.1fkg 普通效果有效"), Weight),
            Encumbrance->EncumbranceHandle.IsValid(), bExpectEncumbered);
        TestEqual(FString::Printf(TEXT("%.1fkg 严重负重效果有效"), Weight),
            Encumbrance->HeavyDrainHandle.IsValid(), bExpectHeavy);
    };

    // 30 以下不产生负重；30 本身仍不产生（严格大于）；30.1 起产生普通负重。
    CheckState(29.9f, false, false);
    CheckState(30.f, false, false);
    CheckState(30.1f, true, false);
    TestTrue(TEXT("30.1kg 移速略低于 1"), Vitals->GetMoveSpeedMultiplier() < 1.f);
    TestTrue(TEXT("30.1kg 冲刺消耗倍率略高于 1"), Vitals->GetStaminaDrainMultiplier() > 1.f);

    // 59.9 只有普通负重；60 与 60.1 同时有普通与严重负重。
    CheckState(59.9f, true, false);
    TestFalse(TEXT("59.9kg 尚未严重负重"), Encumbrance->HeavyDrainHandle.IsValid());
    CheckState(60.f, true, true);
    TestTrue(TEXT("60kg 移速约为 0.6"), NearlyEqual(Vitals->GetMoveSpeedMultiplier(), 0.6f));
    TestTrue(TEXT("60kg 冲刺消耗倍率约为 2"), NearlyEqual(Vitals->GetStaminaDrainMultiplier(), 2.f));

    const FActiveGameplayEffectHandle HeavyAt60 = Encumbrance->HeavyDrainHandle;
    CheckState(60.1f, true, true);
    TestTrue(TEXT("60→60.1kg 不重建严重负重效果，避免重置周期"),
        Encumbrance->HeavyDrainHandle == HeavyAt60);

    // 回落到 59.9 立即移除严重负重；回落到 30 移除普通负重。
    CheckState(59.9f, true, false);
    CheckState(30.f, false, false);
    TestTrue(TEXT("30kg 移速恢复为 1"), NearlyEqual(Vitals->GetMoveSpeedMultiplier(), 1.f));
    TestTrue(TEXT("30kg 冲刺消耗倍率恢复为 1"), NearlyEqual(Vitals->GetStaminaDrainMultiplier(), 1.f));
    CheckState(29.9f, false, false);

    // 严重负重的额外周期扣除只在跨过 60kg 时发生，可直接把 0.5 点耐力扣到 0。
    Encumbrance->ApplyCarriedWeight(59.9f);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaAttribute(), 0.5f);
    Encumbrance->ApplyCarriedWeight(60.f);
    TickSeconds(0.2f);
    TestTrue(TEXT("严重负重周期效果把剩余耐力扣到 0"), Vitals->GetStamina() <= KINDA_SMALL_NUMBER);
    TestTrue(TEXT("严重负重周期效果仍然存在"), Encumbrance->HeavyDrainHandle.IsValid());
    Encumbrance->ApplyCarriedWeight(59.9f);
    TestFalse(TEXT("降到 59.9kg 后严重负重周期效果立即移除"), Encumbrance->HeavyDrainHandle.IsValid());

    // 冲刺周期消耗：普通负重下 StaminaDrainMultiplier > 1，移动并冲刺时按周期扣耐力。
    Character->GetCharacterMovement()->Velocity = FVector(100.f, 0.f, 0.f);
    Character->GetCharacterMovement()->GroundFriction = 0.f;
    Character->GetCharacterMovement()->BrakingDecelerationWalking = 0.f;
    Character->SetSprinting(true);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaAttribute(), 50.f);
    TickSeconds(0.2f);
    TestTrue(TEXT("冲刺消耗通过周期 GE 生效"), Vitals->GetStamina() < 50.f);
    Character->SetSprinting(false);
    Character->GetCharacterMovement()->Velocity = FVector::ZeroVector;

    // 正常状态下恢复；冲刺与严重负重的默认规则都不压制普通恢复。
    Encumbrance->ApplyCarriedWeight(29.9f);
    ASC->SetNumericAttributeBase(URuinsAttributes::GetStaminaAttribute(), 50.f);
    TickSeconds(0.2f);
    TestTrue(TEXT("正常状态下周期恢复生效"), Vitals->GetStamina() > 50.f);

    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}

#endif
