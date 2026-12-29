#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Animation/AnimSequence.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Characters/ExplorerLocomotion.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/LightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/RaidLoot.h"
#include "Engine/DataTable.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

// Reproduce the equipped sword on the game pawn. Only runs in an opt-in art review session.
static FAutoConsoleCommandWithWorld CaptureExplorerSlash(TEXT("Ruins.CaptureExplorerSlash"),
    TEXT("Capture each slash pose with the gameplay weapon attachment"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if (!World || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(), TEXT("RuinsArtPreview"))) return;
    auto* PC = World->GetFirstPlayerController();
    FString Item = TEXT("SurveyBlade");
    FParse::Value(FCommandLine::Get(), TEXT("PreviewItem="), Item);
    const bool bRanged = Item == TEXT("ScoutBow") || Item == TEXT("LanternCaster") || Item == TEXT("RoyalRay");
    if (!bRanged && Item != TEXT("SurveyBlade") && Item != TEXT("SunMaul")) return;
    auto* Clip = LoadObject<UAnimSequence>(nullptr,bRanged ? TEXT("/Game/角色/探索者/A_探索者_手弩射击") : TEXT("/Game/角色/探索者/A_探索者_短剑斜斩"));
    if (!PC || !Clip) return;
    const FVector Stage(0,0,2000);
    auto* Pawn = World->SpawnActor<ARuinsMapCharacter>(Stage+FVector(0,0,88),FRotator::ZeroRotator);
    Pawn->SetActorEnableCollision(false);
    Pawn->SetActorTickEnabled(false);
    Pawn->GetCharacterMovement()->DisableMovement();
    Pawn->FindComponentByClass<UExplorerLocomotion>()->SetComponentTickEnabled(false);
    Pawn->InventoryComponent->ItemTable = GetDefault<URaidLootSettings>()->ItemDefinitions.LoadSynchronous();
    Pawn->InventoryComponent->LoadContents({});
    if (!ensure(Pawn->InventoryComponent->AddItemToSlot(FName(*Item),0) != INDEX_NONE))
    {
        FPlatformMisc::RequestExit(false);
        return;
    }
    auto* Mesh = Pawn->GetMesh();
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->PlayAnimation(Clip,false);
    Mesh->SetPlayRate(0.f);
    auto* Camera = World->SpawnActor<ACameraActor>();
    auto* Lens = Camera->GetCameraComponent();
    Lens->SetFieldOfView(52.f);
    Lens->SetConstraintAspectRatio(false);
    PC->SetViewTarget(Camera);
    for (const FRotator Direction : {FRotator(-42,150,0), FRotator(-28,-46,0)})
    {
        auto* Lamp = World->SpawnActor<ADirectionalLight>(Stage,Direction);
        Lamp->GetLightComponent()->SetMobility(EComponentMobility::Movable);
        Lamp->GetLightComponent()->SetIntensity(Direction.Yaw>0 ? 4.f : 2.f);
    }
    auto* Ground = World->SpawnActor<AStaticMeshActor>(Stage-FVector(0,0,8),FRotator::ZeroRotator);
    Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube")));
    Ground->SetActorScale3D(FVector(80,80,.16));
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("ExplorerFBX")/
        (FParse::Param(FCommandLine::Get(),TEXT("SwordBefore")) ? TEXT("UE_SlashBefore") : TEXT("UE_SlashAfter")) / Item);
    IFileManager::Get().MakeDirectory(*Folder,true);
    const auto Step = MakeShared<int32>(0);
    FTimerHandle Timer;
    const int32 LastFrame = FMath::RoundToInt(Clip->GetPlayLength()*30.f);
    World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateLambda([Mesh,Stage,Folder,Camera,Step,LastFrame]()
    {
        const int32 Frame = *Step/2;
        if (Frame>LastFrame) { FPlatformMisc::RequestExit(false); return; }
        if ((*Step)%2==0)
        {
            Mesh->SetPosition(Frame/30.f,false);
            const FVector Target = Stage+FVector(35,0,106);
            const FVector Eye = Target+FVector(222,202,65);
            Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
        }
        else FScreenshotRequest::RequestScreenshot(Folder/FString::Printf(TEXT("%02d.png"),Frame),false,false);
        ++*Step;
    }),.22f,true,1.5f);
}));
#endif
