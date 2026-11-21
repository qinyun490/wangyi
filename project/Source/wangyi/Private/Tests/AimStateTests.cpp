// 系统：角色 / 职责：瞄准状态回归测试——手持远程武器才能开镜、相机切档与还原、武器扩散收紧、换近战/开背包后禁止 / 信号：无 / 方法：RunTest / 依赖：AMyCharacter, AWeapon_Shooting, AWeapon_Melee, USpringArmComponent, UCameraComponent
// 挂载场景：Automation RunTests Wangyi.Aim.AdsState
//
// 为什么要有这条：瞄准这条链的"前半截"以前是空的——AimPressed() 只调了个蓝图钩子
// （OnAimStart），C++ 里既没有瞄准状态、也从来没动过相机；而且默认地图实际跑的原生按键路径
// 连右键都没绑。这三件事编译期全都看不出来，单测也不报错，只有真按右键才发现"毫无反应"。
// 所以这里把状态机、守卫、相机档位、扩散收紧都钉住。

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "MyCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_Shooting.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMJAimStateTest, "Wangyi.Aim.AdsState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMJAimStateTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues()
        .AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false)
        .ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("Test world"), World)) return false;

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AMyCharacter* Character = World->SpawnActor<AMyCharacter>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    if (!TestNotNull(TEXT("Player character"), Character))
    {
        World->DestroyWorld(false);
        return false;
    }
    if (!TestNotNull(TEXT("CameraBoom"), Character->CameraBoom) || !TestNotNull(TEXT("FollowCamera"), Character->FollowCamera))
    {
        World->DestroyWorld(false);
        return false;
    }

    const float BaseArmLength = Character->CameraBoom->TargetArmLength;
    const float BaseFOV = Character->FollowCamera->FieldOfView;

    // ---- 1) 空手：不能瞄准，按了也不进状态 ----
    TestFalse(TEXT("空手时 CanAim 为假"), Character->CanAim());
    Character->SetAiming(true);
    TestFalse(TEXT("空手按右键不会进入瞄准"), Character->IsAiming());

    // ---- 2) 给一把枪：能瞄准，相机切到瞄准档，武器进入 ADS ----
    AWeapon_Shooting* Gun = World->SpawnActor<AWeapon_Shooting>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    if (!TestNotNull(TEXT("Gun"), Gun))
    {
        World->DestroyWorld(false);
        return false;
    }
    Gun->WeaponData = NewObject<UWeapon_DataAsset>(Gun);
    Gun->WeaponData->BaseSpread = 3.f;
    Gun->WeaponData->AimSpreadScale = 0.35f;
    Gun->SetOwner(Character);
    Character->CurrentWeapon = Gun;

    TestTrue(TEXT("持枪时 CanAim 为真"), Character->CanAim());
    Character->SetAiming(true);
    TestTrue(TEXT("进入瞄准状态"), Character->IsAiming());
    TestTrue(TEXT("弹簧臂拉近"), Character->CameraBoom->TargetArmLength < BaseArmLength);
    TestTrue(TEXT("FOV 收窄"), Character->FollowCamera->FieldOfView < BaseFOV);
    TestTrue(TEXT("武器进入 ADS"), Gun->IsAimingDownSights());

    // ---- 3) 松开右键：还原相机档位、武器退出 ADS ----
    Character->SetAiming(false);
    TestFalse(TEXT("退出瞄准状态"), Character->IsAiming());
    TestEqual(TEXT("弹簧臂还原"), Character->CameraBoom->TargetArmLength, BaseArmLength, 0.01f);
    TestEqual(TEXT("FOV 还原"), Character->FollowCamera->FieldOfView, BaseFOV, 0.01f);
    TestFalse(TEXT("武器退出 ADS"), Gun->IsAimingDownSights());

    // ---- 4) 换成近战：不能瞄准（"手持远程武器"这条口径）----
    AWeapon_Melee* Sword = World->SpawnActor<AWeapon_Melee>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
    if (TestNotNull(TEXT("Sword"), Sword))
    {
        Sword->WeaponData = NewObject<UWeapon_DataAsset>(Sword);
        Sword->SetOwner(Character);
        Character->CurrentWeapon = Sword;
        TestFalse(TEXT("近战武器不能瞄准"), Character->CanAim());
        Character->SetAiming(true);
        TestFalse(TEXT("拿近战时按右键不会进入瞄准"), Character->IsAiming());
    }

    // ---- 5) 背包打开：不能瞄准；已经瞄着也会被 Tick 兜底退出 ----
    Character->CurrentWeapon = Gun;
    Character->SetAiming(true);
    TestTrue(TEXT("先正常进入瞄准"), Character->IsAiming());
    Character->bInventoryOpen = true;
    TestFalse(TEXT("背包打开时 CanAim 为假"), Character->CanAim());
    Character->Tick(0.016f);
    TestFalse(TEXT("Tick 兜底把瞄准退出（避免卡在贴镜却打不了）"), Character->IsAiming());
    TestEqual(TEXT("背包打开并退出瞄准后相机也还原了"), Character->CameraBoom->TargetArmLength, BaseArmLength, 0.01f);
    Character->bInventoryOpen = false;

    World->DestroyWorld(false);
    return true;
}
#endif
