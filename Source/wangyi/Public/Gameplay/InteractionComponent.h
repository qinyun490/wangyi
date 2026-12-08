#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InteractionComponent.generated.h"

/** 本地交互目标检测方式。营地使用视线射线，遗迹地图使用邻近扫描。 */
UENUM(BlueprintType, meta=(DisplayName="交互检测方式"))
enum class EInteractionDetection : uint8
{
    ViewTrace UMETA(DisplayName="视线射线"),
    Proximity UMETA(DisplayName="邻近扫描")
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnInteractionRequested, int32 /*RequestId*/, AActor* /*Target*/);
DECLARE_DELEGATE_RetVal(int32, FInteractionRequestIdAllocator);

/**
 * 玩家交互组件。
 *
 * 客户端：按刷新间隔检测当前可交互目标并生成提示；按下交互键时只提交候选目标，
 *         不修改任何游戏状态。
 * 服务器：收到 ServerInteract 后按自己保存的角色位置重新检查距离、视线、目标资格，
 *         再通过 IInteractable::Execute_Interact 执行权威业务。
 *
 * 组件挂载在客户端拥有的 Character 上，Server RPC 走玩家自己的连接；
 * 不会通过修改公共场景 Actor 的 Owner 来绕开 RPC 所有权限制。
 */
UCLASS(ClassGroup=(Custom), meta=(DisplayName="玩家交互组件", BlueprintSpawnableComponent))
class WANGYI_API UInteractionComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UInteractionComponent();

    /** 交互目标检测方式。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="检测方式"))
    EInteractionDetection Detection = EInteractionDetection::ViewTrace;

    /** 视线射线模式下的最大距离。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="视线距离"))
    float TraceDistance = 240.f;

    /** 邻近扫描模式下的最大半径。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="扫描半径"))
    float ScanRadius = 420.f;

    /** 服务器复验时允许的距离余量，吸收客户端与服务器位置误差。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="服务器距离余量"))
    float ServerRangePadding = 100.f;

    /** 客户端目标刷新间隔（秒）。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="刷新间隔"))
    float RefreshInterval = 0.12f;

    /** 服务器两次交互之间的最小间隔，防止同一帧刷请求。 */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="交互", meta=(DisplayName="交互限流间隔"))
    float MinInteractInterval = 0.1f;

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    /** 是否允许本地检测与提交交互（打开界面、死亡、过场时关闭）。 */
    UFUNCTION(BlueprintCallable, Category="交互", meta=(DisplayName="设置交互启用"))
    void SetInteractionEnabled(bool bEnabled);

    UFUNCTION(BlueprintPure, Category="交互", meta=(DisplayName="交互已启用"))
    bool IsInteractionEnabled() const { return bInteractionEnabled; }

    /** 立即重新检测目标与提示。 */
    UFUNCTION(BlueprintCallable, Category="交互", meta=(DisplayName="刷新交互目标"))
    void Refresh();

    /** 响应玩家交互输入。返回请求序号；0 表示没有可提交的目标。 */
    UFUNCTION(BlueprintCallable, Category="交互", meta=(DisplayName="尝试交互"))
    int32 TryInteract();

    UFUNCTION(BlueprintPure, Category="交互", meta=(DisplayName="当前交互目标"))
    AActor* GetTarget() const { return CurrentTarget.Get(); }

    UFUNCTION(BlueprintPure, Category="交互", meta=(DisplayName="当前交互提示"))
    FString GetPrompt() const { return CurrentPrompt; }

    /** 服务器处理本次交互时分配的请求序号，业务结果回包需要带回同一个序号。 */
    int32 GetActiveRequestId() const { return ActiveRequestId; }

    /**
     * 权威端交互入口。单机、监听服主机和 ServerInteract 共用这一条路径。
     * 返回 false 表示目标或距离校验未通过。
     */
    bool HandleAuthorityInteract(AActor* Candidate, int32 RequestId);

    /** 打开交互时发出；营地角色用它记录等待回包的请求序号。 */
    FOnInteractionRequested OnInteractionRequested;

    /**
     * 请求序号分配器。营地角色把它绑定到 UCampNetworkComponent，
     * 让设施打开请求与营地业务命令共用同一个序号空间，避免回包串号。
     */
    FInteractionRequestIdAllocator RequestIdAllocator;

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UFUNCTION(Server, Reliable)
    void ServerInteract(AActor* Candidate, int32 RequestId);

    bool DetectTarget(AActor*& OutTarget, FString& OutPrompt) const;
    bool ValidateAuthorityTarget(AActor* Candidate) const;
    bool IsLocallyControlled() const;

    UPROPERTY(Transient)
    TWeakObjectPtr<AActor> CurrentTarget;

    UPROPERTY(Transient)
    FString CurrentPrompt;

    bool bInteractionEnabled = true;
    float RefreshCountdown = 0.f;
    double LastAuthoritySeconds = -1000.0;
    int32 NextLocalRequestId = 1;
    int32 ActiveRequestId = 0;
};
