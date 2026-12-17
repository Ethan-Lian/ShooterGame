#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ShooterLocalSettings.generated.h"

// Device-local preferences in their own GameUserSettings.ini section; never replicated.
UCLASS(Config = GameUserSettings)
class SHOOTERGAME_API UShooterLocalSettings : public UObject
{
	GENERATED_BODY()

public:
	static UShooterLocalSettings* Get();

	static constexpr float MinSensitivity = 0.1f;
	static constexpr float MaxSensitivity = 3.f;

	float GetLookSensitivityMultiplier() const;
	void SetLookSensitivityMultiplier(float Value);

private:
	UPROPERTY(Config)
	float LookSensitivityMultiplier = 1.f;
};
