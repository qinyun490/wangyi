#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Level.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Game/SurvivalGameMode.h"
#include "BrainComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

ARuinsPatrolGuard::ARuinsPatrolGuard()
{
    AIControllerClass = AAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate.Yaw = 240;
    GetCharacterMovement()->MaxWalkSpeed = 145;
    GetCharacterMovement()->bUseRVOAvoidance = true;
    GetCharacterMovement()->AvoidanceConsiderationRadius = 300.f;
    GetMesh()->SetRelativeLocation(FVector(0,0,-GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
}

void ARuinsPatrolGuard::BeginPlay()
{
    Super::BeginPlay();
    if (MonsterMesh) GetMesh()->SetSkeletalMesh(MonsterMesh);
    if (WalkAnimation) GetMesh()->PlayAnimation(WalkAnimation, true);
    ConfigureEncounter(bAmbush, bElite);
}

int32 ARuinsPatrolGuard::Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass,
    ASurvivalGameMode* Mode, int32 SpawnBudget, int32 LevelLimit, const TArray<FName>& AmbushRoutes)
{
    if (!Level || !GuardClass || !Mode || !Mode->HasAuthority() || !Mode->IsRunning() || SpawnBudget <= 0) return 0;
    int32 Alive = 0;
    int32 LevelAlive = 0;
    TSet<FString> Occupied;
    for (TActorIterator<AEnemyCharacter> It(Level->GetWorld()); It; ++It)
    {
        if (It->Health > 0.f && !It->IsActorBeingDestroyed())
        {
            ++Alive;
            if (It->GetLevel() == Level) ++LevelAlive;
        }
        if (const auto* Guard = Cast<ARuinsPatrolGuard>(*It)) Occupied.Add(Guard->SpawnSlot);
    }
    SpawnBudget = FMath::Min(SpawnBudget, FMath::Max(0, Mode->MaxAliveEnemies - Alive));
    SpawnBudget = FMath::Min(SpawnBudget, FMath::Max(0, LevelLimit - LevelAlive));
    if (SpawnBudget == 0) return 0;
    const auto* State = Level->GetWorld()->GetSubsystem<URuinsEncounterState>();
    TMap<FName,TArray<ARuinsPatrolPoint*>> Routes;
    for (AActor* Actor : Level->Actors)
        if (auto* Point = Cast<ARuinsPatrolPoint>(Actor); Point && !Point->Route.IsNone())
            Routes.FindOrAdd(Point->Route).Add(Point);

    TArray<FName> RouteNames;
    Routes.GetKeys(RouteNames);
    // Fill routes nearest the current player first, with stable ordering for ties.
    const ACombatCharacter* Player = Mode->GetRunPlayer();
    RouteNames.Sort([&](FName A, FName B) {
        const float DA = Player ? Routes[A][0]->GetSquaredDistanceTo(Player) : 0.f;
        const float DB = Player ? Routes[B][0]->GetSquaredDistanceTo(Player) : 0.f;
        return DA == DB ? A.LexicalLess(B) : DA < DB;
    });
    int32 Spawned = 0;
    for (FName RouteName : RouteNames)
    {
        auto& Points = Routes[RouteName];
        Points.Sort([](const ARuinsPatrolPoint& A,const ARuinsPatrolPoint& B){ return A.Order < B.Order; });
        if (Points.Num()<2) continue;
        const auto* First = Points[0];
        const int32 BaseCount = FMath::Clamp(First->GuardCount, 0, 8);
        if (BaseCount == 0) continue;
        const int32 Count = BaseCount + FMath::Clamp(Mode->TideStage, 0, 2);
        for (int32 Slot=0; Slot<Count && Spawned<SpawnBudget; ++Slot)
        {
            const FString SlotID = Level->GetOutermost()->GetName()+TEXT("/")+RouteName.ToString()+FString::Printf(TEXT("/%d"),Slot);
            if (Occupied.Contains(SlotID) || State->DefeatedSlots.Contains(SlotID)) continue;
            const int32 Start = First->bClosedLoop ? Slot*Points.Num()/Count : (Points.Num()-1)/2;
            for (int32 Attempt=0; Attempt<Points.Num(); ++Attempt)
            {
                int32 Index = (Start+Attempt)%Points.Num();
                FVector Location = Points[Index]->GetActorLocation();
                // Never materialize a reinforcement on top of the player.
                if (Player && FVector::DistSquared(Location,Player->GetActorLocation()) < FMath::Square(600.f)) continue;
                Location.Z += GuardClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2;
                FActorSpawnParameters Params;
                Params.OverrideLevel = Level;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
                auto* Guard = Level->GetWorld()->SpawnActor<ARuinsPatrolGuard>(GuardClass,Location,FRotator::ZeroRotator,Params);
                if (!Guard) continue;
                for (auto* P : Points) Guard->Points.Add(P);
                Guard->SpawnSlot = SlotID;
                // Existing authored routes supply two ambush locations without new assets.
                const bool bRouteAmbush = First->bAmbush || AmbushRoutes.Contains(RouteName);
                Guard->ConfigureEncounter(bRouteAmbush && Slot == 0, First->bElite || Slot >= BaseCount);
                Guard->NextPoint = Index;
                Guard->AdvancePatrolTarget();
                if (!Guard->GetController()) Guard->SpawnDefaultController();
                if (auto* AI = Cast<AAIController>(Guard->GetController()); AI && Guard->PatrolTree && !Guard->bAmbush)
                    AI->RunBehaviorTree(Guard->PatrolTree);
                ++Spawned;
                break;
            }
        }
    }
    return Spawned;
}

ARuinsPatrolPoint* ARuinsPatrolGuard::GetPatrolTarget() const
{
    return Points.IsValidIndex(NextPoint) ? Points[NextPoint].Get() : nullptr;
}

void ARuinsPatrolGuard::AdvancePatrolTarget()
{
    if (Points.Num()<2) return;
    if (!Points[0]->bClosedLoop)
    {
        if (NextPoint == 0) Direction = 1;
        if (NextPoint == Points.Num()-1) Direction = -1;
    }
    NextPoint = (NextPoint+Direction+Points.Num())%Points.Num();
}

void ARuinsPatrolGuard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UpdateEncounter(DeltaSeconds, GetWorld()->GetAuthGameMode<ASurvivalGameMode>());
    GetMesh()->SetPlayRate(FMath::Clamp(GetVelocity().Size2D()/145.f,0.f,1.5f));
}

void ARuinsPatrolGuard::ConfigureEncounter(bool bInAmbush, bool bInElite)
{
    if (!bEncounterConfigured)
    {
        HomeLocation = ProgressLocation = GetActorLocation();
        PatrolSpeed = GetCharacterMovement()->MaxWalkSpeed;
        bEncounterConfigured = true;
    }
    bAmbush = bInAmbush;
    bElite = bInElite;
    if (bElite && !bEliteApplied)
    {
        bEliteApplied = true;
        MaxHealth *= 1.5f;
        Health *= 1.5f;
        MeleeDamage *= 1.25f;
        ChaseSpeed *= 1.15f;
        GoldReward = FMath::RoundToInt(GoldReward * 1.5f);
        RefreshHUD();
    }
    if (bAmbush && !bAwakened) SetEncounterState(ERuinsGuardState::Dormant);
}

bool ARuinsPatrolGuard::CanSeeTarget(const ACombatCharacter* Target, float Radius) const
{
    if (!IsValid(Target) || Target->Health <= 0.f || Target->IsActorBeingDestroyed()
        || GetSquaredDistanceTo(Target) > FMath::Square(FMath::Max(0.f,Radius))) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(GuardSight), false, this);
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation(),Target->GetActorLocation(),ECC_Visibility,Query)
        || Hit.GetActor() == Target;
}

void ARuinsPatrolGuard::SetEncounterState(ERuinsGuardState NewState)
{
    if (EncounterState == NewState) return;
    EncounterState = NewState;
    MoveRequestTime = 0.f;
    StuckTime = 0.f;
    ProgressLocation = GetActorLocation();
    auto* AI = Cast<AAIController>(GetController());
    const bool bOwnMovement = NewState != ERuinsGuardState::Patrol;
    if (AI)
    {
        AI->StopMovement();
        if (bOwnMovement)
        {
            if (auto* Brain = AI->GetBrainComponent()) Brain->StopLogic(TEXT("Encounter controls movement"));
        }
        else if (bCombatOwnsMovement && PatrolTree) AI->RunBehaviorTree(PatrolTree);
        if (NewState != ERuinsGuardState::Chasing && NewState != ERuinsGuardState::Attacking)
            AI->ClearFocus(EAIFocusPriority::Gameplay);
    }
    bCombatOwnsMovement = bOwnMovement;
    GetCharacterMovement()->MaxWalkSpeed = NewState == ERuinsGuardState::Chasing ? ChaseSpeed : PatrolSpeed;
    if (NewState != ERuinsGuardState::Attacking) WindupRemaining = 0.f;
}

void ARuinsPatrolGuard::UpdateProgress(float DeltaSeconds, bool bWantsMovement)
{
    if (!bWantsMovement) { StuckTime = 0.f; ProgressLocation = GetActorLocation(); return; }
    if (FVector::DistSquared(ProgressLocation,GetActorLocation()) > FMath::Square(30.f))
    {
        ProgressLocation = GetActorLocation(); StuckTime = 0.f; ConsecutiveRecoveries = 0; return;
    }
    StuckTime += DeltaSeconds;
    if (StuckTime < FMath::Max(.5f,StuckSeconds)) return;
    StuckTime = 0.f; ++RecoveryCount; ++ConsecutiveRecoveries;
    if (auto* AI = Cast<AAIController>(GetController()))
    {
        AI->StopMovement(); MoveRequestTime = 0.f;
        if (EncounterState == ERuinsGuardState::Patrol)
        {
            AdvancePatrolTarget();
            if (auto* Brain = AI->GetBrainComponent()) Brain->RestartLogic();
        }
        else if (EncounterState == ERuinsGuardState::Chasing && ConsecutiveRecoveries >= 2)
            SetEncounterState(ERuinsGuardState::Returning);
        else if (EncounterState == ERuinsGuardState::Returning && ConsecutiveRecoveries >= 3)
        {
            // Try the next authored route point; never teleport through walls/floors.
            AdvancePatrolTarget();
            if (auto* Point = GetPatrolTarget()) HomeLocation = Point->GetActorLocation();
            ConsecutiveRecoveries = 0;
        }
    }
}

void ARuinsPatrolGuard::UpdateEncounter(float DeltaSeconds, ASurvivalGameMode* Mode)
{
    if (!HasAuthority() || Health <= 0.f || DeltaSeconds <= 0.f) return;
    if (!bEncounterConfigured) ConfigureEncounter(bAmbush,bElite);
    if (!Mode || !Mode->IsRunning())
    {
        SetEncounterState(ERuinsGuardState::Stopped);
        return;
    }
    auto* AI = Cast<AAIController>(GetController());
    auto* Player = Mode->GetRunPlayer();
    if (!AI || !IsValid(Player) || Player->Health <= 0.f) return;
    Cooldown = FMath::Max(0.f,Cooldown-DeltaSeconds);
    MoveRequestTime -= DeltaSeconds;
    if (EncounterState == ERuinsGuardState::Stopped)
        SetEncounterState(bAmbush && !bAwakened ? ERuinsGuardState::Dormant : ERuinsGuardState::Patrol);
    if (EncounterState == ERuinsGuardState::Dormant)
    {
        if (!CanSeeTarget(Player,AmbushRadius)) return;
        bAwakened = true; OnAwakened();
        LastSeenLocation = Player->GetActorLocation(); LostSightTime = 0.f;
        SetEncounterState(ERuinsGuardState::Chasing);
    }
    if (EncounterState == ERuinsGuardState::Patrol && CanSeeTarget(Player,DetectionRadius))
    {
        LastSeenLocation = Player->GetActorLocation(); LostSightTime = 0.f;
        SetEncounterState(ERuinsGuardState::Chasing);
    }
    if (EncounterState == ERuinsGuardState::Chasing || EncounterState == ERuinsGuardState::Attacking)
    {
        const bool bVisible = CanSeeTarget(Player,DetectionRadius * 1.5f);
        if (bVisible) { LastSeenLocation = Player->GetActorLocation(); LostSightTime = 0.f; }
        else LostSightTime += DeltaSeconds;
        if (LostSightTime >= FMath::Max(.1f,LostSightSeconds)
            || FVector::DistSquared(Player->GetActorLocation(),HomeLocation) > FMath::Square(FMath::Max(1.f,LeashRadius)))
        {
            SetEncounterState(ERuinsGuardState::Returning);
        }
        else if (EncounterState == ERuinsGuardState::Attacking)
        {
            WindupRemaining -= DeltaSeconds;
            if (WindupRemaining <= 0.f)
            {
                // Recheck at impact, so dodging or closing a door cancels the hit.
                if (CanSeeTarget(Player,MeleeRange))
                    UGameplayStatics::ApplyDamage(Player,FMath::Max(0.f,MeleeDamage),AI,this,nullptr);
                Cooldown = FMath::Max(.1f,AttackInterval);
                SetEncounterState(Mode->IsRunning() ? ERuinsGuardState::Chasing : ERuinsGuardState::Stopped);
            }
            return;
        }
        else if (CanSeeTarget(Player,MeleeRange))
        {
            AI->StopMovement(); AI->SetFocus(Player);
            if (Cooldown <= 0.f)
            {
                SetEncounterState(ERuinsGuardState::Attacking);
                WindupRemaining = FMath::Max(.1f,AttackWindup);
                OnAttackStarted();
            }
            UpdateProgress(DeltaSeconds,false);
            return;
        }
        else if (MoveRequestTime <= 0.f)
        {
            if (bVisible) AI->SetFocus(Player); else AI->ClearFocus(EAIFocusPriority::Gameplay);
            AI->MoveToLocation(LastSeenLocation,45.f,true,true,false,false,nullptr,false);
            MoveRequestTime = .5f;
        }
    }
    if (EncounterState == ERuinsGuardState::Returning)
    {
        if (FVector::Dist2D(GetActorLocation(),HomeLocation) <= 100.f
            && FMath::Abs(GetActorLocation().Z-HomeLocation.Z) <= 150.f)
        {
            SetEncounterState(ERuinsGuardState::Patrol);
        }
        else if (MoveRequestTime <= 0.f)
        {
            AI->MoveToLocation(HomeLocation,60.f,true,true,false,false,nullptr,false);
            MoveRequestTime = 1.f;
        }
    }
    const auto* PatrolPoint = GetPatrolTarget();
    UpdateProgress(DeltaSeconds,EncounterState == ERuinsGuardState::Chasing || EncounterState == ERuinsGuardState::Returning
        || (EncounterState == ERuinsGuardState::Patrol && PatrolPoint && GetDistanceTo(PatrolPoint) > 150.f));
}

float ARuinsPatrolGuard::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
    AController* EventInstigator, AActor* DamageCauser)
{
    const float Applied = Super::TakeDamage(DamageAmount,DamageEvent,EventInstigator,DamageCauser);
    if (Applied > 0.f && Health > 0.f && bAmbush && !bAwakened)
    {
        bAwakened = true; OnAwakened();
        SetEncounterState(ERuinsGuardState::Patrol);
    }
    return Applied;
}

void ARuinsPatrolGuard::Died()
{
    if (HasAuthority() && !SpawnSlot.IsEmpty())
        GetWorld()->GetSubsystem<URuinsEncounterState>()->DefeatedSlots.Add(SpawnSlot);
    Super::Died();
}
