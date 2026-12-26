// 系统：关卡解密 / 职责：密码箱实现——加载已有祭坛匣模型、生成内部奖励容器、按谜题状态给出交互与提示，解锁后复用 AExtractionChest::OpenWithReward / 信号：无 / 方法：见头文件 / 依赖：ARuinsCryptexChest, URuinsPuzzleSubsystem, AExtractionChest, UStaticMeshComponent
// 挂载场景：由 URuinsPuzzleSubsystem 在 raid 初始化时生成到地图中心

#include "Gameplay/RuinsPuzzleActors.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Gameplay/ExtractionActors.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

ARuinsCryptexChest::ARuinsCryptexChest()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CryptexBody"));
    BodyMesh->SetupAttachment(RootComponent);
    // 交互走 UInteractionComponent 的交互点求交；模型不参与碰撞，避免挡住内部奖励容器的视线检查。
    BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BodyMesh->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyAsset(TEXT("/Game/地图/遗迹/场景模型/搜刮容器/SM_地下祭坛匣_主体.SM_地下祭坛匣_主体"));
    if (BodyAsset.Succeeded())
    {
        BodyMesh->SetStaticMesh(BodyAsset.Object);
    }
    else
    {
        // 资产缺失兜底：引擎方块，交互与状态逻辑不受影响。
        static ConstructorHelpers::FObjectFinder<UStaticMesh> Fallback(TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (Fallback.Succeeded())
        {
            BodyMesh->SetStaticMesh(Fallback.Object);
            BodyMesh->SetRelativeScale3D(FVector(0.9f, 0.7f, 0.6f));
        }
    }
    LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CryptexLid"));
    LidMesh->SetupAttachment(RootComponent);
    LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    LidMesh->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> LidAsset(TEXT("/Game/地图/遗迹/场景模型/搜刮容器/SM_地下祭坛匣_活动件.SM_地下祭坛匣_活动件"));
    if (LidAsset.Succeeded()) LidMesh->SetStaticMesh(LidAsset.Object);
}

const TArray<FRuinsRewardStack>& ARuinsCryptexChest::GetRewardStacks()
{
    // 大件在前、按清单顺序装入 6x7=42 格：共占 37 格，余 5 格。
    // 物品 ID 均来自 /Game/物品/DT_物品总表，测试 Wangyi.Puzzle.Rewards 校验存在性/尺寸/可装入。
    static const TArray<FRuinsRewardStack> Stacks = {
        {TEXT("SunMaul"), 1},       // 史诗主武器 3x3
        {TEXT("H01RoyalCore"), 1},  // 隐藏首领核心 3x3
        {TEXT("WardenPlate"), 1},   // 史诗护甲 2x2
        {TEXT("CrownVisor"), 1},    // 史诗头盔 2x2
        {TEXT("AltarCrystal"), 1},  // 史诗遗物 2x2（撤离价值 55）
        {TEXT("FieldKit"), 2},      // 精良急救包 2x2（一摞 2 个）
        {TEXT("FocusTonic"), 3},    // 精良醒神剂 1x1（一摞 3 个）
        {TEXT("CrownDust"), 5},     // 稀有材料 1x1（一摞 5 个）
        {TEXT("MistPearl"), 3},     // 史诗遗物 1x1（一摞 3 个）
    };
    return Stacks;
}

URuinsPuzzleSubsystem* ARuinsCryptexChest::GetPuzzle() const
{
    return GetWorld() ? GetWorld()->GetSubsystem<URuinsPuzzleSubsystem>() : nullptr;
}

void ARuinsCryptexChest::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) EnsureVault();
}

void ARuinsCryptexChest::EnsureVault()
{
    if (IsValid(Vault) || !GetWorld() || !HasAuthority()) return;
    const FTransform Transform = GetActorTransform();
    // 延迟生成：在 BeginPlay 之前关掉地面掉落点与物品池，把奖励完全交给 OpenWithReward。
    AExtractionChest* NewVault = GetWorld()->SpawnActorDeferred<AExtractionChest>(
        AExtractionChest::StaticClass(), Transform, this, nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!NewVault)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Puzzle] 密码箱内部奖励容器生成失败"));
        return;
    }
    NewVault->bPlaceGroundPoint = false;
    NewVault->PointID = FString::Printf(TEXT("RuinsPuzzleVault_%s"), *GetName());
    // 内部容器只做奖励数据/搜刮流程的载体：不给模型（避免与密码箱外观重叠），也不让它去
    // BeginPlay 里按池找模型/接管附近场景模型——BodyMesh 预先是空的时候会扫周边 160cm 的
    // RuinsLootVisual 并把 Owner 改成自己；这里先放一个隐藏的无碰撞方块堵住那条分支。
    NewVault->LootPool = TEXT("PuzzleVault"); // 未登记的池名 → Find 返回空，不套用任何既有容器外观/搜索
    if (NewVault->BodyMesh)
    {
        if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
            NewVault->BodyMesh->SetStaticMesh(Cube);
        NewVault->BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        NewVault->BodyMesh->SetVisibility(false);
    }
    NewVault->bLocked = true;             // 密码正确前即使有其它入口也搜刮不到
    NewVault->Tags.Add(TEXT("RuinsPuzzleVault"));
    NewVault->FinishSpawning(Transform);
    Vault = NewVault;
}

bool ARuinsCryptexChest::OpenVault(ARuinsMapCharacter* Player)
{
    if (!HasAuthority() || !IsValid(Player)) return false;
    URuinsPuzzleSubsystem* Puzzle = GetPuzzle();
    if (!Puzzle || !Puzzle->IsOpened()) return false;
    EnsureVault();
    if (!IsValid(Vault)) return false;
    Vault->bLocked = false;
    if (!Vault->OpenWithReward(Player, GetRewardStacks(), RewardWidth, RewardHeight))
    {
        Player->NotifyRaidInteraction(TEXT("密码箱暂时无法打开"));
        return false;
    }
    return true;
}

bool ARuinsCryptexChest::CanInteract_Implementation(AActor* Interactor)
{
    ARuinsMapCharacter* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (!Player || !Player->HasAuthority() || Player->Health <= 0.f || IsActorBeingDestroyed()) return false;
    return FVector::DistSquared(GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(InteractRange);
}

FString ARuinsCryptexChest::GetInteractionText_Implementation(AActor* Interactor)
{
    const URuinsPuzzleSubsystem* Puzzle = GetPuzzle();
    if (Puzzle && Puzzle->IsLocked()) return TEXT("E  密码箱已锁死");
    if (Puzzle && Puzzle->IsOpened()) return TEXT("E  打开密码箱");
    return TEXT("E  输入密码");
}

void ARuinsCryptexChest::Interact_Implementation(AActor* Interactor)
{
    ARuinsMapCharacter* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (!HasAuthority() || !IsValid(Player) || Player->Health <= 0.f) return;
    URuinsPuzzleSubsystem* Puzzle = GetPuzzle();
    if (!Puzzle) return;
    if (Puzzle->IsLocked())
    {
        Player->NotifyRaidInteraction(TEXT("密码箱已永久锁死，无法再输入或搜刮"));
        return;
    }
    if (Puzzle->IsOpened())
    {
        OpenVault(Player);
        return;
    }
    if (!Player->OpenPasswordPanel(this))
        Player->NotifyRaidInteraction(TEXT("当前无法打开密码输入面板"));
}

float ARuinsCryptexChest::GetInteractionRadius_Implementation()
{
    return 200.f;
}

FVector ARuinsCryptexChest::GetInteractionLocation_Implementation()
{
    // 交互点抬到箱体中部：相机准星对准箱体即可命中，不依赖模型碰撞。
    return GetActorLocation() + FVector(0.f, 0.f, 55.f);
}
