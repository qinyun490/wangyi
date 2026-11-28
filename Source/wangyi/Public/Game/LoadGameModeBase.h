// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Game/MatchGameMode.h"
#include "HAL/PlatformProcess.h"
#include "LoadGameModeBase.generated.h"


/**
 * 大厅 GameMode(数据中枢 + 进程管理者)。
 * 玩家连进来只看房间列表;创建房间时,由它启动一个独立对战服务器进程。
 */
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
