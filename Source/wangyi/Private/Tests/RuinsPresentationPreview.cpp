#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolGuard.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "Camera/CameraActor.h"
#include "Gameplay/RuinsBossBeam.h"
#include "Gameplay/ExtractionActors.h"
#include "Components/StaticMeshComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Game/RuinsMapGameMode.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Quests/RuinsQuests.h"
#include "Quests/CampResident.h"
#include "Quests/CampStation.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"
#include "UI/StorageScreen.h"
#include "Components/NativeWidgetHost.h"

// Opt-in art review in a disposable game session. Capture the actual viewport, including Slate.
static FAutoConsoleCommandWithWorld PreviewRuinsPresentation(TEXT("Ruins.PreviewPresentation"),TEXT("Capture the inventory and a boss laser in the loaded ruins map"),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
{
    if(!World || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(),TEXT("RuinsArtPreview")))return;
    struct FPreview { int32 Step=0, Tries=0; TWeakObjectPtr<ARuinsPatrolGuard> Boss; };
    const auto State=MakeShared<FPreview>();
    FTimerHandle Timer;
    World->GetTimerManager().SetTimer(Timer,FTimerDelegate::CreateLambda([World,State]()
    {
        auto* Mode=World->GetAuthGameMode<ARuinsMapGameMode>();
        auto* Player=Mode?Cast<ARuinsMapCharacter>(Mode->GetRunPlayer()):nullptr;
        auto* PC=World->GetFirstPlayerController();
        if(++State->Tries>100){UE_LOG(LogTemp,Error,TEXT("ArtPreview timeout at step %d"),State->Step);FPlatformMisc::RequestExit(false);return;}
        auto Shot=[](const TCHAR* Name,bool UI)
        {
            const auto Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("Saved/遗迹界面实机"));
            IFileManager::Get().MakeDirectory(*Dir,true);
            FScreenshotRequest::RequestScreenshot(Dir/(FString(Name)+TEXT(".png")),UI,false);
        };
        if(auto* Camp=World->GetAuthGameMode<AQuestHubMode>())
        {
            static const ECampStationType Stops[]={ECampStationType::Board,ECampStationType::Shop,ECampStationType::Craft,ECampStationType::Storage};
            auto* Resident=PC?Cast<ACampResident>(PC->GetPawn()):nullptr;
            if(!Resident)return;
            const int32 Index=State->Step/3;
            if(Index>=UE_ARRAY_COUNT(Stops)){FPlatformMisc::RequestExit(false);return;}
            const auto Stop=Stops[Index];
            if(State->Step==0){
                if(auto* Profile=World->GetGameInstance()->GetSubsystem<URuinsQuests>()){
                    Profile->State->Credits=140;
                    Profile->Warehouse->AddItemAuto(TEXT("RuinsShard"),7);
                    Profile->Warehouse->AddItemAuto(TEXT("FieldWrap"),2);
                    Profile->CampPack->AddItemAuto(TEXT("SurveyBlade"));
                }
            }
            switch(State->Step++%3){
            case 0:
                Camp->ReturnToHouse();
                for(TActorIterator<ACampStation> It(World);It;++It){
                    if(It->StationType!=Stop)continue;
                    const FVector Origin=It->GetActorLocation();
                    const FVector Stand=Origin+FVector(0,Origin.Y<0?135:-135,86);
                    Resident->SetActorLocation(Stand);
                    const FVector Target=Origin+FVector(0,0,Stop==ECampStationType::Storage?75:96);
                    PC->SetControlRotation((Target-Stand-FVector(0,0,65)).Rotation());
                    break;
                }
                break;
            case 1:
                if(auto* Facility=Resident->FocusedStation();Facility && Facility->StationType==Stop)Resident->Interact();
                if(!Camp->HasCampPanel()){UE_LOG(LogTemp,Error,TEXT("ArtPreview failed at camp station %d"),Index);FPlatformMisc::RequestExit(false);}
                break;
            case 2:
                static const TCHAR* Names[]={TEXT("委托板"),TEXT("商店"),TEXT("合成台"),TEXT("营地仓库")};
                Shot(Names[Index],true);
                break;
            }
            return;
        }
        if(!Player || !PC || !Mode->IsRunning())return;
        // 单独采集搜刮演示时，不依赖本局是否随机刷出日轮圣卫。
        if (State->Step==0 && FParse::Param(FCommandLine::Get(),TEXT("RuinsLootPreview")))
        {
            Player->GetCharacterMovement()->DisableMovement();
            State->Step=6;
        }
        if(State->Step==0)
        {
            auto* Bag=Player->InventoryComponent;
            Bag->AddItemAuto(TEXT("SurveyBlade"));Bag->AddItemAuto(TEXT("RuinsShard"),5);Bag->AddItemAuto(TEXT("FieldWrap"),2);
            Bag->AddItemAuto(TEXT("B01SolarCore"));Bag->AddItemAuto(TEXT("StoneVest"));
            Player->ToggleStorage();
        }
        else if(State->Step==1) Shot(TEXT("搜刮背包"),true);
        else if(State->Step==2) {Player->CloseStorage();Shot(TEXT("探索状态"),true);}
        else if(State->Step==3)
        {
            ARuinsPatrolGuard* Boss=nullptr;
            for(TActorIterator<ARuinsPatrolGuard> It(World);It;++It)
                if(It->SpawnSlot==TEXT("Boss/Sentinel")){Boss=*It;break;}
            if(!Boss)return;
            if(auto* AI=Cast<AAIController>(Boss->GetController()))
            {
                AI->StopMovement();
                if(AI->GetBrainComponent())AI->GetBrainComponent()->StopLogic(TEXT("Capture attack pose"));
            }
            const FVector Start=Boss->GetActorLocation();
            const float Distance=FMath::Min(Boss->CastRange*.78f,680.f);
            for(int32 I=0;I<12;++I)
            {
                const FVector Offset=FVector::ForwardVector.RotateAngleAxis(I*30,FVector::UpVector)*Distance;
                const FVector End=Start+Offset;
                FCollisionQueryParams Query(SCENE_QUERY_STAT(PreviewCamera),false,Boss);
                Query.AddIgnoredActor(Player);
                if(World->LineTraceTestByChannel(Start,End,ECC_Visibility,Query))continue;
                const FVector Mid=(Start+End)*.5f;
                const FVector Side=FVector::CrossProduct(Offset.GetSafeNormal(),FVector::UpVector);
                FVector CameraLocation=Mid+Side*(Distance*.95)+FVector(0,0,155);
                if(World->LineTraceTestByChannel(Mid,CameraLocation,ECC_Visibility,Query))
                    CameraLocation=Mid-Side*(Distance*.95)+FVector(0,0,155);
                if(World->LineTraceTestByChannel(Mid,CameraLocation,ECC_Visibility,Query))continue;
                Player->SetActorLocation(End);
                Player->GetCharacterMovement()->DisableMovement();
                if(!Boss->TryBeginStrike(Player))continue;
                auto* Camera=World->SpawnActor<ACameraActor>(CameraLocation,(Mid-CameraLocation).Rotation());
                PC->SetViewTarget(Camera);
                State->Boss=Boss;
                break;
            }
            if(!State->Boss.IsValid())return;
        }
        else if(State->Step==4)
        {
            auto* Boss=State->Boss.Get();
            if(!Boss)return;
            const float HP=Player->Health;
            for(int32 I=0;I<360 && Player->Health==HP;++I)
                if(Boss->TickStrike(Player,1.f/60.f))break;
            if(Player->Health>=HP){UE_LOG(LogTemp,Error,TEXT("ArtPreview beam missed"));FPlatformMisc::RequestExit(false);return;}
        }
        else if(State->Step==5)
        {
            for(TActorIterator<ARuinsBossBeam> It(World);It;++It)
            {
                TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
                for(auto* Part:Parts)
                    UE_LOG(LogTemp,Display,TEXT("ArtPreview %s visible=%d pos=%s size=%s"),
                        *Part->GetName(),Part->IsVisible(),*Part->GetComponentLocation().ToString(),*Part->Bounds.BoxExtent.ToString());
            }
            Shot(TEXT("日轮圣卫激光"),false);
        }
        else if(State->Step==6)
        {
            PC->SetViewTarget(Player);
            for(TActorIterator<AExtractionChest> It(World);It;++It)
            {
                // 当前区域可能没有祭坛匣。只尝试玩家能正常搜索的已加载容器。
                if(It->bLocked || It->LootPool.IsNone() || !It->Loot)continue;
                // Use a reachable interaction position before aiming the review camera inside the room.
                const FVector Chest=It->GetActorLocation();
                FCollisionQueryParams Query(SCENE_QUERY_STAT(ChestPreview),false,Player);
                Query.AddIgnoredActor(*It);
                Player->SetActorLocation(Chest+FVector(0,0,75));
                if(!It->CanSearch(Player))continue;
                FVector Stand=Player->GetActorLocation();
                for(int32 I=0;I<12;++I){
                    const FVector Heading=FVector::ForwardVector.RotateAngleAxis(30.f*I,FVector::UpVector);
                    Player->SetActorLocation(Chest+Heading*112.f+FVector(0,0,65));
                    if(It->CanSearch(Player)){Stand=Player->GetActorLocation();break;}
                }
                Player->SetActorLocation(Stand);
                if(It->Open(Player) && !It->Loot->GetGridItems().IsEmpty()){
                    const FVector Eye=Stand+FVector(0,0,105);
                    FVector Forward=FVector::ForwardVector;
                    float BestDepth=-1;
                    for(int32 I=0;I<16;++I){
                        const FVector Heading=FVector::ForwardVector.RotateAngleAxis(I*22.5f,FVector::UpVector);
                        FHitResult Hit;
                        const float Depth=World->LineTraceSingleByChannel(Hit,Eye,Eye+Heading*2400,ECC_Visibility,Query)?Hit.Distance:2400.f;
                        if(Depth>BestDepth){Forward=Heading;BestDepth=Depth;}
                    }
                    PC->SetViewTarget(World->SpawnActor<ACameraActor>(Eye,Forward.Rotation()));
                    break;
                }
                Player->CloseStorage();
            }
        }
        else if(State->Step==7){
            if(Player->SearchedChest.IsValid()){Shot(TEXT("搜索宝箱"),true);}
            else{UE_LOG(LogTemp,Error,TEXT("ArtPreview could not reach a nonempty container"));FPlatformMisc::RequestExit(false);return;}
        }
        else if(State->Step==8 && Player->SearchedChest.IsValid())
        {
            auto* Chest=Player->SearchedChest.Get();
            auto* Bag=Player->InventoryComponent;
            bool Transferred=false;
            for(TObjectIterator<UStorageScreen> It;It && !Transferred;++It){
                if(It->GetWorld()!=World || !It->InteractionSurface || !It->SourceRegion || !It->PackRegion)continue;
                const auto Grid=It->InteractionSurface->GetContent();
                if(!Grid)continue;
                const auto& Geometry=Grid->GetCachedGeometry();
                auto CellCenter=[](UWidget* Region,UInventoryComponent* Container,int32 X,int32 Y){
                    const auto& R=Region->GetCachedGeometry();
                    const auto S=R.GetLocalSize();
                    const double Step=FMath::Min(S.X/Container->GridWidth,S.Y/Container->GridHeight);
                    return R.LocalToAbsolute(FVector2D(X+.5,Y+.5)*Step);
                };
                for(const auto& Entry:Chest->Loot->GetGridItems()){
                    for(int Y=0;Y<Bag->GridHeight && !Transferred;++Y)for(int X=0;X<Bag->GridWidth && !Transferred;++X){
                        if(!Bag->CanTransfer(Chest->Loot,Entry.UID,Entry.bRotated,{X,Y},INDEX_NONE))continue;
                        const auto Pick=CellCenter(It->SourceRegion,Chest->Loot,Entry.GridX,Entry.GridY);
                        const auto Drop=CellCenter(It->PackRegion,Bag,X,Y);
                        auto Mouse=[](FVector2D P){return FPointerEvent(0,P,P,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0,FModifierKeysState());};
                        Grid->OnMouseButtonDown(Geometry,Mouse(Pick));
                        Grid->OnMouseMove(Geometry,Mouse(Drop));
                        Grid->OnMouseButtonUp(Geometry,Mouse(Drop));
                        FInventoryItem Check;
                        Transferred=!Chest->Loot->FindItem(Entry.UID,Check);
                    }
                    if(Transferred)break;
                }
            }
            Player->CloseStorage();
            if(Transferred && !Player->bInventoryOpen && !PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored() && !PC->bShowMouseCursor){
                UE_LOG(LogTemp,Display,TEXT("ArtPreview chest drag and exploration input restored"));
            }else{
                UE_LOG(LogTemp,Error,TEXT("ArtPreview field inventory interaction failed"));
            }
        }
        else { UE_LOG(LogTemp,Display,TEXT("ArtPreview captures complete"));FPlatformMisc::RequestExit(false); }
        ++State->Step;
    }),1.f,true,3.f);
}));
#endif
