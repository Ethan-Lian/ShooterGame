#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MultiplayerSessionFlowSubsystem.generated.h"

class APlayerController;
class UNetDriver;
class ULocalPlayer;
class UMultiplayerSessionsSubsystem;

UENUM(BlueprintType)
enum class EMultiplayerSessionFlowState : uint8
{
	Idle,
	CreatingSession,
	JoiningSession,
	Traveling,
	Lobby,
	InGame,
	Leaving,
	CleanupFailed,
	StartingGame,
	Recovering
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnMultiplayerSessionFlowStateChanged, EMultiplayerSessionFlowState, State, FText, Error);

// Coordinates local session lifecycle and travel; widgets only submit commands and observe state.
UCLASS()
class MULTIPLAYERSESSION_API UMultiplayerSessionFlowSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Return values describe admission, not eventual completion. Observe OnStateChanged for results.
	// Zero capacity uses the configured GameSession.MaxPlayers; explicit values must fit that limit.
	UFUNCTION(BlueprintCallable, Category = "Multiplayer Sessions|Flow")
	bool HostGame(int32 NumPublicConnections = 0, FString MatchType = TEXT("FreeForAll"), FString LobbyMapPath = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Multiplayer Sessions|Flow")
	bool StartHostedGame();

	UFUNCTION(BlueprintCallable, Category = "Multiplayer Sessions|Flow")
	bool InviteFriends();

	UFUNCTION(BlueprintCallable, Category = "Multiplayer Sessions|Flow")
	bool LeaveSession();

	// Keeps the exit intent in the GameInstance while the ordinary session cleanup completes.
	UFUNCTION(BlueprintCallable, Category = "Multiplayer Sessions|Flow")
	bool QuitToDesktop();

	UFUNCTION(BlueprintPure, Category = "Multiplayer Sessions|Flow")
	EMultiplayerSessionFlowState GetState() const { return State; }

	UFUNCTION(BlueprintPure, Category = "Multiplayer Sessions|Flow")
	FText GetLastError() const { return LastError; }

	UFUNCTION(BlueprintPure, Category = "Multiplayer Sessions|Flow")
	bool IsBusy() const;

	UFUNCTION(BlueprintPure, Category = "Multiplayer Sessions|Flow")
	bool CanInviteFriends() const;

	UFUNCTION(BlueprintPure, Category = "Multiplayer Sessions|Flow")
	bool CanStartHostedGame() const;

	UFUNCTION(BlueprintPure, Category = "Multiplayer Sessions|Flow")
	int32 GetSessionCapacity() const;

	// Server-local policy retained across gameplay travel and round restarts.
	bool IsAcceptingNewPlayers() const { return !bDeinitializing && bAcceptingNewPlayers; }

	UPROPERTY(BlueprintAssignable, Category = "Multiplayer Sessions|Flow")
	FOnMultiplayerSessionFlowStateChanged OnStateChanged;

private:
	enum class ETravelDestination : uint8 { Lobby, Session, Game, Menu };
	enum class EAfterLeave : uint8 { Menu, Quit };

	struct FTravelRequest
	{
		ETravelDestination Destination;
		FString MapPath;
	};

	struct FLeaveContext
	{
		EAfterLeave Destination;
		bool bSessionCleanupFailed = false;
	};

	void HandleCreateSessionComplete(bool bWasSuccessful);
	void HandleJoinSessionComplete(EOnJoinSessionCompleteResult::Type Result, const FString& Address);
	void HandleDestroySessionComplete(bool bWasSuccessful);
	void HandleSessionJoiningClosed(bool bWasSuccessful);
	void HandleInviteAccepted(bool bWasSuccessful, const FOnlineSessionSearchResult& InviteResult);
	void HandlePostLoadMap(UWorld* LoadedWorld);
	void BindLocalPlayerControllerChanged();
	void HandleLocalPlayerControllerChanged(APlayerController* Controller);
	void HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver, ENetworkFailure::Type FailureType, const FString& Error);
	void HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error);
	bool TickWorldReady(float DeltaTime);
	bool TickRecovery(float DeltaTime);
	bool IsFailureForThisGameInstance(UWorld* World, UNetDriver* NetDriver) const;
	bool BeginJoinSession(const FOnlineSessionSearchResult& InviteResult);
	void BeginCleanup(EAfterLeave Destination);
	void ReturnToMenu();
	void FinishReturnToMenu();
	void RequestRecovery(const FText& Error);
	bool ContinueRecoveryIfRequested();
	FText GetMapValidationError(const FString& MapPath) const;
	bool BeginTravel(FTravelRequest Request);
	bool IsTravelingTo(ETravelDestination Destination) const;
	// Publish only after updating the full context; false means a listener superseded this transition.
	bool SetState(EMultiplayerSessionFlowState NewState);
	bool ReportError(const FText& Error);
	bool BroadcastStateChanged();
	APlayerController* GetLocalPlayerController() const;
	bool HasGameConnection() const;

	UPROPERTY(Transient)
	TObjectPtr<UMultiplayerSessionsSubsystem> Sessions;

	EMultiplayerSessionFlowState State = EMultiplayerSessionFlowState::Idle;
	FText LastError;
	uint64 StateRevision = 0;
	// Present only while creating, starting, or traveling; joining has no map until OSS resolves it.
	TOptional<FTravelRequest> PendingTravel;
	// Present only while leaving or traveling back to the menu.
	TOptional<FLeaveContext> LeaveContext;
	TWeakObjectPtr<UWorld> ReadyWorld;
	TWeakObjectPtr<ULocalPlayer> ControllerEventLocalPlayer;
	FDelegateHandle PlayerControllerChangedHandle;
	FTSTicker::FDelegateHandle WorldReadyTickerHandle;
	FTSTicker::FDelegateHandle RecoveryTickerHandle;
	FDelegateHandle PostLoadMapHandle;
	FDelegateHandle WorldInitializedActorsHandle;
	FDelegateHandle NetworkFailureHandle;
	FDelegateHandle TravelFailureHandle;
	bool bAcceptingNewPlayers = true;
	bool bDeinitializing = false;
};
