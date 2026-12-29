#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Camera/CameraComponent.h"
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
#include "Gameplay/RuinsBossBeam.h"
#include "UI/RuinsMapHUD.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsMuzzleTest, "Wangyi.MapIntegration.LanternMuzzle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRuinsMuzzleTest::RunTest(const FString& Parameters)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false)
        .CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    auto* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    if (!TestNotNull(TEXT("World"), World)) return false;
    auto* Player = World->SpawnActor<ARuinsMapCharacter>();
    auto* Caster = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/物品/武器/模型/SM_祭灯铳.SM_祭灯铳"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    if (TestNotNull(TEXT("Player"), Player) && TestNotNull(TEXT("Caster"), Caster) && TestNotNull(TEXT("Cube"), Cube))
    {
        Player->FollowCamera->SetWorldLocation(FVector(-300, 0, 100));
        Player->HandWeapon->SetStaticMesh(Caster);
        Player->HandWeapon->SetWorldTransform(FTransform(FRotator(0, 180, 0), FVector(34.175, 45, 70.062)));
        auto AddBox = [&](FVector Position)
        {
            auto* Box = World->SpawnActor<AStaticMeshActor>();
            auto* Mesh = Box->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(Cube);
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
            Box->SetActorScale3D(FVector(.2, .2, .2));
            Box->SetActorLocation(Position);
            return Box;
        };
        auto* Target = AddBox(FVector(800, 0, 100));
        FVector Start, End;
        FHitResult Hit;
        TestTrue(TEXT("Muzzle converges on camera target"), Player->TraceWeaponShot(false, 1000, Start, End, Hit) && Hit.GetActor() == Target);
        TestTrue(TEXT("Starts at barrel center"), Start.Equals(FVector(50,45,85), .05));
        TestTrue(TEXT("Ends at target surface"), End.Equals(FVector(790,0,100), .1));
        TestTrue(TEXT("Caster has an authored muzzle"), Caster->FindSocket(TEXT("Muzzle")) != nullptr);
        auto* Beam = World->SpawnActor<ARuinsBossBeam>(Start, FRotator::ZeroRotator);
        Beam->ShowShot(Player->HandWeapon, End, FLinearColor::Yellow, true, true);
        Player->HandWeapon->AddWorldOffset(FVector(8, 5, 25));
        Beam->Tick(.033f);
        TestTrue(TEXT("Moving gun carries the live beam"), Beam->GetActorLocation().Equals(Player->HandWeapon->GetSocketLocation(TEXT("Muzzle")), .05));
        Player->HandWeapon->AddWorldOffset(FVector(-8, -5, -25));
        // 准心能看到目标，但枪口前方被低矮掩体挡住。
        auto* Cover = AddBox(FVector(110, 41, 86));
        FHitResult Blocked;
        TestTrue(TEXT("Cover blocks damage"), Player->TraceWeaponShot(false, 1000, Start, End, Blocked) && Blocked.GetActor() == Cover);
        TestTrue(TEXT("Beam stops at cover"), FMath::IsNearlyEqual(End.X, 100., .1));
        FHitResult Short;
        TestTrue(TEXT("Range is measured from muzzle"), Player->TraceWeaponShot(false, 30, Start, End, Short) &&
            !Short.bBlockingHit && FMath::IsNearlyEqual(FVector::Dist(Start, End), 30., .1));
    }
    World->DestroyWorld(false);
    return true;
}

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
        Test->TestTrue(TEXT("Mouse Y is not double-inverted by legacy settings"), FMath::IsNearlyEqual(Controller->RotationInput.Pitch, 1.f));
        Controller->RotationInput = FRotator::ZeroRotator;
        Mouse(EKeys::MouseY, -1.f);
        Test->TestTrue(TEXT("Mouse down lowers pitch"), FMath::IsNearlyEqual(Controller->RotationInput.Pitch, -1.f));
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
