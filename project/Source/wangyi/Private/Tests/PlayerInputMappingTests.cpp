// 系统：测试 / 职责：验证输入映射——兜底 IMC 的方向修饰器与 Mouse2D 是否正确；以及 RuinsMapCharacter 是否关掉了 Enhanced Input 这一路（避免双驱动） / 信号：无 / 方法：RunTest / 依赖：AMyCharacter, ARuinsMapCharacter, UInputMappingContext, UInputModifierNegate, UInputModifierSwizzleAxis
// 挂载场景：自动化测试，无场景

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "EnhancedActionKeyMapping.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "InputCoreTypes.h"
#include "MyCharacter.h"
#include "Characters/RuinsMapCharacter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJFallbackInputMappingTest, "Wangyi.Input.FallbackMappingContext",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	bool HasModifierOfClass(const FEnhancedActionKeyMapping& Mapping, TSubclassOf<UInputModifier> ModifierClass)
	{
		for (const TObjectPtr<UInputModifier>& Modifier : Mapping.Modifiers)
		{
			if (Modifier && Modifier->IsA(ModifierClass))
			{
				return true;
			}
		}
		return false;
	}
}

bool FMJFallbackInputMappingTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	AMyCharacter* Player = World->SpawnActor<AMyCharacter>();
	if (!TestNotNull(TEXT("Character"), Player))
	{
		World->DestroyWorld(false);
		return false;
	}

	// 测试世界不会自动跑 BeginPlay，手动派发一次——兜底 IMC 正是在 BeginPlay 里建的
	Player->DispatchBeginPlay();

	UInputMappingContext* Context = Player->InventoryMappingContext;
	if (!TestNotNull(TEXT("Fallback mapping context created"), Context))
	{
		World->DestroyWorld(false);
		return false;
	}
	if (!TestNotNull(TEXT("Move action created"), Player->MoveAction) || !TestNotNull(TEXT("Look action created"), Player->LookAction))
	{
		World->DestroyWorld(false);
		return false;
	}

	// 新建的 UInputAction 默认是 Boolean，Move/Look 必须是 Axis2D，
	// 否则 Look()/Move() 里的 Value.Get<FVector2D>() 取不到值
	TestEqual(TEXT("Move action is Axis2D"), (int32)Player->MoveAction->ValueType, (int32)EInputActionValueType::Axis2D);
	TestEqual(TEXT("Look action is Axis2D"), (int32)Player->LookAction->ValueType, (int32)EInputActionValueType::Axis2D);

	bool bFoundW = false;
	bool bFoundS = false;
	bool bFoundA = false;
	bool bFoundD = false;
	bool bFoundMouse2D = false;

	Context->ForEachKeyMapping([&](const FEnhancedActionKeyMapping& Mapping)
	{
		const bool bNegate = HasModifierOfClass(Mapping, UInputModifierNegate::StaticClass());
		const bool bSwizzle = HasModifierOfClass(Mapping, UInputModifierSwizzleAxis::StaticClass());

		if (Mapping.Action == Player->MoveAction)
		{
			// W/S 要落在 Y 分量（前后），S/A 要取负；不加修饰器四个键会全挤在 X 上互相抵消
			if (Mapping.Key == EKeys::W) { bFoundW = true; TestFalse(TEXT("W not negated"), bNegate); TestTrue(TEXT("W swizzled to Y"), bSwizzle); }
			if (Mapping.Key == EKeys::S) { bFoundS = true; TestTrue(TEXT("S negated"), bNegate); TestTrue(TEXT("S swizzled to Y"), bSwizzle); }
			if (Mapping.Key == EKeys::A) { bFoundA = true; TestTrue(TEXT("A negated"), bNegate); TestFalse(TEXT("A stays on X"), bSwizzle); }
			if (Mapping.Key == EKeys::D) { bFoundD = true; TestFalse(TEXT("D not negated"), bNegate); TestFalse(TEXT("D stays on X"), bSwizzle); }
		}

		// 鼠标必须用 Mouse2D（Mouse XY 2D-Axis），X 给偏航、Y 给俯仰；
		// 引擎的 MouseY 已经是"上滑为正"，再加 Negate 就会变成反转
		if (Mapping.Action == Player->LookAction && Mapping.Key == EKeys::Mouse2D)
		{
			bFoundMouse2D = true;
			TestFalse(TEXT("Look does not negate MouseY (engine MouseY is already up-positive)"), bNegate);
		}
	});

	TestTrue(TEXT("W mapped to Move"), bFoundW);
	TestTrue(TEXT("S mapped to Move"), bFoundS);
	TestTrue(TEXT("A mapped to Move"), bFoundA);
	TestTrue(TEXT("D mapped to Move"), bFoundD);
	TestTrue(TEXT("Look mapped to Mouse2D"), bFoundMouse2D);

	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJRuinsMapRawInputOnlyTest, "Wangyi.Input.RuinsMapUsesRawInputOnly",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJRuinsMapRawInputOnlyTest::RunTest(const FString& Parameters)
{
	const UWorld::InitializationValues Init = UWorld::InitializationValues()
		.AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
		.ShouldSimulatePhysics(false).SetTransactional(false);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
	if (!TestNotNull(TEXT("World"), World)) return false;

	ARuinsMapCharacter* Player = World->SpawnActor<ARuinsMapCharacter>();
	if (!TestNotNull(TEXT("RuinsMapCharacter"), Player))
	{
		World->DestroyWorld(false);
		return false;
	}

	// 这个角色在 SetupPlayerInputComponent 里用原生 BindKey/BindAxisKey 接管全部操作，
	// 必须关掉 Enhanced Input，否则同一动作会被两套输入各触发一次：
	// 鼠标灵敏度翻倍、Tab 开了立刻又关、开火与交互重复执行。
	TestFalse(TEXT("RuinsMapCharacter disables the Enhanced Input path"), Player->bUseEnhancedInput);

	// 关掉之后就不该再建兜底 IMC（建了也只会白占内存）
	Player->DispatchBeginPlay();
	TestNull(TEXT("No fallback mapping context is built when Enhanced Input is off"), Player->InventoryMappingContext);

	World->DestroyWorld(false);
	return true;
}

#endif
