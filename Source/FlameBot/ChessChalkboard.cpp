#include "ChessChalkboard.h"
#include "ChessDemoDirector.h"

#include "ChessNetSubsystem.h"
#include "Engine/GameInstance.h"

#include "CoreGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Font.h"
#include "Misc/ConfigCacheIni.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	template <typename T>
	T* FindAsset(const TCHAR* Path)
	{
		ConstructorHelpers::FObjectFinder<T> Finder(Path);
		return Finder.Succeeded() ? Finder.Object : nullptr;
	}

	constexpr float SlabDepth = 6.f;
	constexpr float FrontX = SlabDepth * 0.5f;       // pano on yuzu
	constexpr float LineX = FrontX + 0.2f;
	constexpr float PlateX = FrontX + 0.3f;
	constexpr float TextX = FrontX + 1.2f;
	constexpr float ButtonDepth = 4.f;
	constexpr float ButtonFrontX = FrontX + ButtonDepth;
	constexpr float PressDepth = 2.6f;
	constexpr float PressSeconds = 0.12f;

	// Izleyiciye gore yatay konum U (sol eksi, sag arti); yerel Y = -U.
	// Ana sayfa
	constexpr float PlateU = 170.f, PlateZ = 120.f, PlateW = 326.f, PlateH = 62.f;
	constexpr float FootZ = -126.f, FootH = 46.f;
	// Ayarlar sayfasi
	constexpr float RowTopZ = 68.f;
	constexpr float RowStep = 38.f;
	constexpr float StepperW = 76.f;
	constexpr float StepperH = 32.f;
	constexpr float MinusU = 40.f, ValueU = 170.f, PlusU = 300.f;
	// "Geri" her sayfada sol altta
	constexpr float BackU = -260.f;
	constexpr float BackW = 150.f;

	// Sekme basina ayar satirlari (deger: ChangeSetting satir numarasi)
	const int32 GameRows[] = { 7, 8, 5, 6, 4 };
	const int32 MoveRows[] = { 0, 1, 2, 3 };
	int32 RowSlot(int32 Row, int32 Tab)
	{
		if (Tab == 0) { for (int32 i = 0; i < UE_ARRAY_COUNT(GameRows); ++i) if (GameRows[i] == Row) return i; }
		else { for (int32 i = 0; i < UE_ARRAY_COUNT(MoveRows); ++i) if (MoveRows[i] == Row) return i; }
		return INDEX_NONE;
	}

	constexpr const TCHAR* ConfigSection = TEXT("FlameBotSettings");

	const TCHAR* RowNames[] = { TEXT("Yürüme hızı"), TEXT("Hareket"), TEXT("Vinyet (tünel)"), TEXT("Dönüş tipi"), TEXT("Titreşim"), TEXT("Fırlatma"), TEXT("Ses"), TEXT("Bot motoru"), TEXT("Bot seviyesi") };
}

AChessChalkboard::AChessChalkboard()
{
	PrimaryActorTick.bCanEverTick = true;          // yalniz dugme basma hareketi icin
	PrimaryActorTick.bStartWithTickEnabled = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	CubeMesh = FindAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	GearMesh = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Gear.SM_Gear"));
	MatBoard = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_Board.MI_UI_Board"));
	MatDeep = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_BoardDeep.MI_UI_BoardDeep"));
	MatRaised = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_BoardRaised.MI_UI_BoardRaised"));
	MatChalk = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_Chalk.MI_UI_Chalk"));
	MatDim = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_ChalkDim.MI_UI_ChalkDim"));
	MatBrass = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_Brass.MI_UI_Brass"));
	MatBrassLit = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_BrassLit.MI_UI_BrassLit"));
	MatFlag = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_Flag.MI_UI_Flag"));
	MatFrame = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/UI/MI_UI_Wood.MI_UI_Wood"));
	UiFont = FindAsset<UFont>(ChessUi::FontPath);
	TextMat = FindAsset<UMaterialInterface>(ChessUi::TextMaterialPath);
	ClickSound = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Click.S_Click"));

	Slab = MakeCube(TEXT("Slab"), MatBoard, true);
	Frame = MakeCube(TEXT("Frame"), MatFrame);
	LegLeft = MakeCube(TEXT("LegLeft"), MatFrame);
	LegRight = MakeCube(TEXT("LegRight"), MatFrame);
	LineVertMain = MakeCube(TEXT("LineVertMain"), MatDim);
	LineHeader = MakeCube(TEXT("LineHeader"), MatDim);
	LineFooter = MakeCube(TEXT("LineFooter"), MatDim);
	LineSettingsTitle = MakeCube(TEXT("LineSettingsTitle"), MatDim);
	PlateWhiteBg = MakeCube(TEXT("PlateWhiteBg"), MatDeep);
	PlateBlackBg = MakeCube(TEXT("PlateBlackBg"), MatDeep);
	PlateWhiteFlag = MakeCube(TEXT("PlateWhiteFlag"), MatFlag);
	PlateBlackFlag = MakeCube(TEXT("PlateBlackFlag"), MatFlag);

	const FColor Chalk = ChessUi::ForText(ChessUi::Chalk);
	const FColor Soft = ChessUi::ForText(ChessUi::ChalkSoft);
	StatusText = MakeText(TEXT("StatusText"), EHTA_Center, EVRTA_TextCenter, Chalk);
	StatusDetail = MakeText(TEXT("StatusDetail"), EHTA_Center, EVRTA_TextCenter, Soft);
	WhiteHeader = MakeText(TEXT("WhiteHeader"), EHTA_Left, EVRTA_TextCenter, Chalk);   // plaka: isim
	BlackHeader = MakeText(TEXT("BlackHeader"), EHTA_Left, EVRTA_TextCenter, Chalk);
	WhiteSide = MakeText(TEXT("WhiteSide"), EHTA_Left, EVRTA_TextCenter, Soft);
	BlackSide = MakeText(TEXT("BlackSide"), EHTA_Left, EVRTA_TextCenter, Soft);
	WhiteValue = MakeText(TEXT("WhiteValue"), EHTA_Right, EVRTA_TextCenter, Chalk);
	BlackValue = MakeText(TEXT("BlackValue"), EHTA_Right, EVRTA_TextCenter, Chalk);
	MoveNumText = MakeText(TEXT("MoveNum"), EHTA_Right, EVRTA_TextTop, Soft);
	WhiteMovesText = MakeText(TEXT("WhiteMoves"), EHTA_Left, EVRTA_TextTop, Chalk);
	BlackMovesText = MakeText(TEXT("BlackMoves"), EHTA_Left, EVRTA_TextTop, Chalk);

	SettingsTitle = MakeText(TEXT("SettingsTitle"), EHTA_Right, EVRTA_TextCenter, Chalk);
	SettingsTitle->SetText(FText::FromString(TEXT("Ayarlar")));
	ChoiceTitle = MakeText(TEXT("ChoiceTitle"), EHTA_Left, EVRTA_TextCenter, Chalk);
	ChoiceTitle->SetText(FText::FromString(TEXT("Yeni oyun: rengini seç")));
	PageTitle = MakeText(TEXT("PageTitle"), EHTA_Left, EVRTA_TextCenter, Chalk);
	PageInfo = MakeText(TEXT("PageInfo"), EHTA_Center, EVRTA_TextCenter, Chalk);
	PageHint = MakeText(TEXT("PageHint"), EHTA_Center, EVRTA_TextCenter, Soft);
	for (int32 r = 0; r < NumRows; ++r)
	{
		UTextRenderComponent* Label = MakeText(*FString::Printf(TEXT("RowLabel_%d"), r), EHTA_Left, EVRTA_TextCenter, Chalk);
		Label->SetText(FText::FromString(RowNames[r]));
		RowLabels.Add(Label);
		RowValues.Add(MakeText(*FString::Printf(TEXT("RowValue_%d"), r), EHTA_Center, EVRTA_TextCenter, ChessUi::ForText(ChessUi::Brass)));
	}

	AddButton(BtnNewGame, PageMain, TEXT("Yeni oyun"));
	AddButton(BtnUndo, PageMain, TEXT("Geri al"));
	AddButton(BtnSettings, PageMain, TEXT(""));
	AddButton(BtnPlayWhite, PageNewGame, TEXT("Beyaz"));
	AddButton(BtnPlayBlack, PageNewGame, TEXT("Siyah"));
	AddButton(BtnCancelNew, PageNewGame, TEXT("Geri"));

	// Mod sayfasi (Yeni oyun): bota karsi / oyun kur / oyuna katil; ag oyununda ek dugmeler.
	AddButton(BtnModeBot, PageMode, TEXT("Bota karşı"));
	AddButton(BtnModeHost, PageMode, TEXT("Oyun kur"));
	AddButton(BtnModeJoin, PageMode, TEXT("Oyuna katıl"));
	AddButton(BtnRematch, PageMode, TEXT("Rövanş"));
	AddButton(BtnDraw, PageMode, TEXT("Beraberlik"));
	AddButton(BtnResign, PageMode, TEXT("Pes et"));
	AddButton(BtnLeave, PageMode, TEXT("Oyundan çık"));
	AddButton(BtnModeBack, PageMode, TEXT("Geri"));

	// Ana sayfa: gelen teklif icin
	AddButton(BtnAccept, PageMain, TEXT("Kabul et"));
	AddButton(BtnDecline, PageMain, TEXT("Reddet"));

	// Oyuna katil: bulunan oyunlar + IP
	AddButton(BtnJoinSlot0, PageJoin, TEXT(""));
	AddButton(BtnJoinSlot1, PageJoin, TEXT(""));
	AddButton(BtnJoinSlot2, PageJoin, TEXT(""));
	AddButton(BtnJoinRefresh, PageJoin, TEXT("Yenile"));
	AddButton(BtnJoinIp, PageJoin, TEXT("IP gir"));
	AddButton(BtnJoinBack, PageJoin, TEXT("Geri"));

	// IP tus takimi
	static const TCHAR* Keys[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"), TEXT("7"), TEXT("8"), TEXT("9"), TEXT("."), TEXT("0"), TEXT("Sil") };
	for (int32 k = 0; k <= BtnKeyLast - BtnKeyFirst; ++k)
	{
		AddButton(BtnKeyFirst + k, PageIp, Keys[k]);
	}
	AddButton(BtnIpConnect, PageIp, TEXT("Bağlan"));
	AddButton(BtnIpBack, PageIp, TEXT("Geri"));

	for (FChalkButton& B : Buttons)
	{
		B.bHidden = IsInitiallyHidden(B.Id);
	}
	for (int32 r = 0; r < NumRows; ++r)
	{
		AddButton(BtnRowBase + r * 2, PageSettings, TEXT("-"));
		AddButton(BtnRowBase + r * 2 + 1, PageSettings, TEXT("+"));
	}
	AddButton(BtnBack, PageSettings, TEXT("Geri"));
	AddButton(BtnTabGame, PageSettings, TEXT("Oyun"));
	AddButton(BtnTabMove, PageSettings, TEXT("Hareket"));

	GearIcon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GearIcon"));
	GearIcon->SetupAttachment(Root);
	GearIcon->SetStaticMesh(GearMesh);
	GearIcon->SetMaterial(0, MatChalk);
	GearIcon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GearIcon->SetCastShadow(false);

	Plates[0].Side = TEXT("Beyaz");
	Plates[1].Side = TEXT("Siyah");
	SetStatus(TEXT("64 Adım"), ChessUi::Chalk);
	Layout();
	ApplyPage();
}

UStaticMeshComponent* AChessChalkboard::MakeCube(const TCHAR* Name, UMaterialInterface* Mat, bool bCollision)
{
	UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	C->SetupAttachment(Root);
	C->SetStaticMesh(CubeMesh);
	C->SetMaterial(0, Mat);
	C->SetCastShadow(false);
	if (bCollision)
	{
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	}
	else
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	return C;
}

UTextRenderComponent* AChessChalkboard::MakeText(const TCHAR* Name, EHorizTextAligment HAlign, EVerticalTextAligment VAlign, FColor Color)
{
	UTextRenderComponent* T = CreateDefaultSubobject<UTextRenderComponent>(Name);
	T->SetupAttachment(Root);
	T->SetHorizontalAlignment(HAlign);
	T->SetVerticalAlignment(VAlign);
	T->SetTextRenderColor(Color);
	T->SetCastShadow(false);
	StyleText(T);
	return T;
}

void AChessChalkboard::StyleText(UTextRenderComponent* T)
{
	if (!T) return;
	if (UiFont) T->SetFont(UiFont);
	if (TextMat) T->SetTextMaterial(TextMat);
}

void AChessChalkboard::FitText(UTextRenderComponent* T, const FString& Text, float Size, float MaxWidth)
{
	if (!T) return;
	T->SetText(FText::FromString(Text));
	T->SetWorldSize(Size);
	const float W = T->GetTextLocalSize().Y;
	if (MaxWidth > 0.f && W > MaxWidth) T->SetWorldSize(Size * MaxWidth / W);
}

void AChessChalkboard::AddButton(int32 Id, int32 Page, const TCHAR* LabelText)
{
	const FString Name = FString::Printf(TEXT("Btn_%d"), Id);
	FChalkButton B;
	B.Id = Id;
	B.Page = Page;
	B.Cube = MakeCube(*Name, MatRaised, true);
	B.Label = MakeText(*(Name + TEXT("_Label")), EHTA_Center, EVRTA_TextCenter, ChessUi::ForText(ChessUi::Chalk));
	B.Label->SetText(FText::FromString(LabelText));
	Buttons.Add(B);
}

void AChessChalkboard::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RebuildComponentTables();
	Layout();
	ApplyPage();
	RebuildHistory();
	RefreshSettingsTexts();
}

void AChessChalkboard::Layout()
{
	auto SetCube = [](UStaticMeshComponent* C, const FVector& Center, const FVector& Size)
	{
		if (!C) return;
		C->SetRelativeLocation(Center);
		C->SetRelativeScale3D(Size / 100.f); // kup 100 cm
	};
	auto Paint = [](UStaticMeshComponent* C, UMaterialInterface* M) { if (C && M) C->SetMaterial(0, M); };
	auto Place = [this](UTextRenderComponent* T, float U, float Z, float Size, float X = TextX)
	{
		if (!T) return;
		StyleText(T);
		T->SetRelativeLocation(FVector(X, -U, Z));
		T->SetWorldSize(Size);
	};

	const float HalfW = Width * 0.5f;
	const float HalfH = Height * 0.5f;

	SetCube(Slab, FVector(0.f, 0.f, 0.f), FVector(SlabDepth, Width, Height));
	SetCube(Frame, FVector(-2.f, 0.f, 0.f), FVector(SlabDepth, Width + 16.f, Height + 16.f));
	SetCube(LegLeft, FVector(-2.f, HalfW - 20.f, -HalfH - BottomHeight * 0.5f), FVector(SlabDepth, 10.f, BottomHeight));
	SetCube(LegRight, FVector(-2.f, -HalfW + 20.f, -HalfH - BottomHeight * 0.5f), FVector(SlabDepth, 10.f, BottomHeight));
	Paint(Slab, MatBoard); Paint(Frame, MatFrame); Paint(LegLeft, MatFrame); Paint(LegRight, MatFrame);

	// Bolme cizgileri (ana sayfa)
	SetCube(LineHeader, FVector(LineX, 0.f, 80.f), FVector(0.4f, Width - 36.f, 1.f));
	SetCube(LineFooter, FVector(LineX, 0.f, -93.f), FVector(0.4f, Width - 36.f, 1.f));
	SetCube(LineVertMain, FVector(LineX, -5.f, -6.f), FVector(0.4f, 1.f, 158.f));
	SetCube(LineSettingsTitle, FVector(LineX, 0.f, 98.f), FVector(0.4f, Width - 36.f, 1.f));
	Paint(LineHeader, MatDim); Paint(LineFooter, MatDim); Paint(LineVertMain, MatDim); Paint(LineSettingsTitle, MatDim);

	// Saat plakalari
	for (int32 s = 0; s < 2; ++s)
	{
		const float U = s == 0 ? -PlateU : PlateU;
		UStaticMeshComponent* Bg = s == 0 ? PlateWhiteBg : PlateBlackBg;
		UStaticMeshComponent* Flag = s == 0 ? PlateWhiteFlag : PlateBlackFlag;
		SetCube(Bg, FVector(PlateX, -U, PlateZ), FVector(0.6f, PlateW, PlateH));
		SetCube(Flag, FVector(PlateX + 0.5f, -(U - PlateW * 0.5f + 4.f), PlateZ), FVector(0.4f, 8.f, PlateH));
		Paint(Flag, MatFlag);
	}

	Place(StatusText, -178.f, 22.f, 40.f);
	Place(StatusDetail, -178.f, -34.f, 23.f);
	Place(MoveNumText, 58.f, 68.f, 21.f);
	Place(WhiteMovesText, 82.f, 68.f, 21.f);
	Place(BlackMovesText, 214.f, 68.f, 21.f);

	Place(SettingsTitle, HalfW - 24.f, 126.f, 34.f);
	Place(ChoiceTitle, -HalfW + 24.f, 126.f, 34.f);
	Place(PageTitle, -HalfW + 24.f, 126.f, 34.f);

	for (int32 r = 0; r < RowLabels.Num() && r < RowValues.Num(); ++r)
	{
		int32 Slot = RowSlot(r, SettingsTab);
		if (Slot == INDEX_NONE) Slot = RowSlot(r, 1 - SettingsTab);
		const float Z = RowTopZ - FMath::Max(Slot, 0) * RowStep;
		Place(RowLabels[r], -HalfW + 24.f, Z, 24.f);
		Place(RowValues[r], ValueU, Z, 24.f);
	}

	// Butonlar
	for (FChalkButton& B : Buttons)
	{
		float U = 0.f, Z = 0.f, W = 160.f, H = FootH, LabelSize = 22.f;
		if (B.Id == BtnNewGame)        { U = -240.f; Z = FootZ; W = 190.f; LabelSize = 25.f; }
		else if (B.Id == BtnUndo)      { U = -52.f; Z = FootZ; W = 156.f; }
		else if (B.Id == BtnSettings)  { U = 306.f; Z = FootZ; W = 56.f; }
		else if (B.Id == BtnAccept)    { U = -240.f; Z = FootZ; W = 190.f; LabelSize = 25.f; }
		else if (B.Id == BtnDecline)   { U = -52.f; Z = FootZ; W = 156.f; }
		else if (B.Id == BtnPlayWhite) { U = -160.f; Z = 2.f; W = 290.f; H = 140.f; LabelSize = 44.f; }
		else if (B.Id == BtnPlayBlack) { U = 160.f; Z = 2.f; W = 290.f; H = 140.f; LabelSize = 44.f; }
		else if (B.Id == BtnCancelNew || B.Id == BtnModeBack || B.Id == BtnJoinBack || B.Id == BtnIpBack || B.Id == BtnBack)
		{
			U = BackU; Z = -130.f; W = BackW; H = 36.f;
		}
		else if (B.Id >= BtnModeBot && B.Id <= BtnModeJoin)
		{
			U = -222.f + (B.Id - BtnModeBot) * 222.f; Z = 44.f; W = 206.f; H = 78.f; LabelSize = 30.f;
		}
		else if (B.Id >= BtnRematch && B.Id <= BtnLeave)
		{
			U = -250.f + (B.Id - BtnRematch) * 166.7f; Z = -58.f; W = 152.f; H = 50.f;
		}
		else if (B.Id >= BtnJoinSlot0 && B.Id <= BtnJoinSlot2)
		{
			U = 0.f; Z = 48.f - (B.Id - BtnJoinSlot0) * 48.f; W = 480.f; H = 42.f;
		}
		else if (B.Id == BtnJoinRefresh) { U = 90.f; Z = -130.f; W = 160.f; H = 36.f; }
		else if (B.Id == BtnJoinIp)      { U = 260.f; Z = -130.f; W = 160.f; H = 36.f; }
		else if (B.Id >= BtnKeyFirst && B.Id <= BtnKeyLast)
		{
			const int32 K = B.Id - BtnKeyFirst;
			U = 90.f + (K % 3) * 96.f; Z = 66.f - (K / 3) * 50.f; W = 86.f; H = 44.f; LabelSize = 28.f;
		}
		else if (B.Id == BtnIpConnect) { U = -170.f; Z = -54.f; W = 220.f; H = 52.f; LabelSize = 27.f; }
		else if (B.Id == BtnTabGame)   { U = -265.f; Z = 122.f; W = 140.f; H = 40.f; LabelSize = 24.f; }
		else if (B.Id == BtnTabMove)   { U = -115.f; Z = 122.f; W = 140.f; H = 40.f; LabelSize = 24.f; }
		else
		{
			const int32 Row = (B.Id - BtnRowBase) / 2;
			const bool bPlus = (B.Id - BtnRowBase) % 2 == 1;
			int32 Slot = RowSlot(Row, SettingsTab);
			if (Slot == INDEX_NONE) Slot = RowSlot(Row, 1 - SettingsTab);
			U = bPlus ? PlusU : MinusU;
			Z = RowTopZ - FMath::Max(Slot, 0) * RowStep;
			W = StepperW;
			H = StepperH;
			LabelSize = 30.f;
		}
		B.Y = -U; B.Z = Z; B.W = W; B.H = H;
		if (B.Cube) SetCube(B.Cube, FVector(FrontX + ButtonDepth * 0.5f, -U, Z), FVector(ButtonDepth, W, H));
		if (B.Label)
		{
			StyleText(B.Label);
			B.Label->SetRelativeLocation(FVector(ButtonFrontX + 0.6f, -U, Z));
			const float Size = LabelSize;
			B.Label->SetWorldSize(Size);
			const float TextW = B.Label->GetTextLocalSize().Y;
			if (TextW > W - 14.f) B.Label->SetWorldSize(Size * (W - 14.f) / TextW);
		}
	}

	if (GearIcon)
	{
		// Disli ikon dairesel mesh; ekseni +X'e bakacak sekilde cevrilir.
		GearIcon->SetRelativeLocation(FVector(ButtonFrontX + 0.6f, -306.f, FootZ));
		GearIcon->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		GearIcon->SetRelativeScale3D(FVector(0.26f));
		Paint(GearIcon, MatChalk);
	}
	RefreshPlates();
}

void AChessChalkboard::SetPlates(const FChessPlate& White, const FChessPlate& Black)
{
	Plates[0] = White;
	Plates[1] = Black;
	RefreshPlates();
}

void AChessChalkboard::RefreshPlates()
{
	for (int32 s = 0; s < 2; ++s)
	{
		const FChessPlate& P = Plates[s];
		const float U = s == 0 ? -PlateU : PlateU;
		UStaticMeshComponent* Bg = s == 0 ? PlateWhiteBg : PlateBlackBg;
		UStaticMeshComponent* Flag = s == 0 ? PlateWhiteFlag : PlateBlackFlag;
		UTextRenderComponent* Name = s == 0 ? WhiteHeader : BlackHeader;
		UTextRenderComponent* Side = s == 0 ? WhiteSide : BlackSide;
		UTextRenderComponent* Value = s == 0 ? WhiteValue : BlackValue;
		if (!Bg || !Name || !Side || !Value) continue;

		// Sirasi gelen plaka pirinc; sure azaldiysa kirmizi.
		UMaterialInterface* Mat = P.bTurn ? (P.bLow ? MatFlag.Get() : MatBrass.Get()) : MatDeep.Get();
		if (Mat) Bg->SetMaterial(0, Mat);
		const bool bDarkText = P.bTurn && !P.bLow;
		const FColor Main = ChessUi::ForText(bDarkText ? ChessUi::Ink : ChessUi::Chalk);
		const FColor Sub = ChessUi::ForText(bDarkText ? ChessUi::Ink : ChessUi::ChalkSoft);
		Name->SetTextRenderColor(Main);
		Side->SetTextRenderColor(Sub);
		Value->SetTextRenderColor(Main);
		if (Flag) Flag->SetVisibility(CurrentPage == PageMain && P.bLow && !P.bTurn);

		const float Left = U - PlateW * 0.5f + 16.f;
		const float Right = U + PlateW * 0.5f - 14.f;
		const bool bNamed = !P.Name.IsEmpty();
		Value->SetRelativeLocation(FVector(TextX, -Right, PlateZ));
		FitText(Value, P.Value, 44.f, PlateW * 0.5f);
		const float NameRoom = PlateW - 46.f - Value->GetTextLocalSize().Y;
		Name->SetRelativeLocation(FVector(TextX, -Left, bNamed ? PlateZ - 9.f : PlateZ));
		FitText(Name, bNamed ? P.Name : P.Side, bNamed ? 29.f : 32.f, NameRoom);
		Side->SetRelativeLocation(FVector(TextX, -Left, PlateZ + 18.f));
		FitText(Side, bNamed ? P.Side : FString(), 17.f, NameRoom);
	}
}

void AChessChalkboard::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Basilan dugme 120 ms icinde iceri girip cikar (ease-out donus).
	PressTime += DeltaSeconds;
	const float A = FMath::Clamp(PressTime / PressSeconds, 0.f, 1.f);
	const float Depth = PressDepth * FMath::Square(1.f - A);
	if (Buttons.IsValidIndex(PressedButton))
	{
		FChalkButton& B = Buttons[PressedButton];
		if (B.Cube) B.Cube->SetRelativeLocation(FVector(FrontX + ButtonDepth * 0.5f - Depth, B.Y, B.Z));
		if (B.Label) B.Label->SetRelativeLocation(FVector(ButtonFrontX + 0.6f - Depth, B.Y, B.Z));
	}
	if (A >= 1.f)
	{
		PressedButton = INDEX_NONE;
		SetActorTickEnabled(false);
	}
}

void AChessChalkboard::ApplyPage()
{
	const bool bMain = (CurrentPage == PageMain);
	auto Show = [](UPrimitiveComponent* C, bool bShow) { if (C) C->SetVisibility(bShow); };

	Show(LineVertMain, bMain);
	Show(LineHeader, bMain);
	Show(LineFooter, bMain);
	Show(PlateWhiteBg, bMain);
	Show(PlateBlackBg, bMain);
	Show(StatusText, bMain);
	Show(StatusDetail, bMain);
	Show(WhiteHeader, bMain);
	Show(BlackHeader, bMain);
	Show(WhiteSide, bMain);
	Show(BlackSide, bMain);
	Show(WhiteValue, bMain);
	Show(BlackValue, bMain);
	Show(MoveNumText, bMain);
	Show(WhiteMovesText, bMain);
	Show(BlackMovesText, bMain);
	Show(PlateWhiteFlag, bMain && Plates[0].bLow && !Plates[0].bTurn);
	Show(PlateBlackFlag, bMain && Plates[1].bLow && !Plates[1].bTurn);

	Show(LineSettingsTitle, !bMain);
	Show(SettingsTitle, CurrentPage == PageSettings);
	Show(ChoiceTitle, CurrentPage == PageNewGame);
	RefreshRowVisibility();

	const bool bNetPage = CurrentPage == PageMode || CurrentPage == PageJoin || CurrentPage == PageIp;
	Show(PageTitle, bNetPage);
	Show(PageInfo, bNetPage && CurrentPage != PageMode);
	Show(PageHint, CurrentPage == PageIp || CurrentPage == PageMode);
	if (PageTitle)
	{
		const TCHAR* Title = CurrentPage == PageMode ? (BroadcastUiMode == 1 ? TEXT("Oyun menüsü") : TEXT("Yeni oyun")) : (CurrentPage == PageJoin ? TEXT("Oyuna katıl") : TEXT("IP ile katıl"));
		PageTitle->SetText(FText::FromString(Title));
	}
	if (PageInfo && PageHint)
	{
		// Sayfaya gore konum / boyut.
		if (CurrentPage == PageIp)
		{
			PageInfo->SetRelativeLocation(FVector(TextX, 170.f, 48.f));
			PageInfo->SetWorldSize(38.f);
			PageHint->SetRelativeLocation(FVector(TextX, 170.f, 0.f));
			PageHint->SetWorldSize(20.f);
		}
		else if (CurrentPage == PageMode)
		{
			PageHint->SetRelativeLocation(FVector(TextX, 0.f, -12.f));
			PageHint->SetWorldSize(20.f);
		}
		else
		{
			PageInfo->SetRelativeLocation(FVector(TextX, 0.f, 84.f));
			PageInfo->SetWorldSize(22.f);
		}
	}
	RefreshNetTexts();

	for (FChalkButton& B : Buttons)
	{
		const bool bShow = (B.Page == CurrentPage) && !B.bHidden;
		if (B.Id == BtnSettings) Show(GearIcon, bShow);
		Show(B.Cube, bShow);
		Show(B.Label, bShow);
		if (B.Cube) B.Cube->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	}
	RefreshButtonMaterials();
}

void AChessChalkboard::GotoPage(int32 NewPage)
{
	if (NewPage == CurrentPage) return;
	CurrentPage = NewPage;
	if (CurrentPage == PageSettings) { SettingsTab = 0; RefreshRowVisibility(); Layout(); }
	HoveredButton = INDEX_NONE;
	PointerButton = INDEX_NONE;

	// El hala eski butonun yerinde: yeni sayfadaki butonlar el cekilene kadar kilitli kalir (istemsiz basis olmasin).
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (FChalkButton& B : Buttons)
	{
		B.bLatched = true;
		B.Cooldown = Now + 0.5;
	}
	if (CurrentPage == PageSettings) RefreshSettingsTexts();
	ApplyPage();
}

void AChessChalkboard::SetSettingsOpen(bool bOpen)
{
	GotoPage(bOpen ? PageSettings : PageMain);
}

const FChessSettings& AChessChalkboard::GetSettings()
{
	if (!bSettingsLoaded) LoadSettings();
	return Settings;
}

void AChessChalkboard::LoadSettings()
{
	bSettingsLoaded = true;
	if (!GConfig) return;
	int32 IntVal = 0;
	bool BoolVal = false;
	if (GConfig->GetInt(ConfigSection, TEXT("WalkSpeed"), IntVal, GGameUserSettingsIni)) Settings.WalkSpeed = FMath::Clamp(IntVal, 40, 260);
	if (GConfig->GetInt(ConfigSection, TEXT("VignettePct"), IntVal, GGameUserSettingsIni)) Settings.VignettePct = FMath::Clamp(IntVal, 0, 100);
	if (GConfig->GetBool(ConfigSection, TEXT("SnapTurn"), BoolVal, GGameUserSettingsIni)) Settings.bSnapTurn = BoolVal;
	if (GConfig->GetBool(ConfigSection, TEXT("Haptics"), BoolVal, GGameUserSettingsIni)) Settings.bHaptics = BoolVal;
	if (GConfig->GetBool(ConfigSection, TEXT("Teleport"), BoolVal, GGameUserSettingsIni)) Settings.bTeleport = BoolVal;
	if (GConfig->GetBool(ConfigSection, TEXT("ThrowV2"), BoolVal, GGameUserSettingsIni)) Settings.bThrow = BoolVal;
	if (GConfig->GetBool(ConfigSection, TEXT("Sound"), BoolVal, GGameUserSettingsIni)) Settings.bSound = BoolVal;
	if (GConfig->GetInt(ConfigSection, TEXT("BotLevel"), IntVal, GGameUserSettingsIni)) Settings.BotLevel = FMath::Clamp(IntVal, 0, 2);
	if (GConfig->GetInt(ConfigSection, TEXT("BotEngine"), IntVal, GGameUserSettingsIni)) Settings.BotEngine = FMath::Clamp(IntVal, 0, 1);
}

void AChessChalkboard::SaveSettings() const
{
	if (!GConfig) return;
	GConfig->SetInt(ConfigSection, TEXT("WalkSpeed"), Settings.WalkSpeed, GGameUserSettingsIni);
	GConfig->SetInt(ConfigSection, TEXT("VignettePct"), Settings.VignettePct, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("SnapTurn"), Settings.bSnapTurn, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Haptics"), Settings.bHaptics, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Teleport"), Settings.bTeleport, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("ThrowV2"), Settings.bThrow, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Sound"), Settings.bSound, GGameUserSettingsIni);
	GConfig->SetInt(ConfigSection, TEXT("BotLevel"), Settings.BotLevel, GGameUserSettingsIni);
	GConfig->SetInt(ConfigSection, TEXT("BotEngine"), Settings.BotEngine, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AChessChalkboard::ChangeSetting(int32 Row, int32 Dir)
{
	GetSettings();
	switch (Row)
	{
	case 0: Settings.WalkSpeed = FMath::Clamp(Settings.WalkSpeed + 20 * Dir, 40, 260); break;
	case 1: Settings.bTeleport = !Settings.bTeleport; break;
	case 2: Settings.VignettePct = FMath::Clamp(Settings.VignettePct + 10 * Dir, 0, 100); break;
	case 3: Settings.bSnapTurn = !Settings.bSnapTurn; break;
	case 4: Settings.bHaptics = !Settings.bHaptics; break;
	case 5: Settings.bThrow = !Settings.bThrow; break;
	case 6: Settings.bSound = !Settings.bSound; break;
	case 7: Settings.BotEngine = 1 - Settings.BotEngine; break;
	case 8: Settings.BotLevel = FMath::Clamp(Settings.BotLevel + Dir, 0, 2); break;
	default: return;
	}
	SaveSettings();
	RefreshSettingsTexts();
	OnSettingsChanged.Broadcast(Settings);
}

void AChessChalkboard::RefreshSettingsTexts()
{
	if (RowValues.Num() < NumRows) return;
	const FChessSettings& S = GetSettings();

	static const TCHAR* Levels[] = { TEXT("Kolay"), TEXT("Orta"), TEXT("Zor") };
	auto OnOff = [](bool b) { return b ? FString(TEXT("Açık")) : FString(TEXT("Kapalı")); };
	const FString Values[NumRows] = {
		FString::Printf(TEXT("%d cm/sn"), S.WalkSpeed),
		S.bTeleport ? FString(TEXT("Işınlanma")) : FString(TEXT("Kayarak")),
		S.VignettePct == 0 ? FString(TEXT("Kapalı")) : FString::Printf(TEXT("%%%d"), S.VignettePct),
		S.bSnapTurn ? FString(TEXT("Kademeli")) : FString(TEXT("Yumuşak")),
		OnOff(S.bHaptics),
		OnOff(S.bThrow),
		OnOff(S.bSound),
		S.BotEngine == 0 ? FString(TEXT("Ignis")) : FString(TEXT("FlameBot")),
		FString(Levels[FMath::Clamp(S.BotLevel, 0, 2)]),
	};
	for (int32 r = 0; r < NumRows; ++r)
	{
		if (RowValues[r]) RowValues[r]->SetText(FText::FromString(Values[r]));
	}
}

void AChessChalkboard::SetStatus(const FString& Text, FColor Color)
{
	if (!StatusText || !StatusDetail) return;
	// Ilk satir baslik (buyuk), geri kalani aciklama.
	FString Head = Text, Detail;
	Text.Split(TEXT("\n"), &Head, &Detail);
	StatusText->SetTextRenderColor(ChessUi::ForText(Color));
	FitText(StatusText, Head, 40.f, 310.f);
	FitText(StatusDetail, Detail, 23.f, 310.f);
}

void AChessChalkboard::AddMove(bool bWhite, const FString& Notation)
{
	(bWhite ? WhiteMoves : BlackMoves).Add(Notation);
	RebuildHistory();
}

void AChessChalkboard::ClearHistory()
{
	WhiteMoves.Reset();
	BlackMoves.Reset();
	RebuildHistory();
}

void AChessChalkboard::GetHistoryCounts(int32& OutWhite, int32& OutBlack) const
{
	OutWhite = WhiteMoves.Num();
	OutBlack = BlackMoves.Num();
}

void AChessChalkboard::TruncateHistory(int32 WhiteCount, int32 BlackCount)
{
	if (WhiteMoves.Num() > WhiteCount) WhiteMoves.SetNum(WhiteCount);
	if (BlackMoves.Num() > BlackCount) BlackMoves.SetNum(BlackCount);
	RebuildHistory();
}

void AChessChalkboard::RebuildHistory()
{
	if (!WhiteMovesText || !BlackMovesText) return;

	const int32 Rows = FMath::Max(WhiteMoves.Num(), BlackMoves.Num());
	const int32 Start = FMath::Max(0, Rows - HistoryRows);

	FString Nums, WhiteLines, BlackLines;
	for (int32 i = Start; i < Rows; ++i)
	{
		const TCHAR* Br = (i == Start) ? TEXT("") : TEXT("\n");
		Nums += Br + FString::Printf(TEXT("%d."), i + 1);
		WhiteLines += Br + (WhiteMoves.IsValidIndex(i) ? WhiteMoves[i] : FString(TEXT(" ")));
		BlackLines += Br + (BlackMoves.IsValidIndex(i) ? BlackMoves[i] : FString(TEXT(" ")));
	}
	if (MoveNumText) MoveNumText->SetText(FText::FromString(Nums));
	WhiteMovesText->SetText(FText::FromString(WhiteLines));
	BlackMovesText->SetText(FText::FromString(BlackLines));
}

void AChessChalkboard::SetNewGameHighlight(bool bHighlight)
{
	if (bNewGameHighlight == bHighlight) return;
	bNewGameHighlight = bHighlight;
	for (FChalkButton& B : Buttons)
	{
		if (B.Id == BtnNewGame && B.Label)
		{
			B.Label->SetText(FText::FromString(bHighlight ? TEXT("Tekrar oyna") : TEXT("Yeni oyun")));
		}
	}
	RefreshButtonMaterials();
}

void AChessChalkboard::RefreshButtonMaterials()
{
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		FChalkButton& B = Buttons[i];
		if (!B.Cube) continue;
		const bool bHover = (i == HoveredButton) || (i == PointerButton);
		// Sayfa basina tek birincil eylem pirinc; digerleri sessiz. Renk secimi taraflarin rengindedir.
		const bool bPrimary = B.Id == BtnNewGame || B.Id == BtnAccept || B.Id == BtnModeBot || B.Id == BtnIpConnect
			|| B.Id == BtnJoinSlot0 || (B.Id == BtnTabGame && SettingsTab == 0) || (B.Id == BtnTabMove && SettingsTab == 1)
			|| (B.Id == BtnRematch && bNewGameHighlight);
		UMaterialInterface* Mat = bPrimary ? MatBrass.Get() : MatRaised.Get();
		FColor Ink = bPrimary ? ChessUi::Ink : ChessUi::Chalk;
		if (B.Id == BtnPlayWhite) { Mat = MatChalk; Ink = ChessUi::Ink; }
		if (B.Id == BtnPlayBlack) { Mat = MatDeep; Ink = ChessUi::Chalk; }
		if (bHover)
		{
			if (bPrimary || B.Id == BtnPlayWhite) Mat = MatBrassLit;
			else Mat = MatDim;
			if (bPrimary || B.Id == BtnPlayWhite) Ink = ChessUi::Ink;
		}
		if (Mat && B.Cube->GetMaterial(0) != Mat) B.Cube->SetMaterial(0, Mat);
		if (B.Label) B.Label->SetTextRenderColor(ChessUi::ForText(Ink));
	}
}

void AChessChalkboard::RefreshRowVisibility()
{
	for (int32 r = 0; r < NumRows; ++r)
	{
		const bool bInTab = RowSlot(r, SettingsTab) != INDEX_NONE;
		const bool bShow = CurrentPage == PageSettings && bInTab;
		if (RowLabels.IsValidIndex(r) && RowLabels[r]) RowLabels[r]->SetVisibility(bShow);
		if (RowValues.IsValidIndex(r) && RowValues[r]) RowValues[r]->SetVisibility(bShow);
		for (FChalkButton& B : Buttons)
		{
			if (B.Id == BtnRowBase + r * 2 || B.Id == BtnRowBase + r * 2 + 1) B.bHidden = !bInTab;
		}
	}
}

int32 AChessChalkboard::ButtonAt(const FVector& WorldLocation, float MaxDistance) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	// On yuzun onunde olmali ve (en fazla MaxDistance) yakin.
	if (Local.X < FrontX || Local.X > ButtonFrontX + MaxDistance) return INDEX_NONE;
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		const FChalkButton& B = Buttons[i];
		if (B.Page != CurrentPage || B.bHidden) continue;
		if (FMath::Abs(Local.Z - B.Z) <= B.H * 0.5f && FMath::Abs(Local.Y - B.Y) <= B.W * 0.5f) return i;
	}
	return INDEX_NONE;
}

void AChessChalkboard::UpdateHover(const FVector& HandA, const FVector& HandB)
{
	int32 Index = ButtonAt(HandA, 20.f);
	if (Index == INDEX_NONE) Index = ButtonAt(HandB, 20.f);
	if (Index != HoveredButton)
	{
		HoveredButton = Index;
		RefreshButtonMaterials();
	}

	// El butondan (20 cm bolgesinden) cikinca kilit acilir: her dokunus tek basis.
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		if (i != Index) Buttons[i].bLatched = false;
	}
}

void AChessChalkboard::PressButton(int32 ButtonIdx, bool bUseLatch)
{
	if (!Buttons.IsValidIndex(ButtonIdx)) return;
	FChalkButton& B = Buttons[ButtonIdx];
	if (B.Page != CurrentPage || B.bHidden) return;
	if (bUseLatch && B.bLatched) return;
	B.bLatched = true;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if (Now < B.Cooldown) return;
	const bool bStepper = (B.Id >= BtnRowBase && B.Id < BtnBack) || (B.Id >= BtnKeyFirst && B.Id <= BtnKeyLast);
	B.Cooldown = Now + (bStepper ? 0.25 : 0.8);

	AChessDemoDirector::LogSfx(ClickSound, 0.8f, 1.f);
	if (ClickSound && GetSettings().bSound) UGameplayStatics::PlaySound2D(this, ClickSound, 0.8f);
	if (Buttons.IsValidIndex(PressedButton)) { PressTime = PressSeconds; Tick(0.f); } // onceki yerine otursun
	PressedButton = ButtonIdx;
	PressTime = 0.f;
	SetActorTickEnabled(true);
	Tick(0.f);
	RunAction(B.Id);
}

void AChessChalkboard::RunAction(int32 Id)
{
	UChessNetSubsystem* Net = GetNet();
	if (Id == BtnNewGame) GotoPage(PageMode);
	else if (Id == BtnModeBot || Id == BtnModeHost)
	{
		ChoiceMode = (Id == BtnModeHost) ? 1 : 0;
		if (ChoiceTitle) ChoiceTitle->SetText(FText::FromString(ChoiceMode == 1 ? TEXT("Oyun kur: rengini seç") : TEXT("Bota karşı: rengini seç")));
		GotoPage(PageNewGame);
	}
	else if (Id == BtnModeJoin)
	{
		GotoPage(PageJoin);
		if (Net) Net->FindGames();
	}
	else if (Id == BtnModeBack) GotoPage(PageMain);
	else if (Id >= BtnRematch && Id <= BtnResign)
	{
		GotoPage(PageMain);
		OnPvpAction.Broadcast(Id == BtnRematch ? 1 : (Id == BtnDraw ? 2 : 3));
	}
	else if (Id == BtnLeave)
	{
		GotoPage(PageMain);
		if (Net) Net->Leave();
	}
	else if (Id == BtnAccept || Id == BtnDecline)
	{
		OnPvpAction.Broadcast(Id == BtnAccept ? 4 : 5);
	}
	else if (Id >= BtnJoinSlot0 && Id <= BtnJoinSlot2)
	{
		if (Net) Net->JoinFound(Id - BtnJoinSlot0);
	}
	else if (Id == BtnJoinRefresh)
	{
		if (Net) Net->FindGames();
	}
	else if (Id == BtnJoinIp) GotoPage(PageIp);
	else if (Id == BtnJoinBack) GotoPage(PageMode);
	else if (Id >= BtnKeyFirst && Id <= BtnKeyLast)
	{
		const int32 K = Id - BtnKeyFirst;
		if (K == 11) { if (IpEntry.Len() > 0) IpEntry.LeftChopInline(1); }
		else if (IpEntry.Len() < 21)
		{
			static const TCHAR* Chars[] = { TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6"), TEXT("7"), TEXT("8"), TEXT("9"), TEXT("."), TEXT("0") };
			IpEntry += Chars[K];
		}
		RefreshNetTexts();
	}
	else if (Id == BtnIpConnect)
	{
		if (Net && !IpEntry.IsEmpty()) Net->JoinAddress(IpEntry);
	}
	else if (Id == BtnIpBack) GotoPage(PageJoin);
	else if (Id == BtnPlayWhite || Id == BtnPlayBlack)
	{
		GotoPage(PageMain);
		if (ChoiceMode == 1)
		{
			if (Net) Net->HostGame(Id == BtnPlayWhite);
		}
		else
		{
			OnNewGameChosen.Broadcast(Id == BtnPlayWhite);
		}
	}
	else if (Id == BtnCancelNew) GotoPage(PageMode);
	else if (Id == BtnUndo) OnUndoPressed.Broadcast();
	else if (Id == BtnSettings) GotoPage(PageSettings);
	else if (Id == BtnBack) GotoPage(PageMain);
	else if (Id == BtnTabGame || Id == BtnTabMove)
	{
		SettingsTab = (Id == BtnTabMove) ? 1 : 0;
		RefreshRowVisibility();
		Layout();
		ApplyPage();
	}
	else if (Id >= BtnRowBase && Id < BtnBack)
	{
		const int32 Row = (Id - BtnRowBase) / 2;
		const bool bPlus = (Id - BtnRowBase) % 2 == 1;
		ChangeSetting(Row, bPlus ? +1 : -1);
	}
}

bool AChessChalkboard::TryPoke(const FVector& HandLocation)
{
	const int32 Index = ButtonAt(HandLocation, PokeDistance);
	if (Index == INDEX_NONE) return false;
	const bool bWasLatched = Buttons[Index].bLatched;
	PressButton(Index, true);
	return !bWasLatched;
}

void AChessChalkboard::SetPointerHover(const UPrimitiveComponent* Comp)
{
	int32 Index = INDEX_NONE;
	if (Comp)
	{
		for (int32 i = 0; i < Buttons.Num(); ++i)
		{
			if (Buttons[i].Cube == Comp && Buttons[i].Page == CurrentPage && !Buttons[i].bHidden) { Index = i; break; }
		}
	}
	if (Index != PointerButton)
	{
		PointerButton = Index;
		RefreshButtonMaterials();
	}
}

bool AChessChalkboard::IsButtonComponent(const UPrimitiveComponent* Comp) const
{
	for (const FChalkButton& B : Buttons)
	{
		if (B.Cube == Comp && B.Page == CurrentPage && !B.bHidden) return true;
	}
	return false;
}

bool AChessChalkboard::PressComponent(const UPrimitiveComponent* Comp)
{
	if (!Comp) return false;
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		if (Buttons[i].Cube == Comp && Buttons[i].Page == CurrentPage && !Buttons[i].bHidden)
		{
			PressButton(i, false);
			return true;
		}
	}
	return false;
}

// ---------------- Ag oyunu ----------------

UChessNetSubsystem* AChessChalkboard::GetNet() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UChessNetSubsystem>() : nullptr;
}

void AChessChalkboard::BeginPlay()
{
	Super::BeginPlay();
	RebuildComponentTables();
	Layout();
	ApplyPage();
	RebuildHistory();
	if (UChessNetSubsystem* Net = GetNet())
	{
		NetChangedHandle = Net->OnNetChanged.AddUObject(this, &AChessChalkboard::RefreshNetTexts);
	}
}

void AChessChalkboard::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UChessNetSubsystem* Net = GetNet())
	{
		Net->OnNetChanged.Remove(NetChangedHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AChessChalkboard::SetButtonHidden(int32 Id, bool bHide, bool& bChanged)
{
	for (FChalkButton& B : Buttons)
	{
		if (B.Id == Id && B.bHidden != bHide)
		{
			B.bHidden = bHide;
			bChanged = true;
		}
	}
}

void AChessChalkboard::SetButtonLabel(int32 Id, const FString& Text)
{
	for (FChalkButton& B : Buttons)
	{
		if (B.Id == Id && B.Label) B.Label->SetText(FText::FromString(Text));
	}
}

void AChessChalkboard::SetNetUi(bool bNetGame, bool bIncomingOffer, int32 BroadcastMode)
{
	bool bChanged = (bNetUi != bNetGame) || (BroadcastUiMode != BroadcastMode);
	bNetUi = bNetGame;
	BroadcastUiMode = BroadcastMode;
	for (int32 Id = BtnRematch; Id <= BtnLeave; ++Id)
	{
		bool bHide = !bNetGame;
		if (BroadcastMode == 1) bHide = !(Id == BtnDraw || Id == BtnResign); // oyuncu: sadece beraberlik / teslim istegi
		else if (BroadcastMode == 2) bHide = true;                            // hakem: yesil tahtada ag dugmesi yok
		SetButtonHidden(Id, bHide, bChanged);
	}
	if (BroadcastMode != 0)
	{
		// Bota donus / host kur / katil ve (hakemde) geri al, yeni oyun yayin modunda kapali.
		for (int32 Id = BtnModeBot; Id <= BtnModeJoin; ++Id) SetButtonHidden(Id, true, bChanged);
		if (BroadcastMode == 1) SetButtonLabel(BtnNewGame, TEXT("Menü"));
	}
	// Alt serit: gelen teklifte yalniz Kabul / Reddet.
	SetButtonHidden(BtnNewGame, bIncomingOffer || BroadcastMode == 2, bChanged);
	SetButtonHidden(BtnUndo, bIncomingOffer || BroadcastMode == 2, bChanged); // yayin modunda oyuncunun istegi hakeme gider
	SetButtonHidden(BtnSettings, bIncomingOffer, bChanged);
	SetButtonHidden(BtnAccept, !bIncomingOffer, bChanged);
	SetButtonHidden(BtnDecline, !bIncomingOffer, bChanged);
	if (bChanged) ApplyPage();
}

void AChessChalkboard::RefreshNetTexts()
{
	UChessNetSubsystem* Net = GetNet();
	if (!PageInfo || !PageHint) return;

	if (CurrentPage == PageMode)
	{
		PageHint->SetText(FText::FromString(BroadcastUiMode == 1 ? TEXT("Geri alma, beraberlik ve pes isteği hakeme gider")
			: (bNetUi ? TEXT("Ağ oyunu") : TEXT("Aynı Wi-Fi ağındaki iki gözlük birlikte oynayabilir"))));
	}
	else if (CurrentPage == PageJoin)
	{
		FString Status = Net ? Net->GetStatusText() : FString(TEXT("Ağ kullanılamıyor"));
		if (Status.IsEmpty()) Status = TEXT("Oyun aramak için Yenile");
		PageInfo->SetText(FText::FromString(Status.Replace(TEXT("\n"), TEXT(" - "))));

		const TArray<FChessFoundGame> Empty;
		const TArray<FChessFoundGame>& Found = Net ? Net->GetFoundGames() : Empty;
		bool bChanged = false;
		for (int32 i = 0; i < 3; ++i)
		{
			const bool bHas = Found.IsValidIndex(i);
			SetButtonHidden(BtnJoinSlot0 + i, !bHas, bChanged);
			if (bHas) SetButtonLabel(BtnJoinSlot0 + i, FString::Printf(TEXT("Katıl: %s"), *Found[i].Name));
		}
		if (bChanged)
		{
			for (FChalkButton& B : Buttons)
			{
				if (B.Page != PageJoin) continue;
				const bool bShow = !B.bHidden;
				if (B.Cube) { B.Cube->SetVisibility(bShow); B.Cube->SetCollisionEnabled(bShow ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision); }
				if (B.Label) B.Label->SetVisibility(bShow);
			}
		}
	}
	else if (CurrentPage == PageIp)
	{
		PageInfo->SetText(FText::FromString(IpEntry.IsEmpty() ? FString(TEXT("_")) : IpEntry));
		FString Status = Net ? Net->GetStatusText() : FString();
		if (Status.IsEmpty() || !Status.StartsWith(TEXT("Bağlan"))) Status = TEXT("Rakibin tahtasında\nyazan IP'yi girin");
		PageHint->SetText(FText::FromString(Status));
	}
}

bool AChessChalkboard::DemoButtonLocation(int32 Id, FVector& Out) const
{
	for (const FChalkButton& B : Buttons)
	{
		if (B.Id != Id || B.Page != CurrentPage || B.bHidden || !B.Cube) continue;
		Out = B.Cube->GetComponentLocation();
		return true;
	}
	return false;
}

bool AChessChalkboard::DebugPressId(int32 Id)
{
	for (int32 i = 0; i < Buttons.Num(); ++i)
	{
		if (Buttons[i].Id == Id && Buttons[i].Page == CurrentPage && !Buttons[i].bHidden)
		{
			Buttons[i].Cooldown = 0.0;
			PressButton(i, false);
			return true;
		}
	}
	return false;
}

bool AChessChalkboard::IsInitiallyHidden(int32 Id) const
{
	// Ag oyunu dugmeleri ve bos oyun satirlari baslangicta gizli.
	return (Id >= BtnRematch && Id <= BtnLeave) || Id == BtnAccept || Id == BtnDecline
		|| (Id >= BtnJoinSlot0 && Id <= BtnJoinSlot2);
}

int32 AChessChalkboard::PageForId(int32 Id) const
{
	if (Id == BtnNewGame || Id == BtnSettings || Id == BtnUndo || Id == BtnAccept || Id == BtnDecline) return PageMain;
	if (Id >= BtnPlayWhite && Id <= BtnCancelNew) return PageNewGame;
	if (Id >= BtnModeBot && Id <= BtnModeBack) return PageMode;
	if (Id >= BtnJoinSlot0 && Id <= BtnJoinBack) return PageJoin;
	if (Id >= BtnKeyFirst && Id <= BtnIpBack) return PageIp;
	return PageSettings;
}

void AChessChalkboard::RebuildComponentTables()
{
	TMap<FString, UTextRenderComponent*> Texts;
	TInlineComponentArray<UTextRenderComponent*> TextComps(this);
	for (UTextRenderComponent* T : TextComps) { if (T) Texts.Add(T->GetName(), T); }

	// Eski degerleri (gizli / kilit) kimlige gore koru.
	TMap<int32, bool> HiddenById;
	for (const FChalkButton& B : Buttons) HiddenById.Add(B.Id, B.bHidden);

	TArray<FChalkButton> NewButtons;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (UStaticMeshComponent* M : Meshes)
	{
		if (!M) continue;
		const FString Name = M->GetName();
		if (!Name.StartsWith(TEXT("Btn_"))) continue;
		FChalkButton B;
		B.Id = FCString::Atoi(*Name.Mid(4));
		B.Page = PageForId(B.Id);
		B.Cube = M;
		B.Label = Texts.FindRef(Name + TEXT("_Label"));
		const bool* OldHidden = HiddenById.Find(B.Id);
		B.bHidden = OldHidden ? *OldHidden : IsInitiallyHidden(B.Id);
		NewButtons.Add(B);
	}
	NewButtons.Sort([](const FChalkButton& A, const FChalkButton& B) { return A.Id < B.Id; });
	Buttons = MoveTemp(NewButtons);

	RowLabels.Reset();
	RowValues.Reset();
	for (int32 r = 0; r < NumRows; ++r)
	{
		if (UTextRenderComponent* L = Texts.FindRef(FString::Printf(TEXT("RowLabel_%d"), r)))
		{
			L->SetText(FText::FromString(RowNames[r]));
			RowLabels.Add(L);
		}
		if (UTextRenderComponent* V = Texts.FindRef(FString::Printf(TEXT("RowValue_%d"), r))) RowValues.Add(V);
	}
	HoveredButton = INDEX_NONE;
	PointerButton = INDEX_NONE;
}
