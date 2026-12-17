#include "AbilitySystem/Abilities/GA_FireWeapon.h"
#include "AbilitySystem/ShooterGameplayTags.h"
#include "AbilitySystem/ShooterAbilitySystemComponent.h"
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
#include "TimerManager.h"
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
		FGameplayAbilitySpecHandle FireHandle,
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
		const float HealthBefore = TargetASC->GetNumericAttribute(UCombatAttributeSet::GetHealthAttribute());
		const TWeakObjectPtr<AShooterPlayerController> AttackerController =
			Cast<AShooterPlayerController>(ShooterPawn.GetController());

		const FActiveGameplayEffectHandle Applied = SourceASC.ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);

		UE_LOG(LogShooterGame, Verbose, TEXT("Damage target=%s applied=%d health=%.1f->%.1f"),
			*GetNameSafe(HitActor), Applied.WasSuccessfullyApplied(), HealthBefore,
			TargetASC->GetNumericAttribute(UCombatAttributeSet::GetHealthAttribute()));
		if (HealthBefore > 0.f && Applied.WasSuccessfullyApplied() && AttackerController.IsValid())
		{
			AttackerController->ClientConfirmHit(FireHandle);
		}
	}
}

UGA_FireWeapon::UGA_FireWeapon()
{
	ActivationOwnedTags.AddTag(TAG_State_Weapon_Firing);
	FGameplayTagContainer AbilityTagContainer;
	AbilityTagContainer.AddTag(TAG_Ability_Weapon_Fire);
	SetAssetTags(AbilityTagContainer);
	CancelAbilitiesWithTag.AddTag(TAG_Ability_Movement_Sprint);
	BlockAbilitiesWithTag.AddTag(TAG_Ability_Movement_Sprint);
}

bool UGA_FireWeapon::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	const APlayerCharacter* Pawn = CastChecked<APlayerCharacter>(ActorInfo->AvatarActor.Get());
	const UShooterWeaponEquipmentComponent* Equipment = Pawn->GetWeaponEquipmentComponent();
	const UShooterWeaponInstance* Weapon = Equipment->GetEquippedWeaponInstance();
	const FWeaponFireConfig& Config = Weapon->GetDefinition()->FireConfig;
	return Config.DamageEffectClass && FMath::IsFinite(Config.FireInterval) && Config.FireInterval > 0.f
		&& Equipment->GetDisplayAmmo(*Weapon) > 0;
}

void UGA_FireWeapon::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	const uint32 Started = ++ActivationSerial;
	bHasAcceptedShotThisPress = false;

	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	if (!IsActive() || ActivationSerial != Started)
	{
		return;
	}
	WaitForRelease();
	if (!IsActive() || ActivationSerial != Started)
	{
		return;
	}
	if (IsPredictingClient())
	{
		PredictShot();
	}
}

void UGA_FireWeapon::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (DeferredShot)
	{
		GetWorld()->GetTimerManager().ClearTimer(DeferredShotTimer);
		const FShooterShotRequest Request = *DeferredShot;
		DeferredShot.Reset();
		// No other shot can advance the magazine while this request is pending.
		LastSnapshot.ProcessedThrough = Request.ShotId;
		LastSnapshot.Result = EShooterShotResult::Rejected;
		UE_LOG(LogShooterGame, Verbose, TEXT("Cancel deferred spec=%s shot=%u ammo=%d"),
			*Request.SpecHandle.ToString(), Request.ShotId, LastSnapshot.Ammo);
		CastChecked<UShooterAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get())->ClientResolveShot(Request, LastSnapshot);
	}
	if (FireDelayTask != nullptr)
	{
		FireDelayTask->EndTask();
		FireDelayTask = nullptr;
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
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

	// The activation key only predicts the hold. Impacts and damage are authoritative.
	FScopedPredictionWindow AuthorityWindow(SourceAbilitySystem, FPredictionKey(), false);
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
		ResolveWeaponHit(*ShooterPawn, EquippedWeaponActor, *SourceAbilitySystem, CurrentSpecHandle, FireConfig, Hit);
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
	if (!ShooterPawn->HasAuthority())
	{
		SourceAbilitySystem->InvokeGameplayCueEvent(TAG_GameplayCue_Weapon_Fire, EGameplayCueEvent::Executed, FireCueParameters);
		return;
	}

	// Only the muzzle was predicted. The originating client skips the echo; observers still play it.
	FScopedPredictionWindow MuzzleWindow(SourceAbilitySystem, CurrentActivationInfo.GetActivationPredictionKey(), false);
	SourceAbilitySystem->ExecuteGameplayCue(TAG_GameplayCue_Weapon_Fire, FireCueParameters);
}

void UGA_FireWeapon::HandleRepeatedFire()
{
	FireDelayTask = nullptr;
	PredictShot();
}

void UGA_FireWeapon::PredictShot()
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetAvatarActorFromActorInfo());
	UShooterAbilitySystemComponent* ASC = Cast<UShooterAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo());
	const UShooterWeaponInstance* Weapon = Cast<UShooterWeaponInstance>(GetCurrentSourceObject());
	if (!Pawn || !ASC || !Weapon || !IsCurrentWeapon(CurrentSpecHandle, CurrentActorInfo)
		|| Pawn->GetCombatComponent()->IsReloading())
	{
		return;
	}

	const float Interval = Weapon->GetDefinition()->FireConfig.FireInterval;
	if (!FMath::IsFinite(Interval) || Interval <= 0.f || GetDisplayAmmo(*Weapon) <= 0)
	{
		return;
	}

	FShooterShotRequest Request;
	Request.SpecHandle = CurrentSpecHandle;
	Request.ItemId = Weapon->GetItemId();
	Request.ActivationKey = CurrentActivationInfo.GetActivationPredictionKey();
	Request.ShotId = NextShotId++;

	// While requests are in flight, a raw property update has no ShotId watermark.
	if (PendingShots.IsEmpty() && Weapon->GetMagazineRevision() >= LastSnapshot.MagazineRevision)
	{
		LastSnapshot.Ammo = Weapon->GetCurrentMagazineAmmo();
		LastSnapshot.MagazineRevision = Weapon->GetMagazineRevision();
	}
	PendingShots.Add(Request.ShotId);
	DisplayAmmo = ReconcileMagazine(LastSnapshot, PendingShots);
	UE_LOG(LogShooterGame, Verbose, TEXT("Predict item=%d spec=%s key=%s shot=%u pending=%d HUD=%d"),
		Request.ItemId, *Request.SpecHandle.ToString(), *Request.ActivationKey.ToString(), Request.ShotId, PendingShots.Num(), DisplayAmmo);
	ASC->ServerSubmitShot(Request);

	const uint32 Started = ActivationSerial;
	if (AShooterWeaponEquipmentActor* Actor = Pawn->GetEquippedWeapon(); IsValid(Actor))
	{
		ExecuteFireCue(Pawn, Actor, ASC, Actor->GetMuzzleTransform().GetLocation());
	}
	if (IsActive() && ActivationSerial == Started)
	{
		QueueNextShot(Interval);
	}
}

void UGA_FireWeapon::ProcessShotRequest(
	const FShooterShotRequest& Request, const UShooterWeaponInstance& Weapon, UShooterAbilitySystemComponent& ASC)
{
	// Reliable, ordered on the ASC. The watermark belongs to the grant, not the press.
	if (Request.ShotId <= LastSnapshot.ProcessedThrough || (DeferredShot && Request.ShotId <= DeferredShot->ShotId))
	{
		return;
	}

	// Two arrivals in the same interval: settle the older one first, never build a backlog.
	if (DeferredShot)
	{
		GetWorld()->GetTimerManager().ClearTimer(DeferredShotTimer);
		const FShooterShotRequest Older = *DeferredShot;
		DeferredShot.Reset();
		ResolveAndReply(Older, Weapon, ASC);
	}

	const double Delay = Weapon.GetRemainingFireDelay(ASC.GetWorld()->GetTimeSeconds());
	if (Delay > 0.0 && IsActive() && bHasAcceptedShotThisPress && Request.ActivationKey.IsValidKey()
		&& Request.ActivationKey == CurrentActivationInfo.GetActivationPredictionKey())
	{
		DeferredShot = Request;
		UE_LOG(LogShooterGame, Verbose, TEXT("Defer spec=%s shot=%u delay=%.6f"),
			*Request.SpecHandle.ToString(), Request.ShotId, Delay);
		GetWorld()->GetTimerManager().SetTimer(DeferredShotTimer, this, &ThisClass::FinishDeferredShot, static_cast<float>(Delay));
		return;
	}
	ResolveAndReply(Request, Weapon, ASC);
}

void UGA_FireWeapon::FinishDeferredShot()
{
	const FShooterShotRequest Request = *DeferredShot;
	DeferredShot.Reset();
	// Timer and world ticks can straddle the deadline. Recheck it and the active grant.
	ProcessShotRequest(Request, *CastChecked<UShooterWeaponInstance>(GetCurrentSourceObject()),
		*CastChecked<UShooterAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo()));
}

void UGA_FireWeapon::ResolveAndReply(
	const FShooterShotRequest& Request, const UShooterWeaponInstance& Weapon, UShooterAbilitySystemComponent& ASC)
{
	const uint32 Started = ActivationSerial;
	const bool bSamePress = IsActive() && Request.ActivationKey.IsValidKey()
		&& Request.ActivationKey == CurrentActivationInfo.GetActivationPredictionKey();
	const int32 AmmoBefore = Weapon.GetCurrentMagazineAmmo();
	const EShooterShotResult Result = bSamePress ? ResolveRequestedShot(Request) : EShooterShotResult::Rejected;
	LastSnapshot.ProcessedThrough = Request.ShotId;
	LastSnapshot.Ammo = Weapon.GetCurrentMagazineAmmo();
	LastSnapshot.MagazineRevision = Weapon.GetMagazineRevision();
	LastSnapshot.Result = Result;
	UE_LOG(LogShooterGame, Verbose, TEXT("Resolve item=%d spec=%s key=%s shot=%u result=%s ammo=%d revision=%u pawn=%s time=%.9f next=%.9f before=%d samePress=%d"),
		Request.ItemId, *Request.SpecHandle.ToString(), *Request.ActivationKey.ToString(), Request.ShotId,
		*UEnum::GetValueAsString(Result), LastSnapshot.Ammo, LastSnapshot.MagazineRevision,
		*GetNameSafe(ASC.GetAvatarActor()), ASC.GetWorld()->GetTimeSeconds(), Weapon.GetNextAllowedFireTime(), AmmoBefore, bSamePress);
	ASC.ClientResolveShot(Request, LastSnapshot);
	if (bSamePress && IsActive() && ActivationSerial == Started)
	{
		if (Result == EShooterShotResult::Accepted)
		{
			APlayerCharacter* Pawn = CastChecked<APlayerCharacter>(GetAvatarActorFromActorInfo());
			FireHitscanShot(Pawn, Pawn->GetEquippedWeapon(), GetAbilitySystemComponentFromActorInfo(), Weapon.GetDefinition()->FireConfig);
		}
		// Jitter may compress consecutive arrivals. Drop an early shot without terminating the hold.
		if (IsActive() && ActivationSerial == Started && Result != EShooterShotResult::RateLimited
			&& (Result != EShooterShotResult::Accepted || LastSnapshot.Ammo == 0))
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, Result != EShooterShotResult::Accepted);
		}
	}
}

void UGA_FireWeapon::ReceiveShotSnapshot(const FShooterShotRequest& Request, const FShooterShotSnapshot& Snapshot)
{
	// Even after release an older press may still have unacknowledged requests.
	if (Snapshot.ProcessedThrough <= LastSnapshot.ProcessedThrough || !PendingShots.Contains(Request.ShotId))
	{
		return;
	}
	LastSnapshot = Snapshot;
	DisplayAmmo = ReconcileMagazine(LastSnapshot, PendingShots);

	UE_LOG(LogShooterGame, Verbose, TEXT("Reconcile item=%d spec=%s through=%u ammo=%d pending=%d HUD=%d active=%d"),
		Request.ItemId, *Request.SpecHandle.ToString(), Snapshot.ProcessedThrough, Snapshot.Ammo, PendingShots.Num(), DisplayAmmo, IsActive());

	// A delayed rejection may restore ammo after the repeat task already saw a predicted empty magazine.
	if (Snapshot.Result == EShooterShotResult::RateLimited && !FireDelayTask && IsActive()
		&& Request.ActivationKey == CurrentActivationInfo.GetActivationPredictionKey()
		&& DisplayAmmo > 0 && IsCurrentWeapon(CurrentSpecHandle, CurrentActorInfo))
	{
		const UShooterWeaponInstance* Weapon = CastChecked<UShooterWeaponInstance>(GetCurrentSourceObject());
		QueueNextShot(Weapon->GetDefinition()->FireConfig.FireInterval);
	}
}

int32 UGA_FireWeapon::GetDisplayAmmo(const UShooterWeaponInstance& Weapon) const
{
	if (!PendingShots.IsEmpty() || LastSnapshot.MagazineRevision > Weapon.GetMagazineRevision())
	{
		return DisplayAmmo;
	}
	return Weapon.GetCurrentMagazineAmmo();
}

EShooterShotResult UGA_FireWeapon::ResolveRequestedShot(const FShooterShotRequest& Request)
{
	APlayerCharacter* Pawn = Cast<APlayerCharacter>(GetAvatarActorFromActorInfo());
	UShooterWeaponInstance* Weapon = Cast<UShooterWeaponInstance>(GetCurrentSourceObject());
	if (!Pawn || !Pawn->HasAuthority() || !Weapon)
	{
		return EShooterShotResult::Rejected;
	}

	const uint32 Started = ActivationSerial;
	const auto CanSubmit = [&]()
	{
		return IsActive() && ActivationSerial == Started && Request.SpecHandle == CurrentSpecHandle
			&& Request.ItemId == Weapon->GetItemId() && GetCurrentSourceObject() == Weapon
			&& GetAvatarActorFromActorInfo() == Pawn && IsCurrentWeapon(CurrentSpecHandle, CurrentActorInfo)
			&& !Pawn->GetCombatComponent()->IsReloading();
	};
	if (!CanSubmit() || Weapon->GetCurrentMagazineAmmo() <= 0)
	{
		return EShooterShotResult::Rejected;
	}

	// An early repeat can be caused by jitter. A new press cannot bypass the item's deadline.
	if (Weapon->GetRemainingFireDelay(GetWorld()->GetTimeSeconds()) > 0.0)
	{
		UE_LOG(LogShooterGame, Verbose, TEXT("Early shot=%u repeat=%d"), Request.ShotId, bHasAcceptedShotThisPress);
		return bHasAcceptedShotThisPress ? EShooterShotResult::RateLimited : EShooterShotResult::Rejected;
	}

	const bool bCommitted = CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo);
	// A synchronous GAS callback may have replaced the avatar, grant or activation.
	if (!bCommitted || !CanSubmit())
	{
		return EShooterShotResult::Rejected;
	}

	UShooterInventoryComponent* Inventory = Pawn->GetInventoryComponent();
	if (!Inventory || !Inventory->TryCommitShot(*Weapon))
	{
		return EShooterShotResult::Rejected;
	}
	bHasAcceptedShotThisPress = true;
	return EShooterShotResult::Accepted;
}

int32 UGA_FireWeapon::ReconcileMagazine(const FShooterShotSnapshot& Snapshot, TArray<uint32>& Pending)
{
	// The server's ammo already accounts for all decisions through the watermark, including rejections.
	Pending.RemoveAll([&Snapshot](uint32 ShotId)
	{
		return ShotId <= Snapshot.ProcessedThrough;
	});
	return FMath::Max(0, Snapshot.Ammo - Pending.Num());
}
