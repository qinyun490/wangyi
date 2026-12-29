#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "GameFramework/PlayerController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Gameplay/RuinsRitual.h"
#include "Gameplay/RuinsBossBeam.h"
#include "Game/RuinsMapGameMode.h"
#include "Characters/RuinsMapCharacter.h"
#include "Inventory/InventoryComponent.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/AnimSequence.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "Gameplay/RaidLoot.h"
#include "Kismet/GameplayStatics.h"

namespace
{
UWorld* MakeEncounterWorld(bool BossRoom=false)
{
    const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreateNavigation(false)
        .CreateAISystem(true).ShouldSimulatePhysics(false).SetTransactional(false);
    auto* World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
    if(World)
    {
        // Pawn damage requires a registered authority GameMode in UE 5.7.
        // Use a temporary instance only to create it; these fixtures do not load camp saves.
        World->SetGameInstance(NewObject<UGameInstance>());
        FURL URL;URL.AddOption(BossRoom?TEXT("game=/Script/wangyi.RuinsMapGameMode"):TEXT("game=/Script/wangyi.SurvivalGameMode"));
        World->SetGameMode(URL);
        World->SetGameInstance(nullptr);
    }
    return World;
}
// Drive the actual saved selector with a deterministic clock in this navigation-free fixture.
void StepTree(AAIController* AI, float Duration)
{
    auto* Tree = CastChecked<UBehaviorTreeComponent>(AI->GetBrainComponent());
    if (!Tree->HasBeenInitialized()) static_cast<UActorComponent*>(Tree)->InitializeComponent();
    while (Duration > KINDA_SMALL_NUMBER)
    {
        const float Delta = FMath::Min(1.f/60.f, Duration);
        AI->GetWorld()->TimeSeconds += Delta;
        if (Tree->IsRunning()) Tree->TickComponent(Delta, LEVELTICK_All, nullptr);
        Duration -= Delta;
    }
}
int32 AliveGuards(UWorld* World)
{
    int32 Count=0;
    for(TActorIterator<ARuinsPatrolGuard> It(World);It;++It)
        if(It->Health>0 && !It->IsActorBeingDestroyed())++Count;
    return Count;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossLaserTest,"Wangyi.RoleB.BossLaser",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FBossLaserTest::RunTest(const FString&)
{
    UWorld* World=MakeEncounterWorld();
    const FVector Origin(0,0,100), OnAxis(700,0,100);
    auto* Player=World->SpawnActor<ACombatCharacter>(OnAxis,FRotator::ZeroRotator);
    World->GetAuthGameMode<ASurvivalGameMode>()->StartRun(Player);
    auto* Beam=World->SpawnActor<ARuinsBossBeam>(Origin,FRotator::ZeroRotator);
    Beam->Aim(FVector::ForwardVector,900,12,FLinearColor::Yellow);
    const float StartHealth=Player->Health;
    Beam->UpdateBeam(Player,7,.1f);
    TestEqual(TEXT("预警没有伤害"),Player->Health,StartHealth);
    auto* Wall=World->SpawnActor<AStaticMeshActor>();
    auto* Mesh=Wall->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->SetActorLocation(FVector(350,0,100));
    Wall->SetActorScale3D(FVector(.15,4,4));
    Beam->Pulse(.3f);
    Beam->UpdateBeam(Player,7,.1f);
    TestEqual(TEXT("掩体挡住光束"),Player->Health,StartHealth);
    Wall->SetActorEnableCollision(false);
    Player->SetActorLocation(OnAxis+FVector(0,180,0));
    Beam->UpdateBeam(Player,7,.05f);
    TestEqual(TEXT("侧移可躲开固定瞄准线"),Player->Health,StartHealth);
    Player->SetActorLocation(OnAxis);
    Beam->UpdateBeam(Player,7,.05f);
    Beam->UpdateBeam(Player,7,.05f);
    TestEqual(TEXT("同一段激光只扣一次血"),Player->Health,StartHealth-7);
    Beam->Pulse(.3f);
    Beam->UpdateBeam(Player,7,.05f);
    TestEqual(TEXT("下一段激光可再次命中"),Player->Health,StartHealth-14);
    World->DestroyWorld(false);
    return true;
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
    Guard->PatrolTree = LoadObject<UBehaviorTree>(nullptr,TEXT("/Game/怪物/行为/BT_遗迹怪物巡逻与战斗.BT_遗迹怪物巡逻与战斗"));
    if (!TestTrue(TEXT("Start the shipped guard tree"),AI->RunBehaviorTree(Guard->PatrolTree))) { World->DestroyWorld(false); return false; }
    Guard->ConfigureEncounter(true,true);
    const float EliteHealth=Guard->Health,EliteDamage=Guard->MeleeDamage;
    Guard->ConfigureEncounter(true,true);
    TestEqual(TEXT("Elite health scales only once"),Guard->Health,EliteHealth);
    TestEqual(TEXT("Elite damage scales only once"),Guard->MeleeDamage,EliteDamage);
    TestEqual(TEXT("Elite health bonus"),EliteHealth,150.f);
    StepTree(AI,.25f);
    TestFalse(TEXT("Ambush ignores a distant player"),Guard->bAwakened);

    Player->SetActorLocation(FVector(130,0,100));
    auto* Wall=World->SpawnActor<AStaticMeshActor>();
    auto* Mesh=Wall->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->SetActorLocation(FVector(65,0,100));Wall->SetActorScale3D(FVector(.1f,4,4));
    StepTree(AI,.25f);
    TestFalse(TEXT("Wall blocks ambush activation"),Guard->bAwakened);
    Wall->SetActorEnableCollision(false);
    StepTree(AI,.25f);
    TestTrue(TEXT("Nearby visible player wakes ambush"),Guard->bAwakened);
    TestEqual(TEXT("Melee begins with windup"),Guard->EncounterState,ERuinsGuardState::Attacking);
    TestEqual(TEXT("Windup does not deal instant damage"),Player->Health,100.f);
    Wall->SetActorEnableCollision(true);
    StepTree(AI,.5f);
    TestEqual(TEXT("Door closed during windup blocks damage"),Player->Health,100.f);
    Wall->SetActorEnableCollision(false);
    StepTree(AI,1.6f);
    StepTree(AI,.5f);
    TestEqual(TEXT("Visible melee deals elite damage"),Player->Health,100.f-EliteDamage);
    StepTree(AI,.25f);
    TestEqual(TEXT("Cooldown prevents repeated hits"),Player->Health,100.f-EliteDamage);
    for (int32 Frame=0; Frame<180 && Guard->EncounterState!=ERuinsGuardState::Attacking; ++Frame)
        StepTree(AI,1.f/60.f);
    TestEqual(TEXT("Next swing starts before the dodge"),Guard->EncounterState,ERuinsGuardState::Attacking);
    Player->SetActorLocation(FVector(500,0,100));
    StepTree(AI,.5f);
    TestEqual(TEXT("Moving out of reach dodges windup"),Player->Health,100.f-EliteDamage);

    // No movement is simulated: two blocked chase windows must trigger recovery.
    StepTree(AI,9.f);
    auto* Board = AI->GetBlackboardComponent();
    auto* Active = CastChecked<UBehaviorTreeComponent>(AI->GetBrainComponent())->GetActiveNode();
    TestTrue(FString::Printf(TEXT("Blocked chase schedules recovery (count=%d, task=%s, distance=%.0f, target=%s, approach=%d, movement=%d, return=%d)"),
        Guard->RecoveryCount, Active ? *Active->GetNodeName() : TEXT("None"), Guard->GetDistanceTo(Player),
        *GetNameSafe(Board->GetValueAsObject(TEXT("CombatTarget"))), Board->GetValueAsBool(TEXT("NeedsApproach")),
        Board->GetValueAsBool(TEXT("MoveAvailable")), Board->GetValueAsBool(TEXT("ReturnRequired"))), Guard->RecoveryCount>=2);
    auto* Dormant=World->SpawnActor<ARuinsPatrolGuard>(FVector(2000,0,100),FRotator::ZeroRotator);
    Dormant->ConfigureEncounter(true,false);
    TestEqual(TEXT("Ambush accepts a hit during the run"),UGameplayStatics::ApplyDamage(Dormant,1.f,nullptr,Player,nullptr),1.f);
    TestTrue(TEXT("Damaged ambush wakes even outside detection range"),Dormant->bAwakened);
    const float BeforeStop=Player->Health;
    Mode->FinishRun(EExtractionResult::TimedOut);
    StepTree(AI,1.f);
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
    // 刷新判定从控制器枚举玩家。六条路线均处于 60 米内，且不触发 6 米避让。
    auto* Player=World->SpawnActor<ACombatCharacter>(FVector(3000,-1800,100),FRotator::ZeroRotator);
    auto* PC=World->SpawnActor<APlayerController>();
    // 临时世界未进入 BeginPlay，控制器不会像正式关卡一样自动注册。
    if (World->GetNumPlayerControllers()==0) World->AddController(PC);
    PC->Possess(Player);
    TestEqual(TEXT("刷新逻辑可以枚举玩家"),World->GetNumPlayerControllers(),1);
    TestTrue(TEXT("玩家控制器已接管角色"),PC->GetPawn()==Player);
    for(int32 Route=0;Route<6;++Route)for(int32 Index=0;Index<3;++Index)
    {
        auto* Point=World->SpawnActor<ARuinsPatrolPoint>(FVector(Route*1200,Index*500,0),FRotator::ZeroRotator);
        Point->Route=FName(*FString::Printf(TEXT("Test%d"),Route));Point->Order=Index;Point->GuardCount=1;
    }
    auto Populate=[&](int32 Limit=16){return ARuinsPatrolGuard::Populate(World->PersistentLevel,ARuinsPatrolGuard::StaticClass(),Mode,2,Limit);};
    TestEqual(TEXT("No generation before start"),Populate(),0);
    TestTrue(TEXT("开始对局后才允许分批生成"),Mode->StartRun(Player));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRuinsRitualTest,"Wangyi.RoleB.BossRitual",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRuinsRitualTest::RunTest(const FString&)
{
    auto* W=MakeEncounterWorld(true);
    auto* Mode=W->GetAuthGameMode<ARuinsMapGameMode>();
    auto* Player=W->SpawnActor<ARuinsMapCharacter>(FVector(-1500,0,100),FRotator::ZeroRotator);
    auto* Bag=Player->FindComponentByClass<UInventoryComponent>();
    Bag->ItemTable=LoadObject<UDataTable>(nullptr,TEXT("/Game/物品/DT_物品总表.DT_物品总表"));
    Mode->StartRun(Player);
    for(int32 Layer=0;Layer<2;++Layer)
        for(int32 I=0;I<4;++I)
        {
            auto* P=W->SpawnActor<ARuinsPatrolPoint>(FVector(I*500,Layer*3000,0),FRotator::ZeroRotator);
            P->Route=Layer?TEXT("U04"):TEXT("D02");P->Order=I;
        }
    Mode->bSpawnSentinel=false; Mode->bSpawnWarden=false;
    Mode->UpdateBossRoom(W->PersistentLevel,false);
    TestEqual(TEXT("Missed roll leaves surface altar but no boss"),AliveGuards(W),0);
    Mode->bSpawnSentinel=true; Mode->bSpawnWarden=true;
    Mode->UpdateBossRoom(W->PersistentLevel,false);
    Mode->UpdateBossRoom(W->PersistentLevel,true);
    TestEqual(TEXT("Ordinary bosses each occupy one slot"),AliveGuards(W),2);
    ARuinsCoreAltar* Sun=nullptr;ARuinsCoreAltar* Vault=nullptr;
    for(TActorIterator<ARuinsCoreAltar> It(W);It;++It)
        (It->IsDungeon()?Vault:Sun)=*It;
    if(!TestNotNull(TEXT("Sun altar"),Sun) || !TestNotNull(TEXT("Vault altar"),Vault)){W->DestroyWorld(false);return false;}
    const int32 SunID=Bag->AddItemAuto(TEXT("B01SolarCore"));
    Vault->Offer(Player);
    Player->SetActorLocation(Vault->GetActorLocation()+FVector(0,0,90));
    Vault->Offer(Player);
    TestFalse(TEXT("Sun core cannot light dungeon altar"),Mode->IsAltarLit(true));
    Player->SetActorLocation(Sun->GetActorLocation()+FVector(0,0,90));
    Sun->Offer(Player);
    FInventoryItem Copy;
    TestTrue(TEXT("Sun core spent once"),Mode->IsAltarLit(false) && !Bag->FindItem(SunID,Copy));
    const int32 Spare=Bag->AddItemAuto(TEXT("B01SolarCore"));
    Sun->Offer(Player);
    TestTrue(TEXT("Lit altar preserves extra core"),Bag->FindItem(Spare,Copy));
    Mode->UpdateBossRoom(W->PersistentLevel,false);
    TestEqual(TEXT("One offering cannot summon the king"),AliveGuards(W),2);
    Bag->AddItemAuto(TEXT("B02VaultCore"));
    Player->SetActorLocation(Vault->GetActorLocation()+FVector(0,0,90));
    Vault->Offer(Player);
    for(int32 I=0;I<3;++I)Mode->UpdateBossRoom(W->PersistentLevel,false);
    TestEqual(TEXT("Two offerings summon exactly one king"),AliveGuards(W),3);
    for(TActorIterator<ARuinsPatrolGuard> It(W);It;++It)
    {
        auto* P=It->GetPatrolTarget();
        TestTrue(TEXT("Boss patrol belongs to the correct floor"),P &&
            P->Route==(It->SpawnSlot==TEXT("Boss/Warden")?FName(TEXT("U04")):FName(TEXT("D02"))));
        TestTrue(TEXT("Boss blueprint has locomotion, attack and signature assets"),It->PatrolTree && It->WalkAnimation && It->AttackAnimation && It->SpecialAnimation);
    }
    // Exercise a real TombGuard blueprint, including single-node playback and bolt collision.
    auto* C=LoadClass<ARuinsPatrolGuard>(nullptr,TEXT("/Game/怪物/普通怪物/幽蓝墓卫/BP_幽蓝墓卫.BP_幽蓝墓卫_C"));
    auto* Mage=W->SpawnActor<ARuinsPatrolGuard>(C,FVector(0,6000,100),FRotator::ZeroRotator);
    Player->SetActorLocation(FVector(800,6000,100));
    auto* AI=W->SpawnActor<AAIController>(); AI->Possess(Mage);
    Mage->DispatchBeginPlay();
    StepTree(AI,.12f);
    auto* Anim=Mage->GetMesh()->GetSingleNodeInstance();
    TestTrue(TEXT("Mage casts at eight metres with its bolt animation"),Mage->EncounterState==ERuinsGuardState::Attacking && Anim && Anim->GetCurrentAsset()==Mage->AttackAnimation);
    StepTree(AI,.85f);
    const float Hp=Player->Health;
    int32 Shots=0;
    for(TActorIterator<ARuinsSpellBolt> It(W);It;++It){++Shots;It->Tick(.8f);}
    TestTrue(TEXT("Swept projectile hits player at casting range"),Shots==1 && Player->Health<Hp);
    W->DestroyWorld(false);
    return true;
}
#endif
