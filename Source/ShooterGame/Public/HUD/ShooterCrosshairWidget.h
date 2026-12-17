#pragma once

#include "Blueprint/UserWidget.h"
#include "ShooterCrosshairWidget.generated.h"

UCLASS()
class SHOOTERGAME_API UShooterCrosshairWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void NotifyWeaponFired();
	void ResetSpread();

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	// Visual scale only; does not change the weapon's damage trace.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair", meta = (ClampMin = "0.0"))
	float SpreadPerShot = 0.18f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair", meta = (ClampMin = "0.0"))
	float MaxSpread = 0.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Crosshair", meta = (ClampMin = "0.1"))
	float SpreadRecoverySpeed = 8.f;

private:
	float CurrentSpread = 0.f;
};
