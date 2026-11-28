// 世界中的物品掉落物：玩家走进范围即尝试拾取进背包

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemPickup.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UPrimitiveComponent;

UCLASS(meta=(DisplayName="可拾取物品"))
class WANGYI_API AItemPickup : public AActor
{
	GENERATED_BODY()

public:
	AItemPickup();

	// 拾取后进背包的物品（在编辑器/生成时设置）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="拾取", meta=(DisplayName="物品标识"))
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="拾取", meta=(DisplayName="堆叠数量"))
	int32 StackCount = 1;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="拾取", meta=(DisplayName="模型"))
	UStaticMeshComponent* Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="拾取", meta=(DisplayName="拾取触发区"))
	USphereComponent* Trigger;

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
