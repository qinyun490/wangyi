// 系统：AI / 职责：遗迹巡逻守卫的实现——按预算/上限刷怪（Populate/SpawnOnRoute）、沿路点推进并让行走动画速率跟随移速、感知到玩家切战斗树、卡住绕行；同时承载 main 并入的遭遇状态机（伏击/精英/追击/攻击/归位 + Boss 激光） / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/AIDataAsset.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "NavigationSystem.h"
#include "Engine/LevelStreaming.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "GameFramework/PlayerStart.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Game/RuinsGridMap.h"
#include "Game/RuinsMapGameMode.h"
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
#include "BehaviorTree/BlackboardComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "Game/RuinsGridMap.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Gameplay/RuinsBossBeam.h"
#include "Gameplay/RuinsRitual.h"
#include "Game/SurvivalGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Weapons/Weapon_Shooting.h"

ARuinsPatrolGuard::ARuinsPatrolGuard()
{
    AIControllerClass = AAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = true;
    GetCharacterMovement()->RotationRate.Yaw = 240;
    GetCharacterMovement()->MaxWalkSpeed = 145;
    GetMesh()->SetRelativeLocation(FVector(0,0,-GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));

    // 首领/施法型的蓄力灯：平时强度 0（不可见），BeginStrike 时才点亮（自 main 并入）
    CastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SpellWindup"));
    CastLight->SetupAttachment(GetCapsuleComponent());
    CastLight->SetRelativeLocation(FVector(35,0,30));
    CastLight->SetAttenuationRadius(320);
    CastLight->SetCastShadows(false);
    CastLight->SetIntensity(0);

    // 守卫在 BP 里既没配 WeaponClass 也没配 AICharacterAsset（已核对 BP_MossGuard / BP_TombGuard 等）。
    // 后果：就算给它跑战斗树，BTTaskNode_Fire 也会因为 AICharacterAsset 为空直接放弃、
    // 或者因为 CurrentWeapon 为空直接判 Failed —— 这是"看到玩家毫无反应"的另一半原因。
    // 这里做零资产兜底，和 5 种怪的 LoadTypeDefaults 同一个思路。
    if (!WeaponClass)
    {
        WeaponClass = AWeapon_Shooting::StaticClass();
    }

    // 守卫之间迎头相遇会互相顶死：以前双方都只会硬挤，谁也不让。
    // 开 RVO 避让让它们在移动中互相绕行（引擎给这类"两个 mover 迎头相遇"的标准解法）。
    // 本工程此前从未开过避让，所以"两只面对面卡住"是必然出现的，不是偶发。
    //
    // 2026-12-02 澄清（别再照着错因改）：RVO 走的是世界里的 UAvoidanceManager（纯速度修正），
    // **跟 RecastNavMesh / UCrowdManager 没关系**。日志里那句
    //   LogCrowdFollowing: Warning: Unable to find RecastNavMesh instance while trying to create UCrowdManager
    // 来自 UCrowdManager::CreateCrowdManager（AIModule/Private/Navigation/CrowdManager.cpp），
    // 触发方是 UNavigationSystemV1 在 DoInitialSetup / navmesh 更新时建 crowd manager，
    // 而本工程没有任何 UCrowdFollowingComponent 使用者。所以这条警告是引擎噪音，不是避让开错。
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bUseRVOAvoidance = true;
        Move->AvoidanceConsiderationRadius = 300.f;
    }
}

void ARuinsPatrolGuard::BeginPlay()
{
    Super::BeginPlay();
    if (MonsterMesh) GetMesh()->SetSkeletalMesh(MonsterMesh);
    if (WalkAnimation) GetMesh()->PlayAnimation(WalkAnimation, true);

    // 战斗树与 AI 参数走零资产兜底：守卫 BP 里两者都是空的。
    // BT_MJEnemy 就是 develop 那棵四段树（巡逻→警戒→追击→攻击），
    // 它的 BTService_MJTarget 会把 AEnemyCharacter::CurrentEnemy 搬进黑板，
    // 所以只要树在跑，感知到玩家就会自动进入追击/攻击分支，不需要我们另写战斗逻辑。
    if (!CombatTree)
    {
        CombatTree = LoadObject<UBehaviorTree>(nullptr, TEXT("/Game/AI/BT_MJEnemy.BT_MJEnemy"));
    }
    if (!AICharacterAsset)
    {
        AICharacterAsset = LoadObject<UAIDataAsset>(nullptr, TEXT("/Game/Data/DA_AI_Basic.DA_AI_Basic"));
    }

    // 遭遇配置（自 main 并入）：精英抬血抬伤、伏击设成潜伏态。
    // 客户端初始静止时不能先循环行走；移动速度复制到达后再启动。
    if (!HasAuthority()) GetMesh()->SetPlayRate(0.f);

    ConfigureEncounter(bAmbush, bElite);

    // ★ 守卫的枪必须带 WeaponData，否则整条攻击链断在这一层（2026-11-25 补）：
    //   AWeapon_Shooting::BeginPlay 第一句就是 `if (!WeaponData) return;` → CurrentAmmo 永远停在 0；
    //   然后 BTTaskNode_Fire 每帧走"没子弹 → Reload()"，而 Reload() 也因 WeaponData 为空直接返回，
    //   于是**永远不会调用 Fire()** —— 表现就是"发现了玩家、也切了战斗树，但就是不开枪"。
    //   5 种怪靠 AMJEnemyBase::ApplyEnemyData 灌 WeaponData，守卫（AEnemyCharacter 直系）没有这条路。
    if (AWeapon_Shooting* Gun = Cast<AWeapon_Shooting>(CurrentWeapon))
    {
        if (!Gun->WeaponData)
        {
            Gun->WeaponData = LoadObject<UWeapon_DataAsset>(nullptr, TEXT("/Game/Quests/DA_ExplorerSidearm.DA_ExplorerSidearm"));
            if (!Gun->WeaponData)
            {
                // 连资产都没有就用类默认值兜底：宁可数值朴素，也不能没数据（没数据 = 不开火）
                Gun->WeaponData = NewObject<UWeapon_DataAsset>(Gun);
            }
            // BeginPlay 早就跑过了（那时还没有数据），弹药得手工补满
            Gun->CurrentAmmo = Gun->WeaponData->MagazineSize;
        }
    }

    // 自证日志：这一整条链是"运行时接线"，缺任何一环都只在真机上表现为"看到玩家没反应"，
    // 编译与单测都看不出来（就是这次踩的坑）。把五个前置直接打出来，含弹药与武器数据。
    const AWeapon_Shooting* GunForLog = Cast<AWeapon_Shooting>(CurrentWeapon);
    UE_LOG(LogTemp, Display, TEXT("[Patrol] %s 战斗前置: 巡逻树=%s 战斗树=%s 武器=%s 武器数据=%s 弹药=%d AI参数=%s"),
        *GetName(),
        PatrolTree ? TEXT("有") : TEXT("<无>"),
        CombatTree ? TEXT("有") : TEXT("<无>"),
        CurrentWeapon ? *CurrentWeapon->GetName() : TEXT("<无>"),
        (GunForLog && GunForLog->WeaponData) ? TEXT("有") : TEXT("<无>"),
        GunForLog ? GunForLog->GetCurrentAmmo() : -1,
        AICharacterAsset ? TEXT("有") : TEXT("<无>"));

    // 巡逻树由 possess 时/这里起（自 main 并入；ours 原来在 Populate 里起）
    if (auto* AI = Cast<AAIController>(GetController()); AI && PatrolTree)
    {
        AI->RunBehaviorTree(PatrolTree);
    }
}

void ARuinsPatrolGuard::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    if (auto* AI = Cast<AAIController>(NewController); AI && PatrolTree && HasActorBegunPlay())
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
            if (Occupied.Contains(SlotID) || (State && State->DefeatedSlots.Contains(SlotID))) continue;
            const int32 Start = First->bClosedLoop ? Slot*Points.Num()/Count : (Points.Num()-1)/2;
            for (int32 Attempt=0; Attempt<Points.Num(); ++Attempt)
            {
                int32 Index = (Start+Attempt)%Points.Num();
                FVector Location = Points[Index]->GetActorLocation();
                // Never materialize a reinforcement on top of the player.
                bool NearPlayer=false,TooClose=false,HasPlayerPawn=false;
                for(auto It=Level->GetWorld()->GetPlayerControllerIterator();It;++It)
                {
                    const auto* PC=It->Get();
                    if(!PC || !PC->GetPawn())continue;
                    HasPlayerPawn=true;
                    const FVector P=PC->GetPawn()->GetActorLocation();
                    TooClose|=FVector::DistSquared(Location,P)<FMath::Square(600.f);
                    NearPlayer|=RuinsGrid::Near(P,RuinsGrid::Cell(Location.X),RuinsGrid::Cell(Location.Y),Location.Z < -500)
                        && FVector::DistSquared2D(Location,P)<=FMath::Square(6000.f);
                }
                // 有玩家时只在玩家附近刷（省掉远处的无效生成）；没有玩家 pawn 的场合
                // （测试世界、玩家尚未出生）不适用该门限，否则一只都刷不出来。
                if(TooClose || (HasPlayerPawn && !NearPlayer))continue;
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
    // 路点与起步排位交给基类那份实现（2026-12-02 上提；本类不再自己持有 Points/NextPoint）
    Guard->AssignPatrolPoints(Route,Start);
    Guard->ConfigureEncounter(Ambush,Elite);
    Guard->AdvancePatrolTarget();
    if(!Guard->GetController())Guard->SpawnDefaultController();
    return Guard;
}

// GetPatrolTarget / AdvancePatrolTarget 已上提到 AEnemyCharacter（2026-12-02），本文件不再实现。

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
    UpdateCombat(DeltaSeconds);
    UpdateStuckDetour(DeltaSeconds);
}

bool ARuinsPatrolGuard::ComputeDetourPoint(const FVector& Target, FVector& OutPoint) const
{
    const FVector From = GetActorLocation();
    FVector ToTarget = Target - From;
    ToTarget.Z = 0.f;
    if (ToTarget.SizeSquared() < 1.f)
    {
        return false;
    }

    const FVector Forward = ToTarget.GetSafeNormal();
    const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
    // 按 UniqueID 取左/右：相遇的两只守卫 ID 不同 → 各自往相反方向让，打破对称
    const float Side = (GetUniqueID() % 2 == 0) ? 1.f : -1.f;
    const FVector Candidate = From + Forward * DetourLateralDistance + Right * (Side * DetourLateralDistance);

    if (const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
    {
        FNavLocation Projected;
        if (Nav->ProjectPointToNavigation(Candidate, Projected, FVector(120.f, 120.f, 240.f)))
        {
            OutPoint = Projected.Location;
            return true;
        }
    }
    return false;
}

void ARuinsPatrolGuard::UpdateStuckDetour(float DeltaSeconds)
{
    if (DetourCooldown > 0.f)
    {
        DetourCooldown -= DeltaSeconds;
    }

    // 只管"该在巡逻"的时候：战斗树在跑时站住不动是正常的（在开火/瞄准），不要去绕行打断它
    ARuinsPatrolPoint* Target = bCombatTreeActive ? nullptr : GetPatrolTarget();
    AAIController* AI = Cast<AAIController>(GetController());
    const bool bMoving = GetVelocity().Size2D() >= StuckSpeedThreshold;
    // 2026-11-25 修的一个重要误判：巡逻树里有 BTTask_Wait，守卫**到点停下等待**时速度也是 0。
    // 只看速度会把它当成"被挡住"，实测 90 秒空绕 559 次（每 1.5 秒冷却一到就绕一次）。
    // 真正的判据是"路径跟随认为自己在移动、而实际位移≈0"——那才是被挡住。
    const bool bPathMoving = AI && AI->GetMoveStatus() == EPathFollowingStatus::Moving;
    if (!Target || !AI || bMoving || !bPathMoving)
    {
        StuckTimer = 0.f;
        return;
    }

    StuckTimer += DeltaSeconds;
    if (StuckTimer < StuckSeconds || DetourCooldown > 0.f)
    {
        return;
    }

    FVector Detour;
    if (!ComputeDetourPoint(Target->GetActorLocation(), Detour))
    {
        return;   // 投影不出可通行点就继续等，别乱走
    }

    AI->MoveToLocation(Detour, 60.f);
    StuckTimer = 0.f;
    DetourCooldown = DetourCooldownSeconds;
    UE_LOG(LogTemp, Display, TEXT("[Patrol] %s 被挡住 → 绕行到 %s"), *GetName(), *Detour.ToCompactString());
}

void ARuinsPatrolGuard::UpdateCombat(float DeltaSeconds)
{
    // 目标由 AEnemyCharacter 的感知链维护（OnPerceptionUpdated → PerceivedEnemies → UpdateCurrentEnemy），
    // 这里只根据"手上有没有目标"决定跑哪棵树。
    // 巡逻进度不受切树影响：它在基类 PatrolPoints 里，不依赖黑板。
    const bool bHasTarget = CurrentEnemy.IsValid();

    if (bHasTarget)
    {
        CombatTreeExitCountdown = CombatTreeExitGraceSeconds;

        if (bCombatTreeActive) return;

        AAIController* AI = Cast<AAIController>(GetController());
        if (AI && CombatTree && AI->RunBehaviorTree(CombatTree))
        {
            bCombatTreeActive = true;
            UE_LOG(LogTemp, Display, TEXT("[Patrol] %s 发现玩家 → 切战斗树"), *GetName());
        }
        else if (!CombatTree && !bWarnedNoCombatTree)
        {
            // 没有战斗树就没法攻击——明确报出来，别静默地继续巡逻（这次踩的就是静默失败）
            bWarnedNoCombatTree = true;
            UE_LOG(LogTemp, Warning, TEXT("[Patrol] %s 发现玩家但没有战斗树，只会继续巡逻"), *GetName());
        }
        return;
    }

    if (!bCombatTreeActive) return;

    // 目标消失：留一段宽限再回去巡逻，避免玩家一闪身就来回切树
    CombatTreeExitCountdown -= DeltaSeconds;
    if (CombatTreeExitCountdown > 0.f) return;

    bCombatTreeActive = false;
    if (AAIController* AI = Cast<AAIController>(GetController()))
    {
        if (PatrolTree)
        {
            AI->RunBehaviorTree(PatrolTree);
            UE_LOG(LogTemp, Display, TEXT("[Patrol] %s 失去目标 → 回巡逻"), *GetName());
        }
    }
}

// ==== 遭遇状态机（自 main 并入）====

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
    if(EncounterState==ERuinsGuardState::Attacking){ if (CastLight) CastLight->SetIntensity(0); ClearBeam(); }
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
    const UWorld* World = GetWorld();
    const double Now = World ? World->GetTimeSeconds() : 0.0;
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
    // 退避用 MoveFailureBackoffSeconds（main 口径 2.0），不再借 StuckSeconds（0.7，绕行口径）：
    // 借用的后果是"移动失败 → 0.7 秒就重试 → 又失败"，高频重试在画面里就是原地抖动。
    // 用成 StuckSeconds 的地方只剩 UpdateStuckDetour 与 UBTTask_RuinsMoveToPoint 的"无进展"超时。
    if (UWorld* World = GetWorld()) NextMoveTime = World->GetTimeSeconds() + FMath::Max(.1f, MoveFailureBackoffSeconds);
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
        (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0) < NextStrikeTime || Player != Mode->GetRunPlayer() || !Mode->IsActiveRaidPlayer(Player) || !CanSeeTarget(Player, GetStrikeRange()))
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
    // 收尾可能发生在世界已经拆掉之后（行为树任务在中止/销毁流程里回调本函数，
    // 自动化测试 DestroyWorld 之后也会走到这里）：GetWorld() 与 CastLight 都可能为空，
    // 一律先判空，别让"本局结束"崩在收尾上。
    if (UWorld* World = GetWorld())
    {
        NextStrikeTime = World->GetTimeSeconds() + FMath::Max(.1f, AttackInterval);
    }
    ImpactTimes.Reset();
    if (HasAuthority()) StopReplicatedAttack();
    if (CastLight) CastLight->SetIntensity(0);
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
    if(bCasting && CastLight)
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
    if (bCasting && Hybrid && GetWorld())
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
    if(bCasting && CastLight)CastLight->SetIntensity(500);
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
    if (CastLight) CastLight->SetIntensity(0);
    if (HasAuthority() && !SpawnSlot.IsEmpty())
    {
        if (UWorld* World = GetWorld())
        {
            if (URuinsEncounterState* State = World->GetSubsystem<URuinsEncounterState>())
            {
                State->DefeatedSlots.Add(SpawnSlot);
            }
        }
    }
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
    // 席位预载（main 的联机客户端分支）依赖 AMatchedRaidPlayerController，本工程为单机流程，
    // 主机端恒有 Authority，该分支永不进入，故不编译进来。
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
