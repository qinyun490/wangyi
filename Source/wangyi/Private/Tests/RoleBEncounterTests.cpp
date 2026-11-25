#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Game/SurvivalGameMode.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Kismet/GameplayStatics.h"

namespace
{
UWorld* MakeEncounterWorld()
{
    const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false)
        .CreateAISystem(false).ShouldSimulatePhysics(false).SetTransactional(false);
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
    if(World)
    {
        // Pawn damage requires a registered authority GameMode in UE 5.7.
        // Use a temporary instance only to create it; these fixtures do not load camp saves.
        World->SetGameInstance(NewObject<UGameInstance>());
        FURL URL;URL.AddOption(TEXT("game=/Script/wangyi.SurvivalGameMode"));
        World->SetGameMode(URL);
        World->SetGameInstance(nullptr);
    }
    return World;
}
int32 AliveGuards(UWorld* World)
{
    int32 Count=0;
    for(TActorIterator<ARuinsPatrolGuard> It(World);It;++It)
        if(It->Health>0 && !It->IsActorBeingDestroyed())++Count;
    return Count;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoleBCombatTest,"Wangyi.RoleB.GuardCombat",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRoleBCombatTest::RunTest(const FString&)
{
    UWorld* World=MakeEncounterWorld();
    if(!TestNotNull(TEXT("World"),World))return false;
    auto* Mode=World->GetAuthGameMode<ASurvivalGameMode>();
    auto* Player=World->SpawnActor<ACombatCharacter>(FVector(500,0,100),FRotator::ZeroRotator);
    auto* Guard=World->SpawnActor<ARuinsPatrolGuard>(FVector(0,0,100),FRotator::ZeroRotator);
    auto* AI=World->SpawnActor<AAIController>();AI->Possess(Guard);
    Mode->StartRun(Player);
    Guard->ConfigureEncounter(true,true);
    const float EliteHealth=Guard->Health,EliteDamage=Guard->MeleeDamage;
    Guard->ConfigureEncounter(true,true);
    TestEqual(TEXT("Elite health scales only once"),Guard->Health,EliteHealth);
    TestEqual(TEXT("Elite damage scales only once"),Guard->MeleeDamage,EliteDamage);
    TestEqual(TEXT("Elite health bonus"),EliteHealth,150.f);
    Guard->UpdateEncounter(.1f,Mode);
    TestFalse(TEXT("Ambush ignores a distant player"),Guard->bAwakened);

    Player->SetActorLocation(FVector(130,0,100));
    auto* Wall=World->SpawnActor<AStaticMeshActor>();
    auto* Mesh=Wall->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->SetActorLocation(FVector(65,0,100));Wall->SetActorScale3D(FVector(.1f,4,4));
    Guard->UpdateEncounter(.1f,Mode);
    TestFalse(TEXT("Wall blocks ambush activation"),Guard->bAwakened);
    Wall->SetActorEnableCollision(false);
    Guard->UpdateEncounter(.1f,Mode);
    TestTrue(TEXT("Nearby visible player wakes ambush"),Guard->bAwakened);
    TestEqual(TEXT("Melee begins with windup"),Guard->EncounterState,ERuinsGuardState::Attacking);
    TestEqual(TEXT("Windup does not deal instant damage"),Player->Health,100.f);
    Wall->SetActorEnableCollision(true);
    Guard->UpdateEncounter(.5f,Mode);
    TestEqual(TEXT("Door closed during windup blocks damage"),Player->Health,100.f);
    Wall->SetActorEnableCollision(false);
    Guard->UpdateEncounter(2.f,Mode);
    Guard->UpdateEncounter(.5f,Mode);
    TestEqual(TEXT("Visible melee deals elite damage"),Player->Health,100.f-EliteDamage);
    Guard->UpdateEncounter(.1f,Mode);
    TestEqual(TEXT("Cooldown prevents repeated hits"),Player->Health,100.f-EliteDamage);
    Guard->UpdateEncounter(2.f,Mode);
    Player->SetActorLocation(FVector(500,0,100));
    Guard->UpdateEncounter(.5f,Mode);
    TestEqual(TEXT("Moving out of reach dodges windup"),Player->Health,100.f-EliteDamage);

    // No movement is simulated: two blocked chase windows must trigger recovery.
    Guard->UpdateEncounter(2.1f,Mode);Guard->UpdateEncounter(2.1f,Mode);
    TestTrue(TEXT("Blocked chase schedules recovery"),Guard->RecoveryCount>=2);
    auto* Dormant=World->SpawnActor<ARuinsPatrolGuard>(FVector(2000,0,100),FRotator::ZeroRotator);
    Dormant->ConfigureEncounter(true,false);
    TestEqual(TEXT("Ambush accepts a hit during the run"),UGameplayStatics::ApplyDamage(Dormant,1.f,nullptr,Player,nullptr),1.f);
    TestTrue(TEXT("Damaged ambush wakes even outside detection range"),Dormant->bAwakened);
    const float BeforeStop=Player->Health;
    Mode->FinishRun(EExtractionResult::TimedOut);
    Guard->UpdateEncounter(10.f,Mode);
    TestEqual(TEXT("Terminal run stops guard"),Guard->EncounterState,ERuinsGuardState::Stopped);
    TestEqual(TEXT("Terminal run cannot deal melee damage"),Player->Health,BeforeStop);

    TestEqual(TEXT("Terminal run also rejects external damage"),UGameplayStatics::ApplyDamage(Dormant,1.f,nullptr,Player,nullptr),0.f);
    World->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoleBPopulationTest,"Wangyi.RoleB.PopulationBudget",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRoleBPopulationTest::RunTest(const FString&)
{
    UWorld* World=MakeEncounterWorld();
    if(!TestNotNull(TEXT("World"),World))return false;
    auto* Mode=World->GetAuthGameMode<ASurvivalGameMode>();Mode->MaxAliveEnemies=6;
    auto* Player=World->SpawnActor<ACombatCharacter>(FVector(-5000,0,100),FRotator::ZeroRotator);
    for(int32 Route=0;Route<6;++Route)for(int32 Index=0;Index<3;++Index)
    {
        auto* Point=World->SpawnActor<ARuinsPatrolPoint>(FVector(Route*1200,Index*500,0),FRotator::ZeroRotator);
        Point->Route=FName(*FString::Printf(TEXT("Test%d"),Route));Point->Order=Index;Point->GuardCount=1;
    }
    auto Populate=[&](int32 Limit=16){return ARuinsPatrolGuard::Populate(World->PersistentLevel,ARuinsPatrolGuard::StaticClass(),Mode,2,Limit);};
    TestEqual(TEXT("No generation before start"),Populate(),0);
    Mode->StartRun(Player);
    TestEqual(TEXT("Per pass budget limits first batch"),Populate(),2);
    TestEqual(TEXT("Level limit prevents overflow"),Populate(2),0);
    for(int32 Batch=0;Batch<100;++Batch)Populate();
    TestEqual(TEXT("Repeated batches obey global limit"),AliveGuards(World),6);
    TSet<FString> Slots;
    TArray<ARuinsPatrolGuard*> Victims;
    for(TActorIterator<ARuinsPatrolGuard> It(World);It;++It){Slots.Add(It->SpawnSlot);Victims.Add(*It);}
    TestEqual(TEXT("No duplicate route slots"),Slots.Num(),6);
    for(auto* Guard:Victims)UGameplayStatics::ApplyDamage(Guard,10000,nullptr,Player,nullptr);
    TestEqual(TEXT("Deaths release all active capacity"),AliveGuards(World),0);
    TestEqual(TEXT("Dead route slots cannot respawn in the same stage"),Populate(),0);
    Mode->TideStage=1;
    for(int32 Batch=0;Batch<100;++Batch)Populate();
    TestEqual(TEXT("Next phase fills new slots within global limit"),AliveGuards(World),6);
    for(TActorIterator<ARuinsPatrolGuard> It(World);It;++It)
    {
        TestTrue(TEXT("Phase reinforcement is elite"),It->bElite);
        TestFalse(TEXT("Reinforcements do not reuse defeated slots"),Slots.Contains(It->SpawnSlot));
    }
    Mode->FinishRun(EExtractionResult::TimedOut);
    TestEqual(TEXT("No generation after terminal result"),Populate(),0);
    World->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoleBChainTest,"Wangyi.RoleB.StreamedChestChain",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRoleBChainTest::RunTest(const FString&)
{
    UWorld* World=MakeEncounterWorld();
    if(!TestNotNull(TEXT("World"),World))return false;
    auto SpawnChest=[&](const TCHAR* ID,FName Group,bool Locked){
        auto* Chest=World->SpawnActor<AExtractionChest>();
        Chest->PointID=ID;Chest->ChainGroup=Group;Chest->bLocked=Locked;Chest->bPlaceGroundPoint=false;
        Chest->DispatchBeginPlay();return Chest;
    };
    auto* Red=SpawnChest(TEXT("Red"),TEXT("ChainA"),false);Red->bTriggersChain=true;
    auto* Blue=SpawnChest(TEXT("Blue"),TEXT("ChainA"),true);
    auto* Other=SpawnChest(TEXT("Other"),TEXT("ChainB"),true);
    TestFalse(TEXT("Unopened red chest cannot trigger chain"),Red->UnlockLinkedChests());
    Red->bOpened=true;
    TestTrue(TEXT("First opening publishes chain event"),Red->UnlockLinkedChests());
    TestFalse(TEXT("Loaded linked chest unlocked"),Blue->bLocked);
    TestTrue(TEXT("Other group stays locked"),Other->bLocked);
    TestFalse(TEXT("Chain cannot fire twice"),Red->UnlockLinkedChests());
    auto* Late=SpawnChest(TEXT("LateLoaded"),TEXT("ChainA"),true);
    TestFalse(TEXT("Previously unloaded member inherits group unlock"),Late->bLocked);
    TestFalse(TEXT("Unlocking does not search or grant loot"),Late->bOpened);
    Blue->Destroy();Blue=SpawnChest(TEXT("Blue"),TEXT("ChainA"),true);
    TestFalse(TEXT("Reloaded member retains unlock"),Blue->bLocked);
    World->DestroyWorld(false);
    World=MakeEncounterWorld();
    TestTrue(TEXT("New run resets unlocked groups"),World->GetSubsystem<URaidLootState>()->UnlockedChains.IsEmpty());
    World->DestroyWorld(false);return true;
}
#endif
