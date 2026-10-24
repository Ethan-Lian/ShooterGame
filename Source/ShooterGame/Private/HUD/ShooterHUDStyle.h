#pragma once

#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

namespace ShooterHUDStyle
{

inline const FLinearColor White(0.94f, 0.98f, 1.f);
inline const FLinearColor Cyan(0.12f, 0.88f, 0.82f);
inline const FLinearColor Orange(1.f, 0.42f, 0.16f);
inline const FLinearColor Warning(1.f, 0.75f, 0.2f);
inline const FLinearColor Danger(1.f, 0.18f, 0.16f);

inline void StyleText(UTextBlock* Text, int32 Size, const FName Typeface, const FLinearColor& Color = White)
{
	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
	Font.OutlineSettings.OutlineSize = 1;
	Font.OutlineSettings.OutlineColor = FLinearColor(0.02f, 0.05f, 0.07f, 0.65f);
	Text->SetFont(Font);
	Text->SetColorAndOpacity(FSlateColor(Color));
	Text->SetShadowColorAndOpacity(FLinearColor(0.02f, 0.04f, 0.06f, 0.35f));
	Text->SetShadowOffset(FVector2D(0.f, 1.f));
}

}
