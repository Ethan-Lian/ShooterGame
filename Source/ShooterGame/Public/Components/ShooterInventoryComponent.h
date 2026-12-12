#pragma once

#include "Components/ActorComponent.h"
#include "ShooterInventoryComponent.generated.h"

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
	const UShooterWeaponInstance* GetDefaultWeaponInstance() const;

	// Grants the single default weapon with default ammo on the server.
	bool AddWeaponFromDefinition(UWeaponDataAsset* WeaponDefinition, int32& OutItemId);
	bool RemoveWeaponByItemId(int32 ItemId);

	bool ConsumeMagazineRound(int32 ItemId);
	bool CanReload(int32 ItemId) const;
	bool ReloadMagazine(int32 ItemId);

private:
	int32 FindWeaponIndexByItemId(int32 ItemId) const;

	UPROPERTY(Replicated, VisibleInstanceOnly, Category = "Shooter|Inventory")
	TArray<TObjectPtr<UShooterWeaponInstance>> WeaponInstances;

	// Generates stable runtime item ids for newly granted weapons.
	int32 NextItemId = 1;
};
