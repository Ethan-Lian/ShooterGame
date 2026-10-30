#include "HUD/ShooterHUD.h"

#include "Blueprint/UserWidget.h"
#include "Character/PlayerCharacter.h"
#include "Components/AudioComponent.h"
#include "Components/ShooterHealthComponent.h"
#include "Controller/ShooterPlayerController.h"
#include "Engine/World.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/PlayerState.h"
#include "GameState/ShooterGameState.h"
#include "HUD/ShooterAmmoWidget.h"
#include "HUD/ShooterCombatFeedbackWidget.h"
#include "HUD/ShooterCrosshairWidget.h"
#include "HUD/ShooterHealthWidget.h"
#include "HUD/ShooterMatchWidget.h"
#include "HUD/ShooterSettingsWidget.h"
#include "Kismet/GameplayStatics.h"
#include "ShooterGame.h"
#include "Settings/ShooterLocalSettings.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AShooterHUD::AShooterHUD()
{
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultMatchMusic(
		TEXT("/Game/ShooterGameContent/Sound/Music/SW_Pixelland_Loop.SW_Pixelland_Loop"));
	MatchMusic = DefaultMatchMusic.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultVictoryMusic(
		TEXT("/Game/ShooterGameContent/Sound/Music/SW_Result_Victory.SW_Result_Victory"));
	VictoryMusic = DefaultVictoryMusic.Object;
	static ConstructorHelpers::FObjectFinder<USoundBase> DefaultDefeatMusic(
		TEXT("/Game/ShooterGameContent/Sound/Music/SW_Result_Defeat.SW_Result_Defeat"));
	DefeatMusic = DefaultDefeatMusic.Object;
}

void AShooterHUD::RefreshMatchAudio(const AShooterGameState* State)
{
	if (PlayerOwner == nullptr || !PlayerOwner->IsLocalController() || State == nullptr)
	{
		return;
	}

	const FName Phase = State->GetMatchPhase();
	if (Phase == MatchState::InProgress)
	{
		if (!bMatchMusicStarted)
		{
			bMatchMusicStarted = true;
			MatchMusicComponent = UGameplayStatics::CreateSound2D(this, MatchMusic, MatchMusicVolume);
			if (MatchMusicComponent != nullptr)
			{
				MatchMusicComponent->bIsUISound = false;
				MatchMusicComponent->FadeIn(MusicFadeDuration);
			}
		}
		return;
	}

	if (bMatchMusicStarted && !bMatchMusicStopped)
	{
		bMatchMusicStopped = true;
		if (IsValid(MatchMusicComponent))
		{
			MatchMusicComponent->FadeOut(MusicFadeDuration, 0.f);
		}
	}

	// Do not start a result sting during travel, or while either the result or identity is pending.
	if (Phase != MatchState::WaitingPostMatch || bResultMusicPlayed || !State->GetMatchResults().bIsFinalized
		|| (IsValid(MatchMusicComponent) && MatchMusicComponent->IsPlaying()))
	{
		return;
	}

	const APlayerState* LocalPlayerState = PlayerOwner->PlayerState;
	if (LocalPlayerState == nullptr)
	{
		return;
	}
	const int32 LocalPlayerId = LocalPlayerState->GetPlayerId();
	const FShooterMatchResultRow* LocalResult = State->GetMatchResults().PlayersResultRows.FindByPredicate(
		[LocalPlayerId](const FShooterMatchResultRow& Row) { return Row.PlayerId == LocalPlayerId; });
	if (LocalResult == nullptr)
	{
		return;
	}

	// ShowResults and the match HUD refresh every frame; this latch belongs to the entire HUD lifetime.
	bResultMusicPlayed = true;
	ResultMusicComponent = UGameplayStatics::CreateSound2D(
		this, LocalResult->bIsWinner ? VictoryMusic : DefeatMusic, ResultMusicVolume);
	if (ResultMusicComponent != nullptr)
	{
		ResultMusicComponent->Play();
	}
}

void AShooterHUD::SetObservedPawn(APawn* NewPawn)
{
	if (ObservedPawn == NewPawn)
	{
		RefreshHealthBinding();
		return;
	}

	ObservedPawn = NewPawn;
	if (CombatFeedbackWidgetInstance != nullptr)
	{
		CombatFeedbackWidgetInstance->ResetFeedback();
	}
	if (CrosshairWidgetInstance != nullptr)
	{
		CrosshairWidgetInstance->ResetSpread();
	}
	RefreshHealthBinding();
}

void AShooterHUD::NotifyWeaponFired()
{
	if (!bMatchEndedPresentation && CrosshairWidgetInstance != nullptr)
	{
		CrosshairWidgetInstance->NotifyWeaponFired();
	}
}

void AShooterHUD::NotifyConfirmedKill(const FString& VictimName)
{
	if (bMatchEndedPresentation)
	{
		return;
	}
	if (KillConfirmSound != nullptr)
	{
		UGameplayStatics::PlaySound2D(this, KillConfirmSound);
	}
	if (CombatFeedbackWidgetInstance != nullptr)
	{
		CombatFeedbackWidgetInstance->NotifyConfirmedKill(VictimName);
	}
}

void AShooterHUD::NotifyConfirmedHit()
{
	if (!bMatchEndedPresentation && CombatFeedbackWidgetInstance != nullptr)
	{
		CombatFeedbackWidgetInstance->NotifyConfirmedHit();
	}
}

void AShooterHUD::BeginPlay()
{
	Super::BeginPlay();

	if (PlayerOwner != nullptr && PlayerOwner->IsLocalController())
	{
		// A seamless-travel controller may still have the previous results screen's mode.
		// Set this before Widget construction, which can immediately enter results again.
		PlayerOwner->SetInputMode(FInputModeGameOnly());
		PlayerOwner->SetShowMouseCursor(false);
	}

	CreateHUDWidgets();
	if (AShooterPlayerController* ShooterController = Cast<AShooterPlayerController>(PlayerOwner))
	{
		ShooterController->NotifyHUDReady(this);
	}
}

void AShooterHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveSettingsInput();
	if (IsValid(MatchMusicComponent))
	{
		MatchMusicComponent->Stop();
	}
	MatchMusicComponent = nullptr;
	if (IsValid(ResultMusicComponent))
	{
		ResultMusicComponent->Stop();
	}
	ResultMusicComponent = nullptr;
	if (bMatchEndedPresentation && PlayerOwner != nullptr)
	{
		// Balance only this HUD's ignore-input requests; the next world owns its mode.
		PlayerOwner->SetIgnoreMoveInput(false);
		PlayerOwner->SetIgnoreLookInput(false);
		bMatchEndedPresentation = false;
	}
	RemoveHUDWidgets();
	Super::EndPlay(EndPlayReason);
}

void AShooterHUD::SetMatchEndedPresentation(bool bMatchEnded, UUserWidget* FocusWidget)
{
	if (bMatchEndedPresentation == bMatchEnded || PlayerOwner == nullptr || !PlayerOwner->IsLocalController())
	{
		return;
	}
	bMatchEndedPresentation = bMatchEnded;
	ResultsFocusWidget = bMatchEnded ? FocusWidget : nullptr;
	if (bMatchEnded && SettingsWidgetInstance != nullptr)
	{
		RemoveSettingsInput();
		SettingsWidgetInstance->HideMenu();
	}
	PlayerOwner->SetIgnoreMoveInput(bMatchEnded);
	PlayerOwner->SetIgnoreLookInput(bMatchEnded);
	PlayerOwner->SetShowMouseCursor(bMatchEnded);
	if (bMatchEnded)
	{
		CastChecked<AShooterPlayerController>(PlayerOwner)->ClearMatchInput();
		FInputModeUIOnly InputMode;
		InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
		PlayerOwner->SetInputMode(InputMode);
	}
	else
	{
		PlayerOwner->SetInputMode(FInputModeGameOnly());
	}
	const ESlateVisibility Visibility = bMatchEnded ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible;
	if (CrosshairWidgetInstance != nullptr)
	{
		CrosshairWidgetInstance->ResetSpread();
		CrosshairWidgetInstance->SetVisibility(Visibility);
	}
	if (HealthWidgetInstance != nullptr)
	{
		HealthWidgetInstance->SetVisibility(Visibility);
	}
	if (AmmoWidgetInstance != nullptr)
	{
		AmmoWidgetInstance->SetVisibility(Visibility);
	}
	if (CombatFeedbackWidgetInstance != nullptr)
	{
		CombatFeedbackWidgetInstance->ResetFeedback();
		CombatFeedbackWidgetInstance->SetVisibility(Visibility);
	}
}

void AShooterHUD::ToggleSettings()
{
	if (PlayerOwner == nullptr || !PlayerOwner->IsLocalController()
		|| SettingsWidgetInstance == nullptr)
	{
		return;
	}
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	if (State != nullptr && State->GetMatchPhase() == MatchState::LeavingMap)
	{
		return;
	}
	if (bSettingsOpen)
	{
		CloseSettings();
		return;
	}

	// Claim the menu's input blocks before stopping actions can invoke Gameplay callbacks.
	bSettingsOpen = true;
	PlayerOwner->SetIgnoreMoveInput(true);
	PlayerOwner->SetIgnoreLookInput(true);
	CastChecked<AShooterPlayerController>(PlayerOwner)->ClearHeldGameplayInput();
	if (!bSettingsOpen || PlayerOwner->GetHUD() != this)
	{
		return;
	}
	PlayerOwner->FlushPressedKeys();
	SettingsWidgetInstance->ShowMenu();
	FInputModeUIOnly InputMode;
	InputMode.SetWidgetToFocus(SettingsWidgetInstance->TakeWidget());
	PlayerOwner->SetInputMode(InputMode);
	PlayerOwner->SetShowMouseCursor(true);
}

void AShooterHUD::CloseSettings()
{
	if (!bSettingsOpen || SettingsWidgetInstance->IsQuitPending())
	{
		return;
	}
	RemoveSettingsInput();
	if (PlayerOwner != nullptr && PlayerOwner->GetHUD() == this)
	{
		PlayerOwner->FlushPressedKeys();
		if (bMatchEndedPresentation)
		{
			if (UUserWidget* Results = ResultsFocusWidget.Get())
			{
				FInputModeUIOnly InputMode;
				InputMode.SetWidgetToFocus(Results->TakeWidget());
				PlayerOwner->SetInputMode(InputMode);
			}
		}
		else
		{
			PlayerOwner->SetInputMode(FInputModeGameOnly());
		}
		PlayerOwner->SetShowMouseCursor(bMatchEndedPresentation);
	}
}

void AShooterHUD::RemoveSettingsInput()
{
	if (!bSettingsOpen)
	{
		return;
	}
	bSettingsOpen = false;
	UShooterLocalSettings::Get()->SaveConfig();
	SettingsWidgetInstance->HideMenu();
	if (PlayerOwner != nullptr)
	{
		PlayerOwner->SetIgnoreMoveInput(false);
		PlayerOwner->SetIgnoreLookInput(false);
	}
}

void AShooterHUD::CreateHUDWidgets()
{
	if (PlayerOwner == nullptr || !PlayerOwner->IsLocalController())
	{
		return;
	}

	SettingsWidgetInstance = CreateWidget<UShooterSettingsWidget>(PlayerOwner, UShooterSettingsWidget::StaticClass());
	SettingsWidgetInstance->AddToPlayerScreen(100);

	if (CombatFeedbackWidgetInstance == nullptr)
	{
		CombatFeedbackWidgetInstance = CreateWidget<UShooterCombatFeedbackWidget>(
			PlayerOwner, UShooterCombatFeedbackWidget::StaticClass());
		if (CombatFeedbackWidgetInstance != nullptr)
		{
			CombatFeedbackWidgetInstance->SetFeedbackSounds(HitConfirmSound, DamageTakenSound);
			CombatFeedbackWidgetInstance->AddToPlayerScreen(20);
			CombatFeedbackWidgetInstance->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
	}

	// Keep match UI independent of optional health/crosshair configuration.
	if (MatchWidgetInstance == nullptr)
	{
		if (MatchWidgetClass == nullptr)
		{
			UE_LOG(LogShooterGame, Warning, TEXT("%s has no MatchWidgetClass assigned."), *GetName());
		}
		else
		{
			MatchWidgetInstance = CreateWidget<UShooterMatchWidget>(PlayerOwner, MatchWidgetClass);
			if (MatchWidgetInstance != nullptr)
			{
				MatchWidgetInstance->AddToPlayerScreen();
			}
		}
	}

	if (AmmoWidgetInstance == nullptr)
	{
		if (AmmoWidgetClass == nullptr)
		{
			UE_LOG(LogShooterGame, Warning, TEXT("%s has no AmmoWidgetClass assigned."), *GetName());
		}
		else
		{
			AmmoWidgetInstance = CreateWidget<UShooterAmmoWidget>(PlayerOwner, AmmoWidgetClass);
			if (AmmoWidgetInstance != nullptr)
			{
				AmmoWidgetInstance->AddToPlayerScreen();
				AmmoWidgetInstance->SetVisibility(bMatchEndedPresentation
					? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
			}
		}
	}

	if (CrosshairWidgetInstance == nullptr)
	{
		if (CrosshairWidgetClass == nullptr)
		{
			UE_LOG(LogShooterGame, Warning, TEXT("%s has no CrosshairWidgetClass assigned."), *GetName());
		}
		else
		{
			CrosshairWidgetInstance = CreateWidget<UShooterCrosshairWidget>(PlayerOwner, CrosshairWidgetClass);
			if (CrosshairWidgetInstance != nullptr)
			{
				CrosshairWidgetInstance->AddToPlayerScreen();
				CrosshairWidgetInstance->SetVisibility(bMatchEndedPresentation
					? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
			}
		}
	}

	if (HealthWidgetInstance == nullptr)
	{
		if (HealthWidgetClass == nullptr)
		{
			UE_LOG(LogShooterGame, Warning, TEXT("%s has no HealthWidgetClass assigned."), *GetName());
			return;
		}

		HealthWidgetInstance = CreateWidget<UShooterHealthWidget>(PlayerOwner, HealthWidgetClass);
		if (HealthWidgetInstance != nullptr)
		{
			HealthWidgetInstance->AddToPlayerScreen();
			HealthWidgetInstance->SetVisibility(bMatchEndedPresentation
				? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
			RefreshHealthBinding();
		}
	}

}

void AShooterHUD::RemoveHUDWidgets()
{
	if (SettingsWidgetInstance != nullptr)
	{
		SettingsWidgetInstance->RemoveFromParent();
		SettingsWidgetInstance = nullptr;
	}

	if (CombatFeedbackWidgetInstance != nullptr)
	{
		CombatFeedbackWidgetInstance->ClearHealthBinding();
		CombatFeedbackWidgetInstance->RemoveFromParent();
		CombatFeedbackWidgetInstance = nullptr;
	}

	if (AmmoWidgetInstance != nullptr)
	{
		AmmoWidgetInstance->RemoveFromParent();
		AmmoWidgetInstance = nullptr;
	}

	if (HealthWidgetInstance != nullptr)
	{
		HealthWidgetInstance->ClearHealthBinding();
		HealthWidgetInstance->RemoveFromParent();
		HealthWidgetInstance = nullptr;
	}

	if (CrosshairWidgetInstance != nullptr)
	{
		CrosshairWidgetInstance->RemoveFromParent();
		CrosshairWidgetInstance = nullptr;
	}

	if (MatchWidgetInstance != nullptr)
	{
		MatchWidgetInstance->RemoveFromParent();
		MatchWidgetInstance = nullptr;
	}
}

void AShooterHUD::RefreshHealthBinding()
{
	const APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(ObservedPawn);
	UShooterHealthComponent* HealthComponent = PlayerCharacter != nullptr ? PlayerCharacter->GetHealthComponent() : nullptr;
	if (HealthWidgetInstance != nullptr)
	{
		HealthWidgetInstance->InitializeFromHealthComponent(HealthComponent);
	}
	if (CombatFeedbackWidgetInstance != nullptr)
	{
		CombatFeedbackWidgetInstance->InitializeFromHealthComponent(HealthComponent);
	}
}
