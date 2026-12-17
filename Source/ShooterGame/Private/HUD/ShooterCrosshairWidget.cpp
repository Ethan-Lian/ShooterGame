#include "HUD/ShooterCrosshairWidget.h"
#include "Character/PlayerCharacter.h"

void UShooterCrosshairWidget::NotifyWeaponFired()
{
	CurrentSpread = FMath::Min(CurrentSpread + SpreadPerShot, MaxSpread);
	SetRenderScale(FVector2D(1.f + CurrentSpread));
}

void UShooterCrosshairWidget::ResetSpread()
{
	CurrentSpread = 0.f;
	SetRenderScale(FVector2D::UnitVector);
}

void UShooterCrosshairWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const APlayerCharacter* Pawn = GetOwningPlayerPawn<APlayerCharacter>();
	// Keep ticking while transparent so the next possessed Pawn restores the reticle.
	SetRenderOpacity(Pawn != nullptr && !Pawn->IsDead() ? 1.f : 0.f);
	if (CurrentSpread > 0.f)
	{
		CurrentSpread = FMath::FInterpTo(CurrentSpread, 0.f, InDeltaTime, SpreadRecoverySpeed);
		SetRenderScale(FVector2D(1.f + CurrentSpread));
	}
}
