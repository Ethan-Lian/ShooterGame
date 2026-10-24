#include "HUD/ShooterHealthWidget.h"

#include "Components/ProgressBar.h"
#include "Components/ShooterHealthComponent.h"
#include "Components/TextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "HUD/ShooterHUDStyle.h"
#include "ShooterGame.h"

void UShooterHealthWidget::InitializeFromHealthComponent(UShooterHealthComponent* InHealthComponent)
{
	if (ObservedHealthComponent.Get() == InHealthComponent)
	{
		RefreshHealthDisplay();
		return;
	}

	ClearHealthBinding();
	ObservedHealthComponent = InHealthComponent;

	if (InHealthComponent != nullptr)
	{
		InHealthComponent->OnHealthChanged.AddUniqueDynamic(this, &UShooterHealthWidget::HandleHealthChanged);
	}

	RefreshHealthDisplay();
}

void UShooterHealthWidget::ClearHealthBinding()
{
	if (UShooterHealthComponent* HealthComponent = ObservedHealthComponent.Get())
	{
		HealthComponent->OnHealthChanged.RemoveDynamic(this, &UShooterHealthWidget::HandleHealthChanged);
	}

	ObservedHealthComponent.Reset();
}

void UShooterHealthWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!HasRequiredBindings())
	{
		UE_LOG(LogShooterGame, Warning,
			TEXT("%s requires Blueprint widgets named HealthProgressBar and HealthPercentText."), *GetName());
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	ShooterHUDStyle::StyleText(HealthPercentText, 36, TEXT("Bold"));
	FProgressBarStyle BarStyle;
	BarStyle.SetBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(0.8f, 0.95f, 1.f, 0.22f), 3.f));
	BarStyle.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White, 3.f));
	HealthProgressBar->SetWidgetStyle(BarStyle);
	HealthProgressBar->SetBarFillStyle(EProgressBarFillStyle::Scale);
	HealthProgressBar->SetBorderPadding(FVector2D::ZeroVector);

	RefreshHealthDisplay();
}

void UShooterHealthWidget::NativeDestruct()
{
	ClearHealthBinding();
	Super::NativeDestruct();
}

void UShooterHealthWidget::RefreshHealthDisplay()
{
	if (!HasRequiredBindings())
	{
		return;
	}

	const UShooterHealthComponent* HealthComponent = ObservedHealthComponent.Get();
	const float NormalizedHealth = HealthComponent != nullptr
		? FMath::Clamp(HealthComponent->GetHealthNormalized(), 0.f, 1.f)
		: 0.f;
	const int32 HealthPercent = FMath::RoundToInt(NormalizedHealth * 100.f);

	HealthProgressBar->SetPercent(NormalizedHealth);
	const FLinearColor HealthColor = NormalizedHealth <= 0.25f ? ShooterHUDStyle::Danger : ShooterHUDStyle::Cyan;
	HealthProgressBar->SetFillColorAndOpacity(HealthColor);
	HealthPercentText->SetColorAndOpacity(FSlateColor(NormalizedHealth <= 0.25f ? HealthColor : ShooterHUDStyle::White));
	HealthPercentText->SetText(FText::AsNumber(HealthPercent));
}

void UShooterHealthWidget::HandleHealthChanged(float OldValue, float NewValue)
{
	RefreshHealthDisplay();
}

bool UShooterHealthWidget::HasRequiredBindings() const
{
	return HealthProgressBar != nullptr && HealthPercentText != nullptr;
}
