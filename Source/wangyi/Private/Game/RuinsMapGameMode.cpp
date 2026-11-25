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
    MaxAliveEnemies = 32;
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
    if (IsRunning() && PatrolLevelCheck <= 0.f)
    {
        PatrolLevelCheck = 1.f;
        const auto& Streams = GetWorld()->GetStreamingLevels();
        int32 Budget = FMath::Clamp(SpawnBudgetPerSecond,1,8);
        for (int32 Offset = 0; Offset < Streams.Num() && Budget > 0; ++Offset)
        {
            const ULevelStreaming* Stream = Streams[(NextPatrolLevel+Offset)%Streams.Num()];
            if (!Stream || !Stream->IsLevelVisible()) continue;
            ULevel* Level = Stream->GetLoadedLevel();
            if (!Level) continue;
            const FString Name = Stream->GetWorldAssetPackageName();
            const bool bDungeon = Name.EndsWith(TEXT("L_Underground"));
            if (bDungeon || Name.EndsWith(TEXT("L_Surface")))
            {
                Budget -= ARuinsPatrolGuard::Populate(Level, bDungeon ? UndergroundGuard : SurfaceGuard,
                    this, Budget, MaxEnemiesPerLevel, AmbushRoutes);
            }
        }
        NextPatrolLevel = Streams.IsEmpty() ? 0 : (NextPatrolLevel+1)%Streams.Num();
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
