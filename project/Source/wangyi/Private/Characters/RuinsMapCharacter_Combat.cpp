// 绯荤粺锛氳鑹?/ 鑱岃矗锛氱澧冨湴鍥炬帰绱㈣鑹茬殑寮€鐏风瀯鍑喡疯繎鎴樹笌姝﹀櫒琛ㄧ幇锛堜粠 RuinsMapCharacter.cpp 鎸夎亴璐ｆ媶鍑猴級 / 淇″彿锛氭棤 / 鏂规硶锛歁apFire, MapReload, MapAimStart, RefreshHandWeapon, SweepMeleeWindow 绛?/ 渚濊禆锛欳haracters/RuinsMapCharacter.h
// 鎸傝浇鍦烘櫙锛氳 RuinsMapCharacter.h
#include "Characters/RuinsMapCharacter.h"
#include "Characters/RuinsGearRuntime.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsEncumbrance.h"
#include "Abilities/RuinsItemEffects.h"
#include "Game/RuinsMapGameMode.h"
#include "Player/MatchPlayerState.h"
#include "Weapons/Weapon_Base.h"
#include "Engine/World.h"
#include "Perception/AIPerceptionStimuliSourceComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AISense_Sight.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Math/RotationMatrix.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "EngineUtils.h"
#include "Quests/CampResident.h"
#include "Characters/ExplorerLocomotion.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Abilities/RuinsUseItemAbility.h"
#include "Gameplay/RuinsRitual.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Gameplay/InteractionComponent.h"
#include "Gameplay/Interactable.h"
#include "Gameplay/RaidLoot.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMeshActor.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"
#include "UI/RuinsTacticalMap.h"

void ARuinsMapCharacter::MouseYaw(float Value) { if (CanControl() && !bInventoryOpen) AddControllerYawInput(Value * MouseSensitivity); }
// UE 的 MouseY 轴已经是"鼠标上滑为正"：引擎 SceneViewport 里 MouseDelta.Y -= CursorDelta.Y
// 把屏幕坐标（Y 向下为正）取反过一次，所以这里必须直接透传，再取反就变成"上滑却往下看"。
void ARuinsMapCharacter::MousePitch(float Value) { if (CanControl() && !bInventoryOpen) AddControllerPitchInput(Value * MouseSensitivity); }
void ARuinsMapCharacter::MapJump() { if (CanControl() && !bInventoryOpen) Jump(); }
void ARuinsMapCharacter::MapStopJump() { StopJumping(); }
void ARuinsMapCharacter::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    if (HasAuthority() && GetWorld()->IsGameWorld())
    {
        UseAbility = GetAbilitySystemComponent()->GiveAbility(FGameplayAbilitySpec(URuinsUseItemAbility::StaticClass()));
        InventoryComponent->OnInventoryChanged.AddDynamic(this, &ARuinsMapCharacter::RefreshArmorEffects);
        RefreshArmorEffects();
        InventoryComponent->OnInventoryChanged.AddDynamic(this, &ARuinsMapCharacter::RefreshHandWeapon);
        RefreshHandWeapon();
    }
}

void ARuinsMapCharacter::RefreshHandWeapon()
{
    if (!HasAuthority()) return;
    ++RaidInventoryVersion;
    RaidItems = InventoryComponent->Contents();
    VisibleWeapon = EquippedAttackItem();
    ApplyHeldWeapon(VisibleWeapon);
}

void ARuinsMapCharacter::OnRep_VisibleWeapon()
{
    ApplyHeldWeapon(VisibleWeapon);
}

void ARuinsMapCharacter::ApplyHeldWeapon(FName Next)
{
    if (HeldItem == Next) return;
    HeldItem = Next;
    Locomotion->StopAttack();
    HandWeapon->SetStaticMesh(Next == "ScoutBow" ? CrossbowModel.Get()
        : Next == "SurveyBlade" ? SwordModel.Get() : Next == "SunMaul" ? HammerModel.Get() : nullptr);
    if (auto* G = RuinsGear::GearFor(InventoryComponent, Next))
        if (auto* Model = G->Model.LoadSynchronous()) HandWeapon->SetStaticMesh(Model);
    SetWeaponGrip();
}

void ARuinsMapCharacter::SetWeaponGrip()
{
    const auto* Gear = RuinsGear::GearFor(InventoryComponent, HeldItem);
    const auto Style = RuinsGear::StrikeFor(HeldItem, Gear);
    const bool bBow = Style == ERaidStrike::Bow || Style == ERaidStrike::Caster;
    if (!HandWeapon->GetStaticMesh()) return;
    const auto* Body = GetMesh()->GetSkeletalMeshAsset();
    const FTransform Hand(Body->GetComposedRefPoseMatrix(TEXT("hand_r")));
    // In mesh space the reference palm sits below the wrist and faces +Y.
    const FVector Palm = Hand.GetLocation() + FVector(2.f, 1.f, -8.f);
    const FQuat WeaponAxis = bBow ? FRotator(0,90,0).Quaternion() : FQuat(FVector::ForwardVector,-HALF_PI);
    // Authored rest-space grip offsets. The bow rail is level when both elbows are at the ribs.
    const FQuat GripRotation = bBow ? FQuat(-.8268989, -.0492736, .2202329, .5150804)
        : FQuat(FVector::UpVector, FMath::DegreesToRadians(115.f)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-52.f));
    const FQuat Facing = GripRotation * WeaponAxis;
    const FVector Grip = bBow ? FVector(-13,0,4.3) : FVector(0,0,Style == ERaidStrike::Hammer ? 13.f : 7.8f);
    const FTransform Weapon(Facing, Palm - Facing.RotateVector(Grip));
    HandWeapon->SetRelativeTransform((Gear ? Gear->GripOffset : FTransform::Identity) * Weapon.GetRelativeTransform(Hand));
}

void ARuinsMapCharacter::MapFire()
{
    if (!CanControl() || bInventoryOpen || Locomotion->IsAttacking()) return;
    if (HasAuthority()) StartAuthorityAttack();
    else ServerRequestAttack();
}

bool ARuinsMapCharacter::CanResolveAttack() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return HasAuthority() && GetController() && Health > 0.f && !bInventoryOpen
        && (!HasNetworkRaidStatus() || NetworkRaidOutcome == uint8(EExtractionResult::Playing))
        && (!IsLocallyControlled() || !IsTacticalMapOpen())
        && (!Mode || Mode->IsRunning() || (GetNetMode() == NM_Standalone && Mode->Result == EExtractionResult::Waiting));
}

void ARuinsMapCharacter::MulticastAttackMotion_Implementation(bool bBow)
{
    if (!HasAuthority())
        Locomotion->PlayAttack(bBow ? CrossbowShot : SwordSlash, FSimpleDelegate());
}

void ARuinsMapCharacter::StartAuthorityAttack()
{
    if (!CanResolveAttack() || bServerRaidInventoryOpen || Locomotion->IsAttacking()) return;
    CancelItemUse();
    const FName ID = EquippedAttackItem();
    if (ID.IsNone()) { ShowNotice(TEXT("请先装备武器")); return; }
    const float Now = GetWorld()->GetTimeSeconds();
    if (Now < ShotReady) return;
    auto* Gear = RuinsGear::GearFor(InventoryComponent, ID);
    const auto Style = RuinsGear::StrikeFor(ID, Gear);
    const float Interval = Gear ? FMath::Clamp(Gear->Interval, 0.f, 60.f) : 0.f;
    if (Style == ERaidStrike::Blade || Style == ERaidStrike::Hammer)
    {
        SwingHits.Reset();
        if (Locomotion->PlayAttack(SwordSlash, FSimpleDelegate(),
            TDelegate<void(float, float)>::CreateUObject(this, &ARuinsMapCharacter::SweepMeleeWindow)))
        {
            ShotReady = Now + Interval;
            MulticastAttackMotion(false);
        }
        return;
    }
    if (Style == ERaidStrike::Bow)
    {
        const FName Ammo = RuinsGear::AmmoFor(Style, Gear);
        if (!InventoryComponent->GetGridItems().ContainsByPredicate([Ammo](const FInventoryItem& Item)
            { return Item.ItemID == Ammo && Item.StackCount > 0; }))
        {
            NotifyRaidInteraction(TEXT("背包弹药不足"));
            return;
        }
        if (Locomotion->PlayAttack(CrossbowShot, FSimpleDelegate::CreateUObject(this, &ARuinsMapCharacter::ReleaseAttack, ID)))
        {
            ShotReady = Now + (Interval > 0 ? Interval : .85f);
            MulticastAttackMotion(true);
        }
        return;
    }
    ReleaseAttack(ID);
}

void ARuinsMapCharacter::ReleaseAttack(FName ID)
{
    if (!CanResolveAttack() || EquippedAttackItem() != ID) return;
    FVector Eye;
    FRotator Aim;
    if (const auto* PC = Cast<APlayerController>(GetController())) PC->GetPlayerViewPoint(Eye, Aim);
    else GetActorEyesViewPoint(Eye, Aim);
    const FVector Direction = Aim.Vector();
    auto* Gear = RuinsGear::GearFor(InventoryComponent, ID);
    const auto Style = RuinsGear::StrikeFor(ID, Gear);
    if (Style == ERaidStrike::Bow || Style == ERaidStrike::Caster)
    {
        const bool bBow = Style == ERaidStrike::Bow;
        if (!InventoryComponent->ConsumeOne(RuinsGear::AmmoFor(Style, Gear)))
        {
            ShowNotice(TEXT("背包弹药不足"));
            return;
        }
        if (!bBow) ShotReady = GetWorld()->GetTimeSeconds()
            + (Gear && Gear->Interval > 0 ? FMath::Clamp(Gear->Interval, .15f, 60.f) : .55f);
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsRanged), false, this);
        const ECollisionChannel Channel = RuinsGear::RaidAttackChannel(*this);
        FVector Target = Eye + Direction * 6500.f;
        FHitResult AimHit;
        if (GetWorld()->LineTraceSingleByChannel(AimHit, Eye, Target, Channel, Params))
            Target = AimHit.ImpactPoint;
        const FVector Origin = bBow && HandWeapon->GetStaticMesh()
            ? HandWeapon->GetComponentTransform().TransformPosition(FVector(15,0,4))
            : GetPawnViewLocation();
        if (FVector::DotProduct(Target-Origin, Direction) <= 0.f) return;
        FHitResult Impact;
        if (GetWorld()->LineTraceSingleByChannel(Impact, Origin,
            Target + (Target-Origin).GetSafeNormal()*2.f, Channel, Params))
            ApplyWeaponDamage(Impact.GetActor(), bBow ? 30.f : 45.f);
        return;
    }
}

void ARuinsMapCharacter::ApplyWeaponDamage(AActor* Target, float Damage)
{
    if (!HasAuthority() || !IsValid(Target) || Target == this) return;
    const auto* Rules = URaidDesign::Get();
    auto* G = RuinsGear::GearFor(InventoryComponent, EquippedAttackItem());
    if (G && !bPowerHit) Damage = G->BaseDamage;
    if (auto* Other = Cast<ARuinsMapCharacter>(Target))
    {
        if (!Rules || !Rules->EnablePvP || !HasNetworkRaidStatus() || !Other->HasNetworkRaidStatus()
            || !Other->CanPerformAuthorityAction()) return;
        Damage = FMath::Min(Rules->PlayerDamageCap, Damage * (G ? G->PvP : .45f));
    }
    else if (G)
    {
        const auto Path = Target->GetClass()->GetPathName();
        Damage *= Path.Contains(TEXT("首领")) ? G->Boss : G->PvE;
    }
    const float Applied = UGameplayStatics::ApplyDamage(Target, Damage, GetController(), this, nullptr);
    if (Applied <= 0.f) return;

    ClientHitFeedback(Applied);
}

bool ARuinsMapCharacter::ShowsRangedReticle() const
{
    const FName Weapon = EquippedAttackItem();
    const auto Style = RuinsGear::StrikeFor(Weapon, RuinsGear::GearFor(InventoryComponent, Weapon));
    return CanControl() && (Style == ERaidStrike::Bow || Style == ERaidStrike::Caster);
}

void ARuinsMapCharacter::SweepMeleeWindow(float From, float To)
{
    if (!CanResolveAttack() || !SwordSlash || !HandWeapon->GetStaticMesh()) return;
    const auto& Skeleton = SwordSlash->GetSkeleton()->GetReferenceSkeleton();
    const int32 HandIndex = Skeleton.FindBoneIndex(TEXT("hand_r"));
    if (HandIndex == INDEX_NONE) return;

    const bool bHammer = RuinsGear::StrikeFor(HeldItem, RuinsGear::GearFor(InventoryComponent, HeldItem)) == ERaidStrike::Hammer;
    const FBox Bounds = HandWeapon->GetStaticMesh()->GetBoundingBox();
    auto WeaponAt = [&](float Time)
    {
        FTransform Hand = FTransform::Identity;
        const FAnimExtractContext Context(static_cast<double>(Time));
        for (int32 Index = HandIndex; Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
        {
            FTransform Local;
            SwordSlash->GetBoneTransform(Local, FSkeletonPoseBoneIndex(Index), Context, false);
            Hand = Hand * Local;
        }
        return HandWeapon->GetRelativeTransform() * Hand * GetMesh()->GetComponentTransform();
    };

    const ECollisionChannel Channel = RuinsGear::RaidAttackChannel(*this);
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(RuinsMelee), false, this);
    const int32 Steps = FMath::Max(1, FMath::CeilToInt((To-From)*120.f));
    FTransform Previous = WeaponAt(From);
    for (int32 Step = 1; Step <= Steps; ++Step)
    {
        const FTransform Current = WeaponAt(FMath::Lerp(From, To, float(Step)/Steps));
        for (int32 Point = 0; Point <= 4; ++Point)
        {
            const FVector Local(0,0,FMath::Lerp(Bounds.Max.Z*(bHammer ? .75f : .24f), Bounds.Max.Z, Point/4.f));
            const FVector Start = Previous.TransformPosition(Local);
            const FVector End = Current.TransformPosition(Local);
            TArray<FHitResult> Hits;
            GetWorld()->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, Channel,
                FCollisionShape::MakeSphere(bHammer ? 13.f : 6.f), Params);
            for (const FHitResult& Hit : Hits)
            {
                auto* Target = Cast<ACombatCharacter>(Hit.GetActor());
                const TWeakObjectPtr<AActor> Key(Target);
                if (!Target || SwingHits.Contains(Key)) continue;
                SwingHits.Add(Key);
                ApplyWeaponDamage(Target, bHammer ? 65.f : GetDefault<UWeapon_DataAsset>()->Damage);
            }
        }
        Previous = Current;
    }
}

void ARuinsMapCharacter::MapStopFire() { FireReleased(); }
void ARuinsMapCharacter::MapReload() { if (CanControl()) ReloadPressed(); }
// 按下：走 AimPressed → SetAiming(true)。手上不是远程武器时会被 CanAim 挡掉，右键就是没反应。
void ARuinsMapCharacter::MapAimStart() { if (CanControl()) AimPressed(); }
// 松开：无条件退出。这里若也查 CanControl，扣血到 0 或结算瞬间松手就会卡在瞄准姿态里。
void ARuinsMapCharacter::MapAimStop() { AimReleased(); }

void ARuinsMapCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    if (HasAuthority()) CloseRaidContainerAuthority();
    CloseStorageLocal(false);
    ClosePasswordPanel(false);
    RemoveMapWidgets();
    CancelItemUse();
    Super::EndPlay(Reason);
}

void ARuinsMapCharacter::MapInteract()
{
    if (!CanControl() || bInventoryOpen) return;
    if (IsPasswordPanelOpen()) return;

    // 本地单机：调查地点只需要本地记录；联机由服务器在撤离结算时确认。
    if (!HasNetworkRaidStatus())
    {
        if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
            Quests && Quests->Survey(GetActorLocation()))
        {
            ShowNotice(TEXT("调查已记录 · 请在本局安全撤离"));
            return;
        }
    }

    // 单机与联机共用同一个入口：客户端只提交候选目标，服务器复验后执行接口实现。
    if (Interaction) Interaction->TryInteract();
}
