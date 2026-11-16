#include "Gameplay/RuinsPassageStreamer.h"

#include "Engine/LevelStreaming.h"
#include "Engine/TriggerBox.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

void ARuinsPassageStreamer::BeginPlay()
{
    Super::BeginPlay();

    Surface = UGameplayStatics::GetStreamingLevel(this, TEXT("L_Surface"));
    Underground = UGameplayStatics::GetStreamingLevel(this, TEXT("L_Underground"));

    if (!TopTrigger || !BottomTrigger || !SurfaceExitTrigger || !SurfacePreloadTrigger || !Surface || !Underground)
    {
        UE_LOG(LogTemp, Error, TEXT("%s: missing S01 trigger or level"), *GetName());
        return;
    }
    
    TopTrigger->OnActorBeginOverlap.AddUniqueDynamic(this, &ARuinsPassageStreamer::OnPreloadEntered);
    SurfacePreloadTrigger->OnActorBeginOverlap.AddUniqueDynamic(this, &ARuinsPassageStreamer::OnPreloadEntered);

    SurfaceExitTrigger->OnActorEndOverlap.AddUniqueDynamic(this, &ARuinsPassageStreamer::OnExitLeft);
    BottomTrigger->OnActorEndOverlap.AddUniqueDynamic(this, &ARuinsPassageStreamer::OnExitLeft);

    Surface->OnLevelShown.AddUniqueDynamic(this, &ARuinsPassageStreamer::TryFinishPassage);
    Underground->OnLevelShown.AddUniqueDynamic(this, &ARuinsPassageStreamer::TryFinishPassage);
}

void ARuinsPassageStreamer::OnPreloadEntered(AActor* Trigger, AActor* OtherActor)
{
    if (OtherActor != UGameplayStatics::GetPlayerPawn(this, 0))
    {
        return;
    }

    bPassageActive = true;
    PendingExitLevel = nullptr;

    Surface->SetShouldBeLoaded(true);
    Surface->SetShouldBeVisible(true);

    Underground->SetShouldBeLoaded(true);
    Underground->SetShouldBeVisible(true);
}

void ARuinsPassageStreamer::OnExitLeft(AActor* Trigger, AActor* OtherActor)
{
    if (!bPassageActive || OtherActor != UGameplayStatics::GetPlayerPawn(this, 0))
    {
        return;
    }

    const bool bSurfaceExit = Trigger == SurfaceExitTrigger.Get();

    const ATriggerBox* InnerTrigger = bSurfaceExit ? TopTrigger.Get() : SurfacePreloadTrigger.Get();

    const FVector ExitCenter = Trigger->GetActorLocation();
    const FVector Outward = ExitCenter - InnerTrigger->GetActorLocation();
    const FVector PlayerOffset = OtherActor->GetActorLocation() - ExitCenter;

    if (FVector::DotProduct(PlayerOffset, Outward) <= 0.0)
    {
        PendingExitLevel = nullptr;
        return;
    }

    PendingExitLevel = bSurfaceExit ? Surface.Get() : Underground.Get();
    TryFinishPassage();
}

void ARuinsPassageStreamer::TryFinishPassage()
{
    if (!bPassageActive || !PendingExitLevel || !PendingExitLevel->IsLevelVisible())
    {
        return;
    }

    const bool bSurfaceExit = PendingExitLevel.Get() == Surface.Get();
    const ATriggerBox* Exit = bSurfaceExit ? SurfaceExitTrigger.Get() : BottomTrigger.Get();
    const ATriggerBox* Inner = bSurfaceExit ? TopTrigger.Get() : SurfacePreloadTrigger.Get();
    APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);

    if (!Player || Exit->IsOverlappingActor(Player) || FVector::DotProduct(Player->GetActorLocation() - Exit->GetActorLocation(),
        Exit->GetActorLocation() - Inner->GetActorLocation()) <= 0.0)
    {
        return;
    }

    ULevelStreaming* LevelToUnload =  bSurfaceExit ? Underground.Get() : Surface.Get();

    PendingExitLevel = nullptr;
    bPassageActive = false;

    LevelToUnload->SetShouldBeVisible(false);
    LevelToUnload->SetShouldBeLoaded(false);
}


