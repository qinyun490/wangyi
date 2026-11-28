#include "Characters/RuinsMapCharacter.h"
#include "Characters/ExplorerLocomotion.h"
#include "Abilities/RuinsAttributes.h"
#include "Abilities/RuinsItemEffects.h"
#include "Abilities/RuinsUseItemAbility.h"
#include "Gameplay/RuinsRitual.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Gameplay/RuinsMapDoor.h"
#include "UI/RuinsStorageView.h"
#include "Gameplay/RaidLoot.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Weapons/Weapon_Base.h"
#include "Weapons/Weapon_Melee.h"
#include "Weapons/Weapon_DataAsset.h"
#include "Inventory/InventoryComponent.h"
#include "Gameplay/ExtractionActors.h"
#include "Game/SurvivalGameMode.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"

ARuinsMapCharacter::ARuinsMapCharacter()
{
    static ConstructorHelpers::FObjectFinder<UTexture2D> Surface(TEXT("/Game/界面/地图/T_地表测绘.T_地表测绘"));
    static ConstructorHelpers::FObjectFinder<UTexture2D> Dungeon(TEXT("/Game/界面/地图/T_地下测绘.T_地下测绘"));
    SurfaceChart=Surface.Object;
    DungeonChart=Dungeon.Object;
    static ConstructorHelpers::FClassFinder<AWeapon_Base> Sidearm(TEXT("/Game/角色/武器/BP_探险者配枪"));
    WeaponClass=Sidearm.Class;
    GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
    GetCharacterMovement()->MaxStepHeight = 45.f;
    GetCharacterMovement()->JumpZVelocity = 480.f;
    CameraBoom->TargetArmLength = 300.f;
    CameraBoom->SocketOffset = FVector(0.f, 45.f, 55.f);

    UExplorerLocomotion::ConfigureBody(*this, false);
    CreateDefaultSubobject<UExplorerLocomotion>(TEXT("ExplorerLocomotion"));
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
    Input->BindKey(EKeys::Three,IE_Pressed,this,&ARuinsMapCharacter::Bandage);
    Input->BindKey(EKeys::Four,IE_Pressed,this,&ARuinsMapCharacter::FirstAid);
    Input->BindKey(EKeys::Five,IE_Pressed,this,&ARuinsMapCharacter::Tonic);
    Input->BindKey(EKeys::One, IE_Pressed, this, &ARuinsMapCharacter::BuySpeed);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARuinsMapCharacter::BuyHealth);
}

bool ARuinsMapCharacter::CanControl() const
{
    return !IsTacticalMapOpen() && CanExplore();
}

bool ARuinsMapCharacter::CanExplore() const
{
    if (!IsLocallyControlled() || Health <= 0.f) return false;
    const ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>();
    return !Mode || Mode->IsRunning() || Mode->Result == EExtractionResult::Waiting;
}

void ARuinsMapCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (NoticeRemaining > 0.f)
    {
        NoticeRemaining -= DeltaSeconds;
        if (NoticeRemaining <= 0.f) Notice.Empty();
    }
    if (UseAbility.IsValid() && (!CanControl() || bInventoryOpen || GetVelocity().SizeSquared() > 100.f))
        CancelItemUse();
    if (!CanExplore()) { if(StoragePanel) CloseStorage(); RemoveMapWidgets(); InteractionPrompt.Empty(); return; }
    LastMapUnderground=IsOnUndergroundMap();
    if (!MinimapPanel) AttachMinimap();
    if (IsTacticalMapOpen()) return;
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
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
            const float Rate = Sprint ? -14.f : (PC->IsInputKeyDown(EKeys::LeftShift) ? 0.f : GetVitals()->GetStaminaRegen());
            const float Current = GetVitals()->GetStamina();
            if (HasAuthority() && ((Rate < 0.f && Current > 0.f) || (Rate > 0.f && Current < 100.f)))
                GetAbilitySystemComponent()->ApplyModToAttribute(URuinsAttributes::GetStaminaAttribute(), EGameplayModOp::Additive, Rate * DeltaSeconds);
            GetCharacterMovement()->MaxWalkSpeed=Sprint?SprintSpeed:WalkSpeed;
        }
    }
    if(StoragePanel && !SearchedChest.IsExplicitlyNull() && (!SearchedChest.IsValid() || !SearchedChest->CanSearch(this)))CloseStorage();
    InteractionRefresh -= DeltaSeconds;
    if (InteractionRefresh <= 0.f)
    {
        RefreshInteraction();
        InteractionRefresh = .12f;
    }
}

void ARuinsMapCharacter::MouseYaw(float Value) { if (CanControl() && !bInventoryOpen) AddControllerYawInput(Value * MouseSensitivity); }
void ARuinsMapCharacter::MousePitch(float Value) { if (CanControl() && !bInventoryOpen) AddControllerPitchInput(-Value * MouseSensitivity); }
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
    if (!HasAuthority() || !CanControl() || !InventoryComponent->FindItem(UID, Stack)
        || Stack.Container != EContainerType::Grid || Stack.StackCount < 1) return false;
    const auto* Def = InventoryComponent->GetDefinition(Stack.ItemID);
    if (!Def || (Def->UseSeconds > 0.f && GetVelocity().SizeSquared() > 100.f)) return false;
    return (Def->HealAmount > 0.f && Health < MaxHealth) || (Def->StaminaAmount > 0.f && GetVitals()->GetStamina() < 100.f);
}

bool ARuinsMapCharacter::UseInventoryStack(int32 UID)
{
    auto* ASC = GetAbilitySystemComponent();
    const auto* Spec = ASC->FindAbilitySpecFromHandle(UseAbility);
    FInventoryItem Stack;
    if (!Spec || Spec->IsActive() || !CanUseStack(UID, Stack)) return false;
    if (bInventoryOpen) CloseStorage();
    TGuardValue<int32> Request(RequestedStackUID, UID);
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
        ShowNotice(TEXT("使用已中断"));
    }
}

void ARuinsMapCharacter::Bandage(){ UseFirstStack("FieldWrap"); }
void ARuinsMapCharacter::FirstAid(){ UseFirstStack("FieldKit"); }
void ARuinsMapCharacter::Tonic(){ UseFirstStack("FocusTonic"); }
void ARuinsMapCharacter::MapFire()
{
    if(!CanControl() || bInventoryOpen)return;
    CancelItemUse();
    for(const auto& S:InventoryComponent->Slots)
    {
        const FName ID=S.Item.ItemID;
        if(ID=="ScoutBow" || ID=="LanternCaster"){
            float Now=GetWorld()->GetTimeSeconds();if(Now<ShotReady)return;
            if(!InventoryComponent->ConsumeOne(ID=="ScoutBow"?FName("StoneBolt"):FName("GlowRound"))){ShowNotice(TEXT("背包弹药不足"));return;}
            ShotReady=Now+(ID=="ScoutBow"?.85f:.55f);
            FVector Eye;FRotator Aim;GetActorEyesViewPoint(Eye,Aim);FHitResult Hit;
            if(GetWorld()->LineTraceSingleByChannel(Hit,Eye,Eye+GetControlRotation().Vector()*6500,ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(RuinsRanged),false,this)))
                UGameplayStatics::ApplyDamage(Hit.GetActor(),ID=="ScoutBow"?30.f:45.f,GetController(),this,nullptr);
            return;
        }
        if(ID!="SurveyBlade" && ID!="SunMaul")continue;
        if(!IsValid(Blade)){
            FActorSpawnParameters Params;Params.Owner=this;
            Blade=GetWorld()->SpawnActor<AWeapon_Melee>(AWeapon_Melee::StaticClass(),GetActorTransform(),Params);
            if(!Blade)return;
            Blade->WeaponData=NewObject<UWeapon_DataAsset>(Blade);
            Blade->WeaponData->MaxRange=185;Blade->WeaponData->RateOfFire=2;
        }
        Blade->WeaponData->Damage=ID=="SunMaul"?65.f:GetDefault<UWeapon_DataAsset>()->Damage;
        Blade->WeaponData->MeleeRadius=ID=="SunMaul"?85.f:40.f;
        Blade->WeaponData->RateOfFire=ID=="SunMaul"?.8f:2.f;
        FVector Eye;FRotator Aim;GetActorEyesViewPoint(Eye,Aim);
        Blade->Fire(Eye,GetControlRotation().Vector());return;
    }
    FirePressed();
}
void ARuinsMapCharacter::MapStopFire() { FireReleased(); }
void ARuinsMapCharacter::MapReload() { if (CanControl()) ReloadPressed(); }
void ARuinsMapCharacter::ToggleStorage()
{
    if(IsTacticalMapOpen())return;
    if(StoragePanel){CloseStorage();return;}
    auto* PC=Cast<APlayerController>(GetController());
    auto* View=GetWorld()->GetGameViewport();
    if(!CanControl() || !PC || !View) return;
    CancelItemUse();
    StorageController=PC;
    bInventoryOpen=true;
    TArray<AActor*> CarriedActors;
    GetAttachedActors(CarriedActors,true,true);
    CarriedActors.Add(this);
    for(AActor* Actor:CarriedActors){
        if(IsValid(Actor) && !PC->HiddenActors.Contains(Actor)){
            PC->HiddenActors.Add(Actor);
            HiddenForStorage.Add(Actor);
        }
    }
    if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::Collapsed);
    FireReleased();StopSprint();StopJumping();ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    PC->SetIgnoreMoveInput(true);PC->SetIgnoreLookInput(true);
    FStorageView Builder;
    StoragePanel=Builder.Make(GetGameInstance()->GetSubsystem<URuinsQuests>(),InventoryComponent,FSimpleDelegate::CreateUObject(this,&ARuinsMapCharacter::CloseStorage));
    View->AddViewportWidgetContent(StoragePanel.ToSharedRef(),80);
    FInputModeUIOnly Input;Input.SetWidgetToFocus(Builder.FocusTarget.Pin());PC->SetInputMode(Input);
    PC->bShowMouseCursor=true;OnInventoryOpened();
}
void ARuinsMapCharacter::CloseStorage()
{
    if(!StoragePanel)return;
    if(auto* View=GetWorld()->GetGameViewport())View->RemoveViewportWidgetContent(StoragePanel.ToSharedRef());
    SearchedChest.Reset();StoragePanel.Reset();bInventoryOpen=false;
    if(MinimapPanel)MinimapPanel->SetVisibility(EVisibility::HitTestInvisible);
    if(auto* PC=StorageController.Get())
    {
        for(const auto& Actor:HiddenForStorage)
            if(Actor.IsValid())PC->HiddenActors.Remove(Actor.Get());
        PC->SetIgnoreMoveInput(false);PC->SetIgnoreLookInput(false);
        PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;
    }
    HiddenForStorage.Reset();StorageController.Reset();OnInventoryClosed();
}
void ARuinsMapCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseStorage();
    RemoveMapWidgets();
    CancelItemUse();
    if(IsValid(Blade))Blade->Destroy();
    Super::EndPlay(Reason);
}

void ARuinsMapCharacter::UnPossessed()
{
    CloseStorage();
    RemoveMapWidgets();
    Super::UnPossessed();
}

void ARuinsMapCharacter::ShowNotice(const FString& Text) { Notice = Text; NoticeRemaining = 3.5f; }
void ARuinsMapCharacter::GrantKey(FName KeyId)
{
    if (!KeyId.IsNone()) { Keys.Add(KeyId); ShowNotice(TEXT("已获得钥匙 · ") + KeyId.ToString()); }
}
bool ARuinsMapCharacter::HasKey(FName KeyId) const { return !KeyId.IsNone() && Keys.Contains(KeyId); }

void ARuinsMapCharacter::RefreshInteraction()
{
    InteractionTarget.Reset();
    InteractionPrompt.Empty();
    if (bInventoryOpen) return;
    float BestScore = TNumericLimits<float>::Max();
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Candidate = *It;
        float Distance = GetDistanceTo(Candidate);
        float Radius = 200.f;
        FVector TargetLocation = Candidate->GetActorLocation() + FVector(0.f, 0.f, 35.f);
        FString Prompt;
        if (const ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Candidate))
        {
            Distance = Door->InteractionDistance(this);
            Radius = Door->InteractionRadius;
            TargetLocation = Door->GetInteractionLocation();
            Prompt = Door->bLocked ? (HasKey(Door->KeyId) ? TEXT("E  解锁并开门") : TEXT("已上锁 · 需要钥匙 ") + Door->KeyId.ToString())
                                  : (Door->bOpen ? TEXT("E  关门") : TEXT("E  开门"));
        }
        else if (const AExtractionChest* Chest = Cast<AExtractionChest>(Candidate))
        {

            Prompt = Chest->bLocked ? TEXT("已上锁 · 先搜索关联宝箱") : TEXT("E  搜索宝箱");
        }
        else if(auto* Ground=Cast<ARaidGroundLoot>(Candidate)){
            if(!Ground->Reachable(this))continue;
            Radius=GetDefault<URaidLootSettings>()->SearchRadius;TargetLocation=Ground->GetActorLocation();Prompt=TEXT("E  拾取");
        }
        else if (auto* Altar=Cast<ARuinsCoreAltar>(Candidate)){Radius=220;Prompt=Altar->Prompt();}
        else if (Candidate->IsA<AExtractionGold>()) Prompt = TEXT("E  拾取金币");
        else continue;
        if (Distance > Radius || Distance >= BestScore) continue;

        // Do not interact through a wall. The imported visible chest may be a separate actor.
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RuinsInteraction), false, this);
        if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0.f, 0.f, 35.f), TargetLocation, ECC_Visibility, Query))
        {
            const ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Candidate);
            const bool bDoorLeaf = Door && (Hit.GetActor() == Door->LeftLeaf || Hit.GetActor() == Door->RightLeaf);
            const bool bLootVisual = Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("RuinsLootVisual"))
                && FVector::Dist(Hit.ImpactPoint, TargetLocation) <= 100.f;
            if (Hit.GetActor() != Candidate && !bDoorLeaf && !bLootVisual) continue;
        }
        BestScore = Distance;
        InteractionTarget = Candidate;
        InteractionPrompt = Prompt;
    }
    if (GetGameInstance()->GetSubsystem<URuinsQuests>()->NearSite(GetActorLocation())) InteractionPrompt=TEXT("E  调查遗迹");
}

void ARuinsMapCharacter::MapInteract()
{
    if (!CanControl() || bInventoryOpen) return;
    RefreshInteraction();
    if (GetGameInstance()->GetSubsystem<URuinsQuests>()->Survey(GetActorLocation())) {ShowNotice(TEXT("调查已记录 · 请在本局安全撤离"));return;}
    AActor* Target = InteractionTarget.Get();
    if (ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Target)) Door->Interact(this);
    else if (AExtractionChest* Chest = Cast<AExtractionChest>(Target))
    {
        const bool First=!Chest->bOpened;
        if (Chest->Open(this))
        {

            if(First)ShowNotice(FString::Printf(TEXT("已搜索 · +%d 金币"),Chest->GoldReward));
            if (First && !Chest->ChainGroup.IsNone())
                for (TActorIterator<ARuinsMapDoor> It(GetWorld()); It; ++It)
                    if (It->KeyId == Chest->ChainGroup) { GrantKey(Chest->ChainGroup); break; }
        }
        else ShowNotice(Chest->bLocked ? TEXT("需要先搜索关联宝箱") : TEXT("无法搜刮 · 请检查背包空间和箱内余量"));
    }
    else if(auto* Ground=Cast<ARaidGroundLoot>(Target)) PickupGround(Ground);
    else if(auto* Altar=Cast<ARuinsCoreAltar>(Target)) Altar->Offer(this);
    else if (AExtractionGold* Gold = Cast<AExtractionGold>(Target))
    {
        const int32 Amount = Gold->Amount;
        if (Gold->Collect(this)) ShowNotice(FString::Printf(TEXT("+%d 金币"), Amount));
    }
    RefreshInteraction();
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

bool ARuinsMapCharacter::CanUseLoot(UInventoryComponent* Container)const
{
    if(!Container || !bInventoryOpen)return false;
    if(auto* Chest=SearchedChest.Get())return Chest->Loot==Container && Chest->CanSearch(this);
    auto* Ground=Cast<ARaidGroundLoot>(Container->GetOwner());
    return Ground && Ground->Items==Container && Ground->Reachable(this);
}
void ARuinsMapCharacter::PickupGround(ARaidGroundLoot* Ground)
{
    if(!Ground || !Ground->Reachable(this))return;
    auto Contents=Ground->Items->GetGridItems();
    if(Contents.IsEmpty())return;
    auto& Stack=Contents[0];
    int32 Count=InventoryComponent->ReceiveLoot(Stack.ItemID,Stack.StackCount);
    if(!Count){ShowNotice(TEXT("背包空间不足 · Tab 整理"));return;}
    Stack.StackCount-=Count;if(!Stack.StackCount)Contents.Reset();
    Ground->Items->LoadContents(Contents);Ground->Sync();
    ShowNotice(FString::Printf(TEXT("已拾取 ×%d"),Count));
}
bool ARuinsMapCharacter::DropAtFeet(UInventoryComponent* From,int32 UID)
{
    auto* Q=GetGameInstance()->GetSubsystem<URuinsQuests>();
    FInventoryItem I;
    if(!bInventoryOpen || (From!=InventoryComponent && From!=Q->Safe) || !From->FindItem(UID,I))return false;
    FHitResult Floor;
    if(!GetWorld()->LineTraceSingleByChannel(Floor,GetActorLocation(),GetActorLocation()-FVector(0,0,230),ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(DropFloor),false,this)))return false;
    FTransform T(Floor.ImpactPoint+FVector(0,0,14));
    auto* Ground=GetWorld()->SpawnActorDeferred<ARaidGroundLoot>(ARaidGroundLoot::StaticClass(),T);
    if(!Ground)return false;
    Ground->PointID=FGuid::NewGuid().ToString();
    Ground->Items->ItemTable=InventoryComponent->ItemTable;
    Ground->Items->GridWidth=Ground->Items->GridHeight=FMath::Max(InventoryComponent->GridWidth,InventoryComponent->GridHeight);
    Ground->AppearanceChance=0;
    auto& Record=GetWorld()->GetSubsystem<URaidLootState>()->Records.FindOrAdd(Ground->PointID);
    I.GridX=I.GridY=0;I.Container=EContainerType::Grid;I.SlotIndex=INDEX_NONE;
    Record.Items={I};Record.Searched=true;
    Ground->FinishSpawning(T);
    const auto Before=From->Contents();From->DropItem(UID);
    if(From==Q->Safe && !Q->SaveStorage()){
        From->LoadContents(Before);Ground->Items->LoadContents({});Ground->Sync();return false;
    }
    for(TActorIterator<ARuinsCoreAltar> It(GetWorld());It;++It)
        if(It->OfferDropped(this,Ground))break;
    return true;
}

