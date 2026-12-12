#pragma once

#include "Components/ActorComponent.h"
#include "GameplayAbilitySpecHandle.h"
#include "ShooterWeaponEquipmentComponent.generated.h"

class APlayerCharacter;
class AShooterPlayerState;
class AShooterWeaponEquipmentActor;
class UAbilitySystemComponent;
class UShooterWeaponInstance;
class UWeaponDataAsset;

UCLASS(ClassGroup = (ShooterGame), Blueprintable, BlueprintType, meta = (BlueprintSpawnableComponent))
class SHOOTERGAME_API UShooterWeaponEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShooterWeaponEquipmentComponent();

	// Replicates the equipped weapon pointer for remote attachment state.
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Returns the weapon presentation actor currently attached to the owning character.
	UFUNCTION(BlueprintPure, Category = "Shooter|Combat")
	AShooterWeaponEquipmentActor* GetEquippedWeapon() const { return EquippedWeapon; }

	const UShooterWeaponInstance* GetEquippedWeaponInstance() const;

	// Returns the logical inventory item currently equipped by this pawn.
	UFUNCTION(BlueprintPure, Category = "Shooter|Combat")
	int32 GetEquippedItemId() const { return EquippedItemId; }

	// The owner may receive the handle, spec and source instance in any order.
	bool IsCurrentWeaponSpec(const UAbilitySystemComponent& ASC, FGameplayAbilitySpecHandle Handle) const;
	int32 GetDisplayAmmo(const UShooterWeaponInstance& Weapon) const;
	void SwitchToSlot(int32 Slot, FGameplayAbilitySpecHandle RequestHandle);

	void RefreshEquipmentForPawnReady();
	void RefreshPresentation();
	void UninitializeForPawn(AShooterPlayerState* BoundPlayerState);

private:
	void EquipDefaultWeapon(APlayerCharacter& Pawn, AShooterPlayerState& PlayerState);
	void BindWeapon(AShooterPlayerState& PlayerState, UShooterWeaponInstance& Weapon);
	void RevokeWeapon(UAbilitySystemComponent* ASC);
	void SpawnPresentation(APlayerCharacter& Pawn, UWeaponDataAsset& Definition);
	void ClearLocalEquippedWeaponPresentation(AShooterWeaponEquipmentActor* WeaponToClear);

	UFUNCTION()
	void OnRep_EquippedWeapon(AShooterWeaponEquipmentActor* OldEquippedWeapon);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Combat", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UWeaponDataAsset> DefaultWeaponDefinition;

	// An unset second slot uses the primary definition with its own runtime state.
	UPROPERTY(EditDefaultsOnly, Category = "Player|Combat")
	TObjectPtr<UWeaponDataAsset> SecondaryWeaponDefinition;

	UPROPERTY(Replicated)
	TArray<FGameplayAbilitySpecHandle> WeaponHandles;

	FGameplayAbilitySpecHandle SwitchHandle;
	bool bChangingWeapon = false;

	// Replicated weapon pointer used by remote attachment logic and weapon presentation.
	UPROPERTY(ReplicatedUsing = OnRep_EquippedWeapon, VisibleInstanceOnly, BlueprintReadOnly, Category = "Player|Combat", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AShooterWeaponEquipmentActor> EquippedWeapon;

	// Replicated logical inventory id currently equipped by this pawn.
	UPROPERTY(Replicated, VisibleInstanceOnly, BlueprintReadOnly, Category = "Player|Combat", meta = (AllowPrivateAccess = "true"))
	int32 EquippedItemId = INDEX_NONE;
};
