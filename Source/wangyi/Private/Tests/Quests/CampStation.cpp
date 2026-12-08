#include "Quests/CampStation.h"
#include "Quests/CampResident.h"
#include "Quests/CampNetworkComponent.h"
#include "Quests/CampNetworkTypes.h"
#include "Gameplay/InteractionComponent.h"
#include "Game/QuestHubMode.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

void ACampStation::BeginPlay()
{
    Super::BeginPlay();
    // 设施模型本体如果没有可见性碰撞，就在原模型上启用查询碰撞，不调整位置/尺寸。
    if (auto* Mesh = GetStaticMeshComponent();
        Mesh && Mesh->GetStaticMesh() && Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision)
    {
        Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Mesh->SetCollisionObjectType(ECC_WorldDynamic);
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    }
}

FString ACampStation::DisplayName() const
{
    switch (StationType)
    {
    case ECampStationType::Craft: return TEXT("合成台");
    case ECampStationType::Shop: return TEXT("商店");
    case ECampStationType::Storage: return TEXT("仓库");
    case ECampStationType::Departure: return TEXT("遗迹入口");
    default: return TEXT("委托板");
    }
}

bool ACampStation::CanInteract_Implementation(AActor* Interactor)
{
    // 资格细项（账号、距离、设施类型）由服务器网关复验；这里只做对象类型门槛。
    return Cast<ACampResident>(Interactor) != nullptr;
}

FString ACampStation::GetInteractionText_Implementation(AActor* Interactor)
{
    const auto* Resident = Cast<ACampResident>(Interactor);
    if (StationType == ECampStationType::Departure)
        return FString::Printf(TEXT("E  %s"),
            Resident && Resident->IsMatchingRaid() ? TEXT("取消匹配") : TEXT("匹配进入遗迹"));
    return FString::Printf(TEXT("E  打开%s"), *DisplayName());
}

float ACampStation::GetInteractionRadius_Implementation()
{
    // 大厅里设施模型较小，240 cm 对应原来的视线交互距离。
    return 260.f;
}

FVector ACampStation::GetInteractionLocation_Implementation()
{
    return GetActorLocation() + FVector(0.f, 0.f, 35.f);
}

void ACampStation::Interact_Implementation(AActor* Interactor)
{
    auto* Resident = Cast<ACampResident>(Interactor);
    auto* Hub = GetWorld() ? GetWorld()->GetAuthGameMode<AQuestHubMode>() : nullptr;
    if (!HasAuthority() || !Resident) return;

    if (!Hub || !Hub->HostsNetworkCamp())
    {
        // 单机与监听服主机：权威数据就在本进程，直接打开本地界面。
        if (Resident->IsLocallyControlled()) Resident->OpenLocalStation(StationType);
        else Resident->ShowCampNotice(TEXT("营地联机设施需要专用服务器"));
        return;
    }

    // 联机：设施只调用业务管理者，由它校验授权并读取权威快照；
    // 结果作为本次交互 RPC 的响应定向发回（一次往返完成授权 + 初始数据）。
    FCampCommandResponse Response;
    Hub->OpenCampFacility(Resident, this, Response);
    if (auto* Network = Resident->GetCampNetwork())
        Network->SendServerResponse(Resident->GetInteraction()->GetActiveRequestId(), Response);
}
