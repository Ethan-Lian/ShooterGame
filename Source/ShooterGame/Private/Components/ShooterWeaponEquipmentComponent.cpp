#include "Components/ShooterWeaponEquipmentComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Character/PlayerCharacter.h"
#include "Components/ShooterInventoryComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "PlayerState/ShooterPlayerState.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "Weapon/WeaponDataAsset.h"
#include "UObject/ConstructorHelpers.h"
#include "ShooterGame.h"

UShooterWeaponEquipmentComponent::UShooterWeaponEquipmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);

	static ConstructorHelpers::FObjectFinder<UWeaponDataAsset> DefaultWeapon(
		TEXT("/Game/ShooterGameContent/DataConfig/DA_Weapon_AK47.DA_Weapon_AK47"));
	if (DefaultWeapon.Succeeded())
	{
		DefaultWeaponDefinition = DefaultWeapon.Object;
	}
}

void UShooterWeaponEquipmentComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UShooterWeaponEquipmentComponent, EquippedWeapon);
	DOREPLIFETIME_CONDITION(UShooterWeaponEquipmentComponent, EquippedItemId, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UShooterWeaponEquipmentComponent, FireAbilityHandle, COND_OwnerOnly);
}

const UShooterWeaponInstance* UShooterWeaponEquipmentComponent::GetEquippedWeaponInstance() const
{
	const APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	const UShooterInventoryComponent* Inventory = Pawn ? Pawn->GetInventoryComponent() : nullptr;
	return Inventory ? Inventory->FindWeaponByItemId(EquippedItemId) : nullptr;
}

const FGameplayAbilitySpec* UShooterWeaponEquipmentComponent::GetReadyFireSpec(const UAbilitySystemComponent& ASC) const
{
	if (!FireAbilityHandle.IsValid() || ASC.GetAvatarActor() != GetOwner())
	{
		return nullptr;
	}

	const UShooterWeaponInstance* Weapon = GetEquippedWeaponInstance();
	const FGameplayAbilitySpec* Spec = ASC.FindAbilitySpecFromHandle(FireAbilityHandle, EConsiderPending::None);
	if (!Weapon || !Weapon->GetDefinition() || !Spec || !Spec->Ability || Spec->SourceObject.Get() != Weapon)
	{
		return nullptr;
	}
	return Spec;
}

void UShooterWeaponEquipmentComponent::RefreshEquipmentForPawnReady()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (!Pawn || !Pawn->GetPawnExtensionComponent()->IsGameplayReady() || Pawn->IsDead())
	{
		return;
	}

	if (Pawn->HasAuthority() && EquippedItemId == INDEX_NONE)
	{
		AShooterPlayerState* PlayerState = Pawn->GetPlayerState<AShooterPlayerState>();
		if (PlayerState && PlayerState->GetAbilitySystemComponent()->GetAvatarActor() == Pawn)
		{
			EquipDefaultWeapon(*Pawn, *PlayerState);
		}
	}

	RefreshPresentation();
}

void UShooterWeaponEquipmentComponent::EquipDefaultWeapon(APlayerCharacter& Pawn, AShooterPlayerState& PlayerState)
{
	if (!DefaultWeaponDefinition)
	{
		UE_LOG(LogShooterGame, Error, TEXT("%s has no default weapon definition."), *Pawn.GetName());
		return;
	}

	UWeaponDataAsset* Secondary = SecondaryWeaponDefinition ? SecondaryWeaponDefinition.Get() : DefaultWeaponDefinition.Get();
	UShooterWeaponInstance* Weapon = PlayerState.GetInventoryComponent()->InitializeLoadout(Pawn, *DefaultWeaponDefinition, *Secondary);
	if (!Weapon || !PlayerState.GetFireAbilityClass())
	{
		UE_LOG(LogShooterGame, Error, TEXT("Cannot grant Fire for %s."), *Pawn.GetName());
		return;
	}

	UAbilitySystemComponent* ASC = PlayerState.GetAbilitySystemComponent();
	FGameplayAbilitySpec Spec(PlayerState.GetFireAbilityClass(), 1, INDEX_NONE, Weapon);
	Spec.GetDynamicSpecSourceTags().AddTag(TAG_Input_Fire);

	// GiveAbility can call back into Pawn teardown before it returns.
	EquippedItemId = Weapon->GetItemId();
	FireAbilityHandle = Spec.Handle;
	const FGameplayAbilitySpecHandle Granted = ASC->GiveAbility(Spec);
	if (FireAbilityHandle != Spec.Handle)
	{
		return;
	}
	if (!Granted.IsValid() || !ASC->FindAbilitySpecFromHandle(Granted, EConsiderPending::PendingAdd))
	{
		FireAbilityHandle = {};
		EquippedItemId = INDEX_NONE;
		UE_LOG(LogShooterGame, Error, TEXT("Failed to grant Fire for %s."), *Pawn.GetName());
	}
}

void UShooterWeaponEquipmentComponent::UninitializeForPawn(AShooterPlayerState* BoundPlayerState)
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (!Pawn || !Pawn->HasAuthority())
	{
		// Clients keep replicated fields intact until the server updates them.
		ClearLocalEquippedWeaponPresentation(EquippedWeapon);
		return;
	}

	const FGameplayAbilitySpecHandle OldHandle = FireAbilityHandle;
	AShooterWeaponEquipmentActor* OldWeapon = EquippedWeapon;
	EquippedItemId = INDEX_NONE;
	FireAbilityHandle = {};
	EquippedWeapon = nullptr;

	if (BoundPlayerState)
	{
		if (OldHandle.IsValid())
		{
			BoundPlayerState->GetAbilitySystemComponent()->ClearAbility(OldHandle);
		}
		BoundPlayerState->GetInventoryComponent()->ClearLoadoutForPawn(*Pawn);
	}
	if (OldWeapon)
	{
		OldWeapon->Destroy();
	}
}

void UShooterWeaponEquipmentComponent::RefreshPresentation()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (!Pawn || !Pawn->GetPawnExtensionComponent()->IsGameplayReady() || Pawn->IsDead())
	{
		ClearLocalEquippedWeaponPresentation(EquippedWeapon);
		return;
	}

	if (Pawn->HasAuthority() && !EquippedWeapon)
	{
		const UShooterWeaponInstance* Weapon = GetEquippedWeaponInstance();
		if (Weapon && Weapon->GetDefinition()->EquipmentActorClass)
		{
			SpawnPresentation(*Pawn, *Weapon->GetDefinition());
		}
	}
	if (IsValid(EquippedWeapon) && !EquippedWeapon->IsActorBeingDestroyed())
	{
		EquippedWeapon->EnterEquippedState(Pawn);
	}
	Pawn->RefreshFirstPersonPresentation();
}

void UShooterWeaponEquipmentComponent::SpawnPresentation(APlayerCharacter& Pawn, UWeaponDataAsset& Definition)
{
	AShooterWeaponEquipmentActor* Actor = GetWorld()->SpawnActorDeferred<AShooterWeaponEquipmentActor>(
		Definition.EquipmentActorClass, Pawn.GetActorTransform(), &Pawn, &Pawn,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Actor)
	{
		EquippedWeapon = Actor;
		Actor->InitializeFromDefinition(&Definition);
		Actor->FinishSpawning(Pawn.GetActorTransform());
		if (EquippedWeapon == Actor && Actor->IsActorBeingDestroyed())
		{
			EquippedWeapon = nullptr;
		}
	}
}

void UShooterWeaponEquipmentComponent::ClearLocalEquippedWeaponPresentation(AShooterWeaponEquipmentActor* WeaponToClear)
{
	if (WeaponToClear)
	{
		WeaponToClear->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		WeaponToClear->SetActorHiddenInGame(true);
		WeaponToClear->SetActorEnableCollision(false);
	}
}

void UShooterWeaponEquipmentComponent::OnRep_EquippedWeapon(AShooterWeaponEquipmentActor* OldEquippedWeapon)
{
	if (OldEquippedWeapon != EquippedWeapon)
	{
		ClearLocalEquippedWeaponPresentation(OldEquippedWeapon);
	}
	RefreshPresentation();
}
