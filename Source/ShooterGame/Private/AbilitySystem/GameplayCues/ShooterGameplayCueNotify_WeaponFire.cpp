#include "AbilitySystem/GameplayCues/ShooterGameplayCueNotify_WeaponFire.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "ShooterGame.h"
#include "Components/ShooterFirstPersonPresentationComponent.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"
#include "Weapon/WeaponDataAsset.h"
#include "Character/PlayerCharacter.h"

UShooterGameplayCueNotify_WeaponFire::UShooterGameplayCueNotify_WeaponFire()
{
	GameplayCueTag = TAG_GameplayCue_Weapon_Fire;
}

bool UShooterGameplayCueNotify_WeaponFire::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	Super::OnExecute_Implementation(MyTarget, Parameters);
	const APlayerCharacter* Shooter = Cast<APlayerCharacter>(Parameters.Instigator.Get());
	if (!Shooter || Shooter != MyTarget || Shooter->IsDead() || Shooter->GetEquippedWeapon() != Parameters.EffectCauser.Get())
	{
		return false;
	}

	AShooterWeaponEquipmentActor* Weapon = nullptr;
	UStaticMeshComponent* WeaponMesh = nullptr;
	if (!ResolveWeaponCueTarget(Parameters, Weapon, WeaponMesh))
	{
		UE_LOG(LogShooterGame, Warning, TEXT("WeaponFire GameplayCue skipped: EffectCauser has no valid equipment actor, definition or weapon mesh."));
		return false;
	}

	if (UShooterFirstPersonPresentationComponent* Presentation = Shooter->GetFirstPersonPresentationComponent())
	{
		Presentation->PlayLocalFire();
	}
	const FWeaponFireConfig& FireConfig = Weapon->GetWeaponDefinition()->FireConfig;
	if (FireConfig.MuzzleSocketName.IsNone() || !WeaponMesh->DoesSocketExist(FireConfig.MuzzleSocketName))
	{
		UE_LOG(
			LogShooterGame,
			Warning,
			TEXT("WeaponFire GameplayCue skipped: weapon %s mesh %s does not have muzzle socket '%s'."),
			*GetNameSafe(Weapon),
			*GetNameSafe(WeaponMesh),
			*FireConfig.MuzzleSocketName.ToString());
		return false;
	}

	USceneComponent* CueMesh = WeaponMesh;
	FName CueSocket = FireConfig.MuzzleSocketName;
	// Niagara emits along +X; the world muzzle socket aligns +Z with the barrel.
	FRotator CueRotation(90.f, 0.f, 0.f);
	bool bFirstPersonCue = false;
	if (APlayerCharacter* Pawn = Cast<APlayerCharacter>(Parameters.Instigator.Get()); Pawn != nullptr)
	{
		if (UShooterFirstPersonPresentationComponent* Presentation = Pawn->GetFirstPersonPresentationComponent();
			Presentation != nullptr && Pawn->IsLocallyControlled()
			&& Presentation->GetFirstPersonWeapon() != nullptr && Presentation->GetFirstPersonWeapon()->IsVisible())
		{
			CueMesh = Presentation->GetFirstPersonWeapon();
			CueSocket = TEXT("FP_Muzzle");
			// Keep the first-person rifle's existing flash orientation.
			CueRotation = FRotator(0.f, 0.f, 90.f);
			bFirstPersonCue = true;
		}
	}
	bool bSpawnedCueEffect = false;
	if (FireConfig.MuzzleFlashEffect != nullptr)
	{
		UNiagaraComponent* Effect = UNiagaraFunctionLibrary::SpawnSystemAttached(
			FireConfig.MuzzleFlashEffect,
			CueMesh,
			CueSocket,
			FVector::ZeroVector,
			CueRotation,
			EAttachLocation::SnapToTarget,
			true,
			false);
		if (Effect != nullptr)
		{
			if (bFirstPersonCue)
			{
				Effect->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
				Effect->SetOnlyOwnerSee(true);
			}
			Effect->SetVariableFloat(TEXT("User.Global Scale"), bFirstPersonCue ? 0.08f : 0.16f);
			Effect->SetVariableBool(TEXT("User.Use Smoke"), false);
			Effect->Activate();
		}
		bSpawnedCueEffect = true;
	}

	if (FireConfig.FireSound != nullptr)
	{
		UGameplayStatics::SpawnSoundAttached(
			FireConfig.FireSound,
			CueMesh,
			CueSocket,
			FVector::ZeroVector,
			FRotator::ZeroRotator,
			EAttachLocation::SnapToTarget);
		bSpawnedCueEffect = true;
	}

	if (!bSpawnedCueEffect)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("WeaponFire GameplayCue executed but weapon %s has no muzzle flash or fire sound configured."), *GetNameSafe(Weapon));
	}

	UE_LOG(LogShooterGame, Verbose, TEXT("Muzzle pawn=%s local=%d firstPerson=%d"),
		*Shooter->GetName(), Shooter->IsLocallyControlled(), bFirstPersonCue);
	return bSpawnedCueEffect;
}

bool UShooterGameplayCueNotify_WeaponFire::ResolveWeaponCueTarget(
	const FGameplayCueParameters& Parameters,
	AShooterWeaponEquipmentActor*& OutWeapon,
	UStaticMeshComponent*& OutWeaponMesh)
{
	OutWeapon = Cast<AShooterWeaponEquipmentActor>(Parameters.EffectCauser.Get());
	OutWeaponMesh = OutWeapon != nullptr ? OutWeapon->GetWeaponMesh() : nullptr;
	return OutWeapon != nullptr && OutWeaponMesh != nullptr && OutWeapon->GetWeaponDefinition() != nullptr;
}
