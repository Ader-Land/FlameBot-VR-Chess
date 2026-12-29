#include "SChessBroadcastOverlay.h"

#include "ChessBoardActor.h"
#include "ChessChalkboard.h"
#include "ChessNetSubsystem.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FLinearColor Lin(const FColor& C, float A = 1.f)
	{
		FLinearColor L = FLinearColor::FromSRGBColor(C);
		L.A = A;
		return L;
	}

	/** Boyut tasarim pikselidir (Slate punto: 96 dpi). */
	FSlateFontInfo Face(float Px, bool bBold = true)
	{
		auto Load = [](const TCHAR* File)
		{
			return MakeShared<FStandaloneCompositeFont>(NAME_None, FPaths::ProjectContentDir() / TEXT("UI/Fonts") / File,
				EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		};
		static const TSharedPtr<const FCompositeFont> Bold = Load(TEXT("IBMPlexSansCondensed-Bold.ttf"));
		static const TSharedPtr<const FCompositeFont> SemiBold = Load(TEXT("IBMPlexSansCondensed-SemiBold.ttf"));
		return FSlateFontInfo(bBold ? Bold : SemiBold, FMath::RoundToInt(Px * 0.75f));
	}

	const FSlateBrush* Box()
	{
		static const FSlateRoundedBoxBrush Brush(FLinearColor::White, 10.f);
		return &Brush;
	}

	TSharedRef<STextBlock> Label(const FString& Text, float Px, const FColor& Color, bool bBold = true)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(Face(Px, bBold)).ColorAndOpacity(Lin(Color));
	}
}

void SChessBroadcastOverlay::Construct(const FArguments& InArgs)
{
	Board = InArgs._Board;

	auto Status = [this](int32 Line)
	{
		if (!Board.IsValid()) return FText::GetEmpty();
		FString Head = Board->GetStatusLine(), Rest;
		Board->GetStatusLine().Split(TEXT("\n"), &Head, &Rest);
		return FText::FromString(Head);
	};
	auto Offer = [this]() { return Board.IsValid() && Board->GetNetState().Offer != EChessOffer::None; };
	auto Waiting = [this]() { return Board.IsValid() && Board->GetNetState().SeatMask != 3 && !Board->IsGameOver(); };

	const TSharedRef<SWidget> Column =
		SNew(SBorder).BorderImage(Box()).BorderBackgroundColor(Lin(ChessUi::Board)).Padding(20.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()[ MakePlate(1) ]
			+ SVerticalBox::Slot().FillHeight(1.f).Padding(12.f, 18.f, 12.f, 10.f)
			[
				SNew(SBox).Clipping(EWidgetClipping::ClipToBounds)[ SAssignNew(Moves, SVerticalBox) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
			[
				SNew(SBorder).BorderImage(Box()).BorderBackgroundColor(Lin(ChessUi::Brass)).Padding(FMargin(18.f, 12.f))
				.Visibility_Lambda([Offer]() { return Offer() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(Face(34.f)).ColorAndOpacity(Lin(ChessUi::Ink)).AutoWrapText(true)
						.Text_Lambda([this]()
						{
							if (!Board.IsValid()) return FText::GetEmpty();
							const FChessNetState& N = Board->GetNetState();
							const FChessMatchInfo& M = Board->GetMatchInfo();
							FString Who = N.bOfferByWhite ? M.WhiteName : M.BlackName;
							if (Who.IsEmpty()) Who = N.bOfferByWhite ? TEXT("Beyaz") : TEXT("Siyah");
							return FText::FromString(Who + TEXT(" ") + AChessBoardActor::RefereeRequestText(N.Offer));
						})
					]
					+ SVerticalBox::Slot().AutoHeight()[ Label(TEXT("Hakem: K kabul · X reddet"), 24.f, ChessUi::Ink, false) ]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(12.f, 0.f, 12.f, 16.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Face(34.f)).ColorAndOpacity(Lin(ChessUi::Chalk))
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Text_Lambda([Status, Offer]() { return Offer() ? FText::GetEmpty() : Status(0); }) // istek seritte yaziyor
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
				[
					SNew(STextBlock).Font(Face(34.f)).ColorAndOpacity(Lin(ChessUi::ChalkSoft))
					.Text_Lambda([this]() { return FText::FromString(Board.IsValid() ? TEXT("Skor ") + Board->GetScoreText() : FString()); })
				]
			]
			+ SVerticalBox::Slot().AutoHeight()[ MakePlate(0) ]
		];

	ChildSlot
	[
		SNew(SDPIScaler).DPIScale_Lambda([this]() { return Scale; })
		[
			SNew(SOverlay)
			// Bekleme: tahta alaninin ortasinda IP adresi
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride_Lambda([this]() { return DesignW - ColumnWidth(DesignW); }).HAlign(HAlign_Center)
				.Visibility_Lambda([Waiting]() { return Waiting() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[
					SNew(SBorder).BorderImage(Box()).BorderBackgroundColor(Lin(ChessUi::BoardDeep, 0.96f)).Padding(FMargin(48.f, 28.f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(TEXT("Gözlükten katılmak için"), 32.f, ChessUi::ChalkSoft, false) ]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SNew(STextBlock).Font(Face(88.f)).ColorAndOpacity(Lin(ChessUi::Chalk))
							.Text_Lambda([this]()
							{
								const UGameInstance* GI = Board.IsValid() ? Board->GetGameInstance() : nullptr;
								UChessNetSubsystem* Net = GI ? GI->GetSubsystem<UChessNetSubsystem>() : nullptr;
								return FText::FromString(Net ? Net->GetLocalIp() : FString(TEXT("?")));
							})
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(TEXT("M: hakem menüsü"), 22.f, ChessUi::ChalkSoft, false) ]
					]
				]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride_Lambda([this]() { return DesignW - ColumnWidth(DesignW); }).HAlign(HAlign_Center)
				[ MakeResultCard() ]
			]
			+ SOverlay::Slot().HAlign(HAlign_Right).Padding(0.f, 24.f, 24.f, 24.f)
			[
				SNew(SBox).WidthOverride_Lambda([this]() { return ColumnWidth(DesignW) - 24.f; })[ Column ]
			]
			+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride_Lambda([this]() { return DesignW - ColumnWidth(DesignW); }).HAlign(HAlign_Center)
				[ MakeMenu() ]
			]
		]
	];
	SetVisibility(EVisibility::SelfHitTestInvisible);
}

TSharedRef<SWidget> SChessBroadcastOverlay::MakePlate(int32 Seat)
{
	auto Main = [this, Seat]()
	{
		const bool bDark = Plates[Seat].bTurn && !Plates[Seat].bLow;
		return FSlateColor(Lin(bDark ? ChessUi::Ink : ChessUi::Chalk));
	};
	auto Connected = [this, Seat]() { return Board.IsValid() && (Board->GetNetState().SeatMask & (Seat == 0 ? 1 : 2)) != 0; };

	// Genis sutunda sure ismin sagindadir; dar sutunda (4:3) isme yer kalsin diye altina iner.
	auto Time = [this, Seat, Main](float Px, bool bForNarrow)
	{
		return SNew(STextBlock).Font(Face(Px))
			.Visibility_Lambda([this, bForNarrow]() { return IsNarrow() == bForNarrow ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			.ColorAndOpacity_Lambda([this, Seat, Main]()
			{
				// Sirasi olmayan tarafta azalan sure kirmizimsi yazilir.
				return (Plates[Seat].bLow && !Plates[Seat].bTurn) ? FSlateColor(Lin(ChessUi::Bad)) : Main();
			})
			.Text_Lambda([this, Seat]() { return FText::FromString(Plates[Seat].Value); });
	};

	return SNew(SBorder).BorderImage(Box()).Padding(FMargin(22.f, 10.f, 22.f, 6.f))
		.BorderBackgroundColor_Lambda([this, Seat]()
		{
			const FColor Active = Plates[Seat].bLow ? ChessUi::Flag : ChessUi::Brass;
			return FSlateColor(FMath::Lerp(Lin(ChessUi::BoardDeep), Lin(Active), PlateActive[Seat]));
		})
		[
			SNew(SBox).HeightOverride_Lambda([this]() { return FOptionalSize(IsNarrow() ? 190.f : 150.f); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock).Font(Face(26.f, false)).ColorAndOpacity_Lambda(Main)
						.Text_Lambda([this, Seat, Connected]()
						{
							FString S = Seat == 0 ? TEXT("Beyaz") : TEXT("Siyah");
							if (!Connected()) S += TEXT(" · bağlanıyor…");
							else if (Plates[Seat].bTurn) S += TEXT(" · sırada");
							return FText::FromString(S);
						})
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Fill)
					[
						// Uzun isim kesilmez, sigacak kadar kuculur.
						SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly).HAlign(HAlign_Left)
						[
							SNew(STextBlock).Font(Face(52.f)).ColorAndOpacity_Lambda(Main)
							.Text_Lambda([this, Seat]() { return FText::FromString(Plates[Seat].Name.IsEmpty() ? Plates[Seat].Side : Plates[Seat].Name); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight()[ Time(76.f, true) ]
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16.f, 0.f, 0.f, 0.f)
				[
					Time(108.f, false)
				]
			]
		];
}

TSharedRef<SWidget> SChessBroadcastOverlay::MakeResultCard()
{
	// Uzun isimli satirlar tahta alanindan tasmaz, kuculur.
	auto Line = [this](FString* Source, float Px, const FColor& Color, bool bBold)
	{
		return SNew(SBox).MaxDesiredWidth_Lambda([this]() { return FOptionalSize(DesignW - ColumnWidth(DesignW) - 180.f); })
		[
			SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			[
				SNew(STextBlock).Font(Face(Px, bBold)).ColorAndOpacity(Lin(Color)).Justification(ETextJustify::Center)
				.Text_Lambda([Source]() { return FText::FromString(*Source); })
			]
		];
	};
	return SNew(SBorder).BorderImage(Box()).BorderBackgroundColor(Lin(ChessUi::Brass)).Padding(6.f)
		.Visibility_Lambda([this]() { return (bResult && !bMenuOpen) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		.RenderTransformPivot(FVector2D(0.5f, 0.5f))
		.RenderTransform_Lambda([this]()
		{
			const float A = 1.f - FMath::Cube(1.f - FMath::Clamp(ResultAge / 0.3f, 0.f, 1.f)); // ease-out
			return TOptional<FSlateRenderTransform>(FSlateRenderTransform(FMath::Lerp(0.96f, 1.f, A)));
		})
		.ColorAndOpacity_Lambda([this]() { return FLinearColor(1.f, 1.f, 1.f, FMath::Clamp(ResultAge / 0.3f, 0.f, 1.f)); })
		[
			SNew(SBorder).BorderImage(Box()).BorderBackgroundColor(Lin(ChessUi::BoardDeep)).Padding(FMargin(64.f, 36.f))
			[
				SNew(SBox).MinDesiredWidth(560.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Line(&ResultHead, 84.f, ChessUi::Chalk, true) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Line(&ResultReason, 40.f, ChessUi::Brass, true) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 22.f)[ Line(&ResultScore, 44.f, ChessUi::Chalk, false) ]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)[ Label(TEXT("N: yeni oyun · R: rövanş"), 24.f, ChessUi::ChalkSoft, false) ]
				]
			]
		];
}

TSharedRef<SWidget> SChessBroadcastOverlay::MakeMenu()
{
	auto Name = [this](int32 Seat)
	{
		return SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(110.f)[ Label(Seat == 0 ? TEXT("Beyaz") : TEXT("Siyah"), 30.f, ChessUi::Chalk) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SAssignNew(NameBox[Seat], SEditableTextBox).Font(Face(30.f))
				.HintText(FText::FromString(TEXT("Oyuncu adı, en fazla 16 harf")))
				.OnTextChanged_Lambda([this, Seat](const FText& T)
				{
					const FString S = T.ToString();
					if (S.Len() > 16 && NameBox[Seat].IsValid()) NameBox[Seat]->SetText(FText::FromString(S.Left(16)));
				})
				.OnTextCommitted_Lambda([this, Seat](const FText& T, ETextCommit::Type)
				{
					if (Board.IsValid()) Board->HostSetPlayerName(Seat == 0, T.ToString());
				})
			];
	};
	auto Button = [](const FString& Text, TFunction<void()> Action)
	{
		static const FButtonStyle Style = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(Lin(ChessUi::Brass), 8.f))
			.SetHovered(FSlateRoundedBoxBrush(Lin(ChessUi::Chalk), 8.f))
			.SetPressed(FSlateRoundedBoxBrush(Lin(ChessUi::ChalkSoft), 8.f))
			.SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f, 2.f, 0.f, 0.f));
		return SNew(SButton).ButtonStyle(&Style).ContentPadding(FMargin(24.f, 8.f)).IsFocusable(false)
			.OnClicked_Lambda([Action]() { Action(); return FReply::Handled(); })
			[ Label(Text, 28.f, ChessUi::Ink) ];
	};

	const TSharedRef<SVerticalBox> Keys = SNew(SVerticalBox);
	const TCHAR* Rows[][2] = {
		{ TEXT("Boşluk"), TEXT("Saati başlat / duraklat") },
		{ TEXT("Yukarı / Aşağı"), TEXT("Oyuncu süresi ±1 dk (oyun başlamadan)") },
		{ TEXT("Sağ / Sol"), TEXT("Hamle başı ek süre ±1 sn (oyun başlamadan)") },
		{ TEXT("1 / 2"), TEXT("Beyaz'ın süresinden −/+1 dk") },
		{ TEXT("3 / 4"), TEXT("Siyah'ın süresinden −/+1 dk") },
		{ TEXT("K / X"), TEXT("İsteği kabul et / reddet") },
		{ TEXT("N / R"), TEXT("Yeni oyun / rövanş (renkler değişir)") },
		{ TEXT("U"), TEXT("Son hamleyi geri al") },
		{ TEXT("H"), TEXT("Bu katmanı gizle / göster") },
		{ TEXT("Tab"), TEXT("Görünümü değiştir") },
	};
	for (const auto& Row : Rows)
	{
		Keys->AddSlot().AutoHeight().Padding(0.f, 2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(200.f)[ Label(Row[0], 24.f, ChessUi::Brass) ] ]
			+ SHorizontalBox::Slot().FillWidth(1.f)[ Label(Row[1], 24.f, ChessUi::Chalk, false) ]
		];
	}

	return SNew(SBorder).BorderImage(Box()).BorderBackgroundColor(Lin(ChessUi::BoardDeep)).Padding(36.f)
		.Visibility_Lambda([this]() { return bMenuOpen ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBox).WidthOverride(720.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)[ Label(TEXT("Hakem menüsü"), 46.f, ChessUi::Chalk) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[ Name(0) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)[ Name(1) ]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 18.f)[ Keys ]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Skoru sıfırla"), [this]() { if (Board.IsValid()) Board->HostResetScore(); }) ]
					+ SHorizontalBox::Slot().FillWidth(1.f)[ SNew(SSpacer) ]
					+ SHorizontalBox::Slot().AutoWidth()[ Button(TEXT("Kapat"), [this]() { SetMenuOpen(false); }) ]
				]
			]
		];
}

void SChessBroadcastOverlay::SetMenuOpen(bool bOpen)
{
	if (!Board.IsValid() || bOpen == bMenuOpen) return;
	bMenuOpen = bOpen;
	APlayerController* PC = Board->GetWorld()->GetFirstPlayerController();
	if (bOpen)
	{
		const FChessMatchInfo& M = Board->GetMatchInfo();
		if (NameBox[0].IsValid()) NameBox[0]->SetText(FText::FromString(M.WhiteName));
		if (NameBox[1].IsValid()) NameBox[1]->SetText(FText::FromString(M.BlackName));
		if (PC)
		{
			PC->SetShowMouseCursor(true);
			FInputModeGameAndUI Mode;
			Mode.SetHideCursorDuringCapture(false);
			PC->SetInputMode(Mode);
		}
	}
	else
	{
		// Yazilip Enter'a basilmadan kapatilan adlar da kaydedilir.
		for (int32 s = 0; s < 2; ++s)
		{
			if (NameBox[s].IsValid()) Board->HostSetPlayerName(s == 0, NameBox[s]->GetText().ToString());
		}
		if (PC)
		{
			PC->SetShowMouseCursor(false);
			PC->SetInputMode(FInputModeGameOnly());
		}
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

FReply SChessBroadcastOverlay::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (bMenuOpen && InKeyEvent.GetKey() == EKeys::Escape)
	{
		SetMenuOpen(false);
		return FReply::Handled();
	}
	return FReply::Unhandled();
}

void SChessBroadcastOverlay::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.Y > 1.f)
	{
		Scale = Size.Y / 1080.f;
		DesignW = Size.X / Scale;
	}
	if (!Board.IsValid()) return;

	Board->GetPlates(Plates[0], Plates[1]);
	for (int32 s = 0; s < 2; ++s)
	{
		PlateActive[s] = FMath::FInterpConstantTo(PlateActive[s], Plates[s].bTurn ? 1.f : 0.f, InDeltaTime, 5.f); // 200 ms
	}

	RebuildMoves();
	RowFade = FMath::Min(RowFade + InDeltaTime / 0.18f, 1.f);

	int32 Winner = 0;
	FString Reason;
	const bool bNow = Board->GetResultInfo(Winner, Reason);
	ResultAge = bNow ? ResultAge + InDeltaTime : 0.f;
	bResult = bNow;
	if (bNow)
	{
		const FChessMatchInfo& M = Board->GetMatchInfo();
		const FString White = M.WhiteName.IsEmpty() ? FString(TEXT("Beyaz")) : M.WhiteName;
		const FString Black = M.BlackName.IsEmpty() ? FString(TEXT("Siyah")) : M.BlackName;
		ResultHead = Winner == 0 ? FString(TEXT("Berabere")) : (Winner == 1 ? White : Black) + TEXT(" kazandı");
		ResultReason = Reason;
		// Bu oyun skora hakem yeni oyun baslatinca islenir; kartta simdiden gosterilir.
		auto Points = [](int32 Half) { return FString::Printf(TEXT("%d%s"), Half / 2, (Half % 2) ? TEXT(",5") : TEXT("")); };
		const int32 W = M.WhiteHalfPoints + (Winner == 1 ? 2 : (Winner == 0 ? 1 : 0));
		const int32 B = M.BlackHalfPoints + (Winner == 2 ? 2 : (Winner == 0 ? 1 : 0));
		ResultScore = White + TEXT("  ") + Points(W) + TEXT(" – ") + Points(B) + TEXT("  ") + Black;
	}
}

void SChessBroadcastOverlay::RebuildMoves()
{
	const AChessChalkboard* Chalk = Board.IsValid() ? Board->GetChalkboard() : nullptr;
	if (!Chalk || !Moves.IsValid()) return;
	const TArray<FString>& W = Chalk->GetWhiteMoves();
	const TArray<FString>& B = Chalk->GetBlackMoves();
	const int32 Rows = FMath::Max(W.Num(), B.Num());

	// Gorunen alana sigan son satirlar.
	const float Area = Moves->GetTickSpaceGeometry().GetLocalSize().Y;
	const float Room = FMath::Max(Moves->GetParentWidget().IsValid() ? Moves->GetParentWidget()->GetTickSpaceGeometry().GetLocalSize().Y : Area, 0.f);
	constexpr float RowH = 52.f;
	const int32 MaxRows = FMath::Max(1, FMath::FloorToInt(Room / RowH));
	const int32 First = FMath::Max(0, Rows - MaxRows);

	const FString Key = FString::Printf(TEXT("%d|%d|%d|%s|%s"), W.Num(), B.Num(), MaxRows,
		W.Num() ? *W.Last() : TEXT(""), B.Num() ? *B.Last() : TEXT(""));
	if (Key == MovesKey) return;
	MovesKey = Key;
	RowFade = 0.f;

	Moves->ClearChildren();
	for (int32 i = First; i < Rows; ++i)
	{
		const bool bLast = i == Rows - 1;
		auto Cell = [this, bLast](const FString& Text, const FColor& Color)
		{
			return SNew(STextBlock).Font(Face(38.f)).Text(FText::FromString(Text))
				.ColorAndOpacity_Lambda([this, bLast, Color]() { return FSlateColor(Lin(Color, bLast ? RowFade : 1.f)); });
		};
		Moves->AddSlot().AutoHeight()
		[
			SNew(SBox).HeightOverride(RowH)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ SNew(SBox).WidthOverride(90.f)[ Cell(FString::Printf(TEXT("%d."), i + 1), ChessUi::ChalkSoft) ] ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ Cell(W.IsValidIndex(i) ? W[i] : FString(), ChessUi::Chalk) ]
				+ SHorizontalBox::Slot().FillWidth(1.f)[ Cell(B.IsValidIndex(i) ? B[i] : FString(), ChessUi::Chalk) ]
			]
		];
	}
	// Yeni satirlar ayni karede cizilir: once olculeri hesaplanmazsa bir an ust uste binmis gorunur.
	Moves->SlatePrepass(Moves->GetTickSpaceGeometry().Scale);
}
