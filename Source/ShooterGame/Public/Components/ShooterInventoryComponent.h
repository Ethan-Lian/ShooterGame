#pragma once

#include "Components/ActorComponent.h"
#include "UObject/ObjectKey.h"
#include "ShooterInventoryComponent.generated.h"

class APawn;
class UShooterWeaponInstance;
class UWeaponDataAsset;

UCLASS(ClassGroup = (ShooterGame), Blueprintable, BlueprintType, meta = (BlueprintSpawnableComponent))
class SHOOTERGAME_API UShooterInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UShooterInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	const UShooterWeaponInstance* FindWeaponByItemId(int32 ItemId) const;

	UShooterWeaponInstance* GetSlotForPawn(const APawn& Pawn, int32 Slot) const;

	// Returns the primary slot. Repeated initialization preserves both instances.
	UShooterWeaponInstance* InitializeLoadout(APawn& Pawn, UWeaponDataAsset& Primary, UWeaponDataAsset& Secondary);
	void ClearLoadoutForPawn(const APawn& Pawn);

	bool TryCommitShot(UShooterWeaponInstance& Weapon);
	bool CanReload(int32 ItemId) const;
	bool ReloadMagazine(int32 ItemId);

private:
	void AddWeapon(UWeaponDataAsset& Definition);
	void ResetLoadout();
	FObjectKey LoadoutPawn;

	int32 FindWeaponIndexByItemId(int32 ItemId) const;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Shooter|Inventory")
	TArray<TObjectPtr<UShooterWeaponInstance>> WeaponInstances;

	// Generates stable runtime item ids for newly granted weapons.
	int32 NextItemId = 1;
};
