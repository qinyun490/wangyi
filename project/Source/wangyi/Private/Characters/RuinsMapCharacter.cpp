#include "Characters/RuinsMapCharacter.h"
#include "Gameplay/RuinsMapDoor.h"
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

ARuinsMapCharacter::ARuinsMapCharacter()
{
    // 本角色自包含原生按键（SetupPlayerInputComponent 里直接 BindKey/BindAxisKey），
    // 必须关掉 Enhanced Input 那一路，否则同一个动作会被两套输入各触发一次：
    // 鼠标灵敏度翻倍、Tab 开了立刻又关、开火与交互重复执行。
    bUseEnhancedInput = false;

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
    Input->BindKey(EKeys::Tab, IE_Pressed, this, &ARuinsMapCharacter::MapInventory);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ARuinsMapCharacter::MapFire);
    Input->BindKey(EKeys::LeftMouseButton, IE_Released, this, &ARuinsMapCharacter::MapStopFire);
    Input->BindKey(EKeys::R, IE_Pressed, this, &ARuinsMapCharacter::MapReload);
    // 右键瞄准：本路径原本完全没绑右键（05 文档里写了这个操作、但实机做不到）。
    // 按下/松开都接上，按住期间保持瞄准姿态。
    Input->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &ARuinsMapCharacter::MapAimStart);
    Input->BindKey(EKeys::RightMouseButton, IE_Released, this, &ARuinsMapCharacter::MapAimStop);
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
    if (!CanControl()) { InteractionPrompt.Empty(); return; }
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
            GetCharacterMovement()->MaxWalkSpeed = PC->IsInputKeyDown(EKeys::LeftShift) ? SprintSpeed : WalkSpeed;
        }
    }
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
void ARuinsMapCharacter::MapFire() { if (CanControl()) FirePressed(); }
void ARuinsMapCharacter::MapStopFire() { FireReleased(); }
void ARuinsMapCharacter::MapReload() { if (CanControl()) ReloadPressed(); }
// 按下：走 AimPressed → SetAiming(true)。手上不是远程武器时会被 CanAim 挡掉，右键就是没反应。
void ARuinsMapCharacter::MapAimStart() { if (CanControl()) AimPressed(); }
// 松开：无条件退出。这里若也查 CanControl，扣血到 0 或结算瞬间松手就会卡在瞄准姿态里。
void ARuinsMapCharacter::MapAimStop() { AimReleased(); }
void ARuinsMapCharacter::MapInventory()
{
    if (!CanControl()) return;
    ToggleInventoryPressed();
    // The native inventory is a keyboard-controlled HUD, so Tab must always remain captured.
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        PC->SetInputMode(FInputModeGameOnly());
        PC->bShowMouseCursor = false;
    }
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
            if (Chest->bOpened) continue;
            Prompt = Chest->bLocked ? TEXT("Chest locked - open its linked chest") : TEXT("E  Search chest");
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
}

void ARuinsMapCharacter::MapInteract()
{
    if (!CanControl() || bInventoryOpen) return;
    RefreshInteraction();
    AActor* Target = InteractionTarget.Get();
    if (ARuinsMapDoor* Door = Cast<ARuinsMapDoor>(Target)) Door->Interact(this);
    else if (AExtractionChest* Chest = Cast<AExtractionChest>(Target))
    {
        if (Chest->Open(this))
        {
            ShowNotice(FString::Printf(TEXT("Chest searched: +%d gold"), Chest->GoldReward));
            if (!Chest->ChainGroup.IsNone())
                for (TActorIterator<ARuinsMapDoor> It(GetWorld()); It; ++It)
                    if (It->KeyId == Chest->ChainGroup) { GrantKey(Chest->ChainGroup); break; }
        }
        else ShowNotice(Chest->bLocked ? TEXT("Find the linked chest first") : TEXT("Cannot collect: inventory full or loot unavailable"));
    }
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
