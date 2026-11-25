// 系统：AI / 职责：遗迹巡逻守卫的实现——Populate 按路线批量刷守卫、守卫沿路点推进并让行走动画速率跟随移速 / 信号：无 / 方法：见头文件 / 依赖：见头文件
// 挂载场景：见头文件
#include "AI/RuinsPatrolGuard.h"
#include "AI/RuinsPatrolPoint.h"
#include "AI/AIDataAsset.h"
#include "AIController.h"
#include "Animation/AnimSequence.h"
#include "BehaviorTree/BehaviorTree.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Level.h"
#include "GameFramework/CharacterMovementComponent.h"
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
    if (UCharacterMovementComponent* Move = GetCharacterMovement())
    {
        Move->bUseRVOAvoidance = true;
        Move->AvoidanceConsiderationRadius = 220.f;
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
}

void ARuinsPatrolGuard::Populate(ULevel* Level, TSubclassOf<ARuinsPatrolGuard> GuardClass)
{
    if (!GuardClass) return;
    TMap<FName,TArray<ARuinsPatrolPoint*>> Routes;
    for (AActor* Actor : Level->Actors)
        if (auto* Point = Cast<ARuinsPatrolPoint>(Actor); Point && !Point->Route.IsNone())
            Routes.FindOrAdd(Point->Route).Add(Point);

    int32 Started = 0;
    for (auto& Pair : Routes)
    {
        auto& Points = Pair.Value;
        Points.Sort([](const ARuinsPatrolPoint& A,const ARuinsPatrolPoint& B){ return A.Order < B.Order; });
        if (Points.Num()<2) continue;
        const auto* First = Points[0];
        for (int32 Slot=0; Slot<First->GuardCount; ++Slot)
        {
            const int32 Start = First->bClosedLoop ? Slot*Points.Num()/First->GuardCount : (Points.Num()-1)/2;
            for (int32 Attempt=0; Attempt<Points.Num(); ++Attempt)
            {
                int32 Index = (Start+Attempt)%Points.Num();
                FVector Location = Points[Index]->GetActorLocation();
                Location.Z += GuardClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2;
                FActorSpawnParameters Params;
                Params.OverrideLevel = Level;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
                auto* Guard = Level->GetWorld()->SpawnActor<ARuinsPatrolGuard>(GuardClass,Location,FRotator::ZeroRotator,Params);
                if (!Guard) continue;
                for (auto* P : Points) Guard->Points.Add(P);
                Guard->NextPoint = Index;
                Guard->AdvancePatrolTarget();
                if (auto* AI = Cast<AAIController>(Guard->GetController()); AI && Guard->PatrolTree && AI->RunBehaviorTree(Guard->PatrolTree))
                    ++Started;
                break;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("Patrol trees started: %d, routes: %d, level: %s"), Started,Routes.Num(),*Level->GetName());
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
    GetMesh()->SetPlayRate(FMath::Clamp(GetVelocity().Size2D()/145.f,0.f,1.5f));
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
    // 巡逻进度不受切树影响：它在 Points/NextPoint 里，不依赖黑板。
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
