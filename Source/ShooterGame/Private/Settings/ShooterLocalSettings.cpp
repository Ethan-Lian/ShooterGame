#include "Settings/ShooterLocalSettings.h"

#include "UObject/UObjectGlobals.h"

UShooterLocalSettings* UShooterLocalSettings::Get()
{
	return GetMutableDefault<UShooterLocalSettings>();
}

float UShooterLocalSettings::GetLookSensitivityMultiplier() const
{
	return FMath::Clamp(LookSensitivityMultiplier, MinSensitivity, MaxSensitivity);
}

void UShooterLocalSettings::SetLookSensitivityMultiplier(float Value)
{
	LookSensitivityMultiplier = FMath::Clamp(Value, MinSensitivity, MaxSensitivity);
}
