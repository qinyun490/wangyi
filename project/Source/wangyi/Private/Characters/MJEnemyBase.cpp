// 系统：AI / 职责：5 种怪物类型的共同基类实现 / 信号：无 / 方法：TakeDamage, GetPartForComponent, GetPartForHit, ApplyEnemyData / 依赖：AEnemyCharacter, UEnemyData, MJEnemyTypes
// 挂载场景：作为 AMJEnemy_Basic/Ranged/Support/Scout/Heavy 的父类

#include "Characters/MJEnemyBase.h"

#include "AI/AIDataAsset.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/UEnemyData.h"
#include "Engine/DamageEvents.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_DataAsset.h"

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
}

void AMJEnemyBase::BeginPlay()
{
	Super::BeginPlay();
	ApplyEnemyData();
	ApplyPerception();

	// 模型：填了就挂上，并把占位体转成"不可见判定体"；没填就保持占位几何体（零资产也能跑）
	if (MonsterMesh && GetMesh())
	{
		GetMesh()->SetSkeletalMesh(MonsterMesh);
		// 网格只做视觉：碰撞关掉，部位判定仍走占位体/胶囊的标签与高度推断，护甲规则一行都不用改
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		// 骨骼网格原点在脚底、胶囊原点在中心 → 下移半个胶囊高才贴地
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));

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
}

void AMJEnemyBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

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

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = EnemyData->MoveSpeed;
	}

	// 武器：数据资产里配了就用它的，否则保留角色自带的 WeaponClass
	if (EnemyData->WeaponClass)
	{
		WeaponClass = EnemyData->WeaponClass;
	}

	// 护甲：数据资产覆盖角色上的默认值（策划想调就在资产里改）
	HeadArmor = EnemyData->HeadArmor;
	TorsoArmor = EnemyData->TorsoArmor;
	LimbArmor = EnemyData->LimbArmor;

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

void AMJEnemyBase::StartWalkAnimation()
{
	if (WalkAnimation && GetMesh())
	{
		GetMesh()->PlayAnimation(WalkAnimation, true);
	}
}

void AMJEnemyBase::RestoreWalkAnimation()
{
	// 死亡中不回到行走循环，否则"尸体"会重新走起来
	if (IsDying())
	{
		return;
	}
	StartWalkAnimation();
}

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
	GetWorldTimerManager().SetTimer(AttackAnimTimer, this, &AMJEnemyBase::RestoreWalkAnimation,
		FMath::Max(0.05f, Anim->GetPlayLength()), false);
}

void AMJEnemyBase::LoadTypeDefaults(const TCHAR* Type, const TCHAR* MonsterFolder, const TCHAR* AttackA, const TCHAR* AttackB)
{
	// ---- 数值资产与 AI 参数（由 MJCreateEnemyData 命令let 生成；不在则留空，照旧跑构造函数里的默认值）----
	{
		const FString DataPath = FString::Printf(TEXT("/Game/Data/DA_Enemy_%s.DA_Enemy_%s"), Type, Type);
		ConstructorHelpers::FObjectFinder<UEnemyData> Finder(*DataPath);
		if (Finder.Succeeded())
		{
			EnemyData = Finder.Object;
		}
	}
	{
		const FString AIPath = FString::Printf(TEXT("/Game/Data/DA_AI_%s.DA_AI_%s"), Type, Type);
		ConstructorHelpers::FObjectFinder<UAIDataAsset> Finder(*AIPath);
		if (Finder.Succeeded())
		{
			AICharacterAsset = Finder.Object;
		}
	}

	// ---- 模型与动画：/Game/Monsters/Ruins/<MonsterFolder>/ ----
	const FString Root = FString::Printf(TEXT("/Game/Monsters/Ruins/%s/"), MonsterFolder);
	{
		const FString MeshPath = FString::Printf(TEXT("%sSK_%s.SK_%s"), *Root, MonsterFolder, MonsterFolder);
		ConstructorHelpers::FObjectFinder<USkeletalMesh> Finder(*MeshPath);
		if (Finder.Succeeded())
		{
			MonsterMesh = Finder.Object;
		}
	}

	// 动画命名规则：A_<MonsterFolder>_<动作>
	auto LoadAnim = [&Root, MonsterFolder](const TCHAR* Action) -> UAnimSequence*
	{
		const FString Path = FString::Printf(TEXT("%sAnimations/A_%s_%s.A_%s_%s"),
			*Root, MonsterFolder, Action, MonsterFolder, Action);
		ConstructorHelpers::FObjectFinder<UAnimSequence> Finder(*Path);
		return Finder.Succeeded() ? Finder.Object : nullptr;
	};

	WalkAnimation = LoadAnim(TEXT("Walk"));
	DeathAnimation = LoadAnim(TEXT("Death"));

	if (UAnimSequence* First = LoadAnim(AttackA))
	{
		AttackAnimations.Add(First);
	}
	if (AttackB)
	{
		if (UAnimSequence* Second = LoadAnim(AttackB))
		{
			AttackAnimations.Add(Second);
		}
	}
}

void AMJEnemyBase::ApplyPerception()
{
	// 把角色的视力距离写进感知组件，各型的"看得远/看得近"才真正生效
	SetSightRadius(SightRadius);
}

EArmorLevel AMJEnemyBase::GetArmorForPart(EHitPart Part) const
{
	switch (Part)
	{
	case EHitPart::Head: return HeadArmor;
	case EHitPart::Limb: return LimbArmor;
	case EHitPart::Torso:
	default:             return TorsoArmor;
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
	// 只有点伤害带命中信息（武器用 FPointDamageEvent 发起）；没有就按躯干算
	FHitResult Hit;
	bool bHasHitInfo = false;
	if (DamageEvent.GetTypeID() == FPointDamageEvent::ClassID)
	{
		Hit = static_cast<const FPointDamageEvent&>(DamageEvent).HitInfo;
		bHasHitInfo = true;
	}

	const EHitPart Part = bHasHitInfo ? GetPartForHit(Hit) : EHitPart::Torso;

	// 穿甲等级来自攻击者的武器数据
	EArmorLevel Penetration = EArmorLevel::None;
	if (const AWeapon_Base* Weapon = Cast<AWeapon_Base>(DamageCauser))
	{
		if (Weapon->WeaponData)
		{
			Penetration = Weapon->WeaponData->PenetrationLevel;
		}
	}

	const EArmorLevel PartArmor = GetArmorForPart(Part);
	const float ResolvedDamage = ResolvePartDamage(DamageAmount, Penetration, PartArmor, Part);

	LastHitPart = Part;
	LastHitArmor = PartArmor;

	// 打不穿：一点伤害都不造成，只给个"弹开了"的表现钩子
	if (ResolvedDamage <= 0.f)
	{
		OnDamageDeflected(Part, PartArmor, bHasHitInfo ? Hit.ImpactPoint : GetActorLocation());
		return 0.f;
	}

	return Super::TakeDamage(ResolvedDamage, DamageEvent, EventInstigator, DamageCauser);
}

void AMJEnemyBase::SetupBodyPart(UStaticMeshComponent* Part, const TCHAR* MeshPath, const TCHAR* Tag, const FVector& RelativeLocation, const FVector& RelativeScale)
{
	if (!Part)
	{
		return;
	}

	Part->ComponentTags.Add(Tag);
	Part->SetRelativeLocation(RelativeLocation);
	Part->SetRelativeScale3D(RelativeScale);
}
