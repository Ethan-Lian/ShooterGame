#include "HUD/ShooterAmmoWidget.h"

#include "Character/PlayerCharacter.h"
#include "Components/Border.h"
#include "Components/ShooterCombatComponent.h"
#include "Components/ShooterPawnExtensionComponent.h"
#include "Components/ShooterWeaponEquipmentComponent.h"
#include "Components/TextBlock.h"
#include "HUD/ShooterHUDStyle.h"
#include "ShooterGame.h"
#include "Weapon/ShooterWeaponInstance.h"

void UShooterAmmoWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (AmmoPanel == nullptr || AmmoCountText == nullptr || ReloadHintText == nullptr)
	{
		UE_LOG(LogShooterGame, Warning,
			TEXT("%s requires Blueprint widgets named AmmoPanel, AmmoCountText and ReloadHintText."), *GetName());
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	AmmoPanel->SetBrushColor(FLinearColor::Transparent);
	ShooterHUDStyle::StyleText(AmmoCountText, 36, TEXT("Bold"));
	ShooterHUDStyle::StyleText(ReloadHintText, 12, TEXT("Bold"), ShooterHUDStyle::Cyan);
	AmmoCountText->SetJustification(ETextJustify::Right);
	ReloadHintText->SetJustification(ETextJustify::Right);
	RefreshAmmoDisplay();
}

void UShooterAmmoWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshAmmoDisplay();
}

void UShooterAmmoWidget::RefreshAmmoDisplay()
{
	if (AmmoPanel == nullptr || AmmoCountText == nullptr || ReloadHintText == nullptr)
	{
		return;
	}

	const APlayerCharacter* Pawn = GetOwningPlayerPawn<APlayerCharacter>();
	const UShooterPawnExtensionComponent* Extension = Pawn != nullptr ? Pawn->GetPawnExtensionComponent() : nullptr;
	const UShooterCombatComponent* Combat = Pawn != nullptr ? Pawn->GetCombatComponent() : nullptr;
	const UShooterWeaponEquipmentComponent* Equipment = Pawn != nullptr ? Pawn->GetWeaponEquipmentComponent() : nullptr;
	const UShooterWeaponInstance* Weapon = Equipment != nullptr ? Equipment->GetEquippedWeaponInstance() : nullptr;
	const bool bShowAmmo = Extension != nullptr && Extension->IsGameplayReady()
		&& Combat != nullptr && !Combat->IsWeaponInteractionBlocked()
		&& Weapon != nullptr && Weapon->GetDefinition() != nullptr;

	// Hide only the panel so polling continues while possession/replication catches up.
	AmmoPanel->SetVisibility(bShowAmmo ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	if (!bShowAmmo)
	{
		return;
	}

	const bool bReloading = Combat->IsReloading();
	const int32 MagazineAmmo = Equipment->GetDisplayAmmo(*Weapon);
	const bool bEmpty = MagazineAmmo == 0;
	const FLinearColor AmmoColor = bEmpty ? ShooterHUDStyle::Danger : ShooterHUDStyle::White;
	AmmoCountText->SetText(FText::Format(
		NSLOCTEXT("ShooterHUD", "InfiniteReserveAmmo", "{0} / \u221e"), FText::AsNumber(MagazineAmmo)));
	AmmoCountText->SetColorAndOpacity(FSlateColor(AmmoColor));

	ReloadHintText->SetVisibility(bReloading || bEmpty ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden);
	ReloadHintText->SetText(bReloading
		? NSLOCTEXT("ShooterHUD", "Reloading", "RELOADING...")
		: NSLOCTEXT("ShooterHUD", "ReloadHint", "R  RELOAD"));
	ReloadHintText->SetColorAndOpacity(FSlateColor(bReloading ? ShooterHUDStyle::Cyan : AmmoColor));
}
