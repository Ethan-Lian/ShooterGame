#pragma once

#include "GameplayAbilitySpecHandle.h"
#include "GameplayPrediction.h"
#include "ShooterShot.generated.h"

USTRUCT()
struct FShooterShotRequest
{
	GENERATED_BODY()

	UPROPERTY()
	FGameplayAbilitySpecHandle SpecHandle;

	UPROPERTY()
	int32 ItemId = INDEX_NONE;

	UPROPERTY()
	FPredictionKey ActivationKey;

	// Monotonic within a grant, including subsequent presses.
	UPROPERTY()
	uint32 ShotId = 0;
};

UENUM()
enum class EShooterShotResult : uint8
{
	Rejected,
	RateLimited,
	Accepted
};

USTRUCT()
struct FShooterShotSnapshot
{
	GENERATED_BODY()

	UPROPERTY()
	uint32 ProcessedThrough = 0;

	UPROPERTY()
	int32 Ammo = 0;

	UPROPERTY()
	uint32 MagazineRevision = 0;

	UPROPERTY()
	EShooterShotResult Result = EShooterShotResult::Rejected;
};
