// 系统：游戏 / 职责：靶子，测试伤害判定，用于战斗闭环验证 / 信号：无 / 方法：BeginPlay, Tick, TakeDamage / 依赖：AActor
// 挂载场景：测试场景
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Target.generated.h"

UCLASS(meta=(DisplayName="训练目标"))
class WANGYI_API ATarget : public AActor
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, Category="生命", meta=(DisplayName="当前生命值"))
	float Health = 100.0f;
	
public:	
	// Sets default values for this actor's properties
	ATarget();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:	
	// Called every frame
	virtual void Tick(float DeltaTime) override;
	
	virtual float TakeDamage(float DamageAmount, FDamageEvent const& DamageEvent, AController* EventInstigator, AActor* DamageCauser) override;

};