// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/CsGameStateBase.h"
#include "Net/UnrealNetwork.h"

void ACsGameStateBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ACsGameStateBase, Rooms);
}

void ACsGameStateBase::BeginPlay()
{
	Super::BeginPlay();

	// 只有服务器塞演示房间,复制会同步给所有客户端
	if (HasAuthority())
	{
		AddRoom(FRoomInfo(TEXT("爆破房 A"), 1, 5, TEXT("BattleMap"), TEXT("爆破模式")));
		AddRoom(FRoomInfo(TEXT("死斗房 B"), 2, 8, TEXT("BattleMap"), TEXT("死亡竞赛")));
	}
}

void ACsGameStateBase::AddRoom(const FRoomInfo& Info)
{
	if (!HasAuthority()) return;
	Rooms.Add(Info);
	// 尽快推给客户端,不等下个复制周期
	ForceNetUpdate();
}

void ACsGameStateBase::OnRep_Rooms()
{
	// 只在客户端触发;广播给订阅的 UI 去重建列表
	OnRoomsChanged.Broadcast();
}
