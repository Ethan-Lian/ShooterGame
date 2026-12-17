#include "Components/ShooterPawnExtensionComponent.h"

#include "AbilitySystem/ShooterGameplayTags.h"
#include "AbilitySystem/ShooterAbilitySystemComponent.h"
#include "AbilitySystemComponent.h"
#include "Character/PlayerCharacter.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterHealthComponent.h"
#include "Components/ShooterMovementStateComponent.h"
#include "Components/ShooterFirstPersonPresentationComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "PlayerState/ShooterPlayerState.h"
#include "ShooterGame.h"

UShooterPawnExtensionComponent::UShooterPawnExtensionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

APlayerCharacter* UShooterPawnExtensionComponent::GetOwningPawn() const
{
	return Cast<APlayerCharacter>(GetOwner());
}

void UShooterPawnExtensionComponent::CheckDefaultInitialization()
{
	TryInitializePawn();
}

void UShooterPawnExtensionComponent::HandleControllerChanged()
{
	if (UAbilitySystemComponent* AbilitySystemComponent = BoundAbilitySystemComponent.Get())
	{
		if (APlayerCharacter* Pawn = GetOwningPawn(); AbilitySystemComponent->GetAvatarActor() == Pawn)
		{
			if (AbilitySystemComponent->GetOwnerActor() != nullptr)
			{
				AbilitySystemComponent->RefreshAbilityActorInfo();
			}
			else
			{
				UninitializePawn();
				return;
			}
		}
	}

	CheckDefaultInitialization();
}

void UShooterPawnExtensionComponent::TryInitializePawn()
{
	APlayerCharacter* Pawn = GetOwningPawn();
	if (Pawn == nullptr)
	{
		return;
	}

	AShooterPlayerState* ShooterPlayerState = Pawn->GetPlayerState<AShooterPlayerState>();
	UAbilitySystemComponent* AbilitySystemComponent = ShooterPlayerState != nullptr
		? ShooterPlayerState->GetAbilitySystemComponent()
		: nullptr;

	if (BoundPlayerState.Get() != ShooterPlayerState || BoundAbilitySystemComponent.Get() != AbilitySystemComponent)
	{
		if (BoundPlayerState.IsValid() || BoundAbilitySystemComponent.IsValid())
		{
			UninitializePawn();
		}
	}

	if (ShooterPlayerState == nullptr)
	{
		return;
	}

	if (AbilitySystemComponent == nullptr)
	{
		return;
	}

	if (BoundPlayerState.Get() == ShooterPlayerState
		&& BoundAbilitySystemComponent.Get() == AbilitySystemComponent
		&& AbilitySystemComponent->GetAvatarActor() == Pawn
		&& InitState == EShooterPawnInitState::GameplayReady)
	{
		RefreshPawnLifeState();
		return;
	}

	SetInitState(EShooterPawnInitState::PlayerStateReady);

	if (AActor* ExistingAvatar = AbilitySystemComponent->GetAvatarActor())
	{
		if (ExistingAvatar != Pawn)
		{
			if (APlayerCharacter* ExistingPlayerCharacter = Cast<APlayerCharacter>(ExistingAvatar))
			{
				if (UShooterPawnExtensionComponent* ExistingExtension = ExistingPlayerCharacter->GetPawnExtensionComponent())
				{
					ExistingExtension->UninitializePawn();
				}
				else if (AbilitySystemComponent->GetOwnerActor() != nullptr)
				{
					UE_LOG(LogShooterGame, Warning, TEXT("ASC %s had existing avatar %s without a ShooterPawnExtensionComponent."), *GetNameSafe(AbilitySystemComponent), *GetNameSafe(ExistingAvatar));
					AbilitySystemComponent->SetAvatarActor(nullptr);
				}
			}
			else if (AbilitySystemComponent->GetOwnerActor() != nullptr)
			{
				UE_LOG(LogShooterGame, Warning, TEXT("ASC %s had non-Shooter avatar %s; detaching it before rebinding."), *GetNameSafe(AbilitySystemComponent), *GetNameSafe(ExistingAvatar));
				AbilitySystemComponent->SetAvatarActor(nullptr);
			}
		}
	}

	if (AbilitySystemComponent->GetAvatarActor() != Pawn)
	{
		ShooterPlayerState->InitializeAbilitySystem(Pawn);
	}

	if (AbilitySystemComponent->GetAvatarActor() != Pawn)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("Failed to initialize ASC %s with Pawn %s as avatar."), *GetNameSafe(AbilitySystemComponent), *GetNameSafe(Pawn));
		return;
	}

	BoundPlayerState = ShooterPlayerState;
	BoundAbilitySystemComponent = AbilitySystemComponent;
	SetInitState(EShooterPawnInitState::ASCReady);

	BindPawnComponents(AbilitySystemComponent);
	SetInitState(EShooterPawnInitState::ComponentBindingsReady);

	SetInitState(EShooterPawnInitState::GameplayReady);
	if (!IsValid(Pawn) || Pawn->IsActorBeingDestroyed() || GetOwningPawn() != Pawn
		|| !IsGameplayReady() || BoundPlayerState.Get() != ShooterPlayerState
		|| BoundAbilitySystemComponent.Get() != AbilitySystemComponent
		|| AbilitySystemComponent->GetAvatarActor() != Pawn)
	{
		return;
	}

	RefreshPawnLifeState();
}

void UShooterPawnExtensionComponent::BindPawnComponents(UAbilitySystemComponent* InAbilitySystemComponent)
{
	APlayerCharacter* Pawn = GetOwningPawn();
	if (Pawn == nullptr || InAbilitySystemComponent == nullptr)
	{
		return;
	}

	if (BoundAbilitySystemComponent.Get() != InAbilitySystemComponent)
	{
		UnbindDeathStateTag();
		BoundAbilitySystemComponent = InAbilitySystemComponent;
	}

	if (UShooterHealthComponent* HealthComponent = Pawn->GetHealthComponent())
	{
		HealthComponent->InitializeWithAbilitySystem(InAbilitySystemComponent);
	}

	if (UShooterMovementStateComponent* MovementComponent = Pawn->GetMovementStateComponent())
	{
		MovementComponent->InitializeWithAbilitySystem(InAbilitySystemComponent);
	}

	BindDeathStateTag(InAbilitySystemComponent);
}

void UShooterPawnExtensionComponent::BindDeathStateTag(UAbilitySystemComponent* InAbilitySystemComponent)
{
	if (BoundAbilitySystemComponent.Get() == InAbilitySystemComponent && DeathStateTagChangedDelegateHandle.IsValid())
	{
		return;
	}

	UnbindDeathStateTag();

	if (InAbilitySystemComponent == nullptr)
	{
		return;
	}

	DeathStateTagChangedDelegateHandle = InAbilitySystemComponent->RegisterGameplayTagEvent(
		TAG_State_Dead,
		EGameplayTagEventType::NewOrRemoved).AddUObject(
		this,
		&UShooterPawnExtensionComponent::HandleDeathStateTagChanged);
}

void UShooterPawnExtensionComponent::UnbindDeathStateTag()
{
	if (UAbilitySystemComponent* AbilitySystemComponent = BoundAbilitySystemComponent.Get())
	{
		if (DeathStateTagChangedDelegateHandle.IsValid())
		{
			AbilitySystemComponent->RegisterGameplayTagEvent(TAG_State_Dead).Remove(DeathStateTagChangedDelegateHandle);
		}
	}

	DeathStateTagChangedDelegateHandle.Reset();
}

void UShooterPawnExtensionComponent::HandleDeathStateTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	if (Tag == TAG_State_Dead && IsGameplayReady())
	{
		RefreshPawnLifeState();
	}
}

void UShooterPawnExtensionComponent::RefreshPawnLifeState()
{
	APlayerCharacter* Pawn = GetOwningPawn();
	UAbilitySystemComponent* ASC = BoundAbilitySystemComponent.Get();
	if (!Pawn || !ASC || ASC->GetAvatarActor() != Pawn)
	{
		return;
	}

	UShooterWeaponEquipmentComponent* Equipment = Pawn->GetWeaponEquipmentComponent();
	if (ASC->HasMatchingGameplayTag(TAG_State_Dead))
	{
		Equipment->UninitializeForPawn(BoundPlayerState.Get());
		Pawn->GetCombatComponent()->HandleOwnerDeath();
		Pawn->GetMovementStateComponent()->HandleOwnerDeath();
		Pawn->ApplyDeathPresentation();
		return;
	}

	Pawn->GetCombatComponent()->HandleOwnerRespawn();
	Pawn->RestoreAlivePresentation();
	Equipment->RefreshEquipmentForPawnReady();
}

void UShooterPawnExtensionComponent::UninitializePawn()
{
	APlayerCharacter* Pawn = GetOwningPawn();
	UAbilitySystemComponent* AbilitySystemComponent = BoundAbilitySystemComponent.Get();

	UnbindDeathStateTag();
	if (Pawn && Pawn->GetWeaponEquipmentComponent())
	{
		Pawn->GetWeaponEquipmentComponent()->UninitializeForPawn(BoundPlayerState.Get());
	}

	if (AbilitySystemComponent != nullptr && Pawn != nullptr && AbilitySystemComponent->GetAvatarActor() == Pawn)
	{
		// Phase 1 treats all active abilities as Pawn-scoped. Future PlayerState-scoped
		// abilities must opt into a survive-avatar tag and be excluded here.
		AbilitySystemComponent->CancelAbilities();
		if (AbilitySystemComponent->GetAvatarActor() == Pawn)
		{
			if (UShooterAbilitySystemComponent* ShooterAbilitySystemComponent = Cast<UShooterAbilitySystemComponent>(AbilitySystemComponent))
			{
				ShooterAbilitySystemComponent->ClearAbilityInput();
			}
			AbilitySystemComponent->RemoveAllGameplayCues();
		}
	}

	if (Pawn != nullptr)
	{
		if (UShooterFirstPersonPresentationComponent* Presentation = Pawn->GetFirstPersonPresentationComponent())
		{
			Presentation->StopReloadPresentation();
		}

		if (UShooterCombatComponent* CombatComponent = Pawn->GetCombatComponent())
		{
			CombatComponent->UninitializeForPawn();
		}

		if (UShooterMovementStateComponent* MovementComponent = Pawn->GetMovementStateComponent())
		{
			MovementComponent->UninitializeFromAbilitySystem();
		}

		if (UShooterHealthComponent* HealthComponent = Pawn->GetHealthComponent())
		{
			HealthComponent->UninitializeFromAbilitySystem();
		}
	}

	if (AbilitySystemComponent != nullptr && Pawn != nullptr && AbilitySystemComponent->GetAvatarActor() == Pawn)
	{
		if (AbilitySystemComponent->GetOwnerActor() != nullptr)
		{
			AbilitySystemComponent->SetAvatarActor(nullptr);
		}
		else
		{
			AbilitySystemComponent->ClearActorInfo();
		}
	}

	BoundAbilitySystemComponent.Reset();
	BoundPlayerState.Reset();
	SetInitState(EShooterPawnInitState::Spawned);
}

void UShooterPawnExtensionComponent::SetInitState(EShooterPawnInitState NewState)
{
	const bool bWasGameplayReady = IsGameplayReady();
	InitState = NewState;
	const bool bIsGameplayReady = IsGameplayReady();
	if (bWasGameplayReady != bIsGameplayReady)
	{
		OnGameplayReadyChanged.Broadcast(this, bIsGameplayReady);
	}
}
