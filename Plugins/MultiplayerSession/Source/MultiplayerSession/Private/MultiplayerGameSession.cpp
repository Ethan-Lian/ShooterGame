#include "MultiplayerGameSession.h"

#include "Engine/World.h"
#include "GameFramework/GameMode.h"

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
	const AGameMode* GameMode = World->GetAuthGameMode<AGameMode>();

	if (GameMode == nullptr ||
		GameMode->GetMatchState() != MatchState::WaitingToStart ||
		World->IsInSeamlessTravel())
	{
		return TEXT("The server is closed to new players.");
	}

	return FString();
}
