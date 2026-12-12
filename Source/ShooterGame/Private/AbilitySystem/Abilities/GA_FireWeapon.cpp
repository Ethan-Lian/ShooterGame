#include "AbilitySystem/Abilities/GA_FireWeapon.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "Weapon/WeaponDataAsset.h"
#include "ShooterGame.h"
#include "Engine/World.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterInventoryComponent.h"
#include "Character/PlayerCharacter.h"
#include "AbilitySystem/Attributes/CombatAttributeSet.h"
#include "Controller/ShooterPlayerController.h"

namespace
{
	bool TraceWeaponHit(
		const UWorld& World,
		const APawn& ShooterPawn,
		const AController& Controller,
		const AShooterWeaponEquipmentActor* WeaponActor,
		float AimTraceDistance,
		FHitResult& OutHit)
	{
		// Read the stance eye height without the character's camera interpolation.
		const FVector Start = ShooterPawn.APawn::GetPawnViewLocation();
		const float Distance = AimTraceDistance > 0.f ? AimTraceDistance : 100000.f;
		const FVector End = Start + Controller.GetControlRotation().Vector() * Distance;

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(WeaponViewDamageTrace), false, &ShooterPawn);
		if (WeaponActor != nullptr)
		{
			QueryParams.AddIgnoredActor(WeaponActor);
		}

		FCollisionObjectQueryParams ObjectTypes;
		ObjectTypes.AddObjectTypesToQuery(ECC_WorldStatic);
		ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
		ObjectTypes.AddObjectTypesToQuery(ECC_Pawn);

		return World.LineTraceSingleByObjectType(OutHit, Start, End, ObjectTypes, QueryParams);
	}

	void ResolveWeaponHit(
		APawn& ShooterPawn,
		AShooterWeaponEquipmentActor* WeaponActor,
		UAbilitySystemComponent& SourceASC,
		const FWeaponFireConfig& FireConfig,
		const FHitResult& Hit)
	{
		AActor* HitActor = Hit.GetActor();
		if (HitActor == nullptr || HitActor == &ShooterPawn || HitActor == WeaponActor)
		{
			return;
		}

		UAbilitySystemComponent* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(HitActor);

		if (TargetASC == nullptr)
		{
			FGameplayCueParameters ImpactCue;
			ImpactCue.Instigator = &ShooterPawn;
			ImpactCue.EffectCauser = WeaponActor;
			ImpactCue.Location = Hit.ImpactPoint;
			ImpactCue.Normal = Hit.ImpactNormal;
			ImpactCue.EffectContext = SourceASC.MakeEffectContext();
			ImpactCue.EffectContext.AddHitResult(Hit, true);
			SourceASC.ExecuteGameplayCue(TAG_GameplayCue_Damage_Hit, ImpactCue);
			return;
		}

		if (FireConfig.BaseDamage <= 0.f)
		{
			return;
		}

		FGameplayEffectContextHandle Context = SourceASC.MakeEffectContext();
		Context.AddInstigator(&ShooterPawn, WeaponActor);
		Context.AddSourceObject(WeaponActor);
		Context.AddHitResult(Hit, true);

		const FGameplayEffectSpecHandle Spec =
			SourceASC.MakeOutgoingSpec(FireConfig.DamageEffectClass, 1.f, Context);
		if (!Spec.IsValid())
		{
			UE_LOG(LogShooterGame, Warning, TEXT("%s failed to create hitscan damage spec."), *ShooterPawn.GetName());
			return;
		}

		Spec.Data->SetSetByCallerMagnitude(TAG_Data_Damage, FireConfig.BaseDamage);

		// Damage can synchronously trigger death. Capture both before applying it.
		const bool bTargetWasAlive = TargetASC->GetNumericAttribute(UCombatAttributeSet::GetHealthAttribute()) > 0.f;
		const TWeakObjectPtr<AShooterPlayerController> AttackerController =
			Cast<AShooterPlayerController>(ShooterPawn.GetController());

		const FActiveGameplayEffectHandle Applied = SourceASC.ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);

		if (bTargetWasAlive && Applied.WasSuccessfullyApplied() && AttackerController.IsValid())
		{
			AttackerController->ClientConfirmHit();
		}
	}
}

UGA_FireWeapon::UGA_FireWeapon()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// only server can execute fire logic
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;

	FGameplayTagContainer AbilityTagContainer;
	AbilityTagContainer.AddTag(TAG_Ability_Weapon_Fire);
	SetAssetTags(AbilityTagContainer);
	ActivationBlockedTags.AddTag(TAG_State_Dead);
	CancelAbilitiesWithTag.AddTag(TAG_Ability_Movement_Sprint);
	BlockAbilitiesWithTag.AddTag(TAG_Ability_Movement_Sprint);
}

void UGA_FireWeapon::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	const uint32 Started = ++ActivationSerial;
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (IsActive() && ActivationSerial == Started)
	{
		TryFire(EShotTrigger::Press);
	}
}

void UGA_FireWeapon::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (FireDelayTask != nullptr)
	{
		FireDelayTask->EndTask();
		FireDelayTask = nullptr;
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_FireWeapon::TryFire(EShotTrigger Trigger)
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetAvatarActorFromActorInfo());
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	UShooterWeaponInstance* Weapon = Cast<UShooterWeaponInstance>(GetCurrentSourceObject());
	const UWeaponDataAsset* Definition = Weapon ? Weapon->GetDefinition() : nullptr;
	if (!Pawn || !ASC || !Definition || !Definition->FireConfig.DamageEffectClass
		|| !FMath::IsFinite(Definition->FireConfig.FireInterval) || Definition->FireConfig.FireInterval <= 0.f)
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return;
	}

	const UShooterWeaponEquipmentComponent* Equipment = Pawn->GetWeaponEquipmentComponent();
	const UShooterCombatComponent* Combat = Pawn->GetCombatComponent();
	UShooterInventoryComponent* Inventory = Pawn->GetInventoryComponent();
	const auto CanFire = [&]()
	{
		const FGameplayAbilitySpec* Spec = Equipment->GetReadyFireSpec(*ASC);
		return Spec && Spec->Handle == CurrentSpecHandle && Spec->SourceObject.Get() == Weapon
			&& Combat->IsFireInputPressed() && !Combat->IsWeaponInteractionBlocked() && !Combat->IsReloading();
	};
	if (!CanFire() || Weapon->GetCurrentMagazineAmmo() <= 0)
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return;
	}

	const double Remaining = Weapon->GetRemainingFireDelay(GetWorld()->GetTimeSeconds());
	if (Remaining > 0.0)
	{
		// Only an already accepted hold may wait for the deadline.
		if (Trigger == EShotTrigger::Repeat)
		{
			QueueNextShot(static_cast<float>(Remaining));
		}
		else
		{
			CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		}
		return;
	}

	const uint32 Started = ActivationSerial;
	CostGameplayEffectClass = FireCostGameplayEffectClass;
	CooldownGameplayEffectClass = FireCooldownGameplayEffectClass;
	const bool bCommitted = CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo);
	if (!IsActive() || ActivationSerial != Started)
	{
		return;
	}

	// GAS callbacks can change possession, equipment or match state.
	if (!bCommitted || !CanFire() || !Inventory->TryCommitShot(*Weapon))
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return;
	}

	AShooterWeaponEquipmentActor* Presentation = Equipment->GetEquippedWeapon();
	FireHitscanShot(Pawn, IsValid(Presentation) ? Presentation : nullptr, ASC, Definition->FireConfig);
	if (!IsActive() || ActivationSerial != Started)
	{
		return;
	}
	if (!CanFire() || Weapon->GetCurrentMagazineAmmo() == 0)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}
	QueueNextShot(static_cast<float>(Weapon->GetRemainingFireDelay(GetWorld()->GetTimeSeconds())));
}

void UGA_FireWeapon::QueueNextShot(float FireInterval)
{
	FireDelayTask = UAbilityTask_WaitDelay::WaitDelay(this, FireInterval);
	if (FireDelayTask == nullptr)
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return;
	}

	FireDelayTask->OnFinish.AddDynamic(this, &UGA_FireWeapon::HandleRepeatedFire);
	FireDelayTask->ReadyForActivation();
}

void UGA_FireWeapon::FireHitscanShot(
	APawn* ShooterPawn,
	AShooterWeaponEquipmentActor* EquippedWeaponActor,
	UAbilitySystemComponent* SourceAbilitySystem,
	const FWeaponFireConfig& FireConfig)
{
	const UWorld* World = GetWorld();
	if (World == nullptr || ShooterPawn == nullptr || SourceAbilitySystem == nullptr)
	{
		return;
	}

	const AController* Controller = ShooterPawn->GetController();
	if (Controller == nullptr)
	{
		return;
	}

	FHitResult Hit;
	const bool bHit = TraceWeaponHit(
		*World, *ShooterPawn, *Controller, EquippedWeaponActor,
		FireConfig.AimTraceDistance, Hit);

	if (EquippedWeaponActor)
	{
		ExecuteFireCue(ShooterPawn, EquippedWeaponActor, SourceAbilitySystem, EquippedWeaponActor->GetMuzzleTransform().GetLocation());
	}

	if (bHit)
	{
		ResolveWeaponHit(*ShooterPawn, EquippedWeaponActor, *SourceAbilitySystem, FireConfig, Hit);
	}
}

void UGA_FireWeapon::ExecuteFireCue(
	APawn* ShooterPawn,
	AShooterWeaponEquipmentActor* EquippedWeaponActor,
	UAbilitySystemComponent* SourceAbilitySystem,
	const FVector& MuzzleLocation) const
{
	if (ShooterPawn == nullptr || SourceAbilitySystem == nullptr)
	{
		return;
	}

	FGameplayCueParameters FireCueParameters;
	FireCueParameters.Instigator = ShooterPawn;
	FireCueParameters.EffectCauser = EquippedWeaponActor;
	FireCueParameters.SourceObject = EquippedWeaponActor;
	FireCueParameters.Location = MuzzleLocation;
	SourceAbilitySystem->ExecuteGameplayCue(TAG_GameplayCue_Weapon_Fire, FireCueParameters);
}

void UGA_FireWeapon::HandleRepeatedFire()
{
	FireDelayTask = nullptr;
	TryFire(EShotTrigger::Repeat);
}
