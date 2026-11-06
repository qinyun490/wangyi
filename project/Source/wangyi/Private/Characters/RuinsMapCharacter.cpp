#include "Characters/RuinsMapCharacter.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Game/SurvivalGameMode.h"
#include "UObject/ConstructorHelpers.h"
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

    // 主角骨骼模型：路径写死、一定会用到 → 引用期加载（通用规范 §6.4）。
    // 这样不用建任何蓝图，Play 一下就是模型；资产不在时只打警告并留空，
    // BeginPlay 里的切换逻辑会自动退回占位几何体，不会崩。
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> CharlotteMesh(TEXT("/Game/Characters/Charlotte/Charlotte.Charlotte"));
    if (CharlotteMesh.Succeeded() && GetMesh())
    {
        GetMesh()->SetSkeletalMeshAsset(CharlotteMesh.Object);

        // MMD 转出的 FBX 轴心与朝向和 UE 官方人形不一样。
        // 需求方实测：以中心 Z 轴为轴逆时针转 90 度才对。
        // UE 里正 Yaw 是"从上往下看顺时针"，所以逆时针 90 度 = Yaw = -90。
        GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
    }}

void ARuinsMapCharacter::MJMeshTune()
{
	// 转发给 GameMode：对位逻辑只写一份，Pawn 只做入口。
	if (UWorld* World = GetWorld())
	{
		if (ASurvivalGameMode* Mode = World->GetAuthGameMode<ASurvivalGameMode>())
		{
			Mode->MJMeshTune();
		}
	}
}

void ARuinsMapCharacter::BeginPlay()
{
    Super::BeginPlay();

    // 有骨骼网格就用它，没有就保持占位几何体 —— 保证"没有美术资产时也能跑"。
    // 模型在蓝图里指：Details → Mesh → Skeletal Mesh。
    // 注意 MMD 转出来的 FBX 通常要在这里调 Mesh 的相对位置/旋转（UE 默认网格在 -90 度朝向、
    // Z 轴 -90 处，那是给官方人形的，MMD 的轴心不一样）。
    if (USkeletalMeshComponent* MeshComp = GetMesh())
    {
        if (USkeletalMesh* Skel = MeshComp->GetSkeletalMeshAsset())
        {
            // 自动对位：用骨骼网格自己的包围盒算出"脚底在本地空间的位置"，
            // 再把网格挪到让脚底正好落在胶囊底部。不管模型轴心在哪都对得上，
            // 不用手工试 Z 偏移。
            const FBoxSphereBounds Bounds = Skel->GetBounds();
            const float MeshBottom = Bounds.Origin.Z - Bounds.BoxExtent.Z;
            const float CapsuleHalf = GetCapsuleComponent() ? GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;

            FVector Loc = MeshComp->GetRelativeLocation();
            Loc.Z = -CapsuleHalf - MeshBottom;
            MeshComp->SetRelativeLocation(Loc);

            UE_LOG(LogTemp, Display, TEXT("[MJCharacter] 模型自动对位：包围盒底 %.1f，胶囊半高 %.1f → 网格 Z=%.1f"),
                MeshBottom, CapsuleHalf, Loc.Z);

            MeshComp->SetVisibility(true, true);
            if (ExplorerBody) ExplorerBody->SetVisibility(false, true);
            if (ExplorerHead) ExplorerHead->SetVisibility(false, true);
        }
    }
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
    Input->BindKey(EKeys::One, IE_Pressed, this, &ARuinsMapCharacter::BuySpeed);
    Input->BindKey(EKeys::Two, IE_Pressed, this, &ARuinsMapCharacter::BuyHealth);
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
