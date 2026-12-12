#pragma once

#include "UObject/Interface.h"
#include "ShooterEquipmentInterface.generated.h"

class UShooterWeaponEquipmentComponent;

UINTERFACE(MinimalAPI)
class UShooterEquipmentInterface : public UInterface
{
	GENERATED_BODY()
};

class SHOOTERGAME_API IShooterEquipmentInterface
{
	GENERATED_BODY()

public:
	// The replicated presentation actor notifies this component when it becomes ready.
	virtual UShooterWeaponEquipmentComponent* GetShooterWeaponEquipmentComponent() const = 0;
};
