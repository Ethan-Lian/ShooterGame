#include "Animation/ShooterFirstPersonAnimInstance.h"

void UShooterFirstPersonAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	bIsMoving = !bIsInAir && GroundSpeed > 10.f;
	bIsSprinting = !bIsInAir && bIsSprinting;
}
