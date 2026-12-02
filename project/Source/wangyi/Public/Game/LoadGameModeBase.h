// 系统：游戏 / 职责：大厅GameMode，数据中枢+进程管理者，分配端口并启动对战服务器进程 / 信号：无 / 方法：SpawnRoomServer / 依赖：AMatchGameMode, FProcHandle
// 挂载场景：大厅地图（本Demo暂不参与默认模式）
#pragma once

#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
#include "HAL/PlatformProcess.h"
#include "LoadGameModeBase.generated.h"

UCLASS(meta=(DisplayName="大厅游戏模式"))
class WANGYI_API ALoadGameModeBase : public AMatchGameMode
{
	GENERATED_BODY()

public:
	ALoadGameModeBase();

	// 分配一个端口并启动一个对战服务器进程,返回它的地址(如 127.0.0.1:7780)。
	// 启动失败返回空字符串,由调用方兜底。
	FString SpawnRoomServer();

protected:
	// 下一个可分配的对战端口(大厅自身用 7777,房间从 7780 起递增)
	int32 NextRoomPort = 7780;

	// 记录 端口 -> 进程句柄。将来房间空了要 TerminateProc 杀进程,句柄从这里拿。
	// FProcHandle 非反射类型,所以是普通成员(不加 UPROPERTY)。
	TMap<int32, FProcHandle> RoomProcessHandles;
};
