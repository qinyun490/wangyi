// 系统：关卡解密 / 职责：密码纸条 Actor——已有小物件模型（缺失用方块兜底）、无碰撞不挡容器/视线、拾取后由子系统记录线索并消失 / 信号：无 / 方法：见头文件 / 依赖：ARuinsPasswordNote, URuinsPuzzleSubsystem, UStaticMeshComponent, ARuinsMapCharacter
// 挂载场景：由 URuinsPuzzleSubsystem 在容器旁、怪物死亡点或中央密码箱旁补位生成

#include "Gameplay/RuinsPuzzleActors.h"
#include "Gameplay/RuinsPuzzleSubsystem.h"
#include "Characters/RuinsMapCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

ARuinsPasswordNote::ARuinsPasswordNote()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NoteMesh"));
    RootComponent = Mesh;
    // 不参与碰撞：不挡 AExtractionChest::CanSearch 的视线射线，也不挡子弹/行走；交互由候选交互点球检测。
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> NoteAsset(TEXT("/Game/RuinsItemKit/Meshes/SM_StarRubbing.SM_StarRubbing"));
    if (NoteAsset.Succeeded())
    {
        Mesh->SetStaticMesh(NoteAsset.Object);
        Mesh->SetRelativeScale3D(FVector(0.8f));
    }
    else
    {
        static ConstructorHelpers::FObjectFinder<UStaticMesh> Fallback(TEXT("/Engine/BasicShapes/Cube.Cube"));
        if (Fallback.Succeeded())
        {
            Mesh->SetStaticMesh(Fallback.Object);
            Mesh->SetRelativeScale3D(FVector(0.22f, 0.30f, 0.015f));
        }
    }
}

bool ARuinsPasswordNote::CanInteract_Implementation(AActor* Interactor)
{
    const ACombatCharacter* Player = Cast<ACombatCharacter>(Interactor);
    if (!Player || !Interactor->HasAuthority() || Player->Health <= 0.f || IsActorBeingDestroyed()) return false;
    return FVector::DistSquared(GetActorLocation(), Player->GetActorLocation()) <= FMath::Square(InteractRange);
}

FString ARuinsPasswordNote::GetInteractionText_Implementation(AActor* Interactor)
{
    const URuinsPuzzleSubsystem* Puzzle = URuinsPuzzleSubsystem::Get(this);
    const int32 Slot = Puzzle ? Puzzle->GetNoteSlot(NoteIndex) : -1;
    return Slot >= 0
        ? FString::Printf(TEXT("E  拾取密码纸条（第 %d 位）"), Slot + 1)
        : FString(TEXT("E  拾取密码纸条"));
}

void ARuinsPasswordNote::Interact_Implementation(AActor* Interactor)
{
    ARuinsMapCharacter* Player = Cast<ARuinsMapCharacter>(Interactor);
    if (!HasAuthority() || !IsValid(Player)) return;
    URuinsPuzzleSubsystem* Puzzle = URuinsPuzzleSubsystem::Get(this);
    if (!Puzzle || !Puzzle->CollectNote(this, Player)) return;
    // 线索已经记入子系统；Actor 只负责消失，避免同一张被重复拾取。
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
    Destroy();
}

float ARuinsPasswordNote::GetInteractionRadius_Implementation()
{
    return InteractRange;
}

FVector ARuinsPasswordNote::GetInteractionLocation_Implementation()
{
    return GetActorLocation() + FVector(0.f, 0.f, 12.f);
}
