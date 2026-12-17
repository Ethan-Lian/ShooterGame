#include "MultiplayerSessionRootWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/PanelWidget.h"
#include "Components/Widget.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"

TSharedRef<SWidget> UMultiplayerSessionRootWidget::RebuildWidget()
{
	BuildRootWidgetTree();
	return Super::RebuildWidget();
}

void UMultiplayerSessionRootWidget::AddWidgetToLayer(UWidget* Widget, int32 ZOrder)
{
	if (!Widget)
	{
		return;
	}

	BuildRootWidgetTree();
	if (!RootCanvas || Widget->GetParent() == RootCanvas)
	{
		return;
	}

	if (UPanelWidget* ExistingParent = Widget->GetParent())
	{
		ExistingParent->RemoveChild(Widget);
	}

	UCanvasPanelSlot* CanvasSlot = RootCanvas->AddChildToCanvas(Widget);
	CanvasSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
	CanvasSlot->SetOffsets(FMargin(0.f));
	CanvasSlot->SetZOrder(ZOrder);
}

void UMultiplayerSessionRootWidget::RemoveWidgetFromLayer(UWidget* Widget)
{
	if (RootCanvas && Widget && Widget->GetParent() == RootCanvas)
	{
		RootCanvas->RemoveChild(Widget);
	}
}

void UMultiplayerSessionRootWidget::ShowStatusMessage(const FText& Message)
{
	BuildRootWidgetTree();
	if (!StatusPanel)
	{
		StatusPanel = WidgetTree->ConstructWidget<UBorder>();
		StatusPanel->SetBrushColor(FLinearColor(0.016f, 0.027f, 0.037f, 0.96f));
		StatusPanel->SetPadding(FMargin(20.f, 14.f));
		UCanvasPanelSlot* StatusSlot = RootCanvas->AddChildToCanvas(StatusPanel);
		StatusSlot->SetAnchors(FAnchors(0.5f, 0.08f));
		StatusSlot->SetAlignment(FVector2D(0.5f, 0.f));
		StatusSlot->SetAutoSize(true);
		StatusSlot->SetZOrder(200);
		StatusText = WidgetTree->ConstructWidget<UTextBlock>();
		StatusText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 18));
		StatusText->SetColorAndOpacity(FSlateColor(FLinearColor(0.94f, 0.98f, 1.f)));
		StatusText->SetWrapTextAt(640.f);
		StatusPanel->SetContent(StatusText);
	}
	StatusText->SetText(Message);
	StatusPanel->SetVisibility(ESlateVisibility::HitTestInvisible);
	GetWorld()->GetTimerManager().SetTimer(StatusTimer, this, &ThisClass::HideStatusMessage, 6.f, false);
}

void UMultiplayerSessionRootWidget::HideStatusMessage()
{
	if (StatusPanel)
	{
		StatusPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UMultiplayerSessionRootWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(StatusTimer);
	}
	Super::NativeDestruct();
}

void UMultiplayerSessionRootWidget::BuildRootWidgetTree()
{
	if (!WidgetTree || RootCanvas)
	{
		return;
	}

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("MultiplayerSessionRootCanvas"));
	WidgetTree->RootWidget = RootCanvas;
}
