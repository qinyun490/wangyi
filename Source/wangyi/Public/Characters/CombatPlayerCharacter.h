// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InputActionValue.h"
#include "Characters/CombatCharacter.h"
#include "CombatPlayerCharacter.generated.h"

class UCameraComponent;
class USkeletalMeshComponent;
class UInputAction;

/**
 * 玩家专属角色:第一人称相机、手臂、输入、HUD 刷新。
 * AI 与玩家共有的部分(血量/武器/受伤/死亡)在基类 ACombatCharacter 里。
 */
UCLASS(meta=(DisplayName="战斗玩家角色"))
class WANGYI_API ACombatPlayerCharacter : public ACombatCharacter
{
	GENERATED_BODY()

	// 玩家专属组件
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="第一人称相机", AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="组件", meta = (DisplayName="第一人称手臂", AllowPrivateAccess = "true"))
	USkeletalMeshComponent* FirstPersonArms;

	// 玩家专属输入
	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="跳跃输入"))
	UInputAction* JumpAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="移动输入"))
	UInputAction* MoveAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="视角输入"))
	UInputAction* LookAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="开火输入"))
	UInputAction* FireAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="切换武器输入"))
	UInputAction* ToggleAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="商店输入"))
	UInputAction* ShopAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="瞄准输入"))
	UInputAction* AimAction;

	UPROPERTY(EditAnywhere, Category="输入", meta=(DisplayName="换弹输入"))
	UInputAction* ReloadAction;

public:
	ACombatPlayerCharacter();

	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	
	virtual void RefreshHUD() override;

protected:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void FireStart(const FInputActionValue& Value);
	void FireEnd(const FInputActionValue& Value);
	void Reload(const FInputActionValue& Value);
	UFUNCTION(Server, Reliable)
	void ServerFire(FVector StartLocation, FVector AimDirection);
	UFUNCTION(Server, Reliable)
	void ServerStopFire();
	UFUNCTION(Server, Reliable)
	void ServerReload();
};
