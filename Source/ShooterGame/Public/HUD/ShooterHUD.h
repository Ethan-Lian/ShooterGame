#pragma once

#include "GameFramework/HUD.h"
#include "ShooterHUD.generated.h"

class APawn;
class AShooterGameState;
class UAudioComponent;
class UShooterAmmoWidget;
class UShooterCombatFeedbackWidget;
class UShooterCrosshairWidget;
class UShooterHealthWidget;
class UShooterMatchWidget;
class UShooterSettingsWidget;
class USoundBase;
class UUserWidget;

UCLASS()
class SHOOTERGAME_API AShooterHUD : public AHUD
{
	GENERATED_BODY()

public:
	AShooterHUD();

	// Rebinds local HUD data to the pawn currently owned by this player's controller.
	void SetObservedPawn(APawn* NewPawn);

	// Idempotent local presentation; does not decide or change match results.
	void SetMatchEndedPresentation(bool bMatchEnded, UUserWidget* FocusWidget);

	void ToggleSettings();
	void CloseSettings();
	bool IsSettingsOpen() const { return bSettingsOpen; }
	bool IsMatchEndedPresentation() const { return bMatchEndedPresentation; }

	// Follows replicated match state on the owning client; audio never owns match rules.
	void RefreshMatchAudio(const AShooterGameState* State);

	void NotifyWeaponFired();
	void NotifyConfirmedHit();
	void NotifyConfirmedKill(const FString& VictimName);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	// Widget class used for the persistent center-screen crosshair.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD")
	TSubclassOf<UShooterCrosshairWidget> CrosshairWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Combat")
	TObjectPtr<USoundBase> KillConfirmSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Combat")
	TObjectPtr<USoundBase> HitConfirmSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Combat")
	TObjectPtr<USoundBase> DamageTakenSound;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Music")
	TObjectPtr<USoundBase> MatchMusic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Music")
	TObjectPtr<USoundBase> VictoryMusic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Music")
	TObjectPtr<USoundBase> DefeatMusic;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Music", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MatchMusicVolume = 0.18f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Music", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ResultMusicVolume = 0.55f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD|Music", meta = (ClampMin = "0.0"))
	float MusicFadeDuration = 0.6f;

	// Blueprint widget class used for the local player's health display.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD")
	TSubclassOf<UShooterHealthWidget> HealthWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD")
	TSubclassOf<UShooterMatchWidget> MatchWidgetClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HUD")
	TSubclassOf<UShooterAmmoWidget> AmmoWidgetClass;

private:
	// Creates all local screen-space HUD widgets once.
	void CreateHUDWidgets();

	// Removes screen-space HUD widgets owned by this HUD.
	void RemoveHUDWidgets();

	// Releases only this menu's input blocks; callers decide the next input mode.
	void RemoveSettingsInput();

	// Binds the health widget to the currently observed pawn, if possible.
	void RefreshHealthBinding();

	UPROPERTY(Transient)
	TObjectPtr<UShooterCrosshairWidget> CrosshairWidgetInstance;

	UPROPERTY(Transient)
	TObjectPtr<UShooterHealthWidget> HealthWidgetInstance;

	UPROPERTY(Transient)
	TObjectPtr<APawn> ObservedPawn;

	UPROPERTY(Transient)
	TObjectPtr<UShooterMatchWidget> MatchWidgetInstance;

	UPROPERTY(Transient)
	TObjectPtr<UShooterSettingsWidget> SettingsWidgetInstance;

	TWeakObjectPtr<UUserWidget> ResultsFocusWidget;

	UPROPERTY(Transient)
	TObjectPtr<UShooterAmmoWidget> AmmoWidgetInstance;

	UPROPERTY(Transient)
	TObjectPtr<UShooterCombatFeedbackWidget> CombatFeedbackWidgetInstance;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> MatchMusicComponent;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ResultMusicComponent;

	bool bMatchEndedPresentation = false;
	bool bSettingsOpen = false;
	bool bMatchMusicStarted = false;
	bool bMatchMusicStopped = false;
	bool bResultMusicPlayed = false;
};
