#include "MultiplayerGameSession.h"

#include "Engine/World.h"
#include "GameFramework/GameMode.h"

// TODO
FString AMultiplayerGameSession::ApproveLogin(const FString& Options)
{
	const FString Error = Super::ApproveLogin(Options);

	if (!Error.IsEmpty())
	{
		return Error;
	}

	const ENetMode NetMode = GetNetMode();

	if (NetMode == ENetMode::NM_Standalone)
	{
		return FString();
	}

	if (NetMode != ENetMode::NM_DedicatedServer)
	{
		return TEXT("Multiplayer requires a dedicated server.");
	}

	const UWorld* World = GetWorld();

	const AGameMode* GameMode  = World->GetAuthGameMode<AGameMode>();

	// 比赛管理对象不存在 | 当前不处于等待玩家阶段 | 服务器正在执行无缝地图切换
	if (GameMode == nullptr ||
		GameMode->GetMatchState() != MatchState::WaitingToStart ||
		World->IsInSeamlessTravel())
	{
		return TEXT("this room is closed to new player");
	}

	return FString();
}
