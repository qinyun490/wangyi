// 系统：AI / 职责：5 种怪物类型的共同基类实现 / 信号：无 / 方法：TakeDamage, GetPartForComponent, GetPartForHit, ApplyEnemyData / 依赖：AEnemyCharacter, UEnemyData, MJEnemyTypes
// 挂载场景：作为 AMJEnemy_Basic/Ranged/Support/Scout/Heavy 的父类

#include "Characters/MJEnemyBase.h"
#include "AI/RuinsSquadDiag.h"
#include "GameFramework/PlayerController.h"

#include "AI/AIDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/UEnemyData.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Weapons/Weapon_Crossbow.h"
#include "HAL/IConsoleManager.h"

// 2026-12-30：可见模型横向远大于 34 胶囊（运行实测 Basic 组件半宽 88~101cm，胶囊 R34），
// 用户看到的"巡逻队穿墙"是模型穿墙而非胶囊。只缩可见网格的 X/Y（胶囊/战斗/动画逻辑不动）。
// 2026-12-30 二次（L0 用户反馈"怪物太小了"）：默认改回 0 = 不缩放，模型恢复原始尺寸（Basic 半宽 ~88~101cm）。
// 取舍：模型比胶囊宽是 1.0 尺寸下的既有事实，模型穿墙观感会回来；碰撞/寻路仍以胶囊（R34，白名单）为准，不穿墙。
// 需要对照时可运行：Ruins.EnemyMeshFit 1（按胶囊横向适配，~×0.29）。
static int32 GRuinsEnemyMeshFit = 0;
static FAutoConsoleVariableRef GRuinsEnemyMeshFitRef(TEXT("Ruins.EnemyMeshFit"), GRuinsEnemyMeshFit,
    TEXT("怪物可见网格横向适配胶囊（1=开，按胶囊缩 X/Y；0=关，默认，模型原始尺寸）"), ECVF_Default);

namespace
{
	// 占位体用的引擎基础几何体
	const TCHAR* const CubeMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const SphereMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* const CylinderMeshPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	const TCHAR* const HeadTag = TEXT("Part_Head");
	const TCHAR* const TorsoTag = TEXT("Part_Torso");
	const TCHAR* const LimbTag = TEXT("Part_Limb");
}

AMJEnemyBase::AMJEnemyBase()
{
	PrimaryActorTick.bCanEverTick = true;

	// 占位体：头（球）挂在上方，躯干（方盒）居中，四肢（圆柱）在下
	HeadPart = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadPart"));
	HeadPart->SetupAttachment(GetRootComponent());
	HeadPart->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HeadPart->SetCollisionResponseToAllChannels(ECR_Ignore);
	HeadPart->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	HeadPart->SetGenerateOverlapEvents(false);
	HeadPart->ComponentTags.Add(HeadTag);
	HeadPart->SetRelativeLocation(FVector(0.f, 0.f, 60.f));
	HeadPart->SetRelativeScale3D(FVector(0.4f));

	TorsoPart = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TorsoPart"));
	TorsoPart->SetupAttachment(GetRootComponent());
	TorsoPart->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TorsoPart->SetCollisionResponseToAllChannels(ECR_Ignore);
	TorsoPart->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	TorsoPart->SetGenerateOverlapEvents(false);
	TorsoPart->ComponentTags.Add(TorsoTag);
	TorsoPart->SetRelativeLocation(FVector(0.f, 0.f, 10.f));
	TorsoPart->SetRelativeScale3D(FVector(0.5f, 0.35f, 0.6f));

	LimbPart = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LimbPart"));
	LimbPart->SetupAttachment(GetRootComponent());
	LimbPart->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	LimbPart->SetCollisionResponseToAllChannels(ECR_Ignore);
	LimbPart->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	LimbPart->SetGenerateOverlapEvents(false);
	LimbPart->ComponentTags.Add(LimbTag);
	LimbPart->SetRelativeLocation(FVector(0.f, 0.f, -40.f));
	LimbPart->SetRelativeScale3D(FVector(0.3f, 0.3f, 0.7f));

	// 静态网格在构造函数里用引用期加载（路径写死、一定会用到）
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(SphereMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(CubeMeshPath);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(CylinderMeshPath);
	if (SphereMesh.Succeeded()) HeadPart->SetStaticMesh(SphereMesh.Object);
	if (CubeMesh.Succeeded()) TorsoPart->SetStaticMesh(CubeMesh.Object);
	if (CylinderMesh.Succeeded()) LimbPart->SetStaticMesh(CylinderMesh.Object);

	// 相互避让（2026-12-02，治"巡逻队互相卡位"）：
	// 编队里 6 只怪沿同一条走廊走，之前**谁都没有开避让**（整个工程只有守卫开了），
	// 于是迎头/并排时只会互相硬挤，谁也过不去。这里打开引擎的 RVO 避让：
	// 它是 UAvoidanceManager 的纯速度修正，**不需要 RecastNavMesh**（那套是 UCrowdFollowingComponent 用的）。
	// 半径 240 略小于守卫的 300：编队间距 180，再大就会把队伍互相推开、反而走不成列。
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->bUseRVOAvoidance = true;
		Movement->AvoidanceConsiderationRadius = 240.f;
	}

	// 守卫同款蓄力灯（2026-12-26）：平时强度 0，施法职业 BeginStrike 时按风格点亮（颜色/强度对齐 ARuinsPatrolGuard）。
	CastLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("SpellWindup"));
	CastLight->SetupAttachment(GetCapsuleComponent());
	CastLight->SetRelativeLocation(FVector(35.f, 0.f, 30.f));
	CastLight->SetAttenuationRadius(320.f);
	CastLight->SetCastShadows(false);
	CastLight->SetIntensity(0.f);
}

void AMJEnemyBase::BeginPlay()
{
	// 先套数值与型别装备（决定 WeaponClass），再让 ACombatCharacter::BeginPlay 按最终 WeaponClass 生成 CurrentWeapon；
	// 否则武器会按构造函数里的旧兜底类刷出来，ApplyEnemyData/ApplyTypeLoadout 的映射落不到已生成的武器上。
	ApplyEnemyData();
	ApplyTypeLoadout();
	Super::BeginPlay();
	ApplyPerception();

	// 模型：填了就挂上，并把占位体转成"不可见判定体"；没填就保持占位几何体（零资产也能跑）
	if (MonsterMesh && GetMesh())
	{
		GetMesh()->SetSkeletalMesh(MonsterMesh);
		// 网格只做视觉：碰撞关掉，部位判定仍走占位体/胶囊的标签与高度推断，部位倍率规则一行都不用改
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// 骨骼网格原点在脚底、胶囊原点在中心 → 下移半个胶囊高才贴地
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
		// 2026-12-23 朝向：怪物模型与探索者同套美术（前向 +Y），Actor 前向 +X —— 不设这个相对旋转，视觉
		// 永远比 Actor 朝向偏 90°（侧身走/攻击）。武器挂在 hand_r 上会跟着一起转。
		GetMesh()->SetRelativeRotation(FRotator(0.f, GRuinsEnemyMeshYaw, 0.f));
		// 2026-12-30 可见网格横向适配：资产/当前组件包围盒都比胶囊宽得多（实测 2m 级 vs 胶囊 0.68m）。
		// 只缩 X/Y（Yaw -90，两轴都覆盖），保留 Z 高度；胶囊、移动、战斗、动画播放都不动。
		if (GRuinsEnemyMeshFit > 0 && GetCapsuleComponent())
		{
			const FBoxSphereBounds AssetBounds = MonsterMesh->GetBounds();
			const FBoxSphereBounds CompBounds = GetMesh()->Bounds;
			const float Horizontal = FMath::Max(
				FMath::Max(FMath::Abs(AssetBounds.BoxExtent.X), FMath::Abs(AssetBounds.BoxExtent.Y)),
				FMath::Max(FMath::Abs(CompBounds.BoxExtent.X), FMath::Abs(CompBounds.BoxExtent.Y)));
			const float Target = GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.75f;
			if (Horizontal > Target && Target > 1.f)
			{
				const float Fit = Target / Horizontal;
				FVector Scale = GetMesh()->GetRelativeScale3D();
				Scale.X *= Fit;
				Scale.Y *= Fit;
				GetMesh()->SetRelativeScale3D(Scale);
				static bool bMeshFitLogged = false;
				if (!bMeshFitLogged)
				{
					bMeshFitLogged = true;
					UE_LOG(LogTemp, Display, TEXT("[Enemy] 可见网格适配：%s 水平半宽 %.0fcm → 目标 %.0fcm（胶囊半径 %.0f），XY 缩放 ×%.2f"),
						*GetName(), Horizontal, Target, GetCapsuleComponent()->GetScaledCapsuleRadius(), Fit);
				}
			}
		}

		HeadPart->SetVisibility(false, true);
		TorsoPart->SetVisibility(false, true);
		LimbPart->SetVisibility(false, true);

		StartWalkAnimation();
	}

	// 变体伤害倍率放在武器就绪之后设，避免被基类 BeginPlay 里的武器生成覆盖。
	// 强力型的"巨量伤害"就走这里，而不是去改共享的 WeaponData。
	if (CurrentWeapon)
	{
		CurrentWeapon->DamageMultiplier = GetVariantDamageMultiplier();
	}

	// 远程型的弩挂到 hand_r 握持（此时上面的模型刚挂完，骨骼位可用）
	if (AWeapon_Crossbow* Crossbow = Cast<AWeapon_Crossbow>(CurrentWeapon))
	{
		if (MonsterMesh && GetMesh())
		{
			Crossbow->AttachToOwnerHand(GetMesh(), FName(TEXT("hand_r")));
		}
	}
}

void AMJEnemyBase::Tick(float DeltaTime)
{
	// 调度器直驱行进（2026-12-21）：Movement 的开关由调度器全权负责，LOD 不再切模式（否则近处会被重新打开）
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		if (IsSchedulerDriven())
		{
			bLODFrozen = false;
		}
		else if (GRuinsAILODDistance > 0.f)
		{
			APawn* PlayerPawn = nullptr;
			if (UWorld* World = GetWorld())
			{
				if (APlayerController* PC = World->GetFirstPlayerController()) { PlayerPawn = PC->GetPawn(); }
			}
			const bool bFar = PlayerPawn && FVector::Dist2D(GetActorLocation(), PlayerPawn->GetActorLocation()) > GRuinsAILODDistance;
			bLODFrozen = bFar;   // 告诉看门狗"这支队伍是被冻结的，不是卡住"
			if (bFar && Move->MovementMode != MOVE_None) { Move->DisableMovement(); }
			else if (!bFar && Move->MovementMode == MOVE_None) { Move->SetMovementMode(MOVE_Walking); }
		}
	}
	Super::Tick(DeltaTime);
	UpdateWalkAnimationRate(DeltaTime);

	// 发现玩家的那一帧做一次性行为（远程型首发即射、侦察型射信号箭）
	const bool bNowHasTarget = CurrentEnemy.IsValid();
	const bool bJustSpotted = bNowHasTarget && !bHasSpottedPlayer;
	if (bJustSpotted)
	{
		bHasSpottedPlayer = true;
	}

	TickEnemyBehavior(DeltaTime, bJustSpotted);
}

void AMJEnemyBase::TickEnemyBehavior(float DeltaSeconds, bool bJustSpotted)
{
	// 基类没有额外行为，交给子类覆写
}

EEnemyRole AMJEnemyBase::GetRole() const
{
	return EnemyData ? EnemyData->Role : EEnemyRole::Basic;
}

void AMJEnemyBase::ApplyEnemyData()
{
	if (!EnemyData)
	{
		return;
	}

	MaxHealth = EnemyData->MaxHealth;
	Health = MaxHealth;
	GoldReward = EnemyData->GoldReward;

	// 移速：走统一入口（内含上限夹紧），不要在别处直接写 Movement->MaxWalkSpeed
	ApplyWalkSpeed(EnemyData->MoveSpeed);

	// 武器：数据资产里配了就用它的，否则保留角色自带的 WeaponClass
	if (EnemyData->WeaponClass)
	{
		WeaponClass = EnemyData->WeaponClass;
	}

	// 部位受伤倍率：数据资产覆盖角色上的默认值（策划想调就在资产里改）
	HeadDamageMultiplier = EnemyData->HeadDamageMultiplier;
	TorsoDamageMultiplier = EnemyData->TorsoDamageMultiplier;
	LimbDamageMultiplier = EnemyData->LimbDamageMultiplier;

	// 感知：视力/听力分开，同样由资产覆盖角色默认值
	SightRadius = EnemyData->SightRadius;
	HearingRadius = EnemyData->HearingRadius;

	// 攻击距离：各型"贴脸砍 / 远远地射"由它决定（BTTaskNode_Move 读 GetPreferredAttackRange）
	AttackRange = EnemyData->AttackRange;

	// AI 参数：没有它 BTTaskNode_Fire 会一直挂住（那边第 54 行直接 return）
	if (EnemyData->AIAsset)
	{
		AICharacterAsset = EnemyData->AIAsset;
	}
}

// LoadTypeDefaults 与 ApplyTypeLoadout 实现见 MJEnemyBase_Loadout.cpp
// 行走循环及按位移配速见 MJEnemyBase_Walk.cpp（本文件保持 ≤400 行）

void AMJEnemyBase::PlayAttackAnimation()
{
	if (IsDying() || AttackAnimations.Num() == 0 || !GetMesh())
	{
		return;
	}

	UAnimSequence* Anim = AttackAnimations[NextAttackAnimation];
	NextAttackAnimation = (NextAttackAnimation + 1) % AttackAnimations.Num();
	if (!Anim)
	{
		return;
	}

	// 单节点动画没有"播完"通知，用时长当计时；播完自动回到行走循环
	GetMesh()->PlayAnimation(Anim, false);
	GetMesh()->SetPlayRate(1.f);   // 行走动画按位移会超过 1 倍速，攻击动作不能继承这个速率
	GetWorldTimerManager().SetTimer(AttackAnimTimer, this, &AMJEnemyBase::RestoreWalkAnimation,
		FMath::Max(0.05f, Anim->GetPlayLength()), false);
}


void AMJEnemyBase::ApplyPerception()
{
	// 把角色的视力距离写进感知组件，各型的"看得远/看得近"才真正生效
	SetSightRadius(SightRadius);
}

float AMJEnemyBase::GetDamageMultiplierForPart(EHitPart Part) const
{
	switch (Part)
	{
	case EHitPart::Head: return HeadDamageMultiplier;
	case EHitPart::Limb: return LimbDamageMultiplier;
	case EHitPart::Torso:
	default:             return TorsoDamageMultiplier;
	}
}

EHitPart AMJEnemyBase::GetPartForComponent(const UPrimitiveComponent* Component) const
{
	if (!Component)
	{
		return EHitPart::Torso;
	}

	if (Component->ComponentHasTag(HeadTag))  return EHitPart::Head;
	if (Component->ComponentHasTag(LimbTag))  return EHitPart::Limb;
	if (Component->ComponentHasTag(TorsoTag)) return EHitPart::Torso;

	return EHitPart::Torso;
}

EHitPart AMJEnemyBase::GetPartForHit(const FHitResult& Hit) const
{
	// 1) 命中部位碰撞体：直接看标签
	if (const UPrimitiveComponent* HitComponent = Hit.GetComponent())
	{
		if (HitComponent->ComponentHasTag(HeadTag) || HitComponent->ComponentHasTag(LimbTag) || HitComponent->ComponentHasTag(TorsoTag))
		{
			return GetPartForComponent(HitComponent);
		}
	}

	// 2) 命中的是胶囊（移动碰撞体）之类：按命中点相对角色的高度/偏移推断。
	//    占位体阶段够用；美术资产到位后改用骨骼插槽，这里可以保留作兜底。
	const float LocalZ = Hit.ImpactPoint.Z - GetActorLocation().Z;
	const float HalfHeight = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;

	if (LocalZ > HalfHeight * 0.55f)
	{
		return EHitPart::Head;
	}
	if (FMath::Abs(LocalZ) > HalfHeight * 0.45f)
	{
		return EHitPart::Limb;
	}
	return EHitPart::Torso;
}

float AMJEnemyBase::TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	// 非正伤害直接返回：不改受击记录、不触发表现
	if (DamageAmount <= 0.f)
	{
		return 0.f;
	}

	// 只有点伤害带命中信息（武器用 FPointDamageEvent 发起）；没有就按躯干算
	FHitResult Hit;
	bool bHasHitInfo = false;
	if (DamageEvent.GetTypeID() == FPointDamageEvent::ClassID)
	{
		Hit = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo;
		bHasHitInfo = true;
	}

	const EHitPart Part = bHasHitInfo ? GetPartForHit(Hit) : EHitPart::Torso;

	// 伤害只由"基础伤害 × 部位倍率"决定；不再有护甲/穿甲的 0 伤害分支
	const float Multiplier = GetDamageMultiplierForPart(Part);
	const float ResolvedDamage = DamageAmount * Multiplier;

	LastHitPart = Part;
	LastHitMultiplier = Multiplier;

	// 记录这次打中的部位倍率（函数名为兼容蓝图保留，已不是"弹开"）
	OnDamageDeflected(Part, Multiplier, bHasHitInfo ? Hit.ImpactPoint : GetActorLocation());

	return Super::TakeDamage(ResolvedDamage, DamageEvent, EventInstigator, DamageCauser);
}

// ==== 近战（2026-12-02）====

void AMJEnemyBase::SetupBodyPart(UStaticMeshComponent* Part, const TCHAR* MeshPath, const TCHAR* Tag, const FVector& RelativeLocation, const FVector& RelativeScale)
{
	if (!Part)
	{
		return;
	}

	Part->ComponentTags.Add(Tag);
	Part->SetRelativeLocation(RelativeLocation);
	Part->SetRelativeScale3D(RelativeScale);

	if (GRuinsNoPartCollision > 0) { Part->SetCollisionEnabled(ECollisionEnabled::NoCollision); }}
