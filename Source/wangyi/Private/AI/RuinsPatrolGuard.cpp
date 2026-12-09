#include "AI/RuinsPatrolGuard.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/MatchedRaidGameMode.h"
#include "Game/RuinsGridMap.h"
#include "Gameplay/RuinsBossBeam.h"
#include "AI/RuinsPatrolPoint.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "NavigationSystem.h"
#include "Engine/LevelStreaming.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

namespace RuinsGrid
{
    static int32 Cell(double V){return RuinsGridMap::CellIndex(V);}
    static bool Near(const FVector& P,int32 X,int32 Y,bool Underground)
    {
        return (Underground ? P.Z < -300 : P.Z > -800)
            && FMath::Abs(Cell(P.X)-X)<=1 && FMath::Abs(Cell(P.Y)-Y)<=1;
    }
}
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Level.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Game/RuinsMapGameMode.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Gameplay/RuinsRitual.h"
#include "Components/PointLightComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

ARuinsPatrolGuard::ARuinsPatrolGuard()
{
    CastLight=CreateDefaultSubobject<UPointLightComponent>(TEXT("SpellWindup"));
    CastLight->SetupAttachment(GetCapsuleComponent());
    CastLight->SetRelativeLocation(FVector(35,0,30));
    CastLight->SetAttenuationRadius(320);
    CastLight->SetCastShadows(false);
    CastLight->SetIntensity(0);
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
    // 客户端初始静止时不能先循环行走；移动速度复制到达后再启动。
    if (!HasAuthority()) GetMesh()->SetPlayRate(0.f);
    ConfigureEncounter(bAmbush, bElite);
    if (auto* AI = Cast<AAIController>(GetController()); AI && PatrolTree)
        AI->RunBehaviorTree(PatrolTree);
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
                bool NearPlayer=false,TooClose=false;
                for(auto It=Level->GetWorld()->GetPlayerControllerIterator();It;++It)
                {
                    const auto* PC=It->Get();
                    if(!PC || !PC->GetPawn())continue;
                    const FVector P=PC->GetPawn()->GetActorLocation();
                    TooClose|=FVector::DistSquared(Location,P)<FMath::Square(600.f);
                    NearPlayer|=RuinsGrid::Near(P,RuinsGrid::Cell(Location.X),RuinsGrid::Cell(Location.Y),Location.Z < -500)
                        && FVector::DistSquared2D(Location,P)<=FMath::Square(6000.f);
                }
                if(TooClose || !NearPlayer)continue;
                if (!SpawnOnRoute(Level,GuardClass,Points,Index,SlotID,
                    (First->bAmbush || AmbushRoutes.Contains(RouteName)) && Slot==0, First->bElite || Slot>=BaseCount)) continue;
                ++Spawned;
                break;
            }
        }
    }
    return Spawned;
}

ARuinsPatrolGuard* ARuinsPatrolGuard::SpawnOnRoute(ULevel* Level,TSubclassOf<ARuinsPatrolGuard> Class,
    const TArray<ARuinsPatrolPoint*>& Route,int32 Start,const FString& Slot,bool Ambush,bool Elite)
{
    if(!Level || !Class || Route.Num()<2 || !Route.IsValidIndex(Start))return nullptr;
    FVector At=Route[Start]->GetActorLocation();
    At.Z+=Class.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2;
    FActorSpawnParameters Params;
    Params.OverrideLevel=Level;
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
    auto* Guard=Level->GetWorld()->SpawnActor<ARuinsPatrolGuard>(Class,At,FRotator::ZeroRotator,Params);
    if(!Guard)return nullptr;
    Guard->SpawnSlot=Slot;
    for(auto* Point:Route)Guard->Points.Add(Point);
    Guard->ConfigureEncounter(Ambush,Elite);
    Guard->NextPoint=Start;
    Guard->AdvancePatrolTarget();
    if(!Guard->GetController())Guard->SpawnDefaultController();
    return Guard;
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

void ARuinsPatrolGuard::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    if (auto* AI = Cast<AAIController>(NewController); AI && PatrolTree && HasActorBegunPlay())
        AI->RunBehaviorTree(PatrolTree);
}

void ARuinsPatrolGuard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority()) return;
    const float Speed = GetVelocity().Size2D();
    if (FMath::Abs(Speed - ReplicatedMoveSpeed) > 5.f)
    {
        ReplicatedMoveSpeed = Speed;
        ForceNetUpdate();
    }
    // 攻击/死亡动画优先；客户端通过 RepNotify 读取同一速度状态。
    if (Health > 0 && !AttackPlayback.bAttacking)
        GetMesh()->SetPlayRate(Speed > 5.f ? FMath::Clamp(Speed / 145.f, 0.f, 1.5f) : 0.f);
}

void ARuinsPatrolGuard::ConfigureEncounter(bool bInAmbush, bool bInElite)
{
    if (!bEncounterConfigured)
    {
        HomeLocation = GetActorLocation();
        PatrolSpeed = GetCharacterMovement()->MaxWalkSpeed;
        bEncounterConfigured = true;
    }
    bAmbush = bInAmbush;
    bElite = bInElite;
    if (bElite && !bEliteApplied)
    {
        bEliteApplied = true;
        ChangeHealthCapacity(MaxHealth * .5f, Health * .5f);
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
    if (HasAuthority() && EncounterState == ERuinsGuardState::Attacking && NewState != ERuinsGuardState::Attacking)
        StopReplicatedAttack();
    if(EncounterState==ERuinsGuardState::Attacking){ CastLight->SetIntensity(0); ClearBeam(); }
    if(EncounterState==ERuinsGuardState::Attacking && Health>0 && WalkAnimation)
        GetMesh()->PlayAnimation(WalkAnimation,true);
    EncounterState = NewState;
    GetCharacterMovement()->MaxWalkSpeed = NewState == ERuinsGuardState::Chasing ? ChaseSpeed : PatrolSpeed;
}

float ARuinsPatrolGuard::GetStrikeRange() const
{
    const bool bHybrid = CombatStyle == ERuinsCombatStyle::Sentinel || CombatStyle == ERuinsCombatStyle::King;
    return CombatStyle == ERuinsCombatStyle::Caster || (bHybrid && SpecialAnimation) ? CastRange : MeleeRange;
}

void ARuinsPatrolGuard::SenseEncounter(UBlackboardComponent& Board, float DeltaSeconds)
{
    if (!bEncounterConfigured) ConfigureEncounter(bAmbush, bElite);
    const auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    auto* Player = Mode && Mode->IsRunning() ? Mode->FindRaidTarget(GetActorLocation()) : nullptr;
    const bool bActive = Health > 0 && IsValid(Player) && Player->Health > 0;
    bool bReturning = bActive && Board.GetValueAsBool(TEXT("ReturnRequired"));
    const bool bTracking = Player && Board.GetValueAsObject(TEXT("CombatTarget")) == Player;
    const bool bDormant = bAmbush && !bAwakened;
    const float SightRadius = bTracking ? DetectionRadius * 1.5f : (bDormant ? AmbushRadius : DetectionRadius);
    const bool bVisible = bActive && !bReturning && CanSeeTarget(Player, SightRadius);
    bool bHasTarget = false;
    if (bActive && !bReturning)
    {
        // Long routes can be much longer than the leash. Anchor each fight where this patrol was interrupted.
        if (!bTracking && bVisible) HomeLocation = GetActorLocation();
        const bool bWithinLeash = FVector::DistSquared(HomeLocation, Player->GetActorLocation()) <= FMath::Square(LeashRadius)
            && FVector::DistSquared(HomeLocation, GetActorLocation()) <= FMath::Square(LeashRadius);
        if (bVisible)
        {
            LastSeenLocation = Player->GetActorLocation();
            LostSightTime = 0.f;
            if (bDormant && bWithinLeash) { bAwakened = true; OnAwakened(); }
        }
        else if (bTracking) LostSightTime += DeltaSeconds;
        bReturning = bTracking && (!bWithinLeash || LostSightTime >= LostSightSeconds);
        bHasTarget = !bReturning && bWithinLeash && (bTracking || bVisible);
    }
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bCanMove = Now >= NextMoveTime;
    const bool bReady = Now >= NextStrikeTime;
    const float Distance = bHasTarget ? GetDistanceTo(Player) : 0.f;
    const bool bInRange = bHasTarget && Distance <= GetStrikeRange();
    // Publish one coherent snapshot before observers search the selector again.
    Board.PauseObserverNotifications();
    Board.SetValueAsVector(TEXT("HomeLocation"), HomeLocation);
    if (bHasTarget) Board.SetValueAsVector(TEXT("LastSeenLocation"), LastSeenLocation);
    else Board.ClearValue(TEXT("LastSeenLocation"));
    Board.SetValueAsFloat(TEXT("ApproachRadius"), bVisible ? FMath::Max(5.f, GetStrikeRange() * .85f) : 25.f);
    Board.SetValueAsBool(TEXT("ReturnRequired"), bReturning);
    Board.SetValueAsObject(TEXT("CombatTarget"), bHasTarget ? Player : nullptr);
    Board.SetValueAsBool(TEXT("HasSight"), bHasTarget && bVisible);
    Board.SetValueAsBool(TEXT("InRange"), bInRange);
    Board.SetValueAsBool(TEXT("StrikeReady"), bReady);
    Board.SetValueAsBool(TEXT("TooCloseForCaster"), bHasTarget && bVisible && CombatStyle == ERuinsCombatStyle::Caster && Distance < KeepDistance);
    Board.SetValueAsBool(TEXT("NeedsApproach"), bHasTarget && (!bInRange || !bVisible));
    Board.SetValueAsBool(TEXT("MoveAvailable"), bCanMove);
    Board.SetValueAsBool(TEXT("CanPatrol"), bActive && !bReturning && !bHasTarget && (!bAmbush || bAwakened) && GetPatrolTarget());
    Board.ResumeObserverNotifications(true);

    if (EncounterState != ERuinsGuardState::Attacking || !bHasTarget)
        SetEncounterState(!bActive ? ERuinsGuardState::Stopped : bReturning ? ERuinsGuardState::Returning :
            bHasTarget ? ERuinsGuardState::Chasing : bAmbush && !bAwakened ? ERuinsGuardState::Dormant : ERuinsGuardState::Patrol);
}

void ARuinsPatrolGuard::RecordMoveFailure(FName Goal, UBlackboardComponent& Board)
{
    if (Goal != FailedGoal) ConsecutiveRecoveries = 0;
    FailedGoal = Goal;
    ++RecoveryCount;
    ++ConsecutiveRecoveries;
    NextMoveTime = GetWorld()->GetTimeSeconds() + FMath::Max(.1f, StuckSeconds);
    Board.SetValueAsBool(TEXT("MoveAvailable"), false);
    if (Goal == TEXT("PatrolTarget"))
        AdvancePatrolTarget();
    else if (Goal == TEXT("LastSeenLocation") && ConsecutiveRecoveries >= 2)
        Board.SetValueAsBool(TEXT("ReturnRequired"), true);
    else if (Goal == TEXT("HomeLocation") && GetPatrolTarget())
    {
        HomeLocation = GetPatrolTarget()->GetActorLocation();
        AdvancePatrolTarget();
    }
}

void ARuinsPatrolGuard::FinishReturn(UBlackboardComponent& Board)
{
    LostSightTime = 0.f;
    ConsecutiveRecoveries = 0;
    Board.SetValueAsBool(TEXT("ReturnRequired"), false);
}

bool ARuinsPatrolGuard::TryBeginStrike(ACombatCharacter* Player)
{
    auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    if (!Mode || !Mode->IsRunning() || Health <= 0 || EncounterState == ERuinsGuardState::Attacking ||
        GetWorld()->GetTimeSeconds() < NextStrikeTime || !Mode->IsActiveRaidPlayer(Player) || !CanSeeTarget(Player, GetStrikeRange()))
        return false;
    BeginStrike(Player);
    return true;
}

bool ARuinsPatrolGuard::TickStrike(ACombatCharacter* Player, float DeltaSeconds)
{
    auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    if (EncounterState != ERuinsGuardState::Attacking || Health <= 0 || !IsValid(Player) || Player->Health <= 0 ||
        !Mode || !Mode->IsRunning() || !Mode->IsActiveRaidPlayer(Player)) return true;
    AttackTime += DeltaSeconds;
    while (NextImpact < ImpactTimes.Num() && AttackTime >= ImpactTimes[NextImpact] && Mode->IsRunning() && Player->Health > 0)
    {
        if (bCasting && NextImpact == 0 && AttackPlayback.CastPhase < 2)
        {
            AttackPlayback.CastPhase = 2;
            ForceNetUpdate();
        }
        ResolveStrike(Player);
        ++NextImpact;
    }
    if (IsValid(Beam)) Beam->UpdateBeam(Player, MeleeDamage, DeltaSeconds);
    return AttackTime >= RecoveryEnd;
}

void ARuinsPatrolGuard::EndStrike()
{
    NextStrikeTime = GetWorld()->GetTimeSeconds() + FMath::Max(.1f, AttackInterval);
    ImpactTimes.Reset();
    CastLight->SetIntensity(0);
    StopReplicatedAttack();
    if (EncounterState == ERuinsGuardState::Attacking && Health > 0)
        SetEncounterState(ERuinsGuardState::Chasing);
}

void ARuinsPatrolGuard::StartReplicatedAttack()
{
    if (!HasAuthority()) return;
    const AGameStateBase* State = GetWorld()->GetGameState();
    AttackPlayback.Sequence = AttackNumber;
    AttackPlayback.bAttacking = true;
    AttackPlayback.bSpecial = bSpecial;
    AttackPlayback.bCasting = bCasting;
    AttackPlayback.CastPhase = bCasting ? 1 : 0;
    AttackPlayback.StartTime = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    AttackPlayback.Rate = 1.f;
    ForceNetUpdate();
}

void ARuinsPatrolGuard::StopReplicatedAttack()
{
    if (!HasAuthority()) return;
    AttackPlayback.bAttacking = false;
    AttackPlayback.bCasting = false;
    AttackPlayback.CastPhase = 0;
    AttackPlayback.StartTime = -1.0;
    AttackPlayback.Rate = 1.f;
    ForceNetUpdate();
}

void ARuinsPatrolGuard::OnRep_AttackPlayback()
{
    if (Health <= 0.f || !GetMesh()) return;
    if (!AttackPlayback.bAttacking)
    {
        if (CastLight) CastLight->SetIntensity(0);
        if (WalkAnimation)
        {
            GetMesh()->PlayAnimation(WalkAnimation, true);
            GetMesh()->SetPlayRate(ReplicatedMoveSpeed > 5.f
                ? FMath::Clamp(ReplicatedMoveSpeed / 145.f, 0.f, 1.5f) : 0.f);
        }
        return;
    }
    UAnimSequence* Anim = AttackPlayback.bSpecial ? SpecialAnimation.Get() : AttackAnimation.Get();
    if (!Anim)
    {
        if (WalkAnimation)
        {
            GetMesh()->PlayAnimation(WalkAnimation, true);
            GetMesh()->SetPlayRate(ReplicatedMoveSpeed > 5.f
                ? FMath::Clamp(ReplicatedMoveSpeed / 145.f, 0.f, 1.5f) : 0.f);
        }
        return;
    }
    GetMesh()->PlayAnimation(Anim, false);
    GetMesh()->SetPlayRate(FMath::Max(.01f, AttackPlayback.Rate));
    const AGameStateBase* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Elapsed = AttackPlayback.StartTime > 0.0
        ? FMath::Max(0.f, float(Now - AttackPlayback.StartTime)) : 0.f;
    GetMesh()->SetPosition(FMath::Clamp(Elapsed * FMath::Max(.01f, AttackPlayback.Rate),
        0.f, Anim->GetPlayLength()), false);
    if (CastLight)
    {
        if (AttackPlayback.bCasting)
        {
            CastLight->SetLightColor(CombatStyle==ERuinsCombatStyle::Caster?FLinearColor(.05,.65,1):
                CombatStyle==ERuinsCombatStyle::King?FLinearColor(.65,.12,1):FLinearColor(1,.6,.05));
            const float Intensity = AttackPlayback.CastPhase == 1 ? 2200.f :
                AttackPlayback.CastPhase == 2 ? 6000.f : 900.f;
            CastLight->SetIntensity(Intensity);
        }
        else CastLight->SetIntensity(0);
    }
}

void ARuinsPatrolGuard::OnRep_Locomotion()
{
    if (Health <= 0.f || AttackPlayback.bAttacking || !GetMesh()) return;
    if (!WalkAnimation) return;
    GetMesh()->PlayAnimation(WalkAnimation, true);
    GetMesh()->SetPlayRate(ReplicatedMoveSpeed > 5.f
        ? FMath::Clamp(ReplicatedMoveSpeed / 145.f, 0.f, 1.5f) : 0.f);
}

void ARuinsPatrolGuard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ARuinsPatrolGuard, AttackPlayback);
    DOREPLIFETIME(ARuinsPatrolGuard, ReplicatedMoveSpeed);
}

void ARuinsPatrolGuard::BeginStrike(ACombatCharacter* Player)
{
    ++AttackNumber;
    const bool Hybrid=CombatStyle==ERuinsCombatStyle::Sentinel || CombatStyle==ERuinsCombatStyle::King;
    bSpecial=SpecialAnimation && ((Hybrid && GetDistanceTo(Player)>MeleeRange) || AttackNumber%3==0);
    bCasting=CombatStyle==ERuinsCombatStyle::Caster || (Hybrid && bSpecial);
    ImpactRange=bCasting?CastRange:MeleeRange;
    SetEncounterState(ERuinsGuardState::Attacking);
    StartReplicatedAttack();
    const FVector Aim=(Player->GetActorLocation()-GetActorLocation()).GetSafeNormal2D();
    if(!Aim.IsNearlyZero())
    {
        FRotator Facing=Aim.Rotation();
        if(CombatStyle==ERuinsCombatStyle::Warden && bSpecial)
            Facing.Yaw-=FMath::RadiansToDegrees(FMath::Atan2(76.f,124.f));
        SetActorRotation(Facing);
    }
    if(bCasting)
    {
        CastLight->SetLightColor(CombatStyle==ERuinsCombatStyle::Caster?FLinearColor(.05,.65,1):
            CombatStyle==ERuinsCombatStyle::King?FLinearColor(.65,.12,1):FLinearColor(1,.6,.05));
        CastLight->SetIntensity(4500);
    }
    auto* Anim=bSpecial?SpecialAnimation.Get():AttackAnimation.Get();
    RecoveryEnd=FMath::Max(.1f,AttackWindup);
    if(Anim)
    {
        GetMesh()->PlayAnimation(Anim,false);
        GetMesh()->SetPlayRate(1.f);
        RecoveryEnd=Anim->GetPlayLength()/FMath::Max(.01f,Anim->RateScale);
    }
    AttackTime=0;
    NextImpact=0;
    ImpactTimes={FMath::Min(RecoveryEnd,FMath::Max(.1f,AttackWindup))};
    if(CombatStyle==ERuinsCombatStyle::King && !bSpecial && Anim)
        ImpactTimes={RecoveryEnd*16/72,RecoveryEnd*29/72,RecoveryEnd*47/72};
    if(CombatStyle==ERuinsCombatStyle::Warden && bSpecial)
        ImpactTimes={FMath::Min(RecoveryEnd,44.f/30)};
    if(CombatStyle==ERuinsCombatStyle::King && bSpecial && Anim)
        ImpactTimes={RecoveryEnd*41/106,RecoveryEnd*57/106,RecoveryEnd*77/106};
    if(CombatStyle==ERuinsCombatStyle::Sentinel && bSpecial && Anim)
        ImpactTimes={RecoveryEnd*48/83};
    if (bCasting && Hybrid)
    {
        FActorSpawnParameters Params;
        Params.Owner = this;
        Params.Instigator = this;
        const FVector Origin = GetActorLocation() + FVector::UpVector * (GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * .55f);
        Beam = GetWorld()->SpawnActor<ARuinsBossBeam>(Origin, GetActorRotation(), Params);
        if (Beam)
        {
            Beam->Aim(Player->GetActorLocation() - Origin, ImpactRange, LaserRadius,
                CombatStyle == ERuinsCombatStyle::King ? FLinearColor(.53f,.09f,1.f) : FLinearColor(1.f,.46f,.055f));
            Beam->ForceNetUpdate();
            RecoveryEnd = FMath::Max(RecoveryEnd, ImpactTimes.Last() + LaserDuration);
        }
    }
    OnAttackStarted();
}
void ARuinsPatrolGuard::ResolveStrike(ACombatCharacter* Player)
{
    if(bCasting)CastLight->SetIntensity(500);
    if (bCasting && CombatStyle != ERuinsCombatStyle::Caster)
    {
        if (IsValid(Beam))
        {
            Beam->Pulse(LaserDuration);
            Beam->UpdateBeam(Player, MeleeDamage, 0.f);
        }
        return;
    }
    if(!CanSeeTarget(Player,ImpactRange) && CombatStyle!=ERuinsCombatStyle::Warden)return;
    if(bCasting)
    {
        const FVector Start=GetActorLocation()+FVector(0,0,35);
        const FVector Aim=(Player->GetActorLocation()-Start).GetSafeNormal();
        FActorSpawnParameters Params;
        Params.Instigator=this;
        if(auto* Bolt=GetWorld()->SpawnActor<ARuinsSpellBolt>(ARuinsSpellBolt::StaticClass(),Start,Aim.Rotation(),Params))
            Bolt->Launch(this,Player,Aim,MeleeDamage,FLinearColor(.05,.65,1));
        return;
    }
    if(CombatStyle==ERuinsCombatStyle::Warden)
    {
        FVector Ground=GetActorLocation()-FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-5);
        if(bSpecial)Ground+=GetActorForwardVector()*124+GetActorRightVector()*76;
        else Ground+=GetActorForwardVector()*MeleeRange*.5f;
        const float ShockRadius=bSpecial?100.f:MeleeRange*.7f;
        if(auto* FX=GetWorld()->SpawnActor<ARuinsMagicFlash>(Ground,FRotator::ZeroRotator))
            FX->Ignite(FLinearColor(.6,.1,1),ShockRadius);
        if(!CanSeeTarget(Player,ImpactRange) || FVector::Dist2D(Player->GetActorLocation(),Ground)>ShockRadius+Player->GetCapsuleComponent()->GetScaledCapsuleRadius())return;
    }
    const float Scale=CombatStyle==ERuinsCombatStyle::King?.55f:(bSpecial?1.4f:1.f);
    UGameplayStatics::ApplyDamage(Player,MeleeDamage*Scale,GetController(),this,nullptr);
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
    StopReplicatedAttack();
    ClearBeam();
    CastLight->SetIntensity(0);
    if (HasAuthority() && !SpawnSlot.IsEmpty())
        GetWorld()->GetSubsystem<URuinsEncounterState>()->DefeatedSlots.Add(SpawnSlot);
    Super::Died();
}

void ARuinsPatrolGuard::ClearBeam()
{
    if (IsValid(Beam)) Beam->Destroy();
    Beam = nullptr;
}

void ARuinsPatrolGuard::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearBeam();
    Super::EndPlay(Reason);
}


void URuinsEncounterState::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if(!World.GetMapName().EndsWith(TEXT("L_遗迹总图")) && !World.GetAuthGameMode<ARuinsMapGameMode>())return;
    UpdateGrid();
    World.GetTimerManager().SetTimer(GridTimer,this,&URuinsEncounterState::UpdateGrid,.25f,true);
}

void URuinsEncounterState::UpdateGrid()
{
    UWorld* W=GetWorld();
    const double Now=W->GetTimeSeconds();
    TArray<FVector> Local, All;
    TSet<TWeakObjectPtr<AActor>> WantedNav;
    for(auto It=W->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=It->Get();
        if(!PC || !PC->GetPawn())continue;
        const FVector P=PC->GetPawn()->GetActorLocation();
        All.Add(P);
        WantedNav.Add(TWeakObjectPtr<AActor>(PC->GetPawn()));
        if(PC->IsLocalController())Local.Add(P);
    }
    const bool Authority=W->GetNetMode()!=NM_Client;
    const TArray<RuinsGridMap::FCell>& Cells = RuinsGridMap::Cells();
    struct FRequest
    {
        ULevelStreaming* Stream;
        int32 Priority;
    };
    TArray<FRequest> Queue;
    TArray<FVector> Sources=Authority?All:Local;
    const bool bStandalone = W->GetNetMode() == NM_Standalone;
    TArray<FVector> StandaloneGuardPositions;
    if (bStandalone)
        for (TActorIterator<ARuinsPatrolGuard> Guard(W); Guard; ++Guard)
            StandaloneGuardPositions.Add(Guard->GetActorLocation());
    TArray<FVector> Ahead;
    for(auto It=W->GetPlayerControllerIterator();It;++It)
    {
        auto* PC=It->Get();
        if(!PC || (!Authority && !PC->IsLocalController()) || !PC->GetPawn())continue;
        APawn* Pawn=PC->GetPawn();
        const FVector Position=Pawn->GetActorLocation();
        const FVector Direction=Pawn->GetVelocity().GetClampedToMaxSize(1500.f);
        Ahead.Add(Position+Direction*3.f);
    }
    bool bWaitingForAssignedSpawn = false;
    FName AssignedSpawnGrid;
    int32 AssignedSpawnRadius = 0;
    if (!Authority && Sources.IsEmpty())
    {
        if (auto* RaidController = Cast<AMatchedRaidPlayerController>(W->GetFirstPlayerController()))
        {
            bWaitingForAssignedSpawn = true;
            AssignedSpawnGrid = RaidController->PendingClientSpawnGrid;
            AssignedSpawnRadius = RaidController->PendingClientSpawnRadius;
        }
    }
    TSet<FName> RequiredSpawnCells;
    if (bWaitingForAssignedSpawn && !AssignedSpawnGrid.IsNone())
    {
        for (const FName& Name : RuinsGridMap::AreaCells(AssignedSpawnGrid, AssignedSpawnRadius))
            RequiredSpawnCells.Add(Name);
        SpawnPreloadGrids = RequiredSpawnCells.Array();
        SpawnPreloadTotal = SpawnPreloadGrids.Num();
        SpawnPreloadLoaded = 0;
        bSpawnPreloadActive = SpawnPreloadTotal > 0;
    }
    else
    {
        SpawnPreloadGrids.Reset();
        SpawnPreloadTotal = 0;
        SpawnPreloadLoaded = 0;
        bSpawnPreloadActive = false;
    }
    if(Sources.IsEmpty() && !bWaitingForAssignedSpawn)
        for(TActorIterator<APlayerStart> It(W);It;++It)Sources.Add(It->GetActorLocation());

    // 楼层子关卡负责巡逻点、容器、门和出生点，网格子关卡负责场景几何。
    for (ULevelStreaming* Layer : W->GetStreamingLevels())
    {
        if (!Layer) continue;
        const FString Package = Layer->GetWorldAssetPackageName();
        const bool bSurface = Package.EndsWith(TEXT("/L_地表"));
        const bool bDungeon = Package.EndsWith(TEXT("/L_地下"));
        if (!bSurface && !bDungeon) continue;

        const bool bNearLayer = Sources.ContainsByPredicate([bDungeon](const FVector& Position)
        {
            return bDungeon ? Position.Z < -100.f : Position.Z > -1050.f;
        });
        const FName Key = Layer->GetWorldAssetPackageFName();
        if (bNearLayer || (bSurface && Sources.IsEmpty()))
        {
            LastNear.Add(Key, Now);
            Layer->SetShouldBeLoaded(true);
            Layer->SetShouldBeVisible(true);
        }
        else if (!Authority && Layer->ShouldBeLoaded() && Now - LastNear.FindRef(Key) > 10.)
        {
            Layer->SetShouldBeVisible(false);
            Layer->SetShouldBeLoaded(false);
        }
    }

    TSet<TWeakObjectPtr<UCharacterMovementComponent>> Waiting;
    int32 Pending=0;
    int32 UnloadBudget=2;
    for(ULevelStreaming* Stream:W->GetStreamingLevels())
    {
        if(!Stream)continue;
        const FString Package=Stream->GetWorldAssetPackageName();
        const RuinsGridMap::FCell* Cell=nullptr;
        for(const RuinsGridMap::FCell& Candidate:Cells)
            if(Package.EndsWith(Candidate.Name.ToString())){Cell=&Candidate;break;}
        if(!Cell)continue;
        auto Covers=[Cell](const FVector& P)
        {
            if((P.Z < -500) != (Cell->Floor != 0))return false;
            const int32 X=RuinsGrid::Cell(P.X),Y=RuinsGrid::Cell(P.Y);
            return X==Cell->X && Y==Cell->Y;
        };
        int32 Priority=4;
        for(const FVector& P:Sources)
        {
            if(Covers(P))Priority=0;
            else if ((Cell->Floor ? P.Z < -100 : P.Z > -1050) &&
                FMath::Abs(RuinsGrid::Cell(P.X)-Cell->X)<=1 &&
                FMath::Abs(RuinsGrid::Cell(P.Y)-Cell->Y)<=1)
                Priority=FMath::Min(Priority,2);
        }
        if (Ahead.ContainsByPredicate(Covers) ||
            Sources.ContainsByPredicate([Cell](const FVector& P)
            {
                const bool bApproachingOtherFloor = Cell->Floor ? P.Z < -100 && P.Z >= -500
                                                              : P.Z <= -800 && P.Z > -1050;
                return bApproachingOtherFloor &&
                    RuinsGrid::Cell(P.X)==Cell->X && RuinsGrid::Cell(P.Y)==Cell->Y;
            }))
            Priority=FMath::Min(Priority,1);
        if (bWaitingForAssignedSpawn && RequiredSpawnCells.Contains(Cell->Name))
            Priority = 0;
        // 联机服按玩家位置加载，已请求过的几何留到对局结束，
        // 保护脱离玩家视野的怪物、掉落物及其脚下碰撞。
        if ((Authority && !bStandalone && Stream->ShouldBeLoaded()) ||
            (bStandalone && StandaloneGuardPositions.ContainsByPredicate(Covers)))
            Priority=FMath::Min(Priority,3);
        const FName Key=Stream->GetWorldAssetPackageFName();
        if(Priority<4)
        {
            LastNear.Add(Key,Now);
            if(!Stream->ShouldBeLoaded())Queue.Add(FRequest{Stream,Priority});
            else
            {
                Stream->SetShouldBeVisible(true);
                if(!Stream->IsLevelVisible())++Pending;
            }
            if(Priority<=2 && !Stream->IsLevelVisible())
            {
                for(auto It=W->GetPlayerControllerIterator();It;++It)
                {
                    auto* PC=It->Get();
                    auto* Character=PC?Cast<ACharacter>(PC->GetPawn()):nullptr;
                    if(!Character || (!Authority && !PC->IsLocalController()))continue;
                    const FVector Location=Character->GetActorLocation();
                    // 只拦住即将踏入未就绪格子的角色，远处的预取继续异步进行。
                    const FVector Step=Character->GetVelocity().GetClampedToMaxSize(1500.f)*.35f;
                    if(!Covers(Location) && !Covers(Location+Step))continue;
                    auto* Move=Character->GetCharacterMovement();
                    if(Move && (Move->IsComponentTickEnabled() || GridHolds.Contains(Move)))
                    {
                        if (PC->IsLocalController() && PC->PlayerCameraManager && !GridHolds.Contains(Move))
                            PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, .12f, FLinearColor::Black, false, true);
                        Move->SetComponentTickEnabled(false);
                        Waiting.Add(Move);
                    }
                }
            }
        }
        else if(Stream->ShouldBeLoaded() && Now-LastNear.FindRef(Key)>10 && UnloadBudget>0)
        {
            Stream->SetShouldBeVisible(false);
            Stream->SetShouldBeLoaded(false);
            --UnloadBudget;
        }
    }
    for(auto WeakMove:GridHolds)
        if (WeakMove.IsValid() && !Waiting.Contains(WeakMove))
        {
            WeakMove->SetComponentTickEnabled(true);
            const auto* Pawn = Cast<APawn>(WeakMove->GetOwner());
            auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
            if (PC && PC->IsLocalController() && PC->PlayerCameraManager)
                PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, .2f, FLinearColor::Black, false, false);
        }
    GridHolds=MoveTemp(Waiting);
    Queue.Sort([](const FRequest& A,const FRequest& B){return A.Priority<B.Priority;});
    int32 Budget=2;
    for(const FRequest& Request:Queue)
    {
        if(Budget<=0 || (Pending>=4 && Request.Priority!=0))break;
        Request.Stream->SetShouldBeLoaded(true);
        Request.Stream->SetShouldBeVisible(true);
        ++Pending;
        --Budget;
    }
    if (bSpawnPreloadActive)
    {
        SpawnPreloadLoaded = 0;
        for (const FName& Grid : SpawnPreloadGrids)
            if (ULevelStreaming* Stream = UGameplayStatics::GetStreamingLevel(W, Grid))
                if (Stream->IsLevelVisible()) ++SpawnPreloadLoaded;
    }
    if(!Authority)return;
    for(TActorIterator<ARuinsPatrolGuard> It(W);It;++It)
    {
        auto* G=*It;
        auto* AI=Cast<AAIController>(G->GetController());
        auto* Brain=AI?AI->GetBrainComponent():nullptr;
        if(!Brain || G->EncounterState==ERuinsGuardState::Stopped)continue;
        const FVector A=G->GetActorLocation();
        const bool Active=(G->EncounterState!=ERuinsGuardState::Patrol && G->EncounterState!=ERuinsGuardState::Dormant)
            || All.ContainsByPredicate([&](const FVector& P){
                return RuinsGrid::Near(P,RuinsGrid::Cell(A.X),RuinsGrid::Cell(A.Y),A.Z < -500)
                    && FVector::DistSquared2D(P,A)<=FMath::Square(G->bGridPaused?5000.:6000.);
            });
        if(Active)G->GridLastActive=Now;
        if(G->EncounterState==ERuinsGuardState::Chasing || G->EncounterState==ERuinsGuardState::Returning || G->EncounterState==ERuinsGuardState::Attacking)
            WantedNav.Add(TWeakObjectPtr<AActor>(G));
        if(Active && G->bGridPaused)
        {
            G->bGridPaused=false;
            Brain->ResumeLogic(TEXT("返回玩家活动网格"));
        }
        else if(!Active && !G->bGridPaused && Now-G->GridLastActive>5 && Brain->IsRunning() && !Brain->IsPaused())
        {
            G->bGridPaused=true;
            Brain->PauseLogic(TEXT("远离所有玩家"));
        }
    }
    if(auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(W))
    {
        for(const auto& Old:GridInvokers)
            if(Old.IsValid() && !WantedNav.Contains(Old))Nav->UnregisterNavigationInvoker(Old.Get());
        for(const auto& Source:WantedNav)
        {
            if(!Source.IsValid() || GridInvokers.Contains(Source))continue;
            const bool Monster=Source->IsA<ARuinsPatrolGuard>();
            Nav->RegisterNavigationInvoker(Source.Get(),Monster?3500.f:8000.f,Monster?4500.f:9500.f);
        }
        GridInvokers=MoveTemp(WantedNav);
    }
}
