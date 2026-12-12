#include "MultiplayerSessionFlowSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/GameState.h"
#include "Interfaces/IPv4/IPv4Endpoint.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"
#include "MultiplayerSessionSettings.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Subsystems/SubsystemCollection.h"
#include "UObject/UObjectGlobals.h"

#define LOCTEXT_NAMESPACE "MultiplayerSessionFlow"

DEFINE_LOG_CATEGORY_STATIC(LogMultiplayerSessionFlow, Log, All);

namespace
{
	bool IsWorldMap(const UWorld* World, const FString& MapPath)
	{
		return World && !MapPath.IsEmpty() && UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) == MapPath;
	}
}

void UMultiplayerSessionFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GetGameInstance()->IsDedicatedServerInstance())
	{
		return;
	}
	bDeinitializing = false;
	Sessions = Collection.InitializeDependency<UMultiplayerSessionsSubsystem>();
	Sessions->MultiplayerOnCreateSessionCompleteDelegate.AddUObject(this, &ThisClass::HandleCreateSessionComplete);
	Sessions->MultiplayerOnJoinSessionCompleteDelegate.AddUObject(this, &ThisClass::HandleJoinSessionComplete);
	Sessions->MultiplayerOnDestroySessionCompleteDelegate.AddUObject(this, &ThisClass::HandleDestroySessionComplete);
	Sessions->OnInviteAccepted.AddUObject(this, &ThisClass::HandleInviteAccepted);
	BindLocalPlayerControllerChanged();
	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMap);
	// PIE duplicates its initial server world instead of loading it through LoadMap.
	WorldInitializedActorsHandle = FWorldDelegates::OnWorldInitializedActors.AddWeakLambda(
		this, [this](const UWorld::FActorsInitializedParams& Params)
		{
			if (Params.World->WorldType == EWorldType::PIE)
			{
				HandlePostLoadMap(Params.World);
			}
		});
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::HandleNetworkFailure);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::HandleTravelFailure);
	}
	if (GetWorld() && GetWorld()->HasBegunPlay())
	{
		HandlePostLoadMap(GetWorld());
	}
}

void UMultiplayerSessionFlowSubsystem::Deinitialize()
{
	bDeinitializing = true;
	FTSTicker::RemoveTicker(WorldReadyTickerHandle);
	FTSTicker::RemoveTicker(RecoveryTickerHandle);
	WorldReadyTickerHandle.Reset();
	RecoveryTickerHandle.Reset();
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	FWorldDelegates::OnWorldInitializedActors.Remove(WorldInitializedActorsHandle);
	if (ULocalPlayer* LocalPlayer = ControllerEventLocalPlayer.Get())
	{
		LocalPlayer->OnPlayerControllerChanged().Remove(PlayerControllerChangedHandle);
	}
	ControllerEventLocalPlayer.Reset();
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	if (Sessions)
	{
		Sessions->MultiplayerOnCreateSessionCompleteDelegate.RemoveAll(this);
		Sessions->MultiplayerOnJoinSessionCompleteDelegate.RemoveAll(this);
		Sessions->MultiplayerOnDestroySessionCompleteDelegate.RemoveAll(this);
		Sessions->OnInviteAccepted.RemoveAll(this);
	}
	Sessions = nullptr;
	Super::Deinitialize();
}

bool UMultiplayerSessionFlowSubsystem::IsBusy() const
{
	return bDeinitializing || (Sessions && Sessions->IsBusy())
		|| State == EMultiplayerSessionFlowState::CreatingSession
		|| State == EMultiplayerSessionFlowState::JoiningSession
		|| State == EMultiplayerSessionFlowState::Traveling
		|| State == EMultiplayerSessionFlowState::Leaving
		|| State == EMultiplayerSessionFlowState::Recovering;
}

APlayerController* UMultiplayerSessionFlowSubsystem::GetLocalPlayerController() const
{
	UGameInstance* GameInstance = GetGameInstance();
	APlayerController* Controller = GameInstance ? GameInstance->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	return Controller && Controller->IsLocalController() && Controller->GetWorld() == GetWorld() ? Controller : nullptr;
}

bool UMultiplayerSessionFlowSubsystem::HasGameConnection() const
{
	const UWorld* World = GetWorld();
	const FWorldContext* Context = World && GEngine ? GEngine->GetWorldContextFromWorld(World) : nullptr;
	return (World && World->GetNetMode() != NM_Standalone) || (Context && Context->PendingNetGame);
}

bool UMultiplayerSessionFlowSubsystem::JoinGame(int32 NumPublicConnections, FString MatchType)
{
	if (!Sessions || IsBusy() || State != EMultiplayerSessionFlowState::Idle || !GetLocalPlayerController()
		|| HasGameConnection())
	{
		ReportError(LOCTEXT("CannotConnect", "Cannot connect to the server in the current state."));
		return false;
	}
	const int32 MaxPlayers = GetDefault<AGameSession>()->MaxPlayers;
	if (NumPublicConnections == 0)
	{
		NumPublicConnections = MaxPlayers;
	}
	if (NumPublicConnections < 1 || NumPublicConnections > MaxPlayers)
	{
		ReportError(FText::Format(LOCTEXT("InvalidCapacity", "Room capacity must be between 1 and {0}."), FText::AsNumber(MaxPlayers)));
		return false;
	}
	Sessions->RefreshOnlineSessionInterface();
	if (Sessions->HasSession())
	{
		LastError = LOCTEXT("SessionStillExists", "Leave the existing session before creating another room.");
		SetState(EMultiplayerSessionFlowState::CleanupFailed);
		return false;
	}
	LastError = FText::GetEmpty();
	if (!Sessions->UsesSteam())
	{
		return ConnectToServer();
	}
	if (!SetState(EMultiplayerSessionFlowState::CreatingSession))
	{
		return true;
	}
	if (!Sessions->CreateSession(NumPublicConnections, MatchType))
	{
		LastError = LOCTEXT("CreateNotAdmitted", "Could not start session creation. Check the online service and local player.");
		SetState(EMultiplayerSessionFlowState::Idle);
		return false;
	}
	return true;
}

void UMultiplayerSessionFlowSubsystem::HandleCreateSessionComplete(bool bWasSuccessful)
{
	if (bDeinitializing || ContinueRecoveryIfRequested() || State != EMultiplayerSessionFlowState::CreatingSession)
	{
		return;
	}
	if (!bWasSuccessful)
	{
		RequestRecovery(LOCTEXT("CreateFailed", "Session creation failed."));
		return;
	}
	ConnectToServer();
}

bool UMultiplayerSessionFlowSubsystem::CanInviteFriends() const
{
	if (IsBusy() || State != EMultiplayerSessionFlowState::WaitingForPlayers || !GetLocalPlayerController()
		|| !Sessions->HasSession())
	{
		return false;
	}
	const AGameState* GameState = GetWorld()->GetGameState<AGameState>();
	if (!GameState || GameState->GetMatchState() != MatchState::WaitingToStart)
	{
		return false;
	}
	int32 MemberCount = 0;
	for (const APlayerState* Player : GameState->PlayerArray)
	{
		if (IsValid(Player) && !Player->IsInactive())
		{
			++MemberCount;
		}
	}
	return MemberCount < GetSessionCapacity();
}

bool UMultiplayerSessionFlowSubsystem::InviteFriends()
{
	return CanInviteFriends() && Sessions->ShowSteamInviteUI();
}

int32 UMultiplayerSessionFlowSubsystem::GetSessionCapacity() const
{
	return Sessions ? Sessions->GetSessionCapacity() : 0;
}

void UMultiplayerSessionFlowSubsystem::HandleInviteAccepted(bool bWasSuccessful, const FOnlineSessionSearchResult& InviteResult)
{
	if (bDeinitializing)
	{
		return;
	}
	if (!bWasSuccessful)
	{
		ReportError(LOCTEXT("InvalidInvite", "Steam 邀请已失效，或双方配置的专服不一致。"));
		return;
	}
	if (State == EMultiplayerSessionFlowState::CleanupFailed)
	{
		ReportError(LOCTEXT("InviteNeedsCleanup", "请先重试离开房间，完成清理后再接受邀请。"));
		return;
	}
	if (IsBusy())
	{
		ReportError(LOCTEXT("InviteWhileBusy", "当前联机操作尚未完成，请稍后重新接受邀请。"));
		return;
	}
	const FString MenuMap = GetDefault<UMultiplayerSessionSettings>()->MenuMap.ToSoftObjectPath().GetLongPackageName();
	if (State != EMultiplayerSessionFlowState::Idle || Sessions->HasSession() || HasGameConnection()
		|| !IsWorldMap(GetWorld(), MenuMap))
	{
		ReportError(LOCTEXT("InviteRequiresMenu", "请先离开当前房间，返回主菜单后再接受邀请。"));
		return;
	}
	BeginJoinSession(InviteResult);
}

bool UMultiplayerSessionFlowSubsystem::BeginJoinSession(const FOnlineSessionSearchResult& InviteResult)
{
	if (IsBusy() || State != EMultiplayerSessionFlowState::Idle || !GetLocalPlayerController()
		|| HasGameConnection() || Sessions->HasSession())
	{
		ReportError(LOCTEXT("CannotJoin", "Leave the current connection before joining another room."));
		return false;
	}
	LastError = FText::GetEmpty();
	if (!SetState(EMultiplayerSessionFlowState::JoiningSession))
	{
		return true;
	}
	if (!Sessions->JoinSession(InviteResult))
	{
		LastError = LOCTEXT("JoinNotAdmitted", "Could not start joining the room.");
		SetState(EMultiplayerSessionFlowState::Idle);
		return false;
	}
	return true;
}

void UMultiplayerSessionFlowSubsystem::HandleJoinSessionComplete(EOnJoinSessionCompleteResult::Type Result)
{
	if (bDeinitializing || ContinueRecoveryIfRequested() || State != EMultiplayerSessionFlowState::JoiningSession)
	{
		return;
	}
	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		switch (Result)
		{
		case EOnJoinSessionCompleteResult::SessionIsFull:
			RequestRecovery(LOCTEXT("RoomFull", "The room is full."));
			break;
		case EOnJoinSessionCompleteResult::SessionDoesNotExist:
			RequestRecovery(LOCTEXT("RoomGone", "The room no longer exists."));
			break;
		default:
			RequestRecovery(LOCTEXT("JoinFailed", "Joining the room failed."));
			break;
		}
		return;
	}
	ConnectToServer();
}

bool UMultiplayerSessionFlowSubsystem::ConnectToServer()
{
	const FString& Address = GetDefault<UMultiplayerSessionSettings>()->DedicatedServerAddress;
	FIPv4Endpoint Endpoint;
	if (!FIPv4Endpoint::Parse(Address, Endpoint) || !Endpoint.Port || Endpoint.ToString() != Address)
	{
		RequestRecovery(LOCTEXT("InvalidServer", "请在 Multiplayer Session 中配置有效的专服 IPv4 地址和端口。"));
		return false;
	}

	APlayerController* Controller = GetLocalPlayerController();
	if (!Controller || HasGameConnection())
	{
		RequestRecovery(LOCTEXT("ServerUnavailable", "Cannot connect to the dedicated server from this world."));
		return false;
	}
	if (!BeginTravel({ETravelDestination::Server, FString()}))
	{
		return true;
	}
	if (Controller != GetLocalPlayerController())
	{
		RequestRecovery(LOCTEXT("PlayerChanged", "The local player changed during connection."));
		return false;
	}
	Controller->ClientTravel(Address, TRAVEL_Absolute);
	return true;
}

bool UMultiplayerSessionFlowSubsystem::LeaveSession()
{
	if (!Sessions || IsBusy())
	{
		return false;
	}
	LastError = FText::GetEmpty();
	BeginCleanup(EAfterLeave::Menu);
	return true;
}

bool UMultiplayerSessionFlowSubsystem::QuitToDesktop()
{
	if (!Sessions || IsBusy())
	{
		return false;
	}
	LastError = FText::GetEmpty();
	BeginCleanup(EAfterLeave::Quit);
	return true;
}

void UMultiplayerSessionFlowSubsystem::BeginCleanup(EAfterLeave Destination)
{
	LeaveContext = FLeaveContext{Destination};
	if (!SetState(EMultiplayerSessionFlowState::Leaving))
	{
		return;
	}
	if (!Sessions->HasSession())
	{
		HandleDestroySessionComplete(true);
	}
	else if (!Sessions->DestroySession())
	{
		HandleDestroySessionComplete(false);
	}
}

void UMultiplayerSessionFlowSubsystem::HandleDestroySessionComplete(bool bWasSuccessful)
{
	if (bDeinitializing || State != EMultiplayerSessionFlowState::Leaving)
	{
		return;
	}
	check(LeaveContext.IsSet());
	if (LeaveContext->Destination == EAfterLeave::Quit)
	{
		// Exiting the process also closes the connection if OSS cleanup reports failure.
		UKismetSystemLibrary::QuitGame(GetGameInstance(), GetLocalPlayerController(), EQuitPreference::Quit, false);
		return;
	}
	LeaveContext->bSessionCleanupFailed = !bWasSuccessful;
	if (!bWasSuccessful)
	{
		const FText CleanupError = LOCTEXT("CleanupFailed", "Session cleanup failed. Retry leaving before joining again.");
		if (!ReportError(LastError.IsEmpty() ? CleanupError
			: FText::Format(LOCTEXT("FailureAndCleanup", "{0}\n{1}"), LastError, CleanupError)))
		{
			return;
		}
	}
	// Returning locally also closes the gameplay connection, even if OSS cleanup needs a retry.
	ReturnToMenu();
}

void UMultiplayerSessionFlowSubsystem::ReturnToMenu()
{
	const FString MenuMap = GetDefault<UMultiplayerSessionSettings>()->MenuMap.ToSoftObjectPath().GetLongPackageName();
	UWorld* World = GetWorld();
	const FText MapError = GetMapValidationError(MenuMap);
	if (!World || !MapError.IsEmpty())
	{
		LastError = World ? MapError : LOCTEXT("MenuWorldMissing", "The local world is unavailable while returning to the menu.");
		SetState(EMultiplayerSessionFlowState::CleanupFailed);
		return;
	}
	const FWorldContext* Context = GEngine ? GEngine->GetWorldContextFromWorld(World) : nullptr;
	if (IsWorldMap(World, MenuMap) && World->GetNetMode() == NM_Standalone && (!Context || !Context->PendingNetGame))
	{
		FinishReturnToMenu();
		return;
	}
	if (BeginTravel({ETravelDestination::Menu, MenuMap}) && GetWorld() == World)
	{
		UGameplayStatics::OpenLevel(World, FName(*MenuMap));
	}
}

void UMultiplayerSessionFlowSubsystem::FinishReturnToMenu()
{
	check(LeaveContext.IsSet());
	SetState(LeaveContext->bSessionCleanupFailed
		? EMultiplayerSessionFlowState::CleanupFailed : EMultiplayerSessionFlowState::Idle);
}

void UMultiplayerSessionFlowSubsystem::RequestRecovery(const FText& Error)
{
	if (bDeinitializing || State == EMultiplayerSessionFlowState::Recovering || State == EMultiplayerSessionFlowState::Leaving)
	{
		return;
	}
	LastError = Error;
	// Engine failure delegates run before default disconnect handling; defer across worlds.
	RecoveryTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickRecovery));
	SetState(EMultiplayerSessionFlowState::Recovering);
}

bool UMultiplayerSessionFlowSubsystem::TickRecovery(float DeltaTime)
{
	RecoveryTickerHandle.Reset();
	if (!bDeinitializing && State == EMultiplayerSessionFlowState::Recovering && !Sessions->IsBusy())
	{
		BeginCleanup(EAfterLeave::Menu);
	}
	return false;
}

bool UMultiplayerSessionFlowSubsystem::ContinueRecoveryIfRequested()
{
	if (State != EMultiplayerSessionFlowState::Recovering)
	{
		return false;
	}
	if (!RecoveryTickerHandle.IsValid())
	{
		BeginCleanup(EAfterLeave::Menu);
	}
	return true;
}

bool UMultiplayerSessionFlowSubsystem::BeginTravel(FTravelRequest Request)
{
	PendingTravel = MoveTemp(Request);
	return SetState(EMultiplayerSessionFlowState::Traveling);
}

bool UMultiplayerSessionFlowSubsystem::IsTravelingTo(ETravelDestination Destination) const
{
	return !bDeinitializing && State == EMultiplayerSessionFlowState::Traveling
		&& PendingTravel.IsSet() && PendingTravel->Destination == Destination;
}

void UMultiplayerSessionFlowSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (bDeinitializing || !LoadedWorld || LoadedWorld->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	Sessions->RefreshOnlineSessionInterface();
	BindLocalPlayerControllerChanged();
	FTSTicker::RemoveTicker(WorldReadyTickerHandle);
	ReadyWorld = LoadedWorld;
	WorldReadyTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &ThisClass::TickWorldReady));
}

void UMultiplayerSessionFlowSubsystem::BindLocalPlayerControllerChanged()
{
	ULocalPlayer* LocalPlayer = GetGameInstance()->GetFirstGamePlayer();
	if (LocalPlayer == ControllerEventLocalPlayer.Get())
	{
		return;
	}
	if (ULocalPlayer* PreviousPlayer = ControllerEventLocalPlayer.Get())
	{
		PreviousPlayer->OnPlayerControllerChanged().Remove(PlayerControllerChangedHandle);
	}
	ControllerEventLocalPlayer = LocalPlayer;
	PlayerControllerChangedHandle.Reset();
	if (LocalPlayer)
	{
		PlayerControllerChangedHandle = LocalPlayer->OnPlayerControllerChanged().AddUObject(
			this, &ThisClass::HandleLocalPlayerControllerChanged);
	}
}

void UMultiplayerSessionFlowSubsystem::HandleLocalPlayerControllerChanged(APlayerController* Controller)
{
	if (!bDeinitializing && Controller && Controller->GetWorld() == ReadyWorld.Get())
	{
		// SetPlayer broadcasts before NetConnection finishes assigning the real controller.
		// A controller change in the old world is not destination-map completion.
		FTSTicker::RemoveTicker(WorldReadyTickerHandle);
		WorldReadyTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &ThisClass::TickWorldReady));
	}
}

bool UMultiplayerSessionFlowSubsystem::TickWorldReady(float DeltaTime)
{
	WorldReadyTickerHandle.Reset();
	UWorld* World = ReadyWorld.Get();
	if (bDeinitializing || State == EMultiplayerSessionFlowState::Recovering || !World || World != GetWorld())
	{
		return false;
	}
	if (State == EMultiplayerSessionFlowState::Traveling)
	{
		check(PendingTravel.IsSet());
		if (!PendingTravel->MapPath.IsEmpty() && !IsWorldMap(World, PendingTravel->MapPath))
		{
			return false;
		}
		APlayerController* Controller = GetLocalPlayerController();
		const ETravelDestination Destination = PendingTravel->Destination;
		if (Destination == ETravelDestination::Server)
		{
			const UNetDriver* NetDriver = World->GetNetDriver();
			if (World->GetNetMode() != NM_Client || !NetDriver || !NetDriver->ServerConnection)
			{
				RequestRecovery(LOCTEXT("ConnectionNotReady", "The destination world is not connected to the room."));
				return false;
			}
			if (!Controller || NetDriver->ServerConnection->PlayerController != Controller)
			{
				// Wait for OnPlayerControllerChanged; the first local controller is a placeholder.
				return false;
			}
		}
		if (!Controller)
		{
			RequestRecovery(LOCTEXT("PlayerNotReady", "The destination world has no usable local player."));
			return false;
		}
		if (Destination == ETravelDestination::Menu)
		{
			FinishReturnToMenu();
			return false;
		}
		RefreshMatchState();
	}
	else if (!IsBusy() && State != EMultiplayerSessionFlowState::CleanupFailed && GetLocalPlayerController())
	{
		const UMultiplayerSessionSettings* Settings = GetDefault<UMultiplayerSessionSettings>();
		if (IsWorldMap(World, Settings->MenuMap.ToSoftObjectPath().GetLongPackageName()))
		{
			SetState(HasGameConnection() ? EMultiplayerSessionFlowState::InGame : EMultiplayerSessionFlowState::Idle);
		}
		else if (IsWorldMap(World, Settings->GameplayMap.ToSoftObjectPath().GetLongPackageName()))
		{
			RefreshMatchState();
		}
	}
	return false;
}

void UMultiplayerSessionFlowSubsystem::HandleMatchStateChanged()
{
	// Initial travel waits for the real local controller in TickWorldReady.
	if (State == EMultiplayerSessionFlowState::InGame || State == EMultiplayerSessionFlowState::WaitingForPlayers)
	{
		RefreshMatchState();
	}
}

void UMultiplayerSessionFlowSubsystem::RefreshMatchState()
{
	if (bDeinitializing || !Sessions || !GetLocalPlayerController())
	{
		return;
	}
	const AGameState* GameState = GetWorld()->GetGameState<AGameState>();
	const bool bWaiting = GameState && GameState->GetMatchState() == MatchState::WaitingToStart
		&& GetWorld()->GetNetMode() == NM_Client && Sessions->HasSession();
	const EMultiplayerSessionFlowState NewState = bWaiting
		? EMultiplayerSessionFlowState::WaitingForPlayers : EMultiplayerSessionFlowState::InGame;
	if (NewState != State)
	{
		SetState(NewState);
	}
}

bool UMultiplayerSessionFlowSubsystem::IsFailureForThisGameInstance(UWorld* World, UNetDriver* NetDriver) const
{
	if (World && World->GetGameInstance() == GetGameInstance())
	{
		return true;
	}
	if (GEngine && NetDriver)
	{
		const FWorldContext* Context = GEngine->GetWorldContextFromPendingNetGameNetDriver(NetDriver);
		return Context && Context->OwningGameInstance == GetGameInstance();
	}
	return false;
}

void UMultiplayerSessionFlowSubsystem::HandleNetworkFailure(UWorld* World, UNetDriver* NetDriver,
	ENetworkFailure::Type FailureType, const FString& Error)
{
	if (bDeinitializing || !NetDriver || !IsFailureForThisGameInstance(World, NetDriver)
		|| (NetDriver->NetDriverName != NAME_GameNetDriver && NetDriver->NetDriverName != NAME_PendingNetDriver))
	{
		return;
	}
	if (State == EMultiplayerSessionFlowState::Leaving
		|| IsTravelingTo(ETravelDestination::Menu))
	{
		return;
	}
	RequestRecovery(FText::Format(LOCTEXT("NetworkFailure", "The multiplayer connection failed: {0}"), FText::FromString(Error)));
}

void UMultiplayerSessionFlowSubsystem::HandleTravelFailure(UWorld* World, ETravelFailure::Type FailureType, const FString& Error)
{
	if (bDeinitializing || !IsFailureForThisGameInstance(World, nullptr))
	{
		return;
	}
	const FText Message = FText::Format(LOCTEXT("TravelFailure", "Map travel failed: {0}"), FText::FromString(Error));
	if (IsTravelingTo(ETravelDestination::Menu))
	{
		LastError = Message;
		SetState(EMultiplayerSessionFlowState::CleanupFailed);
		return;
	}
	RequestRecovery(Message);
}

FText UMultiplayerSessionFlowSubsystem::GetMapValidationError(const FString& MapPath) const
{
	if (!FPackageName::IsValidLongPackageName(MapPath) || !FPackageName::DoesPackageExist(MapPath))
	{
		return FText::Format(LOCTEXT("InvalidMap", "Configure an existing map in Multiplayer Session settings: {0}"), FText::FromString(MapPath));
	}
	return FText::GetEmpty();
}

bool UMultiplayerSessionFlowSubsystem::SetState(EMultiplayerSessionFlowState NewState)
{
	if (NewState != EMultiplayerSessionFlowState::Traveling)
	{
		PendingTravel.Reset();
	}
	if (NewState != EMultiplayerSessionFlowState::Leaving
		&& !(NewState == EMultiplayerSessionFlowState::Traveling
			&& PendingTravel.IsSet() && PendingTravel->Destination == ETravelDestination::Menu))
	{
		LeaveContext.Reset();
	}
	check(NewState != EMultiplayerSessionFlowState::Traveling || PendingTravel.IsSet());
	check(NewState != EMultiplayerSessionFlowState::Leaving || LeaveContext.IsSet());
	check(NewState != EMultiplayerSessionFlowState::Traveling
		|| PendingTravel->Destination != ETravelDestination::Menu || LeaveContext.IsSet());
	if (NewState == EMultiplayerSessionFlowState::Traveling
		|| NewState == EMultiplayerSessionFlowState::Leaving
		|| NewState == EMultiplayerSessionFlowState::Recovering)
	{
		FTSTicker::RemoveTicker(WorldReadyTickerHandle);
		WorldReadyTickerHandle.Reset();
		ReadyWorld.Reset();
	}
	State = NewState;
	++StateRevision;
	UE_LOG(LogMultiplayerSessionFlow, Log, TEXT("Session flow state=%d error=%s"), static_cast<int32>(State), *LastError.ToString());
	return BroadcastStateChanged();
}

bool UMultiplayerSessionFlowSubsystem::ReportError(const FText& Error)
{
	LastError = Error;
	UE_LOG(LogMultiplayerSessionFlow, Warning, TEXT("%s"), *Error.ToString());
	return BroadcastStateChanged();
}

bool UMultiplayerSessionFlowSubsystem::BroadcastStateChanged()
{
	const uint64 Revision = StateRevision;
	const EMultiplayerSessionFlowState PublishedState = State;
	const FText PublishedError = LastError;
	OnStateChanged.Broadcast(PublishedState, PublishedError);
	return !bDeinitializing && StateRevision == Revision;
}

#undef LOCTEXT_NAMESPACE
