#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "GameFramework/HUD.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Game/RuinsMapGameMode.h"
#include "Gameplay/RuinsRitual.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "Inventory/InventoryComponent.h"
#include "Misc/Paths.h"
#include "Quests/CampStation.h"
#include "Quests/RuinsQuests.h"
#include "TimerManager.h"

namespace
{
void FacilityShot(const FString& Name)
{
    const FString Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("Saved/设施材质实机"));
    IFileManager::Get().MakeDirectory(*Dir,true);
    FScreenshotRequest::RequestScreenshot(Dir/(Name+TEXT(".png")),false,false);
}
struct FFacilityReview
{
    int32 Step=0,Waits=0;
    TWeakObjectPtr<ACameraActor> Camera;
    FString Caption;
};
}
static FAutoConsoleCommandWithWorld ReviewFacilitySurfaces(TEXT("Ruins.ReviewFacilitySurfaces"),TEXT("Photograph the placed camp stations or test both core offerings"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if(!World || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(),TEXT("RuinsArtPreview")))return;
    const auto State=MakeShared<FFacilityReview>();
    FTimerHandle Timer;
    World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateLambda([World,State]()
    {
        if(++State->Waits>60){UE_LOG(LogTemp,Error,TEXT("Facility review timeout at %d"),State->Step);FPlatformMisc::RequestExit(false);return;}
        auto* PC=World->GetFirstPlayerController();
        if(!PC || !PC->GetPawn())return;
        if(!State->Camera.IsValid()){
            if(auto* HUD=PC->GetHUD())HUD->bShowHUD=false;
            State->Camera=World->SpawnActor<ACameraActor>();
            State->Camera->GetCameraComponent()->SetFieldOfView(54.f);
            State->Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
            PC->HiddenActors.AddUnique(PC->GetPawn());
        }
        auto Frame=[&](FVector Eye,FVector Target){
            State->Camera->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
            PC->SetViewTarget(State->Camera.Get());
        };
        if(World->GetAuthGameMode<AQuestHubMode>()){
            static const ECampStationType Stops[]={ECampStationType::Board,ECampStationType::Craft,ECampStationType::Shop,ECampStationType::Storage};
            const int32 Index=State->Step/2;
            if(Index>=UE_ARRAY_COUNT(Stops)){FPlatformMisc::RequestExit(false);return;}
            if(State->Step%2==0){
                for(TActorIterator<ACampStation> It(World);It;++It){
                    if(It->StationType!=Stops[Index])continue;
                    FVector Center,Extent;It->GetActorBounds(false,Center,Extent);
                    const double Distance=FMath::Max(210.,Extent.Z*3.85);
                    const FVector Offset=It->GetActorRightVector()*Distance+It->GetActorForwardVector()*(Distance*.24)+FVector(0,0,Extent.Z*.65);
                    Frame(Center+Offset,Center);
                    State->Caption=It->DisplayName();
                    ++State->Step;return;
                }
                return;
            }
            FacilityShot(State->Caption);
        }else{
            auto* Mode=World->GetAuthGameMode<ARuinsMapGameMode>();
            auto* Player=Cast<ARuinsMapCharacter>(PC->GetPawn());
            if(!Mode || !Player || !Mode->IsRunning())return;
            const int32 Index=State->Step/6;
            if(Index>=2){FPlatformMisc::RequestExit(false);return;}
            const bool Vault=Index==1;
            ARuinsCoreAltar* Stone=nullptr;
            for(TActorIterator<ARuinsCoreAltar> It(World);It;++It)if(It->IsDungeon()==Vault){Stone=*It;break;}
            if(!Stone)return;
            const FVector Origin=Stone->GetActorLocation();
            switch(State->Step%6){
            case 0:{
                FCollisionQueryParams Params(SCENE_QUERY_STAT(AltarReview),false,Stone);
                Params.AddIgnoredActor(Player);
                const FVector Target=Origin+FVector(0,0,15);
                FVector Eye=Target+FVector(70,114,88);
                for(int32 I=0;I<16;++I){
                    const FVector Offset=FVector(47,171,110).RotateAngleAxis(22.5*I,FVector::UpVector);
                    if(!World->LineTraceTestByChannel(Target,Target+Offset,ECC_Visibility,Params)){Eye=Target+Offset;break;}
                }
                Player->SetActorLocation(Origin+FVector(75,0,95));
                Frame(Eye,Target);
                State->Caption=Vault?TEXT("地牢供奉台"):TEXT("日轮供奉台");
                break;
            }
            // Allow the normal exposure adaptation to settle when moving from the plaza to the vault.
            case 3:FacilityShot(State->Caption+TEXT("_未点亮"));break;
            case 4:{
                const FName ID=Vault?TEXT("B02VaultCore"):TEXT("B01SolarCore");
                Player->InventoryComponent->AddItemAuto(ID);
                Stone->Offer(Player);
                if(!Mode->IsAltarLit(Vault)){UE_LOG(LogTemp,Error,TEXT("Facility offering failed: %s"),*ID.ToString());FPlatformMisc::RequestExit(false);return;}
                UE_LOG(LogTemp,Display,TEXT("Facility offering accepted: %s"),*ID.ToString());
                break;
            }
            case 5:FacilityShot(State->Caption+TEXT("_已点亮"));break;
            }
        }
        ++State->Step;
    }),1.5f,true,3.f);
}));
#endif
