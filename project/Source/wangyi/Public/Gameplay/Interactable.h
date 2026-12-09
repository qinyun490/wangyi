// 系统：交互 / 职责：可交互物接口——统一提示文本/半径/位置三件套，供视线射线检测 / 信号：无 / 方法：IInteractable / 依赖：UInterface
#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Interactable.generated.h"

/**
 * 场景主动交互接口。
 *
 * 职责划分：
 * - 客户端可以用 CanInteract / GetInteractionText 生成提示；
 * - Interact 只应由权威端（单机本地权威、监听服主机或专用服务器）调用；
 * - 接口本身不负责网络传输，状态变化仍由复制属性或 Client RPC 同步。
 *
 * UInteractionComponent 负责把玩家输入变成 Server RPC，并在服务器复验目标后
 * 通过 Execute_Interact 分发到实现了本接口的 Actor，因此玩家角色不需要
 * Cast 到具体设施类型，也不需要枚举 + switch。
 */
UINTERFACE(BlueprintType, meta=(DisplayName="可交互对象"))
class WANGYI_API UInteractable : public UInterface
{
    GENERATED_BODY()
};

class WANGYI_API IInteractable
{
    GENERATED_BODY()

public:
    /** 指定玩家当前能否交互。服务器把它当作最终资格检查的一部分。 */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="能否交互"))
    bool CanInteract(AActor* Interactor);
    virtual bool CanInteract_Implementation(AActor* Interactor);

    /** 交互提示（通常以按键开头，例如 "E  打开仓库"）。返回空字符串表示不显示提示。 */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="交互提示"))
    FString GetInteractionText(AActor* Interactor);
    virtual FString GetInteractionText_Implementation(AActor* Interactor);

    /** 执行交互。实现内部仍需检查权威端状态，不能假设调用方已经验证过一切。 */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="执行交互"))
    void Interact(AActor* Interactor);
    virtual void Interact_Implementation(AActor* Interactor);

    /** 交互距离，供客户端检测与服务器复验共用。 */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="交互距离"))
    float GetInteractionRadius();
    virtual float GetInteractionRadius_Implementation();

    /** 交互判定位置；返回零向量时由调用方回退到 Actor 原点。 */
    UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="交互", meta=(DisplayName="交互位置"))
    FVector GetInteractionLocation();
    virtual FVector GetInteractionLocation_Implementation();
};
