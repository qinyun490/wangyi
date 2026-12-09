#include "Characters/RuinsMapCharacter.h"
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

// ==== 输入回调 ====

// 营地/仓库那条线的实现（ToggleStorage/CloseStorage 与格子存取辅助）已拆到 Characters/RuinsMapCharacter_Camp.cpp
// （§4.10：宿主超过 400 行；那部分与移动/瞄准/开火互不依赖，拆开两边可各自改）。


ARuinsMapCharacter::ARuinsMapCharacter()
{
    // 本角色自包含原生按键（SetupPlayerInputComponent 里直接 BindKey/BindAxisKey），
    // 必须关掉 Enhanced Input 那一路，否则同一个动作会被两套输入各触发一次：
    // 鼠标灵敏度翻倍、Tab 开了立刻又关、开火与交互重复执行。
    bUseEnhancedInput = false;

    // main：默认武器蓝图（营地枢纽那条线里配的 BP_ExplorerSidearm，不在时只留空不崩）
    static ConstructorHelpers::FClassFinder<AWeapon_Base> Sidearm(TEXT("/Game/Quests/BP_ExplorerSidearm"));
    // main：战术地图底图（地表/地下各一张，中文路径照抄；查不到就留空，UI 会退回手绘网格）
    static ConstructorHelpers::FObjectFinder<UTexture2D> Surface(TEXT("/Game/界面/地图/T_地表测绘.T_地表测绘"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Dungeon(TEXT("/Game/界面/地图/T_地下测绘.T_地下测绘"));
    SurfaceChart=Surface.Object;
    DungeonChart=Dungeon.Object;
    WeaponClass=Sidearm.Class;

    GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
    GetCharacterMovement()->MaxStepHeight = 45.f;
    GetCharacterMovement()->JumpZVelocity = 480.f;
    CameraBoom->TargetArmLength = 300.f;
    CameraBoom->SocketOffset = FVector(0.f, 45.f, 55.f);

    UExplorerLocomotion::ConfigureBody(*this, false);
    Locomotion = CreateDefaultSubobject<UExplorerLocomotion>(TEXT("ExplorerLocomotion"));
    HandWeapon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandWeapon"));
    HandWeapon->SetupAttachment(GetMesh(), TEXT("hand_r"));
    HandWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HandWeapon->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Slash(TEXT("/Game/角色/探索者/A_探索者_短剑斜斩"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Shot(TEXT("/Game/角色/探索者/A_探索者_手弩射击"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sword(TEXT("/Game/物品/武器/模型/SM_勘探短剑"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Bow(TEXT("/Game/物品/武器/模型/SM_探路手弩"));
    SwordSlash = Slash.Object;
    CrossbowShot = Shot.Object;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Hammer(TEXT("/Game/物品/武器/模型/SM_日轮战锤"));
    HammerModel = Hammer.Object;
    SwordModel = Sword.Object;
    CrossbowModel = Bow.Object;

    // 遗迹交互：与营地一致，从相机视线发一条射线；第三人称相机在角色后方，
    // 因此距离要覆盖相机臂长 + 目标交互半径。
    Interaction = CreateDefaultSubobject<UInteractionComponent>(TEXT("Interaction"));
    Interaction->TraceDistance = 800.f;
}

void ARuinsMapCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        // BaseGame.ini supplies a negative legacy pitch multiplier. Normalize it for these raw mouse bindings.
        PRAGMA_DISABLE_DEPRECATION_WARNINGS
        PC->SetDeprecatedInputYawScale(1.f);
        PC->SetDeprecatedInputPitchScale(1.f);
        PRAGMA_ENABLE_DEPRECATION_WARNINGS
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
    Input->BindAxisKey(EKeys::MouseX, this, &ARuinsMapCharacter::MouseYaw);
    Input->BindAxisKey(EKeys::MouseY, this, &ARuinsMapCharacter::MousePitch);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ARuinsMapCharacter::MapJump);
    Input->BindKey(EKeys::SpaceBar, IE_Released, this, &ARuinsMapCharacter::MapStopJump);
    Input->BindKey(EKeys::E, IE_Pressed, this, &ARuinsMapCharacter::MapInteract);
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &ARuinsMapCharacter::ToggleStorage);
    Input->BindKey(EKeys::M, IE_Pressed, this, &ARuinsMapCharacter::ToggleTacticalMap);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARuinsMapCharacter::MapFire);
    Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ARuinsMapCharacter::MapStopFire);
    Input->BindKey(EKeys::R, IE_Pressed, this, &ARuinsMapCharacter::MapReload);
    // 右键瞄准：本路径原本完全没绑右键（05 文档里写了这个操作、但实机做不到）。
    // 按下/松开都接上，按住期间保持瞄准姿态。
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARuinsMapCharacter::MapAimStart);
    Input->BindKey(EKeys::RightMouseButton, IE_Released, this, &ARuinsMapCharacter::MapAimStop);
    // main：药品/体力快捷键（3 绷带 / 4 医疗包 / 5 提神剂）
    Input->BindKey(EKeys::Three,IE_Pressed,this,&ARuinsMapCharacter::Bandage);
    Input->BindKey(EKeys::Four,IE_Pressed,this,&ARuinsMapCharacter::FirstAid);
    Input->BindKey(EKeys::Five,IE_Pressed,this,&ARuinsMapCharacter::Tonic);

    Input->BindKey(EKeys::One, IE_Pressed, this, &ARuinsMapCharacter::BuySpeed);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARuinsMapCharacter::BuyHealth);

    // 自证：把这条路径**实际**绑上的键打出来（读的是 InputComponent，不是写死一句声明）。
    // 输入绑定属于"运行时接线"：编译期、裸世界单测都看不出漏绑——
    // 05 文档 §1 写了"鼠标右键 瞄准"，但这条路径此前压根没绑右键，只有真按下去才发现没反应。
    FString Bound;
    for (const FInputKeyBinding& Binding : Input->KeyBindings)
    {
        Bound += Binding.Chord.Key.GetDisplayName().ToString() + TEXT(" ");
    }
    for (const FInputAxisKeyBinding& Binding : Input->AxisKeyBindings)
    {
        Bound += Binding.AxisKey.GetDisplayName().ToString() + TEXT(" ");
    }
    UE_LOG(LogTemp, Display, TEXT("[Input] RuinsMapCharacter 实际绑定: %s"), *Bound);
}

bool ARuinsMapCharacter::CanControl() const
{
    return !IsTacticalMapOpen() && CanExplore();
}

bool ARuinsMapCharacter::CanExplore() const
{
    if (!IsLocallyControlled() || Health <= 0.f) return false;
    // 联机遗迹：服务端尚未把对局状态复制为 Playing 前禁止移动与交互。
    if (GetNetMode() != NM_Standalone && GetWorld()->GetMapName().EndsWith(TEXT("L_遗迹总图")) &&
        !HasNetworkRaidStatus()) return false;
    if (HasNetworkRaidStatus()) return NetworkRaidOutcome == uint8(EExtractionResult::Playing);
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return !Mode || Mode->IsRunning() || Mode->Result == EExtractionResult::Waiting;
}

bool ARuinsMapCharacter::CanContinueItemUse() const
{
    if (!HasAuthority())
        return CanControl() && !bInventoryOpen && GetVelocity().SizeSquared() <= 100.f;
    return CanPerformAuthorityAction() && !bServerRaidInventoryOpen
        && (!Locomotion || !Locomotion->IsAttacking())
        && GetVelocity().SizeSquared() <= 100.f;
}

void ARuinsMapCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // 服务器与客户端都用 GAS 的负重倍率设置 CMC 的 MaxWalkSpeed；预测与权威模拟取同一速度。
    if (const URuinsAttributes* Stats = GetVitals())
    {
        const bool bSprint = IsSprinting() && Stats->GetStamina() > 0.f && !bInventoryOpen;
        GetCharacterMovement()->MaxWalkSpeed = (bSprint ? SprintSpeed : WalkSpeed) * Stats->GetMoveSpeedMultiplier();
    }
    if (Locomotion->IsAttacking() && (HasAuthority() ? !CanResolveAttack() : Health <= 0.f))
        Locomotion->StopAttack();
    if (NoticeRemaining > 0.f)
    {
        NoticeRemaining -= DeltaSeconds;
        if (NoticeRemaining <= 0.f) Notice.Empty();
    }
    if (UseAbility.IsValid() && !CanContinueItemUse())
        CancelItemUse();
    if (!CanExplore()) { if(StoragePanel) CloseStorage(); RemoveMapWidgets(); InteractionPrompt.Empty(); if(Interaction) Interaction->SetInteractionEnabled(false); return; }
    LastMapUnderground=IsOnUndergroundMap();
    if (!MinimapPanel) AttachMinimap();
    if (IsTacticalMapOpen()) return;
    if (APlayerController* PC = Cast<APlayerController>(GetController()); PC && IsLocallyControlled())
    {
        if (bInventoryOpen) SetSprinting(false);
        if (!bInventoryOpen && !PC->IsMoveInputIgnored())
        {
            FVector2D Axis(
                (PC->IsInputKeyDown(EKeys::D) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::A) ? 1.f : 0.f),
                (PC->IsInputKeyDown(EKeys::W) ? 1.f : 0.f) - (PC->IsInputKeyDown(EKeys::S) ? 1.f : 0.f));
            if (Axis.SizeSquared() > 1.f) Axis.Normalize();
            const FRotator Yaw(0.f, PC->GetControlRotation().Yaw, 0.f);
            AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
            AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
            const bool Sprint=PC->IsInputKeyDown(EKeys::LeftShift) && !Axis.IsNearlyZero() && GetVitals()->GetStamina()>0.f;
            SetSprinting(Sprint);
        }
    }
    if(StoragePanel && !SearchedChest.IsExplicitlyNull() && (!SearchedChest.IsValid() || !SearchedChest->CanSearch(this)))CloseStorage();
    // 交互目标与提示由交互组件在客户端检测；打开背包或不可操作时关闭提交入口。
    if (Interaction)
    {
        Interaction->SetInteractionEnabled(!bInventoryOpen && CanControl());
        RefreshInteraction();
    }
}

float ARuinsMapCharacter::GetStaminaFraction() const { return GetVitals()->GetStamina() / 100.f; }

void ARuinsMapCharacter::RefreshArmorEffects()
{
    auto* ASC = GetAbilitySystemComponent();
    for (auto It = EquippedEffects.CreateIterator(); It; ++It)
    {
        const int32 Slot = It.Key();
        if (!InventoryComponent->Slots.IsValidIndex(Slot) || InventoryComponent->Slots[Slot].Item.ItemID != It.Value().ItemID)
        {
            ASC->RemoveActiveGameplayEffect(It.Value().Handle);
            It.RemoveCurrent();
        }
    }
    for (int32 Slot = 0; Slot < InventoryComponent->Slots.Num(); ++Slot)
    {
        const auto& Item = InventoryComponent->Slots[Slot].Item;
        if (Item.IsEmpty() || EquippedEffects.Contains(Slot)) continue;
        const auto* Def = InventoryComponent->GetDefinition(Item.ItemID);
        if (!Def || Def->Type != EItemType::Equipment) continue;
        if (Def->DamageTakenScale == 1.f && Def->StaminaRegenBonus == 0.f) continue;
        const auto Handle = URuinsArmorEffect::Equip(*ASC, Def->DamageTakenScale, Def->StaminaRegenBonus);
        if (Handle.IsValid()) EquippedEffects.Add(Slot, {Item.ItemID, Handle});
    }
}

bool ARuinsMapCharacter::CanUseStack(int32 UID, FInventoryItem& Stack) const
{
    if (!CanPerformAuthorityAction() || bServerRaidInventoryOpen || !InventoryComponent->FindItem(UID, Stack)
        || Stack.Container != EContainerType::Grid || Stack.StackCount < 1) return false;
    const auto* Def = InventoryComponent->GetDefinition(Stack.ItemID);
    if (!Def || (Def->UseSeconds > 0.f && GetVelocity().SizeSquared() > 100.f)) return false;
    return (Def->HealAmount > 0.f && Health < MaxHealth) || (Def->StaminaAmount > 0.f && GetVitals()->GetStamina() < 100.f);
}

void ARuinsMapCharacter::Died()
{
    if (HasAuthority() && HasNetworkRaidStatus())
    {
        CloseRaidContainerAuthority();
        Locomotion->StopAttack();
        CancelItemUse();
        if (auto* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
            Mode->HandleDeath(GetController(), nullptr);
        return;
    }
    CloseStorage();
    Super::Died();
}

void ARuinsMapCharacter::ServerUseRaidItem_Implementation(int32 UID)
{
    if (HasNetworkRaidStatus() && !UseInventoryStack(UID))
        ClientRaidInteractionNotice(TEXT("当前无法使用该物品"));
}

bool ARuinsMapCharacter::UseInventoryStack(int32 UID)
{
    if (!HasAuthority() && HasNetworkRaidStatus())
    {
        if (!CanControl()) return false;
        ServerUseRaidItem(UID);
        return true;
    }
    auto* ASC = GetAbilitySystemComponent();
    const auto* Spec = ASC->FindAbilitySpecFromHandle(UseAbility);
    FInventoryItem Stack;
    if (!Spec || Spec->IsActive() || !CanUseStack(UID, Stack)) return false;
    if (bInventoryOpen) CloseStorage();    TGuardValue<int32> Request(RequestedStackUID, UID);
    return ASC->TryActivateAbility(UseAbility);
}

void ARuinsMapCharacter::UseFirstStack(FName ID)
{
    if (!CanControl() || bInventoryOpen) return;
    for (const auto& Item : InventoryComponent->GetGridItems())
    {
        if (Item.ItemID != ID) continue;
        if (!UseInventoryStack(Item.UID)) ShowNotice(TEXT("当前无法使用该物品"));
        return;
    }
    ShowNotice(TEXT("背包中没有该物品"));
}

void ARuinsMapCharacter::CancelItemUse()
{
    auto* ASC = GetAbilitySystemComponent();
    const auto* Spec = ASC->FindAbilitySpecFromHandle(UseAbility);
    if (Spec && Spec->IsActive())
    {
        ASC->CancelAbilityHandle(UseAbility);
        NotifyRaidInteraction(TEXT("使用已中断"));
    }
}

void ARuinsMapCharacter::Bandage(){ UseFirstStack("FieldWrap"); }
void ARuinsMapCharacter::FirstAid(){ UseFirstStack("FieldKit"); }
void ARuinsMapCharacter::Tonic(){ UseFirstStack("FocusTonic"); }
FName ARuinsMapCharacter::EquippedAttackItem() const
{
    for (const auto& Slot : InventoryComponent->Slots)
    {
        const FName ID = Slot.Item.ItemID;
        if (ID == "ScoutBow" || ID == "SurveyBlade" || ID == "LanternCaster" || ID == "SunMaul") return ID;
    }
    return NAME_None;
}

void ARuinsMapCharacter::ServerRequestAttack_Implementation()
{
    StartAuthorityAttack();
}

void ARuinsMapCharacter::ClientHitFeedback_Implementation(float Applied)
{
    LastHitDamage = Applied;
    HitFeedbackUntil = GetWorld()->GetTimeSeconds() + HitFeedbackDuration;
}

float ARuinsMapCharacter::GetHitFeedback(float& OutDamage) const
{
    OutDamage = LastHitDamage;
    return FMath::Clamp((HitFeedbackUntil - GetWorld()->GetTimeSeconds()) / HitFeedbackDuration, 0.f, 1.f);
}

void ARuinsMapCharacter::UnPossessed()
{
    if (HasAuthority()) CloseRaidContainerAuthority();
    CloseStorageLocal(false);
    CancelItemUse();
    Locomotion->StopAttack();
    RemoveMapWidgets();
    Super::UnPossessed();
}

void ARuinsMapCharacter::ShowNotice(const FString& Text) { Notice = Text; NoticeRemaining = 3.5f; }
void ARuinsMapCharacter::GrantKey(FName KeyId)
{
    if (!KeyId.IsNone()) { Keys.Add(KeyId); ShowNotice(TEXT("已获得钥匙 · ") + KeyId.ToString()); }
}

bool ARuinsMapCharacter::HasKey(FName KeyId) const
{
    if (KeyId.IsNone()) return false;
    return Keys.Contains(KeyId) || InventoryComponent->GetGridItems().ContainsByPredicate(
        [KeyId](const FInventoryItem& Item)
        {
            return Item.ItemID == KeyId && Item.StackCount > 0;
        });
}

void ARuinsMapCharacter::RefreshInteraction()
{
    InteractionPrompt = Interaction ? Interaction->GetPrompt() : FString();
    if (auto* Quests = GetGameInstance() ? GetGameInstance()->GetSubsystem<URuinsQuests>() : nullptr;
        Quests && Quests->NearSite(GetActorLocation()))
        InteractionPrompt = TEXT("E  调查遗迹");
}

void ARuinsMapCharacter::BuySpeed()
{
    if(!CanControl() || bInventoryOpen)return;
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        ShowNotice(Mode->BuyUpgrade(true) ? TEXT("移动速度已提升") : TEXT("撤离门开放后可在门边消耗 50 金币升级，每项每局限一次"));
}

void ARuinsMapCharacter::BuyHealth()
{
    if(!CanControl() || bInventoryOpen)return;
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        ShowNotice(Mode->BuyUpgrade(false) ? TEXT("生命上限已提升") : TEXT("撤离门开放后可在门边消耗 50 金币升级，每项每局限一次"));
}

