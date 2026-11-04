// 系统：物品 / 职责：世界中的物品掉落物，玩家走进范围即尝试拾取进背包 / 信号：无 / 方法：OnOverlapBegin / 依赖：AActor, UStaticMeshComponent, USphereComponent, UPrimitiveComponent
// 挂载场景：关卡中作为可拾取物品放置
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemPickup.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UPrimitiveComponent;

UCLASS()
class WANGYI_API AItemPickup : public AActor
{
	GENERATED_BODY()

public:
	AItemPickup();

	// 拾取后进背包的物品（在编辑器/生成时设置）
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FName ItemID = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	int32 StackCount = 1;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	UStaticMeshComponent* Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	USphereComponent* Trigger;

	UFUNCTION()
	void OnOverlapBegin(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
