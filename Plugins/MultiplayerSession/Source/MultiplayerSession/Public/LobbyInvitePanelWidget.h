#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MultiplayerSessionFlowSubsystem.h"
#include "TimerManager.h"
#include "LobbyInvitePanelWidget.generated.h"

class UButton;
class UPanelWidget;
class UTextBlock;
class UTexture2D;
class APlayerState;

UCLASS(Abstract)
class MULTIPLAYERSESSION_API ULobbyInvitePanelWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> RoomStatusText;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> MemberList;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UPanelWidget> InviteActions;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> InviteButton;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> StartButton;
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> LeaveButton;

	// Shared decorative portraits, independent of the player's Steam profile image.
	UPROPERTY(EditDefaultsOnly, Category = "Lobby|Appearance")
	TObjectPtr<UTexture2D> MemberPortrait;
	UPROPERTY(EditDefaultsOnly, Category = "Lobby|Appearance")
	TObjectPtr<UTexture2D> EmptyPortrait;

private:
	UFUNCTION()
	void HandleInviteClicked();
	UFUNCTION()
	void HandleStartClicked();
	UFUNCTION()
	void HandleLeaveClicked();
	UFUNCTION()
	void HandleFlowStateChanged(EMultiplayerSessionFlowState State, FText Error);

	void RefreshMembers();
	void AddMemberSeat(const APlayerState* Player);
	void UpdateActions();

	UPROPERTY(Transient)
	TObjectPtr<UMultiplayerSessionFlowSubsystem> Flow;

	FTimerHandle MemberRefreshTimer;
	TArray<TWeakObjectPtr<APlayerState>> CachedMembers;
	TArray<FString> CachedMemberNames;
	TWeakObjectPtr<APlayerState> CachedLocalPlayer;
	int32 CachedCapacity = -1;
};
