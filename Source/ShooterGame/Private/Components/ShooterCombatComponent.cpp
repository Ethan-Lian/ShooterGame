#include "Components/ShooterCombatComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/ShooterAbilitySystemComponent.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "Components/ShooterMovementStateComponent.h"
#include "Interfaces/ShooterCombatInterface.h"
#include "Interfaces/ShooterEquipmentInterface.h"
#include "Net/UnrealNetwork.h"
#include "Components/ShooterInventoryComponent.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "Weapon/WeaponDataAsset.h"
#include "GameFramework/GameStateBase.h"
#include "GameState/ShooterGameState.h"
#include "TimerManager.h"
#include "Engine/World.h"

UShooterCombatComponent::UShooterCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UShooterCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UShooterCombatComponent, bIsAiming);
	DOREPLIFETIME(UShooterCombatComponent, ReloadState);
}

bool UShooterCombatComponent::StartFireInput()
{
	if (bIsFireInputPressed || IsWeaponInteractionBlocked() || IsReloading())
	{
		return false;
	}

	bIsFireInputPressed = true;
	if (IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetOwner()))
	{
		if (UShooterMovementStateComponent* Movement = CombatOwner->GetShooterMovementStateComponent())
		{
			Movement->StopSprintInput();
		}
	}
	// Cancelling sprint can synchronously uninitialize this Pawn through GAS callbacks.
	if (!bIsFireInputPressed || IsWeaponInteractionBlocked())
	{
		return false;
	}

	AActor* OwnerActor = GetOwner();
	if (OwnerActor != nullptr && OwnerActor->HasAuthority())
	{
		HandleFireInputPressed();
	}
	else
	{
		ServerStartFire();
	}

	return true;
}

bool UShooterCombatComponent::StopFireInput()
{
	if (!bIsFireInputPressed)
	{
		return false;
	}

	bIsFireInputPressed = false;

	AActor* OwnerActor = GetOwner();
	if (OwnerActor != nullptr && OwnerActor->HasAuthority())
	{
		HandleFireInputReleased();
	}
	else
	{
		ServerStopFire();
	}

	return true;
}

bool UShooterCombatComponent::StartAimInput()
{
	if (bIsAiming || bOwnerDeathHandled || IsReloading())
	{
		return false;
	}

	if (const UAbilitySystemComponent* AbilitySystemComponent = GetOwningAbilitySystemComponent())
	{
		if (AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead))
		{
			return false;
		}
	}

	SetAimInputPressed(true);

	AActor* OwnerActor = GetOwner();
	if (OwnerActor != nullptr && !OwnerActor->HasAuthority())
	{
		ServerStartAim();
	}

	return true;
}

bool UShooterCombatComponent::StopAimInput()
{
	if (!bIsAiming)
	{
		return false;
	}

	SetAimInputPressed(false);

	AActor* OwnerActor = GetOwner();
	if (OwnerActor != nullptr && !OwnerActor->HasAuthority())
	{
		ServerStopAim();
	}

	return true;
}

bool UShooterCombatComponent::HandleOwnerDeath()
{
	if (bOwnerDeathHandled)
	{
		return false;
	}

	bOwnerDeathHandled = true;
	CancelReload();

	const bool bFireInputStopped = bIsFireInputPressed;
	bIsFireInputPressed = false;
	SetAimInputPressed(false);

	if (UShooterWeaponEquipmentComponent* EquipmentComponent = GetOwningWeaponEquipmentComponent())
	{
		EquipmentComponent->HandleOwnerDeath();
	}

	return bFireInputStopped;
}

void UShooterCombatComponent::HandleOwnerRespawn()
{
	bOwnerDeathHandled = false;
	bIsFireInputPressed = false;
	SetAimInputPressed(false);
}

void UShooterCombatComponent::HandleMatchEnded()
{
	CancelReload();
	bIsFireInputPressed = false;
	SetAimInputPressed(false);
}

void UShooterCombatComponent::UninitializeForPawn()
{
	CancelReload();
	bOwnerDeathHandled = false;
	bIsFireInputPressed = false;
	SetAimInputPressed(false);
}

UAbilitySystemComponent* UShooterCombatComponent::GetOwningAbilitySystemComponent() const
{
	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetOwner());
	return CombatOwner != nullptr ? CombatOwner->GetShooterAbilitySystemComponent() : nullptr;
}

UShooterWeaponEquipmentComponent* UShooterCombatComponent::GetOwningWeaponEquipmentComponent() const
{
	const IShooterEquipmentInterface* EquipmentOwner = Cast<IShooterEquipmentInterface>(GetOwner());
	return EquipmentOwner != nullptr ? EquipmentOwner->GetShooterWeaponEquipmentComponent() : nullptr;
}

UShooterInventoryComponent* UShooterCombatComponent::GetOwningInventoryComponent() const
{
	const IShooterEquipmentInterface* EquipmentOwner = Cast<IShooterEquipmentInterface>(GetOwner());
	return EquipmentOwner != nullptr ? EquipmentOwner->GetShooterInventoryComponent() : nullptr;
}

void UShooterCombatComponent::HandleFireInputPressed()
{
	if (IsWeaponInteractionBlocked() || IsReloading())
	{
		return;
	}
	UShooterAbilitySystemComponent* ShooterASC = Cast<UShooterAbilitySystemComponent>(GetOwningAbilitySystemComponent());
	if (ShooterASC == nullptr || ShooterASC->HasMatchingGameplayTag(TAG_State_Dead))
	{
		return;
	}

	ShooterASC->AbilityInputTagPressed(TAG_Input_Fire);
}

void UShooterCombatComponent::HandleFireInputReleased()
{
	bIsFireInputPressed = false;
	UShooterAbilitySystemComponent* ShooterASC = Cast<UShooterAbilitySystemComponent>(GetOwningAbilitySystemComponent());
	if (ShooterASC == nullptr)
	{
		return;
	}

	ShooterASC->AbilityInputTagReleased(TAG_Input_Fire);
}

void UShooterCombatComponent::SetAimInputPressed(bool bNewIsAiming)
{
	if (bNewIsAiming && (IsWeaponInteractionBlocked() || IsReloading()))
	{
		return;
	}
	if (bIsAiming == bNewIsAiming)
	{
		return;
	}

	bIsAiming = bNewIsAiming;

	if (IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetOwner()))
	{
		CombatOwner->HandleShooterAimStateChanged(bIsAiming);
	}
}

bool UShooterCombatComponent::IsWeaponInteractionBlocked() const
{
	if (bOwnerDeathHandled)
	{
		return true;
	}

	const UAbilitySystemComponent* AbilitySystemComponent = GetOwningAbilitySystemComponent();
	const AShooterGameState* ShooterGameState = GetWorld()->GetGameState<AShooterGameState>();
	return (AbilitySystemComponent != nullptr && AbilitySystemComponent->HasMatchingGameplayTag(TAG_State_Dead))
		|| ShooterGameState == nullptr || !ShooterGameState->IsMatchGameplayAllowed();
}

void UShooterCombatComponent::OnRep_IsAiming()
{
	if (IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(GetOwner()))
	{
		CombatOwner->HandleShooterAimStateChanged(bIsAiming);
	}
}

void UShooterCombatComponent::ServerStartFire_Implementation()
{
	StartFireInput();
}

void UShooterCombatComponent::ServerStopFire_Implementation()
{
	StopFireInput();
}

void UShooterCombatComponent::ServerStartAim_Implementation()
{
	SetAimInputPressed(true);
}

void UShooterCombatComponent::ServerStopAim_Implementation()
{
	SetAimInputPressed(false);
}

void UShooterCombatComponent::StartReloadInput()
{
	if (IsWeaponInteractionBlocked() || IsReloading())
	{
		return;
	}
	StopFireInput();
	if (GetOwner()->HasAuthority())
	{
		BeginReload();
	}
	else
	{
		ServerReload();
	}
}

void UShooterCombatComponent::ServerReload_Implementation()
{
	BeginReload();
}

void UShooterCombatComponent::BeginReload()
{
	UShooterInventoryComponent* Inventory = GetOwningInventoryComponent();
	UShooterWeaponEquipmentComponent* Equipment = GetOwningWeaponEquipmentComponent();
	const int32 ItemId = Equipment != nullptr ? Equipment->GetEquippedItemId() : INDEX_NONE;
	const UShooterWeaponInstance* Weapon = Inventory != nullptr ? Inventory->FindWeaponByItemId(ItemId) : nullptr;
	const UWeaponDataAsset* WeaponDefinition = Weapon != nullptr ? Weapon->GetDefinition() : nullptr;
	const float ReloadDuration = WeaponDefinition != nullptr ? WeaponDefinition->AmmoConfig.ReloadDurationSeconds : 0.f;
	if (IsWeaponInteractionBlocked() || IsReloading() || Inventory == nullptr || Equipment == nullptr
		|| ItemId == INDEX_NONE || !Inventory->CanReload(ItemId)
		|| !FMath::IsFinite(ReloadDuration) || ReloadDuration <= 0.f)
	{
		return;
	}

	AActor* OwnerActor = GetOwner();
	if (OwnerActor == nullptr || !OwnerActor->HasAuthority())
	{
		return;
	}
	ReloadItemId = ItemId;
	const uint32 StartedReloadGeneration = ++ReloadGeneration;
	ReloadState.StartServerTime = GetWorld()->GetTimeSeconds();
	ReloadState.DurationSeconds = ReloadDuration;
	ReloadState.Sequence = StartedReloadGeneration;
	HandleFireInputReleased();
	// Ability cancellation can synchronously uninitialize or kill this Pawn.
	if (ReloadGeneration != StartedReloadGeneration || !IsReloading())
	{
		return;
	}
	if (!IsValid(OwnerActor) || OwnerActor->IsActorBeingDestroyed() || OwnerActor != GetOwner())
	{
		return;
	}
	if (IsWeaponInteractionBlocked() || GetOwningWeaponEquipmentComponent() != Equipment
		|| Equipment->GetEquippedItemId() != ItemId || GetOwningInventoryComponent() != Inventory
		|| !Inventory->CanReload(ItemId))
	{
		CancelReload();
		return;
	}
	SetAimInputPressed(false);
	if (ReloadGeneration != StartedReloadGeneration || !IsReloading())
	{
		return;
	}
	if (!IsValid(OwnerActor) || OwnerActor->IsActorBeingDestroyed() || OwnerActor != GetOwner())
	{
		return;
	}
	if (IsWeaponInteractionBlocked() || GetOwningWeaponEquipmentComponent() != Equipment
		|| Equipment->GetEquippedItemId() != ItemId || GetOwningInventoryComponent() != Inventory
		|| !Inventory->CanReload(ItemId))
	{
		CancelReload();
		return;
	}
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &UShooterCombatComponent::FinishReload, ReloadDuration, false);
	OwnerActor->ForceNetUpdate();
	OnRep_ReloadState();
}

void UShooterCombatComponent::FinishReload()
{
	UShooterInventoryComponent* Inventory = GetOwningInventoryComponent();
	const UShooterWeaponEquipmentComponent* Equipment = GetOwningWeaponEquipmentComponent();
	const int32 ItemId = ReloadItemId;
	if (IsReloading() && !IsWeaponInteractionBlocked() && Inventory != nullptr && Equipment != nullptr
		&& Equipment->GetEquippedItemId() == ItemId)
	{
		Inventory->ReloadMagazine(ItemId);
	}
	CancelReload();
}

void UShooterCombatComponent::CancelReload()
{
	const bool bWasReloading = IsReloading();
	if (GetWorld() != nullptr)
	{
		GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
	}
	ReloadItemId = INDEX_NONE;
	if (!bWasReloading)
	{
		return;
	}
	++ReloadGeneration;
	AActor* OwnerActor = GetOwner();
	if (OwnerActor != nullptr && OwnerActor->HasAuthority())
	{
		ReloadState = FShooterReloadState();
		OwnerActor->ForceNetUpdate();
		OnRep_ReloadState();
	}
}

void UShooterCombatComponent::OnRep_ReloadState()
{
	OnReloadStateChanged.Broadcast();
}

void UShooterCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelReload();
	Super::EndPlay(EndPlayReason);
}
