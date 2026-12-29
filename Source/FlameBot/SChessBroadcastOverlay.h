#pragma once

#include "CoreMinimal.h"
#include "ChessUiStyle.h"
#include "Widgets/SCompoundWidget.h"

class AChessBoardActor;
class SVerticalBox;
class SEditableTextBox;

/**
 * Yayin (hakem) katmani: solda tahta acik kalir, sagda tek sutun (Siyah plakasi, hamleler, durum, Beyaz plakasi).
 * Sonuc karti ve hakem menusu tahta alaninin ortasinda. Tasarim yuksekligi 1080; her cozunurluge olceklenir.
 */
class SChessBroadcastOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SChessBroadcastOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AChessBoardActor>, Board)
	SLATE_END_ARGS()

	/** Sag sutunun genisligi (tasarim birimi), verilen tasarim genisligine gore. */
	static float ColumnWidth(float DesignWidth) { return FMath::Clamp(DesignWidth - 1080.f, DesignWidth * 0.35f, 760.f); }

	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual bool SupportsKeyboardFocus() const override { return true; }

	void SetMenuOpen(bool bOpen);
	bool IsMenuOpen() const { return bMenuOpen; }

private:
	TSharedRef<SWidget> MakePlate(int32 Seat);
	TSharedRef<SWidget> MakeResultCard();
	TSharedRef<SWidget> MakeMenu();
	void RebuildMoves();
	bool IsNarrow() const { return ColumnWidth(DesignW) < 640.f; }

	TWeakObjectPtr<AChessBoardActor> Board;
	TSharedPtr<SVerticalBox> Moves;
	TSharedPtr<SEditableTextBox> NameBox[2];

	float DesignW = 1920.f;
	float Scale = 1.f;
	bool bMenuOpen = false;

	// Her karede tahtadan okunan durum
	FChessPlate Plates[2];
	float PlateActive[2] = { 0.f, 0.f };  // 0..1, 200 ms gecis
	FString MovesKey;
	float RowFade = 1.f;                   // son hamle satiri, 180 ms
	bool bResult = false;
	float ResultAge = 0.f;                 // sonuc karti, 300 ms
	FString ResultHead, ResultReason, ResultScore;
};
