#include "AbilitySystem/GameplayCues/ShooterGameplayCueNotify_DamageHit.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "ShooterGame.h"

UShooterGameplayCueNotify_DamageHit::UShooterGameplayCueNotify_DamageHit()
{
	GameplayCueTag = TAG_GameplayCue_Damage_Hit;
}

bool UShooterGameplayCueNotify_DamageHit::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	Super::OnExecute_Implementation(MyTarget, Parameters);

	FVector ImpactPoint = FVector::ZeroVector;
	FVector ImpactNormal = FVector::ZeroVector;
	if (!ResolveImpactCueTarget(Parameters, ImpactPoint, ImpactNormal))
	{
		UE_LOG(LogShooterGame, Warning, TEXT("DamageHit GameplayCue skipped: cue parameters do not contain a valid HitResult impact normal."));
		return false;
	}

	// Surface hits execute on the shooter's ASC; damage effects execute on the victim's ASC.
	const bool bSurfaceImpact = MyTarget == Parameters.Instigator.Get();
	UNiagaraSystem* Effect = bSurfaceImpact ? SurfaceImpactEffect.Get() : ImpactEffect.Get();
	USoundBase* Sound = bSurfaceImpact ? SurfaceImpactSound.Get() : ImpactSound.Get();
	const FVector EffectScale = bSurfaceImpact ? SurfaceImpactEffectScale : ImpactEffectScale;
	const float SoundVolume = bSurfaceImpact ? SurfaceImpactSoundVolumeMultiplier : ImpactSoundVolumeMultiplier;
	const FRotator ImpactRotation = ImpactNormal.Rotation();
	bool bSpawnedCueEffect = false;
	if (Effect != nullptr)
	{
		UNiagaraComponent* ImpactComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			MyTarget != nullptr ? MyTarget->GetWorld() : nullptr,
			Effect,
			ImpactPoint + ImpactNormal * 0.5f,
			ImpactRotation,
			EffectScale,
			true,
			false);
		if (ImpactComponent != nullptr)
		{
			// The weapon impact systems consume world-space hit vectors before their first tick.
			const FHitResult* Hit = Parameters.EffectContext.GetHitResult();
			const FVector HitDirection = (Hit->TraceEnd - Hit->TraceStart).GetSafeNormal();
			ImpactComponent->SetVariableVec3(TEXT("User.Hit Normal"), ImpactNormal);
			ImpactComponent->SetVariableVec3(TEXT("User.Hit Direction"), HitDirection);
			ImpactComponent->SetVariableVec3(TEXT("User.Hit Velocity"), HitDirection * 10000.f);
			ImpactComponent->SetVariableFloat(TEXT("User.Burst Amount"), bSurfaceImpact ? 12.f : 7.f);
			ImpactComponent->Activate();
		}
		bSpawnedCueEffect = true;
	}

	if (Sound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(
			MyTarget,
			Sound,
			ImpactPoint,
			SoundVolume,
			1.f,
			0.f,
			ImpactSoundAttenuation);
		bSpawnedCueEffect = true;
	}

	if (!bSpawnedCueEffect)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("DamageHit GameplayCue executed but no impact Niagara or sound is configured on the Cue asset."));
	}

	UE_LOG(LogShooterGame, Verbose, TEXT("Impact target=%s surface=%d"), *GetNameSafe(MyTarget), bSurfaceImpact);
	return bSpawnedCueEffect;
}

bool UShooterGameplayCueNotify_DamageHit::ResolveImpactCueTarget(
	const FGameplayCueParameters& Parameters,
	FVector& OutImpactPoint,
	FVector& OutImpactNormal)
{
	if (const FHitResult* HitResult = Parameters.EffectContext.GetHitResult())
	{
		OutImpactPoint = HitResult->ImpactPoint;
		OutImpactNormal = HitResult->ImpactNormal;
		return !OutImpactNormal.IsNearlyZero();
	}

	return false;
}
