#include "HUD/ShooterSettingsWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "HUD/ShooterHUD.h"
#include "HUD/ShooterHUDStyle.h"
#include "InputCoreTypes.h"
#include "MultiplayerSessionFlowSubsystem.h"
#include "Settings/ShooterLocalSettings.h"

#define LOCTEXT_NAMESPACE "ShooterSettings"

UShooterSettingsWidget::UShooterSettingsWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetIsFocusable(true);
}

void UShooterSettingsWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	ShortcutHint = WidgetTree->ConstructWidget<UTextBlock>();
	ShortcutHint->SetText(LOCTEXT("ShortcutHint", "Esc  /  设置"));
	ShooterHUDStyle::StyleText(ShortcutHint, 14, TEXT("Regular"));
	ShortcutHint->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* HintSlot = Root->AddChildToCanvas(ShortcutHint);
	HintSlot->SetAnchors(FAnchors(1.f, 0.f));
	HintSlot->SetAlignment(FVector2D(1.f, 0.f));
	HintSlot->SetPosition(FVector2D(-28.f, 110.f));
	HintSlot->SetAutoSize(true);

	MenuRoot = WidgetTree->ConstructWidget<UBorder>();
	MenuRoot->SetBrushColor(FLinearColor(0.005f, 0.01f, 0.02f, 0.78f));
	MenuRoot->SetPadding(FMargin(0.f));
	UCanvasPanelSlot* MenuSlot = Root->AddChildToCanvas(MenuRoot);
	MenuSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	MenuSlot->SetOffsets(FMargin(0.f));
	MenuSlot->SetZOrder(1);
	UCanvasPanel* MenuCanvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	MenuRoot->SetContent(MenuCanvas);
	USizeBox* PanelSize = WidgetTree->ConstructWidget<USizeBox>();
	PanelSize->SetWidthOverride(480.f);
	UCanvasPanelSlot* PanelSlot = MenuCanvas->AddChildToCanvas(PanelSize);
	PanelSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	PanelSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	PanelSlot->SetAutoSize(true);
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	Panel->SetBrushColor(FLinearColor(0.025f, 0.055f, 0.075f, 1.f));
	Panel->SetPadding(FMargin(30.f));
	PanelSize->SetContent(Panel);
	UVerticalBox* Content = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(Content);

	auto AddText = [this](const FText& Text, int32 Size, const FLinearColor& Color)
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(Text);
		ShooterHUDStyle::StyleText(Label, Size, TEXT("Regular"), Color);
		return Label;
	};
	UTextBlock* Title = AddText(LOCTEXT("Title", "游戏设置"), 28, ShooterHUDStyle::White);
	Content->AddChildToVerticalBox(Title)->SetPadding(FMargin(0.f, 0.f, 0.f, 30.f));

	UHorizontalBox* SensitivityRow = WidgetTree->ConstructWidget<UHorizontalBox>();
	Content->AddChildToVerticalBox(SensitivityRow)->SetPadding(FMargin(0.f, 0.f, 0.f, 14.f));
	SensitivityRow->AddChildToHorizontalBox(AddText(LOCTEXT("Sensitivity", "视角灵敏度"), 18,
		ShooterHUDStyle::White))->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	SensitivityText = AddText(FText::GetEmpty(), 18, ShooterHUDStyle::Cyan);
	SensitivityRow->AddChildToHorizontalBox(SensitivityText);
	SensitivitySlider = WidgetTree->ConstructWidget<USlider>();
	SensitivitySlider->SetMinValue(UShooterLocalSettings::MinSensitivity);
	SensitivitySlider->SetMaxValue(UShooterLocalSettings::MaxSensitivity);
	SensitivitySlider->SetStepSize(0.05f);
	SensitivitySlider->SetSliderHandleColor(ShooterHUDStyle::Cyan);
	SensitivitySlider->SetSliderBarColor(FLinearColor(0.16f, 0.28f, 0.32f));
	Content->AddChildToVerticalBox(SensitivitySlider)->SetPadding(FMargin(0.f, 0.f, 0.f, 12.f));
	SensitivitySlider->OnValueChanged.AddDynamic(this, &ThisClass::HandleSensitivityChanged);
	SensitivitySlider->OnMouseCaptureEnd.AddDynamic(this, &ThisClass::SaveSensitivity);
	SensitivitySlider->OnControllerCaptureEnd.AddDynamic(this, &ThisClass::SaveSensitivity);
	Content->AddChildToVerticalBox(AddText(LOCTEXT("SensitivityHelp", "0.10× — 3.00× · 即时生效，自动保存"),
		12, FLinearColor(0.58f, 0.7f, 0.76f)))->SetPadding(FMargin(0.f, 0.f, 0.f, 30.f));

	StatusText = AddText(LOCTEXT("LiveMatch", "设置期间对局继续进行"), 13, ShooterHUDStyle::Warning);
	StatusText->SetAutoWrapText(true);
	Content->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0.f, 0.f, 0.f, 18.f));
	QuitButton = WidgetTree->ConstructWidget<UButton>();
	QuitButton->SetBackgroundColor(FLinearColor(0.4f, 0.14f, 0.06f));
	UBorder* QuitPadding = WidgetTree->ConstructWidget<UBorder>();
	QuitPadding->SetBrushColor(FLinearColor::Transparent);
	QuitPadding->SetPadding(FMargin(10.f, 12.f));
	UTextBlock* QuitLabel = AddText(LOCTEXT("Quit", "退出到桌面"), 17, ShooterHUDStyle::White);
	QuitLabel->SetJustification(ETextJustify::Center);
	QuitPadding->SetContent(QuitLabel);
	QuitButton->SetContent(QuitPadding);
	Content->AddChildToVerticalBox(QuitButton);
	QuitButton->OnClicked.AddDynamic(this, &ThisClass::HandleQuitClicked);

	const APlayerController* Controller = GetOwningPlayer();
	if (Controller != nullptr && Controller->GetNetMode() == NM_ListenServer)
	{
		UTextBlock* HostWarning = AddText(LOCTEXT("HostWarning", "你是房主，退出将结束所有人的当前对局。"),
			12, ShooterHUDStyle::Orange);
		HostWarning->SetAutoWrapText(true);
		Content->AddChildToVerticalBox(HostWarning)->SetPadding(FMargin(0.f, 12.f, 0.f, 0.f));
	}
	MenuRoot->SetVisibility(ESlateVisibility::Collapsed);
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UShooterSettingsWidget::ShowMenu()
{
	ShortcutHint->SetVisibility(ESlateVisibility::Collapsed);
	SensitivitySlider->SetValue(UShooterLocalSettings::Get()->GetLookSensitivityMultiplier());
	RefreshSensitivityText();
	MenuRoot->SetVisibility(ESlateVisibility::Visible);
}

void UShooterSettingsWidget::HideMenu()
{
	MenuRoot->SetVisibility(ESlateVisibility::Collapsed);
	ShortcutHint->SetVisibility(ESlateVisibility::Collapsed);
}

void UShooterSettingsWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (HintTimeRemaining > 0.f)
	{
		HintTimeRemaining -= InDeltaTime;
		if (HintTimeRemaining <= 0.f)
		{
			ShortcutHint->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
}

FReply UShooterSettingsWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (!InKeyEvent.IsRepeat())
		{
			HandleCloseClicked();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void UShooterSettingsWidget::HandleSensitivityChanged(float Value)
{
	UShooterLocalSettings::Get()->SetLookSensitivityMultiplier(Value);
	RefreshSensitivityText();
}

void UShooterSettingsWidget::RefreshSensitivityText()
{
	FNumberFormattingOptions Format;
	Format.MinimumFractionalDigits = 2;
	Format.MaximumFractionalDigits = 2;
	SensitivityText->SetText(FText::Format(LOCTEXT("SensitivityValue", "{0}×"),
		FText::AsNumber(UShooterLocalSettings::Get()->GetLookSensitivityMultiplier(), &Format)));
}

void UShooterSettingsWidget::SaveSensitivity()
{
	UShooterLocalSettings::Get()->SaveConfig();
}

void UShooterSettingsWidget::HandleCloseClicked()
{
	if (APlayerController* Controller = GetOwningPlayer())
	{
		if (AShooterHUD* HUD = Controller->GetHUD<AShooterHUD>())
		{
			HUD->CloseSettings();
		}
	}
}

void UShooterSettingsWidget::HandleQuitClicked()
{
	if (bQuitPending)
	{
		return;
	}
	UMultiplayerSessionFlowSubsystem* Flow = GetGameInstance()->GetSubsystem<UMultiplayerSessionFlowSubsystem>();
	SaveSensitivity();
	// Session cleanup can complete synchronously and tear down this HUD.
	bQuitPending = true;
	QuitButton->SetIsEnabled(false);
	StatusText->SetText(LOCTEXT("Quitting", "正在离开房间并退出…"));
	if (!Flow->QuitToDesktop())
	{
		bQuitPending = false;
		QuitButton->SetIsEnabled(true);
		StatusText->SetText(LOCTEXT("QuitBusy", "正在处理房间操作，请稍后重试。"));
	}
}

#undef LOCTEXT_NAMESPACE
