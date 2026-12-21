// 系统：武器 / 职责：远程怪物用的弩实现——运行时补 UWeapon_DataAsset、挂 SM_探路手弩 视觉并贴近 hand_r 握持位 / 信号：无 / 方法：构造函数, BeginPlay, AttachToOwnerHand / 依赖：AWeapon_Shooting, UWeapon_DataAsset, UStaticMeshComponent, USkeletalMeshComponent
// 挂载场景：AMJEnemy_Ranged::CurrentWeapon（AMJEnemyBase::ApplyTypeLoadout 指定）

#include "Weapons/Weapon_Crossbow.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Weapons/Weapon_DataAsset.h"

AWeapon_Crossbow::AWeapon_Crossbow()
{
	BowMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BowMesh"));
	RootComponent = BowMesh;
	BowMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BowMesh->SetGenerateOverlapEvents(false);
	BowMesh->SetCanEverAffectNavigation(false);

	// 与玩家手持的弩同一个模型资产
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BowMeshFinder(TEXT("/Game/物品/武器/模型/SM_探路手弩.SM_探路手弩"));
	if (BowMeshFinder.Succeeded())
	{
		BowMesh->SetStaticMesh(BowMeshFinder.Object);
	}
}

void AWeapon_Crossbow::BeginPlay()
{
	// 必须在 Super::BeginPlay（AWeapon_Shooting 会读 MagazineSize 初始化弹药）之前补上数据，
	// 否则 CurrentAmmo 永远是 0 → BTTaskNode_Fire 会卡在"没子弹 → 换弹"里永远不开火。
	if (!WeaponData)
	{
		UWeapon_DataAsset* Data = NewObject<UWeapon_DataAsset>(this);
		Data->Damage = 30.f;              // 与玩家弩的命中伤害一致
		Data->RateOfFire = 1.2f;
		Data->MagazineSize = 60;          // 一次装填 60 发，别几发就打空
		Data->ReloadTime = 2.0f;
		Data->BaseSpread = 2.0f;
		Data->SpreadRecoverySpeed = 10.0f;
		Data->MaxRange = 3000.f;
		Data->bIsAutomatic = false;
		Data->bCanAimDownSights = false;
		WeaponData = Data;
	}
	Super::BeginPlay();
}

void AWeapon_Crossbow::AttachToOwnerHand(USkeletalMeshComponent* OwnerMesh, FName SocketName)
{
	if (!OwnerMesh || !BowMesh)
	{
		return;
	}

	AttachToComponent(OwnerMesh, FAttachmentTransformRules(EAttachmentRule::SnapToTarget, true), SocketName);

	// 玩家 SetWeaponGrip 里的弩握持变换（参考姿态 hand_r 空间）；怪物骨骼同名 hand_r，直接复用
	FTransform Local = FTransform::Identity;
	if (const USkeletalMesh* Body = OwnerMesh->GetSkeletalMeshAsset())
	{
		const FTransform Hand(Body->GetComposedRefPoseMatrix(SocketName));
		const FVector Palm = Hand.GetLocation() + FVector(2.f, 1.f, -8.f);
		const FQuat WeaponAxis = FRotator(0, 90, 0).Quaternion();
		const FQuat GripRotation(-0.8268989, -0.0492736, 0.2202329, 0.5150804);
		const FQuat Facing = GripRotation * WeaponAxis;
		const FVector Grip(-13.f, 0.f, 4.3f);
		const FTransform Weapon(Facing, Palm - Facing.RotateVector(Grip));
		Local = Weapon.GetRelativeTransform(Hand);
	}
	BowMesh->SetRelativeTransform(Local);
}
