#include "HUD/ShooterCombatFeedbackWidget.h"

#include "Components/ShooterHealthComponent.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
	constexpr float HitFeedbackDuration = 0.16f;
	constexpr float DamageFeedbackDuration = 0.45f;
	constexpr float KillNotificationDuration = 3.f;

	void DrawCenteredText(const FGeometry& Geometry, FSlateWindowElementList& Elements,
		int32 LayerId, const FText& Text, const FVector2D& Center, int32 FontSize, const FLinearColor& Color)
	{
		FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), FontSize);
		Font.OutlineSettings.OutlineSize = 1;
		Font.OutlineSettings.OutlineColor = FLinearColor(0.01f, 0.02f, 0.03f, Color.A * 0.9f);
		const FVector2D TextSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font);
		FSlateDrawElement::MakeText(Elements, LayerId,
			Geometry.ToPaintGeometry(TextSize, FSlateLayoutTransform(Center - TextSize * 0.5f)),
			Text, Font, ESlateDrawEffect::None, Color);
	}
}

void UShooterCombatFeedbackWidget::InitializeFromHealthComponent(UShooterHealthComponent* InHealthComponent)
{
	if (ObservedHealthComponent.Get() == InHealthComponent)
	{
		return;
	}

	ClearHealthBinding();
	ObservedHealthComponent = InHealthComponent;
	if (InHealthComponent != nullptr)
	{
		InHealthComponent->OnHealthChanged.AddUniqueDynamic(this, &ThisClass::HandleHealthChanged);
	}
}

void UShooterCombatFeedbackWidget::ClearHealthBinding()
{
	if (UShooterHealthComponent* HealthComponent = ObservedHealthComponent.Get())
	{
		HealthComponent->OnHealthChanged.RemoveDynamic(this, &ThisClass::HandleHealthChanged);
	}
	ObservedHealthComponent.Reset();
	ResetFeedback();
}

void UShooterCombatFeedbackWidget::SetFeedbackSounds(USoundBase* InHitConfirmSound, USoundBase* InDamageTakenSound)
{
	HitConfirmSound = InHitConfirmSound;
	DamageTakenSound = InDamageTakenSound;
}

void UShooterCombatFeedbackWidget::NotifyConfirmedHit()
{
	if (!IsVisible())
	{
		return;
	}
	HitFeedbackRemaining = HitFeedbackDuration;
	if (HitConfirmSound != nullptr)
	{
		UGameplayStatics::PlaySound2D(this, HitConfirmSound, 0.6f);
	}
	InvalidateLayoutAndVolatility();
}

void UShooterCombatFeedbackWidget::ResetFeedback()
{
	KillNotifications.Reset();
	HitFeedbackRemaining = 0.f;
	DamageFeedbackRemaining = 0.f;
	DamageFeedbackStrength = 0.f;
	DamageSoundCooldown = 0.f;
	InvalidateLayoutAndVolatility();
}

void UShooterCombatFeedbackWidget::NotifyConfirmedKill(const FString& VictimName)
{
	if (!IsVisible())
	{
		return;
	}
	if (KillNotifications.Num() == 3)
	{
		KillNotifications.RemoveAt(0);
	}
	KillNotifications.Add({ FText::Format(NSLOCTEXT("ShooterCombat", "KillConfirmed", "你已击杀了{0}"),
		FText::FromString(VictimName)), KillNotificationDuration });
	InvalidateLayoutAndVolatility();
}

void UShooterCombatFeedbackWidget::NativeConstruct()
{
	Super::NativeConstruct();
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UShooterCombatFeedbackWidget::NativeDestruct()
{
	ClearHealthBinding();
	Super::NativeDestruct();
}

void UShooterCombatFeedbackWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	DamageSoundCooldown = FMath::Max(0.f, DamageSoundCooldown - InDeltaTime);
	const bool bHadKillNotifications = !KillNotifications.IsEmpty();
	for (FKillNotification& Notification : KillNotifications)
	{
		Notification.Remaining -= InDeltaTime;
	}
	KillNotifications.RemoveAll([](const FKillNotification& Notification) { return Notification.Remaining <= 0.f; });
	if (HitFeedbackRemaining > 0.f || DamageFeedbackRemaining > 0.f || bHadKillNotifications)
	{
		HitFeedbackRemaining = FMath::Max(0.f, HitFeedbackRemaining - InDeltaTime);
		DamageFeedbackRemaining = FMath::Max(0.f, DamageFeedbackRemaining - InDeltaTime);
		InvalidateLayoutAndVolatility();
	}
}

void UShooterCombatFeedbackWidget::HandleHealthChanged(float OldValue, float NewValue)
{
	if (NewValue >= OldValue || !IsVisible())
	{
		return;
	}
	const UShooterHealthComponent* HealthComponent = ObservedHealthComponent.Get();
	const float MaxHealth = HealthComponent != nullptr ? HealthComponent->GetMaxHealth() : 1.f;
	const float DamageFraction = (OldValue - NewValue) / FMath::Max(1.f, MaxHealth);
	DamageFeedbackStrength = FMath::Clamp(0.18f + DamageFraction * 0.5f, 0.18f, 0.4f);
	DamageFeedbackRemaining = DamageFeedbackDuration;
	if (DamageTakenSound != nullptr && DamageSoundCooldown <= 0.f)
	{
		UGameplayStatics::PlaySound2D(this, DamageTakenSound, 0.65f);
		DamageSoundCooldown = 0.12f;
	}
	InvalidateLayoutAndVolatility();
}

int32 UShooterCombatFeedbackWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const int32 BaseLayer = Super::NativePaint(Args, AllottedGeometry, MyCullingRect,
		OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	const float Opacity = InWidgetStyle.GetColorAndOpacityTint().A;
	if (DamageFeedbackRemaining > 0.f)
	{
		const float EdgeWidth = FMath::Min(Size.X, Size.Y) * 0.13f;
		const float Alpha = DamageFeedbackStrength * FMath::Square(DamageFeedbackRemaining / DamageFeedbackDuration) * Opacity;
		const FLinearColor EdgeColor(0.9f, 0.025f, 0.04f, Alpha);
		const FLinearColor ClearColor(0.9f, 0.025f, 0.04f, 0.f);
		auto DrawEdge = [&](const FVector2D& Position, const FVector2D& Extent, EOrientation Orientation, bool bReverse)
		{
			TArray<FSlateGradientStop> Stops;
			Stops.Emplace(FVector2D::ZeroVector, bReverse ? ClearColor : EdgeColor);
			Stops.Emplace(Extent, bReverse ? EdgeColor : ClearColor);
			FSlateDrawElement::MakeGradient(OutDrawElements, BaseLayer + 1,
				AllottedGeometry.ToPaintGeometry(Extent, FSlateLayoutTransform(Position)), MoveTemp(Stops), Orientation);
		};
		// Slate orientation describes the stop line: vertical stops blend along X.
		DrawEdge(FVector2D::ZeroVector, FVector2D(EdgeWidth, Size.Y), Orient_Vertical, false);
		DrawEdge(FVector2D(Size.X - EdgeWidth, 0.f), FVector2D(EdgeWidth, Size.Y), Orient_Vertical, true);
		DrawEdge(FVector2D::ZeroVector, FVector2D(Size.X, EdgeWidth), Orient_Horizontal, false);
		DrawEdge(FVector2D(0.f, Size.Y - EdgeWidth), FVector2D(Size.X, EdgeWidth), Orient_Horizontal, true);
	}

	if (HitFeedbackRemaining > 0.f)
	{
		const FVector2D Center = Size * 0.5f;
		const FLinearColor Color(1.f, 0.98f, 0.84f, FMath::Min(1.f, HitFeedbackRemaining / 0.06f) * Opacity);
		for (int32 X : { -1, 1 })
		{
			for (int32 Y : { -1, 1 })
			{
				const FVector2D Direction(X, Y);
				const TArray<FVector2D> Points { Center + Direction * 7.f, Center + Direction * 12.f };
				FSlateDrawElement::MakeLines(OutDrawElements, BaseLayer + 2, AllottedGeometry.ToPaintGeometry(),
					Points, ESlateDrawEffect::None, Color, true, 1.8f);
			}
		}
	}
	for (int32 Index = 0; Index < KillNotifications.Num(); ++Index)
	{
		const FKillNotification& Notification = KillNotifications[Index];
		FLinearColor Color(1.f, 0.06f, 0.045f, Opacity * FMath::Min(1.f, Notification.Remaining / 0.4f));
		const float Height = Size.Y - 150.f - (KillNotifications.Num() - 1 - Index) * 32.f;
		DrawCenteredText(AllottedGeometry, OutDrawElements, BaseLayer + 3, Notification.Text,
			FVector2D(Size.X * 0.5f, Height), 20, Color);
	}
	return BaseLayer + 3;
}
