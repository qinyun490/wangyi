#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Characters/ExplorerLocomotion.h"
#include "Characters/RuinsMapCharacter.h"
#include "Quests/CampResident.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/SkeletalMesh.h"
#include "Components/InputComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/RaidLoot.h"
#include "Engine/DataTable.h"

static void CheckWeaponAttacks(FAutomationTestBase& Test, ACharacter& Pawn, UActorComponent& Motion)
{
    auto* Bag = Pawn.FindComponentByClass<UInventoryComponent>();
    if (!Test.TestNotNull(TEXT("Equipment inventory"), Bag) || !Test.TestNotNull(TEXT("Attack input"), Pawn.InputComponent.Get())) return;
    auto Original = Bag->Contents();
    // Loading the ruins directly in PIE skips the camp departure that sets the raid item table.
    auto OriginalTable = Bag->ItemTable;
    Bag->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    Bag->LoadContents({});
    auto Fire = [&]()
    {
        for (const auto& Binding : Pawn.InputComponent->KeyBindings)
            if (Binding.Chord.Key == EKeys::LeftMouseButton && Binding.KeyEvent == IE_Pressed)
                Binding.KeyDelegate.Execute(EKeys::LeftMouseButton);
    };
    auto Clip = [&]() { return GetNameSafe(Pawn.GetMesh()->GetSingleNodeInstance()->GetCurrentAsset()); };
    auto Advance = [&](float Seconds) { Motion.TickComponent(Seconds, LEVELTICK_All, nullptr); };
    auto Bolts = [&]()
    {
        int32 Count = 0;
        for (const auto& Stack : Bag->GetGridItems())
            if (Stack.ItemID == TEXT("StoneBolt")) Count += Stack.StackCount;
        return Count;
    };
    const int32 Sword = Bag->AddItemToSlot(TEXT("SurveyBlade"), 0);
    Test.TestTrue(TEXT("Equip short sword"), Sword != INDEX_NONE);
    Fire();
    Test.TestEqual(TEXT("Click plays slash"), Clip(), FString(TEXT("A_探索者_短剑斜斩")));
    Advance(.92f);
    Test.TestEqual(TEXT("Slash returns to idle"), Clip(), FString(TEXT("A_探索者_待机")));
    Bag->DropItem(Sword);
    Test.TestTrue(TEXT("Equip crossbow"), Bag->AddItemToSlot(TEXT("ScoutBow"), 0) != INDEX_NONE);
    Fire();
    Test.TestEqual(TEXT("Empty crossbow stays ready"), Clip(), FString(TEXT("A_探索者_远程待机")));
    Bag->AddItemToGrid(TEXT("StoneBolt"), 0, 0, 2);
    Fire();
    Test.TestEqual(TEXT("Click plays crossbow shot"), Clip(), FString(TEXT("A_探索者_手弩射击")));
    Advance(.54f);
    Test.TestEqual(TEXT("Aiming preserves ammunition"), Bolts(), 2);
    Fire();
    Advance(.05f);
    Test.TestEqual(TEXT("Release fires one bolt"), Bolts(), 1);
    Advance(.62f);
    Test.TestEqual(TEXT("Recovery does not fire again"), Bolts(), 1);
    Test.TestEqual(TEXT("Shot returns to ready"), Clip(), FString(TEXT("A_探索者_远程待机")));
    auto* Movement = Pawn.GetCharacterMovement();
    Movement->Velocity = FVector(275,0,0);
    Advance(.016f);
    Test.TestEqual(TEXT("Walking with crossbow"), Clip(), FString(TEXT("A_探索者_远程行走")));
    Movement->Velocity = FVector(720,0,0);
    Advance(.016f);
    Test.TestEqual(TEXT("Running with crossbow"), Clip(), FString(TEXT("A_探索者_远程奔跑")));
    Movement->Velocity = FVector::ZeroVector;
    Bag->LoadContents({});
    Advance(.016f);
    Test.TestEqual(TEXT("Unequip restores free hands"), Clip(), FString(TEXT("A_探索者_待机")));
    Bag->ItemTable = OriginalTable;
    Bag->LoadContents(Original);
}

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
    Check(MOVE_Walking, FVector(275,0,0), TEXT("行走"), true);
    Check(MOVE_Walking, FVector(950,0,0), TEXT("奔跑"), true);
    Check(MOVE_Falling, FVector(120,0,360), TEXT("起跳"), false);
    Check(MOVE_Falling, FVector(120,0,-260), TEXT("下落"), false);
    Check(MOVE_Walking, FVector::ZeroVector, TEXT("落地"), false, .30f);
    Check(MOVE_Walking, FVector::ZeroVector, TEXT("待机"), true);
    if (!bCamp) CheckWeaponAttacks(*Test, *Pawn, *Motion);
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
