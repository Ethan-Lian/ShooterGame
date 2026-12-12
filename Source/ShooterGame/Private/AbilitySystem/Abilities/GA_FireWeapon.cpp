#include "AbilitySystem/Abilities/GA_FireWeapon.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Interfaces/ShooterEquipmentInterface.h"
#include "Weapon/ShooterWeaponEquipmentActor.h"
#include "Weapon/ShooterWeaponInstance.h"
#include "Weapon/WeaponDataAsset.h"
#include "ShooterGame.h"
#include "Engine/World.h"
#include "Interfaces/ShooterCombatInterface.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterInventoryComponent.h"
#include "GameplayCueManager.h"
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
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	float FireInterval = 0.f;
	if (FireSingleShot(FireInterval) && IsActive())
	{
		QueueNextShot(FireInterval);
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

bool UGA_FireWeapon::CommitFireShot()
{
	CostGameplayEffectClass = FireCostGameplayEffectClass;
	CooldownGameplayEffectClass = FireCooldownGameplayEffectClass;

	FGameplayTagContainer FailureTags;
	if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, &FailureTags))
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return false;
	}

	return true;
}

bool UGA_FireWeapon::FireSingleShot(float& OutFireInterval)
{
	APawn* ShooterPawn = Cast<APawn>(GetAvatarActorFromActorInfo());
	const IShooterEquipmentInterface* EquipmentOwner = Cast<IShooterEquipmentInterface>(ShooterPawn);
	const UShooterWeaponEquipmentComponent* Equipment = EquipmentOwner != nullptr ? EquipmentOwner->GetShooterWeaponEquipmentComponent() : nullptr;
	UShooterInventoryComponent* Inventory = EquipmentOwner != nullptr ? EquipmentOwner->GetShooterInventoryComponent() : nullptr;
	const UShooterWeaponInstance* Weapon = Equipment != nullptr ? Equipment->GetEquippedWeaponInstance() : nullptr;
	const UWeaponDataAsset* WeaponDefinition = Weapon != nullptr ? Weapon->GetDefinition() : nullptr;
	AShooterWeaponEquipmentActor* EquippedWeaponActor = Equipment != nullptr ? Equipment->GetEquippedWeapon() : nullptr;
	UAbilitySystemComponent* SourceAbilitySystem = GetAbilitySystemComponentFromActorInfo();
	if (ShooterPawn == nullptr
		|| WeaponDefinition == nullptr
		|| EquippedWeaponActor == nullptr
		|| EquippedWeaponActor->GetWeaponDefinition() != WeaponDefinition
		|| SourceAbilitySystem == nullptr)
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return false;
	}

	const int32 ItemId = Weapon->GetItemId();
	const FWeaponFireConfig& FireConfig = WeaponDefinition->FireConfig;
	if (FireConfig.DamageEffectClass == nullptr)
	{
		UE_LOG(LogShooterGame, Warning, TEXT("%s cannot fire because its weapon config is incomplete."), *ShooterPawn->GetName());
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return false;
	}

	const IShooterCombatInterface* CombatOwner = Cast<IShooterCombatInterface>(ShooterPawn);
	const UShooterCombatComponent* Combat = CombatOwner != nullptr ? CombatOwner->GetShooterCombatComponent() : nullptr;
	if (Weapon->GetCurrentMagazineAmmo() <= 0 || (Combat != nullptr && (Combat->IsWeaponInteractionBlocked() || Combat->IsReloading())))
	{
		CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		return false;
	}
	if (!CommitFireShot())
	{
		return false;
	}
	// Commit can invoke GAS callbacks. Resolve the weapon by id again when consuming ammo.
	if (!IsActive() || GetAvatarActorFromActorInfo() != ShooterPawn
		|| Equipment->GetEquippedItemId() != ItemId || Equipment->GetEquippedWeapon() != EquippedWeaponActor
		|| (Combat != nullptr && (Combat->IsWeaponInteractionBlocked() || Combat->IsReloading()))
		|| !Inventory->ConsumeMagazineRound(ItemId))
	{
		if (IsActive())
		{
			CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
		}
		return false;
	}

	const FTransform MuzzleTransform = EquippedWeaponActor->GetMuzzleTransform();
	OutFireInterval = FireConfig.FireInterval;

	FireHitscanShot(ShooterPawn, EquippedWeaponActor, SourceAbilitySystem, FireConfig, MuzzleTransform);
	return true;
}

void UGA_FireWeapon::QueueNextShot(float FireInterval)
{
	if (FireDelayTask != nullptr)
	{
		FireDelayTask->EndTask();
		FireDelayTask = nullptr;
	}

	FireDelayTask = UAbilityTask_WaitDelay::WaitDelay(this, FMath::Max(0.01f, FireInterval));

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
	const FWeaponFireConfig& FireConfig,
	const FTransform& MuzzleTransform)
{
	// 1.Line Trace to collect hitResult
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

	// 2.Broadcast fire cue
	ExecuteFireCue(ShooterPawn, EquippedWeaponActor, SourceAbilitySystem, MuzzleTransform.GetLocation());

	// 3.Resolve HitResults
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

	float FireInterval = 0.f;

	if (FireSingleShot(FireInterval) && IsActive())
	{
		QueueNextShot(FireInterval);
	}
}
