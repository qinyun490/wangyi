// 系统：游戏 / 职责：见头文件 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "UI/RuinsMapHUD.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/RuinsPatrolGuard.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"

ARuinsMapGameMode::ARuinsMapGameMode()
{
    // 两种守卫各一只：地表用 BP_MossGuard，地下用 BP_TombGuard。
    // 路径写死且一定会用到 → 引用期加载；蓝图不在时只是留空，不会崩。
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

    // 每 1 秒看一眼：地表/地下子关卡一加载出来，就按巡逻路点把守卫刷进去。
    // 守卫是"加载后生成"而不是"预先摆在关卡里"，所以重开/换图不会残留上一局的尸体。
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

    // The original extraction mode disables pawn input on completion, so restart belongs to the mode.
    if (Result != EExtractionResult::Waiting && !IsRunning())
        if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
            if (PC->WasInputKeyJustPressed(EKeys::R)) RestartRun();
}
