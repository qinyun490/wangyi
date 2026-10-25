// Fill out your copyright notice in the Description page of Project Settings.


#include "Game/LoadGameModeBase.h"
#include "Player/MatchPlayerState.h"
#include "Game/LobbyGameState.h"
#include "Characters/CombatPlayerCharacter.h"
#include "Misc/Paths.h"
#include "Misc/App.h"

ALoadGameModeBase::ALoadGameModeBase()
{
	DefaultPawnClass = ACombatPlayerCharacter::StaticClass();
	PlayerStateClass = AMatchPlayerState::StaticClass();
	GameStateClass = ALobbyGameState::StaticClass();
}

FString ALoadGameModeBase::SpawnRoomServer()
{
	const int32 Port = NextRoomPort++;
	// 服务端 exe 路径:<项目名>Server.exe,在打包输出的 Windows/ 目录下。
	// 注意:若你的打包输出目录不是 Windows/,这里要跟着改。
	const FString ProjectName = FApp::GetProjectName();
	const FString ServerExe = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("Windows"), ProjectName + TEXT("Server.exe")));
	// 命令行:专用服务器模式 + 端口 + 开局地图
	const FString Params = FString::Printf(TEXT("-server -log -port=%d -map=BattleMap"), Port);
	uint32 ProcessID = 0;
	FProcHandle Handle = FPlatformProcess::CreateProc(
		*ServerExe, *Params,
		true,    // 分离启动,不随大厅进程退出
		false,   // 不隐藏窗口,方便看日志
		false,
		&ProcessID,
		0,       // 普通优先级
		nullptr, // 工作目录(空 = 继承)
		nullptr,
		nullptr);

	if (!Handle.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[大厅] 启动对战服务器失败: %s %s"), *ServerExe, *Params);
		return TEXT("");
	}
	RoomProcessHandles.Add(Port, Handle);
	UE_LOG(LogTemp, Warning, TEXT("[大厅] 已启动对战服务器进程,端口 %d, PID %u"), Port, ProcessID);
	return FString::Printf(TEXT("127.0.0.1:%d"), Port);
}
