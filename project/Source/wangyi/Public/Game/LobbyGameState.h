// 系统：游戏 / 职责：大厅GameState，房间列表数据中枢，可复制给所有客户端 / 信号：OnRoomsChanged / 方法：AddRoom, OnRep_Rooms, GetLifetimeReplicatedProps, BeginPlay / 依赖：AGameStateBase, UInputMappingContext
// 挂载场景：大厅地图（本Demo暂不参与默认模式）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "LobbyGameState.generated.h"

class UInputMappingContext;

// 房间列表变化时广播(客户端 OnRep_Rooms 触发,UI 订阅它自动刷新)
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnRoomsChanged);

USTRUCT(meta=(DisplayName="房间信息"))
struct FRoomInfo
{
	GENERATED_BODY()

	UPROPERTY()
	FString RoomName;

	// 模式(死亡竞赛/爆破模式),先存字符串,将来要按模式开不同局再升级成枚举
	UPROPERTY()
	FString Mode = TEXT("");

	UPROPERTY()
	int32 CurrentPlayers = 0;

	UPROPERTY()
	int32 MaxPlayers = 0;

	// 对战服务器地址;PIE 阶段先存地图名(如 BattleMap),多进程时换真实地址
	UPROPERTY()
	FString ServerAddress;

	FRoomInfo() {}
	FRoomInfo(FString InRoomName, int32 InCurrentPlayers, int32 InMaxPlayers, FString InServerAddress, FString InMode = TEXT(""))
		: RoomName(InRoomName), Mode(InMode), CurrentPlayers(InCurrentPlayers), MaxPlayers(InMaxPlayers), ServerAddress(InServerAddress) {}
};

UCLASS(meta=(DisplayName="大厅状态"))
class WANGYI_API ALobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	// 房间列表(服务器权威,复制给所有客户端)
	UPROPERTY(ReplicatedUsing = OnRep_Rooms)
	TArray<FRoomInfo> Rooms;

	// 房间列表变化时广播(客户端收到复制后触发,UI 订阅它重建列表)
	UPROPERTY(BlueprintAssignable, Category="房间", meta=(DisplayName="房间列表变化时"))
	FOnRoomsChanged OnRoomsChanged;

	// 服务器权威:往列表加一个房间。只有服务器能调;客户端想加要走 RPC。
	void AddRoom(const FRoomInfo& Info);

protected:
	UFUNCTION()
	void OnRep_Rooms();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
};