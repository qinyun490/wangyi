#if WITH_DEV_AUTOMATION_TESTS
#include "AI/RuinsPatrolGuard.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Gameplay/RaidLoot.h"
#include "Inventory/InventoryComponent.h"
#include "Characters/RuinsMapCharacter.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

// In a disposable standalone world: Ruins.TestMaterialPickups
static void TestMaterialPickups(UWorld* World)
{
    bool Ok=true;
    auto* Q=World->GetGameInstance()->GetSubsystem<URuinsQuests>();
    auto* Settings=GetDefault<URaidLootSettings>();
    auto* Definitions=Settings->ItemDefinitions.LoadSynchronous();
    Ok=Definitions && Settings->MonsterDrops.Num()==5;
    if(Definitions)for(auto Key:Definitions->GetRowNames()){
        const auto* D=Q->Warehouse->GetDefinition(Key);
        Ok &= D && D->Icon && D->GroundMesh.LoadSynchronous();
    }
    FActorSpawnParameters P;P.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    FVector Center(0,0,10000);
    auto* Floor=World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),Center,FRotator::ZeroRotator,P);
    Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Floor->SetActorScale3D(FVector(20,20,1));Floor->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
    auto* Player=World->SpawnActor<ARuinsMapCharacter>(ARuinsMapCharacter::StaticClass(),Center+FVector(150,0,145),FRotator::ZeroRotator,P);
    Player->InventoryComponent->ItemTable=Q->Warehouse->ItemTable;
    for(const auto& Profile:Settings->MonsterDrops){
        auto* Class=Profile.Monster.LoadSynchronous();
        if(!Class || Profile.Materials.IsEmpty()){Ok=false;continue;}
        auto* Enemy=World->SpawnActor<ARuinsPatrolGuard>(Class,Center+FVector(0,0,255),FRotator::ZeroRotator,P);
        if(!Enemy){Ok=false;continue;}
        FHitResult H; const bool FloorHit=World->LineTraceSingleByChannel(H,Enemy->GetActorLocation(),Enemy->GetActorLocation()-FVector(0,0,1000),ECC_Visibility,FCollisionQueryParams(NAME_None,false,Enemy));
        const float Damage=UGameplayStatics::ApplyDamage(Enemy,Enemy->Health+1,nullptr,nullptr,nullptr);
        UE_LOG(LogTemp,Display,TEXT("QA %s damage=%f health=%f floor=%d definitions=%d materials=%d"),*Enemy->GetName(),Damage,Enemy->Health,FloorHit,Ok,Profile.Materials.Num());
        UGameplayStatics::ApplyDamage(Enemy,9999,nullptr,nullptr,nullptr);
        TMap<FName,int32> Found;
        for(TActorIterator<ARaidGroundLoot> It(World);It;++It){
            auto* Ground=*It;if(FVector::Dist(Ground->GetActorLocation(),Center)>400)continue;
            auto Items=Ground->Items->Contents();if(Items.IsEmpty()){Ok=false;continue;}
            Found.FindOrAdd(Items[0].ItemID)+=Items[0].StackCount;
            Ok &= Ground->Reachable(Player);
            Player->PickupGround(Ground);
            Ok &= Ground->IsActorBeingDestroyed();
        }
        for(const auto& R:Profile.Materials){
            int32 N=Found.FindRef(R.Item);
            Ok &= (N==0?R.Chance<1.f:(N>=R.MinCount && N<=R.MaxCount));
        }
        UE_LOG(LogTemp,Display,TEXT("ItemKitQA %s collected types=%d cumulative=%d"),*Class->GetName(),Found.Num(),Ok);
        Player->InventoryComponent->LoadContents({});Enemy->Destroy();
    }
    UE_LOG(LogTemp,Display,TEXT("ItemKitQA FINAL=%s"),Ok?TEXT("PASS"):TEXT("FAIL"));
    if(FParse::Param(FCommandLine::Get(),TEXT("QuitAfterItemQA")))FPlatformMisc::RequestExit(false);
}
static FAutoConsoleCommandWithWorld MaterialQA(TEXT("Ruins.TestMaterialPickups"),TEXT("Test five monster blueprints in an isolated game world"),
 FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* W){if(W && W->IsGameWorld()){FTimerHandle Handle;W->GetTimerManager().SetTimer(Handle,FTimerDelegate::CreateStatic(&TestMaterialPickups,W),1.f,false);}}));
#endif
