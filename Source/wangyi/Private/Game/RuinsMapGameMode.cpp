#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "UI/RuinsMapHUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/RuinsPatrolGuard.h"
#include "Engine/LevelStreaming.h"

ARuinsMapGameMode::ARuinsMapGameMode()
{
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M01(TEXT("/Game/AI/BP_MossGuard"));
    static ConstructorHelpers::FClassFinder<ARuinsPatrolGuard> M02(TEXT("/Game/AI/BP_TombGuard"));
    SurfaceGuard = M01.Class;
    UndergroundGuard = M02.Class;
    DefaultPawnClass = ARuinsMapCharacter::StaticClass();
    HUDClass = ARuinsMapHUD::StaticClass();
}

bool ARuinsMapGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
    // A newly logged-in controller starts in Spectating before it has its first pawn.
    // Use the engine's readiness / spectator-only checks for this initial spawn;
    // the match-mode filter treats that temporary state as a post-death spectator.
    return Result == EExtractionResult::Waiting && AGameModeBase::PlayerCanRestart_Implementation(Player);
}

void ARuinsMapGameMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    PatrolLevelCheck -= DeltaSeconds;
    if (PatrolLevelCheck <= 0.f)
    {
        PatrolLevelCheck = 1.f;
        for (const ULevelStreaming* Stream : GetWorld()->GetStreamingLevels())
        {
            if (!Stream || !Stream->IsLevelVisible()) continue;
            ULevel* Level = Stream->GetLoadedLevel();
            if (!Level || PopulatedPatrolLevels.Contains(Level)) continue;
            const FString Name = Stream->GetWorldAssetPackageName();
            const bool bDungeon = Name.EndsWith(TEXT("L_Underground"));
            if (bDungeon || Name.EndsWith(TEXT("L_Surface")))
            {
                PopulatedPatrolLevels.Add(Level);
                ARuinsPatrolGuard::Populate(Level, bDungeon ? UndergroundGuard : SurfaceGuard);
            }
        }
    }
    if (Result == EExtractionResult::Waiting || IsRunning() || bReturningToCamp) return;
    if (Result == EExtractionResult::Extracted) ExtractionResultSeconds += DeltaSeconds;
    auto* PC = UGameplayStatics::GetPlayerController(this, 0);
    if (ExtractionResultSeconds >= 3.f || (PC && PC->WasInputKeyJustPressed(EKeys::R)))
    {
        bReturningToCamp = true;
        UGameplayStatics::OpenLevel(this,TEXT("/Game/Quests/L_QuestHub"));
    }
}
