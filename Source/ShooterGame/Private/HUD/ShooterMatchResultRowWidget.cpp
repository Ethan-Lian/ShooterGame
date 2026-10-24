#include "HUD/ShooterMatchResultRowWidget.h"

#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Gameplay/ShooterMatchResultTypes.h"
#include "HUD/ShooterHUDStyle.h"

void UShooterMatchResultRowWidget::SetResult(const FShooterMatchResultRow& Result, int32 DisplayIndex, bool bIsLocalPlayer)
{
	ShooterHUDStyle::StyleText(RankText, 18, TEXT("Bold"), ShooterHUDStyle::White);
	ShooterHUDStyle::StyleText(PlayerNameText, 18, TEXT("Regular"), bIsLocalPlayer ? ShooterHUDStyle::Cyan : ShooterHUDStyle::White);
	ShooterHUDStyle::StyleText(ResultScoreText, 22, TEXT("Bold"), bIsLocalPlayer ? ShooterHUDStyle::Cyan : ShooterHUDStyle::White);
	ShooterHUDStyle::StyleText(WinnerText, 11, TEXT("Bold"), ShooterHUDStyle::Warning);
	RankText->SetText(FText::AsNumber(DisplayIndex));
	PlayerNameText->SetText(FText::FromString(Result.PlayerName));
	ResultScoreText->SetText(FText::AsNumber(Result.Score));
	WinnerText->SetText(Result.bIsWinner
		? NSLOCTEXT("ShooterMatch", "Winner", "WINNER") : FText::GetEmpty());
	ResultRowBackground->SetBrushColor(FLinearColor::Transparent);
}
