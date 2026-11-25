#include "UI/RuinsMapHUD.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Characters/RuinsMapCharacter.h"
#include "Game/SurvivalGameMode.h"
#include "Gameplay/ExtractionActors.h"
#include "Inventory/InventoryComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

void ARuinsMapHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!Canvas || !PlayerOwner) return;
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    const ARuinsMapCharacter* Player = Cast<ARuinsMapCharacter>(PlayerOwner->GetPawn());
    UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
    const FLinearColor White(.93f, .94f, .91f);
    const FLinearColor Gold(1.f, .78f, .25f);
    const FLinearColor Aqua(.25f, .9f, 1.f);
    const float Width = Canvas->SizeX;
    const float Height = Canvas->SizeY;
    DrawRect(FLinearColor(0.f, 0.f, 0.f, .65f), 16.f, 16.f, FMath::Min(Width - 32.f, 740.f), 100.f);
    DrawText(TEXT("MYSTERY RUINS  |  Connected surface + dungeon"), Gold, 30.f, 26.f, Font, 1.2f);
    DrawText(TEXT("WASD Move   Mouse Look   Shift Sprint   Space Jump   E Interact   Tab Inventory"), White, 30.f, 53.f, Font, 1.f);
    if (Mode)
    {
        const int32 Seconds = FMath::Max(0, FMath::CeilToInt(Mode->Remaining));
        DrawText(FString::Printf(TEXT("HP %.0f / %.0f    Gold %d    Time %02d:%02d    Keys %d"),
            Player ? Player->Health : 0.f, Player ? Player->MaxHealth : 100.f, Mode->Gold, Seconds / 60, Seconds % 60,
            Player ? Player->GetKeyCount() : 0), White, 30.f, 80.f, Font, 1.05f);
        FString Exit = Mode->bExitOpen ? TEXT("Extraction OPEN - hold position inside the northeast portal for 8s")
            : FString::Printf(TEXT("Extraction opens in %ds - explore and search chests"), FMath::Max(0, FMath::CeilToInt(Mode->GetExitOpenTime() - Mode->Elapsed)));
        if (Mode->ExitProgress > 0.f) Exit = FString::Printf(TEXT("EXTRACTING  %.1f / %.1fs   |   1 Speed / 2 Health upgrade: 50 gold"), Mode->ExitProgress, Mode->GetExtractionDuration());
        DrawRect(FLinearColor(0.f, 0.f, 0.f, .6f), 16.f, Height - 70.f, FMath::Min(Width - 32.f, 800.f), 44.f);
        DrawText(Exit, Aqua, 30.f, Height - 60.f, Font, 1.05f);

        if (Player && Mode->IsRunning())
        {
            for (TActorIterator<AExtractionZone> It(GetWorld()); It; ++It)
            {
                if (It->IsA<AExtractionFogZone>()) continue;
                FVector2D Screen;
                if (PlayerOwner->ProjectWorldLocationToScreen(It->GetActorLocation() + FVector(0.f, 0.f, 250.f), Screen)
                    && Screen.X > 20.f && Screen.X < Width - 200.f && Screen.Y > 125.f && Screen.Y < Height - 110.f)
                    DrawText(FString::Printf(TEXT("EXTRACTION  %.0fm"), FVector::Dist(Player->GetActorLocation(), It->GetActorLocation()) / 100.f), Aqua, Screen.X, Screen.Y, Font, 1.1f);
            }
        }
        if (Mode->Result != EExtractionResult::Waiting && !Mode->IsRunning())
        {
            const TCHAR* Outcome = Mode->Result == EExtractionResult::Extracted ? TEXT("EXTRACTION SUCCESS") : (Mode->Result == EExtractionResult::Dead ? TEXT("YOU DIED") : TEXT("TIME EXPIRED"));
            DrawRect(FLinearColor(0.f, 0.f, 0.f, .85f), Width * .5f - 240.f, Height * .4f, 480.f, 130.f);
            DrawText(Outcome, Gold, Width * .5f - 215.f, Height * .4f + 16.f, Font, 1.6f);
            DrawText(FString::Printf(TEXT("Score %d   Gold %d   Extracted value %d"), Mode->Score, Mode->Gold, Mode->ExtractedValue), White, Width * .5f - 215.f, Height * .4f + 56.f, Font, 1.f);
            DrawText(Mode->Result == EExtractionResult::Extracted ? TEXT("即将返回营地 · 按 R 立即返回") : TEXT("按 R 返回营地"), Aqua, Width * .5f - 215.f, Height * .4f + 92.f, Font, 1.1f);
        }
    }
    auto* Quest=GetGameInstance()->GetSubsystem<URuinsQuests>();
    const FString Tracking=Quest->Track(Player?Player->InventoryComponent:nullptr);
    if (!Tracking.IsEmpty())
    {
        float TextWidth=0.f, TextHeight=0.f;
        GetTextSize(Tracking, TextWidth, TextHeight, Font, 1.f);
        const float X=FMath::Max(16.f,Width-TextWidth-40.f);
        const float Y=X<760.f ? 156.f : 24.f;
        DrawRect(FLinearColor(0.f,0.f,0.f,.72f),X-8.f,Y-6.f,TextWidth+16.f,TextHeight+12.f);
        DrawText(Tracking,Gold,X,Y,Font);
        if (Player && Quest->SitePending())
        {
            const FVector Site=Quest->Active()->Site;
            FVector2D Screen;
            if (PlayerOwner->ProjectWorldLocationToScreen(Site,Screen) && Screen.X>16.f && Screen.X<Width-90.f && Screen.Y>110.f && Screen.Y<Height-80.f)
                DrawText(FString::Printf(TEXT("调查点  %.0fm"),FVector::Dist(Player->GetActorLocation(),Site)/100.f),Gold,Screen.X,Screen.Y,Font);
        }
    }
    if (!Quest->Error.IsEmpty()) DrawText(Quest->Error,FLinearColor::Red,30.f,178.f,Font,1.f);
    if (!Player) return;
    if (!Player->InteractionPrompt.IsEmpty())
    {
        DrawRect(FLinearColor(0.f, 0.f, 0.f, .7f), Width * .5f - 230.f, Height * .7f, 460.f, 38.f);
        DrawText(Player->InteractionPrompt, Gold, Width * .5f - 215.f, Height * .7f + 9.f, Font, 1.1f);
    }
    if (!Player->Notice.IsEmpty()) DrawText(Player->Notice, Aqua, 30.f, 132.f, Font, 1.15f);
}

