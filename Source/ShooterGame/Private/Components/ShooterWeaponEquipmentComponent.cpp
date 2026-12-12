#include "Components/ShooterWeaponEquipmentComponent.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Abilities/GA_FireWeapon.h"
#include "Components/ShooterCombatComponent.h"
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
	DOREPLIFETIME_CONDITION(UShooterWeaponEquipmentComponent, WeaponHandles, COND_OwnerOnly);
}

const UShooterWeaponInstance* UShooterWeaponEquipmentComponent::GetEquippedWeaponInstance() const
{
	const APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	const UShooterInventoryComponent* Inventory = Pawn ? Pawn->GetInventoryComponent() : nullptr;
	return Inventory ? Inventory->FindWeaponByItemId(EquippedItemId) : nullptr;
}

bool UShooterWeaponEquipmentComponent::IsCurrentWeaponSpec(
	const UAbilitySystemComponent& ASC, FGameplayAbilitySpecHandle Handle) const
{
	if (ASC.GetAvatarActor() != GetOwner() || !WeaponHandles.Contains(Handle))
	{
		return false;
	}
	const UShooterWeaponInstance* Weapon = GetEquippedWeaponInstance();
	const FGameplayAbilitySpec* Spec = ASC.FindAbilitySpecFromHandle(Handle, EConsiderPending::None);
	return Weapon && Weapon->GetDefinition() && Spec && Spec->Ability && Spec->SourceObject.Get() == Weapon;
}

int32 UShooterWeaponEquipmentComponent::GetDisplayAmmo(const UShooterWeaponInstance& Weapon) const
{
	const UAbilitySystemComponent* ASC = CastChecked<APlayerCharacter>(GetOwner())->GetAbilitySystemComponent();
	for (FGameplayAbilitySpecHandle Handle : WeaponHandles)
	{
		const FGameplayAbilitySpec* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle, EConsiderPending::None) : nullptr;
		if (Spec && Spec->SourceObject.Get() == &Weapon)
		{
			if (const UGA_FireWeapon* Fire = Cast<UGA_FireWeapon>(Spec->GetPrimaryInstance()))
			{
				return Fire->GetDisplayAmmo(Weapon);
			}
		}
	}
	return Weapon.GetCurrentMagazineAmmo();
}

void UShooterWeaponEquipmentComponent::RefreshEquipmentForPawnReady()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (!Pawn || !Pawn->GetPawnExtensionComponent()->IsGameplayReady() || Pawn->IsDead())
	{
		return;
	}

	if (Pawn->HasAuthority() && !bChangingWeapon && !SwitchHandle.IsValid())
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
	if (!Weapon)
	{
		return;
	}

	TGuardValue<bool> Changing(bChangingWeapon, true);
	UAbilitySystemComponent* ASC = PlayerState.GetAbilitySystemComponent();
	FGameplayAbilitySpec Switch(UGA_SwitchWeapon::StaticClass(), 1, INDEX_NONE, &Pawn);
	SwitchHandle = Switch.Handle;
	const FGameplayAbilitySpecHandle Granted = ASC->GiveAbility(Switch);
	if (SwitchHandle != Switch.Handle)
	{
		return;
	}
	if (!Granted.IsValid() || !ASC->FindAbilitySpecFromHandle(Granted, EConsiderPending::PendingAdd))
	{
		SwitchHandle = {};
		UE_LOG(LogShooterGame, Error, TEXT("Failed to grant Switch for %s."), *Pawn.GetName());
		return;
	}
	if (ASC->GetAvatarActor() == &Pawn && !Pawn.IsDead())
	{
		BindWeapon(PlayerState, *Weapon);
	}
}

void UShooterWeaponEquipmentComponent::BindWeapon(AShooterPlayerState& PlayerState, UShooterWeaponInstance& Weapon)
{
	UAbilitySystemComponent* ASC = PlayerState.GetAbilitySystemComponent();
	EquippedItemId = Weapon.GetItemId();
	const auto Grant = [&](TSubclassOf<UGameplayAbility> Ability, FGameplayTag Input)
	{
		if (!Ability)
		{
			return false;
		}
		FGameplayAbilitySpec Spec(Ability, 1, INDEX_NONE, &Weapon);
		Spec.GetDynamicSpecSourceTags().AddTag(Input);
		WeaponHandles.Add(Spec.Handle);
		const FGameplayAbilitySpecHandle Granted = ASC->GiveAbility(Spec);
		return WeaponHandles.Contains(Spec.Handle) && ASC->GetAvatarActor() == GetOwner()
			&& Granted.IsValid() && ASC->FindAbilitySpecFromHandle(Granted, EConsiderPending::PendingAdd);
	};

	if (!Grant(PlayerState.GetFireAbilityClass(), TAG_Input_Fire)
		|| !Grant(UGA_Reload::StaticClass(), TAG_Input_Reload)
		|| !Grant(UGA_Aim::StaticClass(), TAG_Input_Aim))
	{
		if (EquippedItemId == Weapon.GetItemId())
		{
			UE_LOG(LogShooterGame, Error, TEXT("Incomplete weapon grants for item %d."), EquippedItemId);
			RevokeWeapon(ASC);
		}
		return;
	}
	UE_LOG(LogShooterGame, Log, TEXT("%s equipped item %d Fire=%s"), *GetOwner()->GetName(),
		EquippedItemId, *WeaponHandles[0].ToString());
	GetOwner()->ForceNetUpdate();
}

void UShooterWeaponEquipmentComponent::SwitchToSlot(int32 Slot, FGameplayAbilitySpecHandle RequestHandle)
{
	APlayerCharacter* Pawn = CastChecked<APlayerCharacter>(GetOwner());
	AShooterPlayerState* State = Pawn->GetPlayerState<AShooterPlayerState>();
	if (!Pawn->HasAuthority() || !State || bChangingWeapon || !SwitchHandle.IsValid() || SwitchHandle != RequestHandle
		|| State->GetAbilitySystemComponent()->GetAvatarActor() != Pawn || Pawn->GetCombatComponent()->IsWeaponInteractionBlocked())
	{
		return;
	}

	UShooterInventoryComponent* Inventory = State->GetInventoryComponent();
	UShooterWeaponInstance* Target = Inventory->GetSlotForPawn(*Pawn, Slot);
	if (!Target || !Target->GetDefinition() || Target->GetItemId() == EquippedItemId || !State->GetFireAbilityClass())
	{
		return;
	}

	TGuardValue<bool> Changing(bChangingWeapon, true);
	UAbilitySystemComponent* ASC = State->GetAbilitySystemComponent();
	RevokeWeapon(ASC);
	if (SwitchHandle != RequestHandle || ASC->GetAvatarActor() != Pawn || Pawn->GetCombatComponent()->IsWeaponInteractionBlocked()
		|| Inventory->GetSlotForPawn(*Pawn, Slot) != Target)
	{
		return;
	}
	BindWeapon(*State, *Target);
	RefreshPresentation();
}

void UShooterWeaponEquipmentComponent::RevokeWeapon(UAbilitySystemComponent* ASC)
{
	const TArray<FGameplayAbilitySpecHandle> OldHandles = MoveTemp(WeaponHandles);
	AShooterWeaponEquipmentActor* OldWeapon = EquippedWeapon;
	EquippedItemId = INDEX_NONE;
	EquippedWeapon = nullptr;
	if (ASC)
	{
		for (const FGameplayAbilitySpecHandle Handle : OldHandles)
		{
			const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle, EConsiderPending::None);
			if (Spec && Spec->IsActive())
			{
				ASC->CancelAbilityHandle(Handle);
			}
			ASC->ClearAbility(Handle);
		}
	}
	if (OldWeapon)
	{
		OldWeapon->Destroy();
	}
}

void UShooterWeaponEquipmentComponent::UninitializeForPawn(AShooterPlayerState* BoundPlayerState)
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetOwner());
	if (!Pawn || !Pawn->HasAuthority())
	{
		ClearLocalEquippedWeaponPresentation(EquippedWeapon);
		return;
	}

	TGuardValue<bool> Changing(bChangingWeapon, true);
	const FGameplayAbilitySpecHandle OldSwitch = SwitchHandle;
	SwitchHandle = {};
	UAbilitySystemComponent* ASC = BoundPlayerState ? BoundPlayerState->GetAbilitySystemComponent() : nullptr;
	RevokeWeapon(ASC);
	if (BoundPlayerState)
	{
		if (OldSwitch.IsValid())
		{
			ASC->ClearAbility(OldSwitch);
		}
		BoundPlayerState->GetInventoryComponent()->ClearLoadoutForPawn(*Pawn);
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
