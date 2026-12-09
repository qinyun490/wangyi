#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InputComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Game/RuinsMapGameMode.h"
#include "Gameplay/RuinsMapDoor.h"
#include "UI/RuinsMapHUD.h"

DEFINE_LATENT_AUTOMATION_COMMAND_ONE_PARAMETER(FVerifyRuinsPawnControls, FAutomationTestBase*, Test);

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsMapDoorTest, "Wangyi.MapIntegration.DoorsAndControls", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRuinsMapDoorTest::RunTest(const FString& Parameters)
{
    const UWorld::InitializationValues Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    const ARuinsMapGameMode* Defaults = GetDefault<ARuinsMapGameMode>();
    TestTrue(TEXT("Map spawns its self-contained character"), Defaults->DefaultPawnClass == ARuinsMapCharacter::StaticClass());
    TestTrue(TEXT("Map has a native HUD"), Defaults->HUDClass == ARuinsMapHUD::StaticClass());
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (!TestNotNull(TEXT("Engine collision test mesh"), Cube)) { World->DestroyWorld(false); return false; }
    AStaticMeshActor* Left = World->SpawnActor<AStaticMeshActor>();
    AStaticMeshActor* Right = World->SpawnActor<AStaticMeshActor>();
    ARuinsMapDoor* Door = World->SpawnActor<ARuinsMapDoor>();
    ARuinsMapCharacter* Player = World->SpawnActor<ARuinsMapCharacter>();
    if (!Left || !Right || !Door || !Player) { AddError(TEXT("Could not spawn door fixture")); World->DestroyWorld(false); return false; }
    Left->GetStaticMeshComponent()->SetStaticMesh(Cube);
    Right->GetStaticMeshComponent()->SetStaticMesh(Cube);
    Left->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Right->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Left->SetActorLocation(FVector(-150.f, 0.f, 0.f));
    Right->SetActorLocation(FVector(150.f, 0.f, 0.f));
    Left->SetActorScale3D(FVector(.8f, .1f, 2.f));
    Right->SetActorScale3D(FVector(.8f, .1f, 2.f));
    Player->SetActorLocation(FVector(0.f, 250.f, 90.f));
    Door->LeftLeaf = Left;
    Door->RightLeaf = Right;
    Door->bUseLeafOriginsAsHinges = false;
    Door->LeftHingeWorld = FVector(-200.f, 0.f, 0.f);
    Door->RightHingeWorld = FVector(200.f, 0.f, 0.f);
    Door->bLocked = true;
    Door->KeyId = TEXT("Guard_Key");
    Door->InitialOpenFraction = 1.f;
    Door->InitializeLeaves();
    TestEqual(TEXT("A locked initial state wins over stale open metadata"), Door->OpenFraction, 0.f);
    TestFalse(TEXT("Locked door cannot open directly"), Door->SetOpen(true));
    TestFalse(TEXT("Wrong or absent key does not unlock"), Door->ToggleOpenForPlayer(Player));
    Player->GrantKey(TEXT("Guard_Key"));
    TestTrue(TEXT("Collected matching key unlocks door"), Door->ToggleOpenForPlayer(Player));
    TestFalse(TEXT("Lock cleared"), Door->bLocked);
    Door->Tick(1.f);
    TestTrue(TEXT("Left leaf turns around its explicit hinge"), Left->GetActorLocation().Equals(FVector(-200.f, -50.f, 0.f), .1f));
    TestTrue(TEXT("Right leaf turns around its explicit hinge"), Right->GetActorLocation().Equals(FVector(200.f, -50.f, 0.f), .1f));
    TestTrue(TEXT("Imported mesh scale preserved"), Left->GetActorScale3D().Equals(FVector(.8f, .1f, 2.f), .001f));
    TestTrue(TEXT("Open door can close again"), Door->SetOpen(false));
    Door->Tick(1.f);
    TestTrue(TEXT("Closed placement restored exactly"), Left->GetActorLocation().Equals(FVector(-150.f, 0.f, 0.f), .1f));
    TestTrue(TEXT("Closing does not consume the key"), Player->HasKey(TEXT("Guard_Key")));

    AStaticMeshActor* InitiallyOpenLeaf = World->SpawnActor<AStaticMeshActor>();
    InitiallyOpenLeaf->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    InitiallyOpenLeaf->GetStaticMeshComponent()->SetStaticMesh(Cube);
    InitiallyOpenLeaf->SetActorLocation(FVector(1000.f, 0.f, 0.f));
    ARuinsMapDoor* InitiallyOpenDoor = World->SpawnActor<ARuinsMapDoor>();
    InitiallyOpenDoor->LeftLeaf = InitiallyOpenLeaf;
    InitiallyOpenDoor->InitialOpenFraction = 1.f;
    InitiallyOpenDoor->InitializeLeaves();
    TestEqual(TEXT("Authored open passage restored at start"), InitiallyOpenDoor->OpenFraction, 1.f);
    TestTrue(TEXT("Initial pose uses the authored opening angle"), FMath::IsNearlyEqual(InitiallyOpenLeaf->GetActorRotation().Yaw, -90.f, .1f));
    InitiallyOpenDoor->InitializeLeaves();
    InitiallyOpenDoor->SetOpen(false);
    InitiallyOpenDoor->Tick(1.f);
    TestTrue(TEXT("Repeated initialization does not replace the closed reference"), InitiallyOpenLeaf->GetActorRotation().IsNearlyZero(.1f));

    World->DestroyWorld(false);
    // Opening storage installs a real viewport widget and switches the local player's input mode.
    ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/地图/遗迹/L_遗迹总图")));
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifyRuinsPawnControls(this));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

bool FVerifyRuinsPawnControls::Update()
{
    UWorld* World=GEditor->PlayWorld;
    APlayerController* Controller=World?World->GetFirstPlayerController():nullptr;
    auto* Player=Controller?Cast<ARuinsMapCharacter>(Controller->GetPawn()):nullptr;
    if (!Player || !Controller->IsLocalController() || !World->GetGameViewport() || !Player->InputComponent)
    {
        if(GetCurrentRunTime()<45.)return false;
        Test->AddError(TEXT("PIE did not provide a viewport with a possessed ruins explorer and input component"));
        return true;
    }
    UInputComponent* Input = Player->InputComponent;
    if (Test->TestNotNull(TEXT("Possession creates usable input without input assets"), Input))
    {
        auto Mouse = [&](FKey Key, float Value)
        {
            for (const FInputAxisKeyBinding& Binding : Input->AxisKeyBindings)
                if (Binding.AxisKey == Key) Binding.AxisDelegate.Execute(Value);
        };
        auto Press = [&](FKey Key)
        {
            for (const FInputKeyBinding& Binding : Input->KeyBindings)
                if (Binding.Chord.Key == Key && Binding.KeyEvent == IE_Pressed) Binding.KeyDelegate.Execute(Key);
        };
        Controller->RotationInput = FRotator::ZeroRotator;
        Mouse(EKeys::MouseX, 1.f);
        Mouse(EKeys::MouseY, 1.f);
        Test->TestTrue(TEXT("Mouse X reaches controller yaw"), FMath::IsNearlyEqual(Controller->RotationInput.Yaw, 1.f));
        // 我们的 SetupPlayerInputComponent 已把 legacy pitch scale 归一成 1，所以这里期望 +1（main 那边是 -1）。
        Test->TestTrue(TEXT("Mouse Y is not double-inverted by legacy settings"), FMath::IsNearlyEqual(Controller->RotationInput.Pitch, 1.f));
        Press(EKeys::Tab);
        Test->TestTrue(TEXT("Tab opens native inventory"), Player->bInventoryOpen);
        Controller->RotationInput = FRotator::ZeroRotator;
        Mouse(EKeys::MouseX, 1.f);
        Test->TestTrue(TEXT("Inventory suppresses camera motion"), Controller->RotationInput.IsNearlyZero());
        Press(EKeys::Tab);
        Test->TestFalse(TEXT("Tab closes inventory using the same captured binding"), Player->bInventoryOpen);
        Test->TestFalse(TEXT("Closing inventory restores captured cursor state"), Controller->bShowMouseCursor);
        Mouse(EKeys::MouseX, 1.f);
        Test->TestTrue(TEXT("Camera input works again after inventory closes"), FMath::IsNearlyEqual(Controller->RotationInput.Yaw, 1.f));
    }
    return true;
}
#endif
