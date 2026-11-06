// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapons/Weapon_Base.h"
#include "Characters/CombatCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Controller.h"
#include "UObject/ConstructorHelpers.h"

AWeapon_Base::AWeapon_Base()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	// 根组件：没有它就没法把武器挂到角色的手骨上
	WeaponRoot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponRoot"));
	SetRootComponent(WeaponRoot);

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(WeaponRoot);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetGenerateOverlapEvents(false);

	// 默认武器模型：路径写死、一定会用到 → 引用期加载（通用规范 §6.4）。
	// 这样不用建蓝图，武器刷出来就带着模型；资产不在时只打警告并留空，
	// 不影响开火（伤害判定走射线，不依赖模型）。换模型改这一行或改蓝图。
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DefaultWeaponMesh(TEXT("/Game/Weapons/FrostSniper/FrostSniper.FrostSniper"));
	if (DefaultWeaponMesh.Succeeded())
	{
		WeaponMesh->SetStaticMesh(DefaultWeaponMesh.Object);
	}
}

void AWeapon_Base::BeginPlay()
{
	Super::BeginPlay();
	AttachToOwnerHand();
}

void AWeapon_Base::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// 攻击间隔计时是所有武器共有的,放在基类里统一累加
	FireCooldownTimer += DeltaTime;

	// 兜底重试：武器是在持有者的 BeginPlay 里 SpawnActor 出来的，
	// 那一刻 SetOwner 还没执行，所以武器自己的 BeginPlay 里挂手必然失败
	// （Owner 还是空），表现就是"枪留在原地不跟手"。这里每帧补一次，挂上为止。
	if (!bAttachedToOwner && GetOwner())
	{
		AttachToOwnerHand();
	}
}

void AWeapon_Base::AttachToOwnerHand()
{
	ACombatCharacter* OwnerChar = Cast<ACombatCharacter>(GetOwner());
	if (!OwnerChar)
	{
		return;
	}

	// 握持姿态：不管挂到哪根骨头上，都用同一套偏移把武器摆成"手握枪"的样子
	auto ApplyGrip = [this]()
	{
		if (WeaponMesh)
		{
			WeaponMesh->SetRelativeLocationAndRotation(GripOffset, GripRotation);
			WeaponMesh->SetRelativeScale3D(GripScale);
		}
	};

	// 优先挂骨骼插槽；模型里没有这个插槽（MMD 转出来的常见情况）就退回挂在角色身上，
	// 至少不会出现"武器留在原地"。
	if (USkeletalMeshComponent* OwnerMesh = OwnerChar->GetMesh())
	{
		if (OwnerMesh->GetSkeletalMeshAsset() && AttachSocketName != NAME_None && OwnerMesh->DoesSocketExist(AttachSocketName))
		{
			AttachToComponent(OwnerMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, AttachSocketName);
			bAttachedToOwner = true;
			ApplyGrip();
			return;
		}

		// 没有插槽就按名字特征找手部骨骼。
		// MMD 模型是日文骨名（右手首 之类），不会叫 hand_r，所以必须做这一步，
		// 否则就会退回挂在角色中心 —— 表现就是"枪固定在模型中心、不跟手"。
		if (USkeletalMesh* Skel = OwnerMesh->GetSkeletalMeshAsset())
		{
			static const TCHAR* HandHints[] = {
				TEXT("hand_r"), TEXT("righthand"), TEXT("right_hand"), TEXT("wrist_r"), TEXT("r_wrist"),
				TEXT("右手首"), TEXT("右手"), TEXT("hand"), TEXT("wrist"), TEXT("手首")
			};

			const FReferenceSkeleton& RefSkeleton = Skel->GetRefSkeleton();
			for (int32 BoneIndex = 0; BoneIndex < RefSkeleton.GetNum(); ++BoneIndex)
			{
				const FName BoneName = RefSkeleton.GetBoneName(BoneIndex);
				const FString BoneStr = BoneName.ToString();
				for (const TCHAR* Hint : HandHints)
				{
					if (BoneStr.Contains(Hint, ESearchCase::IgnoreCase))
					{
						AttachToComponent(OwnerMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, BoneName);
						bAttachedToOwner = true;
			ApplyGrip();
						UE_LOG(LogTemp, Display, TEXT("[Weapon] 挂到手骨: %s"), *BoneStr);
						return;
					}
				}
			}
		}
	}

	if (USceneComponent* OwnerRoot = OwnerChar->GetRootComponent())
	{
		AttachToComponent(OwnerRoot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		bAttachedToOwner = true;
	}
}

AController* AWeapon_Base::GetShooterController() const
{
	if (ACombatCharacter* OwnerChar = Cast<ACombatCharacter>(GetOwner()))
	{
		return OwnerChar->GetController();
	}
	return nullptr;
}
