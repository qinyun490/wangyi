#include "Characters/RuinsMapCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Quests/RuinsQuests.h"
#include "Engine/GameInstance.h"
#include "Gameplay/RuinsMapDoor.h"
#include "Gameplay/RaidLoot.h"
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
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "UObject/ConstructorHelpers.h"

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
    WeaponClass=Sidearm.Class;

    GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
    GetCharacterMovement()->MaxStepHeight = 45.f;
    GetCharacterMovement()->JumpZVelocity = 480.f;
    CameraBoom->TargetArmLength = 300.f;
    CameraBoom->SocketOffset = FVector(0.f, 45.f, 55.f);

    ExplorerBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExplorerBody"));
    ExplorerBody->SetupAttachment(GetRootComponent());
    ExplorerBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ExplorerBody->SetRelativeLocation(FVector(0.f, 0.f, -15.f));
    ExplorerBody->SetRelativeScale3D(FVector(.4f, .4f, 1.2f));
    ExplorerHead = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExplorerHead"));
    ExplorerHead->SetupAttachment(GetRootComponent());
    ExplorerHead->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ExplorerHead->SetRelativeLocation(FVector(0.f, 0.f, 64.f));
    ExplorerHead->SetRelativeScale3D(FVector(.3f));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> HeadMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (BodyMesh.Succeeded()) ExplorerBody->SetStaticMesh(BodyMesh.Object);
    if (HeadMesh.Succeeded()) ExplorerHead->SetStaticMesh(HeadMesh.Object);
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
    if(!PendingMedical.IsNone()){
        if(!CanControl() || bInventoryOpen || GetVelocity().SizeSquared()>100)PendingMedical=NAME_None;
        else if(GetWorld()->GetTimeSeconds()>=HealAt){
            if(Health<MaxHealth && InventoryComponent->ConsumeOne(PendingMedical)){
                Health=FMath::Min(MaxHealth,Health+(PendingMedical=="FieldKit"?55.f:20.f));RefreshHUD();
            }
            PendingMedical=NAME_None;
        }
    }
    if (!CanControl()) { if(StoragePanel) CloseStorage(); InteractionPrompt.Empty(); return; }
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
            const bool Sprint=PC->IsInputKeyDown(EKeys::LeftShift) && !Axis.IsNearlyZero() && Stamina>0.f;
            bool Heavy=false;for(const auto& Slot:InventoryComponent->Slots)Heavy|=Slot.Item.ItemID=="WardenPlate";
            Stamina=FMath::Clamp(Stamina+DeltaSeconds*(Sprint?-14.f:(PC->IsInputKeyDown(EKeys::LeftShift)?0.f:(Heavy?6.f:10.f))),0.f,100.f);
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
// UE 的 MouseY 轴已经是"鼠标上滑为正"：引擎 SceneViewport 里 MouseDelta.Y -= CursorDelta.Y
// 把屏幕坐标（Y 向下为正）取反过一次，所以这里必须直接透传，再取反就变成"上滑却往下看"。
void ARuinsMapCharacter::MousePitch(float Value) { if (CanControl() && !bInventoryOpen) AddControllerPitchInput(Value * MouseSensitivity); }
void ARuinsMapCharacter::MapJump() { if (CanControl() && !bInventoryOpen) Jump(); }
void ARuinsMapCharacter::MapStopJump() { StopJumping(); }
float ARuinsMapCharacter::TakeDamage(float Damage,const FDamageEvent& Event,AController* InstigatorController,AActor* Causer)
{
    if(InventoryComponent)
        for(const auto& S:InventoryComponent->Slots)
            if(!S.Item.IsEmpty())
                if(const auto* D=InventoryComponent->GetDefinition(S.Item.ItemID)) Damage*=D->DamageTakenScale;
    return Super::TakeDamage(Damage,Event,InstigatorController,Causer);
}
void ARuinsMapCharacter::Bandage(){BeginMedicine("FieldWrap",2.f);}
void ARuinsMapCharacter::FirstAid(){BeginMedicine("FieldKit",4.f);}
void ARuinsMapCharacter::BeginMedicine(FName ID,float Seconds){
    if(!CanControl() || bInventoryOpen || Health>=MaxHealth)return;
    if(!InventoryComponent->GetGridItems().ContainsByPredicate([ID](const auto& I){return I.ItemID==ID;})){ShowNotice(TEXT("背包中没有该药品"));return;}
    PendingMedical=ID;HealAt=GetWorld()->GetTimeSeconds()+Seconds;ShowNotice(TEXT("正在治疗，移动会中断"));
}
void ARuinsMapCharacter::Tonic(){
    if(CanControl() && !bInventoryOpen && Stamina<100 && InventoryComponent->ConsumeOne("FocusTonic")){
        Stamina=FMath::Min(100.f,Stamina+35.f);ShowNotice(TEXT("体力已恢复"));
    }
}
void ARuinsMapCharacter::MapFire()
{
    if(!CanControl() || bInventoryOpen)return;
    for(const auto& S:InventoryComponent->Slots)
    {
        const FName ID=S.Item.ItemID;
        PendingMedical=NAME_None;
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
// 按下：走 AimPressed → SetAiming(true)。手上不是远程武器时会被 CanAim 挡掉，右键就是没反应。
void ARuinsMapCharacter::MapAimStart() { if (CanControl()) AimPressed(); }
// 松开：无条件退出。这里若也查 CanControl，扣血到 0 或结算瞬间松手就会卡在瞄准姿态里。
void ARuinsMapCharacter::MapAimStop() { AimReleased(); }

void ARuinsMapCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    CloseStorage();
    if(IsValid(Blade))Blade->Destroy();
    Super::EndPlay(Reason);
}

void ARuinsMapCharacter::ShowNotice(const FString& Text) { Notice = Text; NoticeRemaining = 3.5f; }
void ARuinsMapCharacter::GrantKey(FName KeyId)
{
    if (!KeyId.IsNone()) { Keys.Add(KeyId); ShowNotice(TEXT("Key acquired: ") + KeyId.ToString()); }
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
            Prompt = Door->bLocked ? (HasKey(Door->KeyId) ? TEXT("E  Unlock and open") : TEXT("Locked - find key: ") + Door->KeyId.ToString())
                                  : (Door->bOpen ? TEXT("E  Close door") : TEXT("E  Open door"));
        }
        else if (const AExtractionChest* Chest = Cast<AExtractionChest>(Candidate))
        {

            Prompt = Chest->bLocked ? TEXT("Chest locked - open its linked chest") : TEXT("E  Search chest");
        }
        else if(auto* Ground=Cast<ARaidGroundLoot>(Candidate)){
            if(!Ground->Reachable(this))continue;
            Radius=GetDefault<URaidLootSettings>()->SearchRadius;TargetLocation=Ground->GetActorLocation();Prompt=TEXT("E  拾取");
        }
        else if (Candidate->IsA<AExtractionGold>()) Prompt = TEXT("E  Collect gold");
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
        else ShowNotice(Chest->bLocked ? TEXT("Find the linked chest first") : TEXT("Cannot collect: inventory full or loot unavailable"));
    }
    else if(auto* Ground=Cast<ARaidGroundLoot>(Target)) PickupGround(Ground);
    else if (AExtractionGold* Gold = Cast<AExtractionGold>(Target))
    {
        const int32 Amount = Gold->Amount;
        if (Gold->Collect(this)) ShowNotice(FString::Printf(TEXT("+%d gold"), Amount));
    }
    RefreshInteraction();
}

void ARuinsMapCharacter::BuySpeed()
{
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        ShowNotice(Mode->BuyUpgrade(true) ? TEXT("Speed upgraded") : TEXT("Requires 50 gold at the open extraction point; once per run"));
}
void ARuinsMapCharacter::BuyHealth()
{
    if (ASurvivalGameMode* Mode = GetWorld()->GetAuthGameMode<ASurvivalGameMode>())
        ShowNotice(Mode->BuyUpgrade(false) ? TEXT("Health upgraded") : TEXT("Requires 50 gold at the open extraction point; once per run"));
}
