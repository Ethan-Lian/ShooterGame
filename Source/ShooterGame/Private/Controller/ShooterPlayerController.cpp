// Copyright Epic Games, Inc. All Rights Reserved.

#include "Controller/ShooterPlayerController.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/ShooterAbilitySystemComponent.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Character/PlayerCharacter.h"
#include "EnhancedInputSubsystems.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterFirstPersonPresentationComponent.h"
#include "Components/ShooterMovementStateComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "GameFramework/Character.h"
#include "HUD/ShooterHUD.h"
#include "Input/ShooterInputConfig.h"
#include "Input/ShooterInputComponent.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputKeyEventArgs.h"
#include "Interfaces/ShooterCombatInterface.h"
#include "ShooterGame.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/PlayerCameraManager.h"
#include "GameState/ShooterGameState.h"
#include "TimerManager.h"

#if WITH_EDITOR
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"

namespace
{
	bool IsPIEServerTravelling()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::PIE && Context.RunAsDedicated && Context.World())
			{
				return Context.World()->IsInSeamlessTravel();
			}
		}
		return false;
	}
}

void AShooterPlayerController::NotifyLoadedWorld(FName WorldPackageName, bool bFinalDest)
{
	Super::NotifyLoadedWorld(WorldPackageName, bFinalDest);
	UWorld* World = GetWorld();
	if (bFinalDest || World->WorldType != EWorldType::PIE || !IsPIEServerTravelling())
	{
		return;
	}

	// UE 5.9 validates visibility even during travel. The server's PIE sublevel names
	// have no files on disk, so wait for its streaming list before loading ours.
	World->SetSeamlessTravelMidpointPause(true);
	UE_LOG(LogShooterGame, Verbose, TEXT("PIE waiting at %s for dedicated server"), *World->GetName());
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(World, [World](float)
	{
		if (!World->IsInSeamlessTravel())
		{
			return false;
		}
		if (IsPIEServerTravelling())
		{
			return true;
		}
		World->SetSeamlessTravelMidpointPause(false);
		return false;
	}));
}
#endif

AShooterPlayerController::AShooterPlayerController()
{
	static ConstructorHelpers::FObjectFinder<UShooterInputConfig> DefaultInputConfig(
		TEXT("/Game/ShooterGameContent/DataConfig/DA_ShooterInputConfig.DA_ShooterInputConfig"));
	if (DefaultInputConfig.Succeeded())
	{
		InputConfig = DefaultInputConfig.Object;
	}
}

void AShooterPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (!IsLocalController())
	{
		return;
	}

	NotifyHUDObservedPawnChanged();

	ULocalPlayer* LocalPlayer = GetLocalPlayer();
	if (LocalPlayer == nullptr)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("%s could not resolve LocalPlayer during BeginPlay."), *GetName());
		return;
	}

	if (InputConfig == nullptr)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("%s has no InputConfig assigned."), *GetName());
		return;
	}

	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>();
	if (InputSubsystem == nullptr)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("%s could not resolve Enhanced Input subsystem."), *GetName());
		return;
	}

	for (const UInputMappingContext* MappingContext : InputConfig->MappingContexts)
	{
		if (MappingContext != nullptr)
		{
			InputSubsystem->AddMappingContext(MappingContext, InputConfig->MappingPriority);
		}
	}
}

void AShooterPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();

	UShooterInputComponent* ShooterInputComponent = Cast<UShooterInputComponent>(InputComponent);
	if (ShooterInputComponent == nullptr)
	{
		UE_LOG(LogShooterGame, Error, TEXT("%s requires UShooterInputComponent."), *GetName());
		return;
	}

	ShooterInputComponent->RemoveBinds(InputBindHandles);

	if (InputConfig == nullptr)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("%s cannot bind input because no InputConfig is assigned."), *GetName());
		return;
	}

	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Move, ETriggerEvent::Triggered, this, &AShooterPlayerController::HandleMove, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Move, ETriggerEvent::Completed, this, &AShooterPlayerController::HandleMoveCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Move, ETriggerEvent::Canceled, this, &AShooterPlayerController::HandleMoveCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Look, ETriggerEvent::Triggered, this, &AShooterPlayerController::HandleLook, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Jump, ETriggerEvent::Started, this, &AShooterPlayerController::HandleJumpStarted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Jump, ETriggerEvent::Completed, this, &AShooterPlayerController::HandleJumpCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Jump, ETriggerEvent::Canceled, this, &AShooterPlayerController::HandleJumpCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Aim, ETriggerEvent::Started, this, &AShooterPlayerController::HandleAimStarted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Aim, ETriggerEvent::Completed, this, &AShooterPlayerController::HandleAimCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Aim, ETriggerEvent::Canceled, this, &AShooterPlayerController::HandleAimCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Crouch, ETriggerEvent::Started, this, &AShooterPlayerController::HandleCrouchStarted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Crouch, ETriggerEvent::Completed, this, &AShooterPlayerController::HandleCrouchCompleted, InputBindHandles);
	ShooterInputComponent->BindNativeAction(InputConfig, TAG_Input_Crouch, ETriggerEvent::Canceled, this, &AShooterPlayerController::HandleCrouchCompleted, InputBindHandles);
	InputComponent->BindKey(EKeys::One, IE_Pressed, this, &AShooterPlayerController::HandleWeaponSlot);
	InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &AShooterPlayerController::HandleWeaponSlot);
	ShooterInputComponent->BindAbilityActions(
		InputConfig,
		this,
		&AShooterPlayerController::HandleAbilityInputPressed,
		&AShooterPlayerController::HandleAbilityInputReleased,
		InputBindHandles);
}

void AShooterPlayerController::SetPawn(APawn* InPawn)
{
	Super::SetPawn(InPawn);
	if (IsLocalController() && bDeathViewActive && InPawn != nullptr && InPawn != DeathViewPawn.Get())
	{
		ResetDeathView();
		if (PlayerCameraManager != nullptr)
		{
			PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.2f, FLinearColor::Black);
		}
	}
	NotifyHUDObservedPawnChanged();
}

void AShooterPlayerController::ClientSetHUD_Implementation(TSubclassOf<AHUD> NewHUDClass)
{
	Super::ClientSetHUD_Implementation(NewHUDClass);

	// SpawnActor can run HUD BeginPlay before MyHUD is assigned. A HUD created
	// before the World starts will request its own sync after creating widgets.
	if (AShooterHUD* ShooterHUD = GetHUD<AShooterHUD>(); ShooterHUD != nullptr && ShooterHUD->HasActorBegunPlay())
	{
		NotifyHUDReady(ShooterHUD);
	}
}

bool AShooterPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (IsLocalController() && Params.Key == EKeys::Escape && Params.Event == IE_Pressed)
	{
		if (AShooterHUD* HUD = GetHUD<AShooterHUD>())
		{
			HUD->ToggleSettings();
			return true;
		}
	}
	return Super::InputKey(Params);
}

void AShooterPlayerController::ClientBeginDeathView_Implementation(APawn* DeadPawn, float RespawnDelay)
{
	if (DeadPawn == nullptr || DeadPawn != GetPawn() || RespawnDelay <= 0.3f)
	{
		return;
	}
	ResetDeathView();
	bDeathViewActive = true;
	DeathViewPawn = DeadPawn;
	GetWorldTimerManager().SetTimer(DeathViewFadeTimer, this,
		&AShooterPlayerController::FadeOutDeathView, RespawnDelay - 0.25f, false);
}

void AShooterPlayerController::FadeOutDeathView()
{
	const AShooterGameState* State = GetWorld()->GetGameState<AShooterGameState>();
	if (bDeathViewActive && DeathViewPawn.IsValid() && GetPawn() == DeathViewPawn.Get()
		&& State != nullptr && State->IsMatchGameplayAllowed() && PlayerCameraManager != nullptr)
	{
		PlayerCameraManager->StartCameraFade(0.f, 1.f, 0.2f, FLinearColor::Black, false, true);
	}
}

void AShooterPlayerController::ResetDeathView()
{
	GetWorldTimerManager().ClearTimer(DeathViewFadeTimer);
	if (bDeathViewActive && PlayerCameraManager != nullptr)
	{
		PlayerCameraManager->StopCameraFade();
	}
	bDeathViewActive = false;
	DeathViewPawn.Reset();
}

void AShooterPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindObservedPawnReadiness();
	ResetDeathView();
	Super::EndPlay(EndPlayReason);
}

void AShooterPlayerController::ClientConfirmKill_Implementation(const FString& VictimName)
{
	if (AShooterHUD* HUD = GetHUD<AShooterHUD>())
	{
		HUD->NotifyConfirmedKill(VictimName);
	}
}

void AShooterPlayerController::ClientConfirmHit_Implementation(FGameplayAbilitySpecHandle FireHandle)
{
	const APlayerCharacter* Shooter = GetPlayerCharacter();
	const UAbilitySystemComponent* ASC = GetControlledAbilitySystemComponent();
	if (!Shooter || !ASC || Shooter->IsDead()
		|| !Shooter->GetWeaponEquipmentComponent()->IsCurrentWeaponSpec(*ASC, FireHandle))
	{
		return;
	}
	if (AShooterHUD* HUD = GetHUD<AShooterHUD>())
	{
		UE_LOG(LogShooterGame, Verbose, TEXT("Hit marker spec=%s"), *FireHandle.ToString());
		HUD->NotifyConfirmedHit();
	}
}

void AShooterPlayerController::NotifyHUDObservedPawnChanged()
{
	if (!IsLocalController())
	{
		UnbindObservedPawnReadiness();
		return;
	}

	APawn* CurrentPawn = GetPawn();
	APlayerCharacter* PlayerCharacter = Cast<APlayerCharacter>(CurrentPawn);
	UShooterPawnExtensionComponent* Extension = PlayerCharacter != nullptr
		? PlayerCharacter->GetPawnExtensionComponent() : nullptr;
	if (ObservedPawnExtension.Get() != Extension)
	{
		UnbindObservedPawnReadiness();
		ObservedPawnExtension = Extension;
		if (Extension != nullptr)
		{
			PawnReadinessChangedDelegateHandle = Extension->OnGameplayReadyChanged.AddUObject(
				this, &AShooterPlayerController::HandleObservedPawnReadinessChanged);
		}
	}

	if (AShooterHUD* ShooterHUD = GetHUD<AShooterHUD>())
	{
		const bool bPawnReady = Extension != nullptr && Extension->GetWorld() == GetWorld()
			&& Extension->GetOwner() == CurrentPawn && Extension->IsGameplayReady();
		ShooterHUD->SetObservedPawn(bPawnReady ? CurrentPawn : nullptr);
	}
}

void AShooterPlayerController::NotifyHUDReady(AShooterHUD* ReadyHUD)
{
	if (IsLocalController() && ReadyHUD != nullptr && ReadyHUD->GetWorld() == GetWorld()
		&& GetHUD() == ReadyHUD)
	{
		NotifyHUDObservedPawnChanged();
	}
}

void AShooterPlayerController::UnbindObservedPawnReadiness()
{
	if (UShooterPawnExtensionComponent* Extension = ObservedPawnExtension.Get())
	{
		if (PawnReadinessChangedDelegateHandle.IsValid())
		{
			Extension->OnGameplayReadyChanged.Remove(PawnReadinessChangedDelegateHandle);
		}
	}
	PawnReadinessChangedDelegateHandle.Reset();
	ObservedPawnExtension.Reset();
}

void AShooterPlayerController::HandleObservedPawnReadinessChanged(
	UShooterPawnExtensionComponent* Extension, bool bGameplayReady)
{
	APlayerCharacter* CurrentPawn = Cast<APlayerCharacter>(GetPawn());
	if (!IsLocalController() || Extension == nullptr || Extension != ObservedPawnExtension.Get()
		|| CurrentPawn == nullptr || Extension->GetOwner() != CurrentPawn
		|| CurrentPawn->GetController() != this || Extension->GetWorld() != GetWorld())
	{
		return;
	}

	if (AShooterHUD* ShooterHUD = GetHUD<AShooterHUD>())
	{
		ShooterHUD->SetObservedPawn(bGameplayReady && Extension->IsGameplayReady() ? CurrentPawn : nullptr);
	}
}

APlayerCharacter* AShooterPlayerController::GetPlayerCharacter() const
{
	return Cast<APlayerCharacter>(GetPawn());
}

ACharacter* AShooterPlayerController::GetControlledCharacter() const
{
	return Cast<ACharacter>(GetPawn());
}

UAbilitySystemComponent* AShooterPlayerController::GetControlledAbilitySystemComponent() const
{
	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetPawn());
	return CombatOwner != nullptr ? CombatOwner->GetShooterAbilitySystemComponent() : nullptr;
}

UShooterAbilitySystemComponent* AShooterPlayerController::GetControlledShooterAbilitySystemComponent() const
{
	return Cast<UShooterAbilitySystemComponent>(GetControlledAbilitySystemComponent());
}

UShooterCombatComponent* AShooterPlayerController::GetControlledCombatComponent() const
{
	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetPawn());
	return CombatOwner != nullptr ? CombatOwner->GetShooterCombatComponent() : nullptr;
}

UShooterMovementStateComponent* AShooterPlayerController::GetControlledMovementStateComponent() const
{
	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetPawn());
	return CombatOwner != nullptr ? CombatOwner->GetShooterMovementStateComponent() : nullptr;
}

bool AShooterPlayerController::IsControlledPawnDead() const
{
	const UAbilitySystemComponent* AbilitySystemComponent = GetControlledAbilitySystemComponent();
	return AbilitySystemComponent != nullptr && AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead);
}

void AShooterPlayerController::ClearMatchInput()
{
	ResetDeathView();
	if (UShooterCombatComponent* Combat = GetControlledCombatComponent())
	{
		Combat->HandleMatchEnded();
	}
	if (APlayerCharacter* PlayerCharacter = GetPlayerCharacter())
	{
		if (UShooterFirstPersonPresentationComponent* Presentation = PlayerCharacter->GetFirstPersonPresentationComponent())
		{
			Presentation->StopReloadPresentation();
		}
	}
	if (UShooterMovementStateComponent* Movement = GetControlledMovementStateComponent())
	{
		Movement->StopSprintInput();
	}
	if (UShooterAbilitySystemComponent* ASC = GetControlledShooterAbilitySystemComponent())
	{
		ASC->ClearAbilityInput();
	}
}

void AShooterPlayerController::ClearHeldGameplayInput()
{
	HandleAbilityInputReleased(TAG_Input_Fire);
	HandleAbilityInputReleased(TAG_Input_Aim);
	if (UShooterMovementStateComponent* Movement = GetControlledMovementStateComponent())
	{
		Movement->StopSprintInput();
	}
	HandleMoveCompleted();
	if (ACharacter* ControlledCharacter = GetControlledCharacter())
	{
		ControlledCharacter->ConsumeMovementInputVector();
		ControlledCharacter->StopJumping();
		ControlledCharacter->UnCrouch();
	}
}

bool AShooterPlayerController::IsGameplayInputBlocked() const
{
	const AShooterHUD* HUD = GetHUD<AShooterHUD>();
	return HUD != nullptr && (HUD->IsSettingsOpen() || HUD->IsMatchEndedPresentation());
}

void AShooterPlayerController::HandleMove(const FInputActionValue& InputValue)
{
	if (IsGameplayInputBlocked())
	{
		return;
	}
	if (APlayerCharacter* PlayerCharacter = GetPlayerCharacter())
	{
		PlayerCharacter->Move(InputValue.Get<FVector2D>());
	}
}

void AShooterPlayerController::HandleMoveCompleted()
{
	if (APlayerCharacter* PlayerCharacter = GetPlayerCharacter())
	{
		PlayerCharacter->Move(FVector2D::ZeroVector);
	}
}

void AShooterPlayerController::HandleLook(const FInputActionValue& InputValue)
{
	if (IsGameplayInputBlocked())
	{
		return;
	}
	if (APlayerCharacter* PlayerCharacter = GetPlayerCharacter())
	{
		PlayerCharacter->Look(InputValue.Get<FVector2D>());
	}
}

void AShooterPlayerController::HandleAbilityInputPressed(FGameplayTag InputTag)
{
	if (IsGameplayInputBlocked())
	{
		return;
	}
	if (InputTag == TAG_Input_Fire || InputTag == TAG_Input_Aim)
	{
		UE_LOG(LogShooterGame, Verbose, TEXT("Pressed %s pawn=%s"), *InputTag.ToString(), *GetNameSafe(GetPawn()));
		if (UShooterMovementStateComponent* Movement = GetControlledMovementStateComponent())
		{
			Movement->StopSprintInput();
		}
	}

	if (InputTag == TAG_Input_Sprint)
	{
		if (UShooterMovementStateComponent* MovementStateComponent = GetControlledMovementStateComponent())
		{
			MovementStateComponent->StartSprintInput();
		}
		return;
	}

	if (UShooterAbilitySystemComponent* ShooterASC = GetControlledShooterAbilitySystemComponent())
	{
		ShooterASC->AbilityInputTagPressed(InputTag);
	}
}

void AShooterPlayerController::HandleAbilityInputReleased(FGameplayTag InputTag)
{
	if (InputTag == TAG_Input_Sprint)
	{
		if (UShooterMovementStateComponent* MovementStateComponent = GetControlledMovementStateComponent())
		{
			MovementStateComponent->StopSprintInput();
		}
		return;
	}

	if (UShooterAbilitySystemComponent* ShooterASC = GetControlledShooterAbilitySystemComponent())
	{
		ShooterASC->AbilityInputTagReleased(InputTag);
	}
}

void AShooterPlayerController::HandleJumpStarted()
{
	if (!IsGameplayInputBlocked() && !IsControlledPawnDead())
	{
		if (ACharacter* ControlledCharacter = GetControlledCharacter())
		{
			ControlledCharacter->Jump();
		}
	}
}

void AShooterPlayerController::HandleJumpCompleted()
{
	if (!IsControlledPawnDead())
	{
		if (ACharacter* ControlledCharacter = GetControlledCharacter())
		{
			ControlledCharacter->StopJumping();
		}
	}
}

void AShooterPlayerController::HandleWeaponSlot(FKey Key)
{
	if (!IsGameplayInputBlocked())
	{
		if (UShooterAbilitySystemComponent* ASC = GetControlledShooterAbilitySystemComponent())
		{
			ASC->RequestWeaponSlot(Key == EKeys::One ? 0 : 1);
		}
	}
}

void AShooterPlayerController::HandleAimStarted()
{
	HandleAbilityInputPressed(TAG_Input_Aim);
}

void AShooterPlayerController::HandleAimCompleted()
{
	HandleAbilityInputReleased(TAG_Input_Aim);
}

void AShooterPlayerController::HandleCrouchStarted()
{
	if (IsGameplayInputBlocked() || IsControlledPawnDead())
	{
		return;
	}

	if (UShooterMovementStateComponent* MovementStateComponent = GetControlledMovementStateComponent())
	{
		if (MovementStateComponent->IsSprinting())
		{
			MovementStateComponent->StopSprintInput();
		}
	}

	if (ACharacter* ControlledCharacter = GetControlledCharacter())
	{
		ControlledCharacter->Crouch();
	}
}

void AShooterPlayerController::HandleCrouchCompleted()
{
	if (!IsControlledPawnDead())
	{
		if (ACharacter* ControlledCharacter = GetControlledCharacter())
		{
			ControlledCharacter->UnCrouch();
		}
	}
}
