// 系统：玩家 / 职责：玩家控制器，输入与相机，HUD创建刷新，房间创建/加入RPC / 信号：无 / 方法：GetHUDWidget, ServerCreateRoom, ServerJoinRoom, BeginPlay, OnPossess / 依赖：APlayerController, UInputMappingContext, UPlayerHUDWidget, URoomMenuWidget, ALobbyGameState
// 挂载场景：玩家控制器蓝图
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Game/LobbyGameState.h"
#include "MatchPlayerController.generated.h"

class UInputMappingContext;
class UPlayerHUDWidget;
class URoomMenuWidget;

UCLASS()
class WANGYI_API AMatchPlayerController : public APlayerController
{
	GENERATED_BODY()
	
	UPROPERTY(EditAnywhere, Category = "Input")
	UInputMappingContext* DefaultMappingContext;
	
	UPROPERTY(EditAnywhere, Category = "UI")
	TSubclassOf<UPlayerHUDWidget> HUDWidgetClass;
	
public:
	UPlayerHUDWidget* GetHUDWidget() const { return HUDWidget; }

	// 请求服务器创建一个房间(客户端调用,服务器往 GameState 加)
	UFUNCTION(Server, Reliable)
	void ServerCreateRoom(FRoomInfo RoomInfo);

	// 请求加入某个房间(客户端调用,服务器让该客户端跳转)
	UFUNCTION(Server, Reliable)
	void ServerJoinRoom(int32 RoomIndex);

protected:
	UPROPERTY()
	UPlayerHUDWidget* HUDWidget = nullptr;
    UPROPERTY() TObjectPtr<URoomMenuWidget> RoomMenu;
    UPROPERTY(EditDefaultsOnly, Category = "UI|Rooms") TSubclassOf<URoomMenuWidget> RoomMenuWidgetClass;
    UPROPERTY(EditDefaultsOnly, Category = "UI|Rooms") bool bShowRoomMenuOnStartup = true;

protected:
	virtual void BeginPlay() override;
	virtual void OnPossess(APawn* InPawn) override;
};
