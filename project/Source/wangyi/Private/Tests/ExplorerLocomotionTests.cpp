#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Characters/ExplorerLocomotion.h"
#include "Characters/RuinsMapCharacter.h"
#include "MyCharacter.h"
#include "Quests/CampResident.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/SkeletalMesh.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckExplorerPawn, FAutomationTestBase*, Test, bool, bCamp);
bool FCheckExplorerPawn::Update()
{
    UWorld* World = GEditor->PlayWorld;
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    auto* Pawn = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
    if (!Pawn && GetCurrentRunTime() < 35.) return false;
    if (!Test->TestNotNull(TEXT("Possessed player"), Pawn)) return true;
    Test->TestTrue(TEXT("Map uses expected pawn"), bCamp ? Pawn->IsA<ACampResident>() : Pawn->IsA<ARuinsMapCharacter>());
    auto* Body = Pawn->GetMesh();
    UActorComponent* Motion = Pawn->FindComponentByClass<UExplorerLocomotion>();
    if (!Test->TestNotNull(TEXT("Locomotion"), Motion) || !Test->TestNotNull(TEXT("Explorer body"), Body->GetSkeletalMeshAsset())) return true;
    Test->TestEqual(TEXT("Explorer mesh"), Body->GetSkeletalMeshAsset()->GetName(), FString(TEXT("SK_探索者")));
    Test->TestEqual(TEXT("First person visibility"), bool(Body->bOwnerNoSee), bCamp);
    auto* Movement = Pawn->GetCharacterMovement();
    // Drive the movement inputs to the pose selector in one PIE frame. This
    // isolates animation transitions from keyboard focus and level collisions.
    auto Check = [&](EMovementMode Mode, FVector Velocity, const TCHAR* Clip, bool bLoop, float Delta=.016f)
    {
        Movement->SetMovementMode(Mode);
        Movement->Velocity = Velocity;
        Motion->TickComponent(Delta, LEVELTICK_All, nullptr);
        auto* Single = Body->GetSingleNodeInstance();
        const bool OK = Single && Single->GetCurrentAsset() && Single->GetCurrentAsset()->GetName() == FString(TEXT("A_探索者_")) + Clip && Single->IsLooping() == bLoop;
        Test->TestTrue(FString::Printf(TEXT("%s plays %s"), *Pawn->GetClass()->GetName(),Clip), OK);
    };
    // Drain any initial landing caused by spawn height.
    Movement->SetMovementMode(MOVE_Walking);
    Movement->Velocity = FVector::ZeroVector;
    Motion->TickComponent(.5f, LEVELTICK_All, nullptr);
    Check(MOVE_Walking, FVector::ZeroVector, TEXT("待机"), true);
    // Idle→Walk has a dead band: the 4~6 cm/s residual speed jitter while blocked
    // must not toggle Idle/Walk (which used to restart the walk clip every frame).
    Check(MOVE_Walking, FVector(6,0,0), TEXT("待机"), true);
    Check(MOVE_Walking, FVector(4,0,0), TEXT("待机"), true);
    Check(MOVE_Walking, FVector(275,0,0), TEXT("行走"), true);
    // A bump/slowdown while sprinting can drop speed below the old 650/620
    // thresholds. The pose selector must use the sprint intent, not absolute speed.
    AMyCharacter* Explorer = Cast<AMyCharacter>(Pawn);
    if (Explorer) Explorer->SetSprinting(true);
    if (Explorer) Check(MOVE_Walking, FVector(650,0,0), TEXT("奔跑"), true);
    Check(MOVE_Walking, FVector(950,0,0), TEXT("奔跑"), true);
    if (Explorer)
    {
        // One frame without sprint intent (e.g. stamina refresh tick) must not
        // drop to Walk and restart the run clip.
        Explorer->SetSprinting(false);
        Check(MOVE_Walking, FVector(600,0,0), TEXT("奔跑"), true);
    }
    Check(MOVE_Falling, FVector(120,0,360), TEXT("起跳"), false);
    Check(MOVE_Falling, FVector(120,0,-260), TEXT("下落"), false);
    Check(MOVE_Walking, FVector::ZeroVector, TEXT("落地"), false, .30f);
    Check(MOVE_Walking, FVector::ZeroVector, TEXT("待机"), true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FExplorerLocomotionTest, "Wangyi.Player.ExplorerLocomotion", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FExplorerLocomotionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/地图/营地/L_营地")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckExplorerPawn(this, true));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/地图/遗迹/L_遗迹总图")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckExplorerPawn(this, false));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif