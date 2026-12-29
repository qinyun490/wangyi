#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Game/QuestHubMode.h"
#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "Quests/CampResident.h"
#include "Quests/CampStation.h"

namespace
{
struct FCampInteractionFixture
{
    TWeakObjectPtr<ACampResident> Resident;
    TWeakObjectPtr<ACampStation> Station;
    TWeakObjectPtr<ACampStation> SpawnedStation;
    TWeakObjectPtr<APlayerController> Controller;
};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FArrangeCampInteraction,
    FAutomationTestBase*, Test, TSharedPtr<FCampInteractionFixture>, Fixture);
bool FArrangeCampInteraction::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World)
    {
        Test->AddError(TEXT("营地 PIE 世界不存在"));
        return true;
    }
    auto* PC = World->GetFirstPlayerController();
    auto* Resident = PC ? Cast<ACampResident>(PC->GetPawn()) : nullptr;
    if (!PC || !Resident)
    {
        Test->AddError(TEXT("营地角色不存在"));
        return true;
    }
    auto* Station = [World]() -> ACampStation*
    {
        for (TActorIterator<ACampStation> It(World); It; ++It)
            if (It->StationType == ECampStationType::Board) return *It;
        return nullptr;
    }();
    if (!Station)
    {
        Test->AddError(TEXT("营地地图缺少委托板"));
        return true;
    }
    // 与 RuinsPresentationPreview 相同的站位，确保相机射线能命中设施。
    const FVector Origin = Station->GetActorLocation();
    const FVector Stand = Origin + FVector(0.f, Origin.Y < 0 ? 135.f : -135.f, 86.f);
    const FVector Target = Origin + FVector(0.f, 0.f, 96.f);
    Resident->SetActorLocation(Stand);
    PC->SetControlRotation((Target - Stand - FVector(0.f, 0.f, 65.f)).Rotation());
    Fixture->Resident = Resident;
    Fixture->Station = Station;
    Fixture->Controller = PC;
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifyCampInteraction,
    FAutomationTestBase*, Test, TSharedPtr<FCampInteractionFixture>, Fixture);
bool FVerifyCampInteraction::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    auto* Resident = Fixture->Resident.Get();
    auto* Station = Fixture->Station.Get();
    auto* Hub = World ? World->GetAuthGameMode<AQuestHubMode>() : nullptr;
    if (!World || !Resident || !Station || !Hub)
    {
        Test->AddError(TEXT("营地交互测试夹具不完整"));
        return true;
    }

    // 瞬移与转向后立即执行与按 E 一致的同步查询，不依赖组件轮询的帧序。
    if (Resident->GetInteraction()) Resident->GetInteraction()->Refresh();
    Test->TestTrue(TEXT("交互组件检测到委托板"),
        Resident->GetInteraction() && Resident->FocusedStation() == Station);
    Resident->Interact();
    Test->TestTrue(TEXT("统一交互接口打开委托板"), Hub->HasCampPanel());

    Hub->ReturnToHouse();
    Test->TestFalse(TEXT("关闭界面后营地 HUD 面板已清理"), Hub->HasCampPanel());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FArrangeRayFallbackStation,
    FAutomationTestBase*, Test, TSharedPtr<FCampInteractionFixture>, Fixture);
bool FArrangeRayFallbackStation::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    auto* Resident = Fixture->Resident.Get();
    auto* PC = Fixture->Controller.Get();
    if (!World || !Resident || !PC)
    {
        Test->AddError(TEXT("射线回退测试夹具不完整"));
        return true;
    }

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    // 故意不设置模型：这个设施没有任何碰撞，只能靠相机射线与交互位置求交命中。
    auto* Station = World->SpawnActor<ACampStation>(ACampStation::StaticClass(),
        Resident->GetActorLocation() + FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, Params);
    if (!Station)
    {
        Test->AddError(TEXT("无碰撞设施生成失败"));
        return true;
    }
    Station->StationType = ECampStationType::Craft;
    Fixture->SpawnedStation = Station;
    const FVector Eye = Resident->GetActorLocation() + FVector(0.f, 0.f, 65.f);
    PC->SetControlRotation((IInteractable::Execute_GetInteractionLocation(Station) - Eye).Rotation());
    return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifyRayFallbackStation,
    FAutomationTestBase*, Test, TSharedPtr<FCampInteractionFixture>, Fixture);
bool FVerifyRayFallbackStation::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    auto* Resident = Fixture->Resident.Get();
    auto* Station = Fixture->SpawnedStation.Get();
    auto* Hub = World ? World->GetAuthGameMode<AQuestHubMode>() : nullptr;
    if (!World || !Resident || !Station || !Hub)
    {
        Test->AddError(TEXT("射线回退测试夹具丢失"));
        return true;
    }

    if (Resident->GetInteraction()) Resident->GetInteraction()->Refresh();
    Test->TestTrue(TEXT("无碰撞设施可被视线射线选中"),
        Resident->GetInteraction() && Resident->FocusedStation() == Station);
    Resident->Interact();
    Test->TestTrue(TEXT("无碰撞设施可以打开界面"), Hub->HasCampPanel());
    Hub->ReturnToHouse();
    World->DestroyActor(Station);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCampInteractionTest,
    "Wangyi.Camp.InteractionInterface",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCampInteractionTest::RunTest(const FString&)
{
    auto Fixture = MakeShared<FCampInteractionFixture>();
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/地图/营地/L_营地")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.f));
    ADD_LATENT_AUTOMATION_COMMAND(FArrangeCampInteraction(this, Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyCampInteraction(this, Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FArrangeRayFallbackStation(this, Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(0.2f));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyRayFallbackStation(this, Fixture));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
