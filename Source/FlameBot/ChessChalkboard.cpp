#include "ChessChalkboard.h"

#include "ChessNetSubsystem.h"
#include "Engine/GameInstance.h"

#include "CoreGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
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
	constexpr float TextX = FrontX + 0.6f;
	constexpr float ButtonDepth = 4.f;
	constexpr float ButtonFrontX = FrontX + ButtonDepth;

	// Ana sayfa: sag altta uc buton (yerel Y boyunca)
	constexpr float ButtonW = 104.f;
	constexpr float ButtonH = 100.f;                 // yerel Z boyunca
	constexpr float ButtonZ = -80.f;
	constexpr float NewGameY = -62.f;
	constexpr float UndoY = -175.f;
	constexpr float SettingsY = -288.f;

	// Yeni Oyun sayfasi
	constexpr float ChoiceW = 200.f;
	constexpr float ChoiceH = 100.f;
	constexpr float ChoiceZ = -20.f;
	constexpr float ChoiceWhiteY = 110.f;            // izleyicinin solu
	constexpr float ChoiceBlackY = -110.f;
	constexpr float CancelZ = -125.f;

	// Ayarlar sayfasi duzeni
	constexpr float RowTopZ = 92.f;
	constexpr float RowStep = 30.f;
	constexpr float StepperW = 70.f;
	constexpr float StepperH = 24.f;
	constexpr float MinusY = 20.f;
	constexpr float ValueY = -110.f;
	constexpr float PlusY = -240.f;
	constexpr float BackZ = -148.f;
	constexpr float BackW = 170.f;
	constexpr float BackH = 22.f;

	constexpr const TCHAR* ConfigSection = TEXT("FlameBotSettings");

	const TCHAR* RowNames[] = { TEXT("Yurume hizi"), TEXT("Hareket"), TEXT("Vinyet (tunel)"), TEXT("Donus tipi"), TEXT("Titresim"), TEXT("Firlatma"), TEXT("Ses"), TEXT("Bot seviyesi") };
}

AChessChalkboard::AChessChalkboard()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	CubeMesh = FindAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));
	GearMesh = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Gear.SM_Gear"));
	MatChalk = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Chalk.MI_Chalk"));
	MatLine = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_ChalkLine.MI_ChalkLine"));
	MatFrame = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Table.MI_Table"));
	MatButton = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Button.MI_Button"));
	MatButtonHover = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_ButtonHover.MI_ButtonHover"));
	ClickSound = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Click.S_Click"));

	Slab = MakeCube(TEXT("Slab"), MatChalk, true);
	Frame = MakeCube(TEXT("Frame"), MatFrame);
	LegLeft = MakeCube(TEXT("LegLeft"), MatFrame);
	LegRight = MakeCube(TEXT("LegRight"), MatFrame);
	LineVertMain = MakeCube(TEXT("LineVertMain"), MatLine);
	LineVertHistory = MakeCube(TEXT("LineVertHistory"), MatLine);
	LineHorizRight = MakeCube(TEXT("LineHorizRight"), MatLine);
	LineHeader = MakeCube(TEXT("LineHeader"), MatLine);
	LineSettingsTitle = MakeCube(TEXT("LineSettingsTitle"), MatLine);

	const FColor Chalk(245, 245, 230);
	StatusText = MakeText(TEXT("StatusText"), EHTA_Center, EVRTA_TextCenter, Chalk);
	WhiteHeader = MakeText(TEXT("WhiteHeader"), EHTA_Center, EVRTA_TextCenter, FColor(255, 255, 255));
	BlackHeader = MakeText(TEXT("BlackHeader"), EHTA_Center, EVRTA_TextCenter, FColor(150, 190, 255));
	WhiteMovesText = MakeText(TEXT("WhiteMoves"), EHTA_Left, EVRTA_TextTop, Chalk);
	BlackMovesText = MakeText(TEXT("BlackMoves"), EHTA_Left, EVRTA_TextTop, FColor(190, 215, 255));
	WhiteHeader->SetText(FText::FromString(TEXT("BEYAZ")));
	BlackHeader->SetText(FText::FromString(TEXT("SIYAH")));

	SettingsTitle = MakeText(TEXT("SettingsTitle"), EHTA_Center, EVRTA_TextCenter, FColor(255, 215, 110));
	SettingsTitle->SetText(FText::FromString(TEXT("AYARLAR")));
	ChoiceTitle = MakeText(TEXT("ChoiceTitle"), EHTA_Center, EVRTA_TextCenter, FColor(255, 215, 110));
	ChoiceTitle->SetText(FText::FromString(TEXT("YENI OYUN - RENK SEC")));
	PageTitle = MakeText(TEXT("PageTitle"), EHTA_Center, EVRTA_TextCenter, FColor(255, 215, 110));
	PageInfo = MakeText(TEXT("PageInfo"), EHTA_Center, EVRTA_TextCenter, Chalk);
	PageHint = MakeText(TEXT("PageHint"), EHTA_Center, EVRTA_TextCenter, FColor(190, 215, 255));
	for (int32 r = 0; r < NumRows; ++r)
	{
		UTextRenderComponent* Label = MakeText(*FString::Printf(TEXT("RowLabel_%d"), r), EHTA_Left, EVRTA_TextCenter, Chalk);
		Label->SetText(FText::FromString(RowNames[r]));
		RowLabels.Add(Label);
		RowValues.Add(MakeText(*FString::Printf(TEXT("RowValue_%d"), r), EHTA_Center, EVRTA_TextCenter, FColor(255, 215, 110)));
	}

	AddButton(BtnNewGame, PageMain, TEXT("Yeni Oyun"));
	AddButton(BtnUndo, PageMain, TEXT("Geri Al"));
	AddButton(BtnSettings, PageMain, TEXT("Ayarlar"));
	AddButton(BtnPlayWhite, PageNewGame, TEXT("BEYAZ"));
	AddButton(BtnPlayBlack, PageNewGame, TEXT("SIYAH"));
	AddButton(BtnCancelNew, PageNewGame, TEXT("Geri"));

	// Mod sayfasi (Yeni Oyun): bota karsi / oyun kur / oyuna katil; ag oyununda ek dugmeler.
	AddButton(BtnModeBot, PageMode, TEXT("Bota karsi"));
	AddButton(BtnModeHost, PageMode, TEXT("Oyun kur"));
	AddButton(BtnModeJoin, PageMode, TEXT("Oyuna katil"));
	AddButton(BtnRematch, PageMode, TEXT("Rovans"));
	AddButton(BtnDraw, PageMode, TEXT("Beraberlik"));
	AddButton(BtnResign, PageMode, TEXT("Teslim ol"));
	AddButton(BtnLeave, PageMode, TEXT("Oyundan cik"));
	AddButton(BtnModeBack, PageMode, TEXT("Geri"));

	// Ana sayfa: gelen teklif icin
	AddButton(BtnAccept, PageMain, TEXT("Kabul"));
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
	AddButton(BtnIpConnect, PageIp, TEXT("Baglan"));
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

	GearIcon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GearIcon"));
	GearIcon->SetupAttachment(Root);
	GearIcon->SetStaticMesh(GearMesh);
	GearIcon->SetMaterial(0, MatLine);
	GearIcon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GearIcon->SetCastShadow(false);

	SetStatus(TEXT("FlameBot"), FColor(245, 245, 230));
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
	return T;
}

void AChessChalkboard::AddButton(int32 Id, int32 Page, const TCHAR* LabelText)
{
	const FString Name = FString::Printf(TEXT("Btn_%d"), Id);
	FChalkButton B;
	B.Id = Id;
	B.Page = Page;
	B.Cube = MakeCube(*Name, MatButton, true);
	B.Label = MakeText(*(Name + TEXT("_Label")), EHTA_Center, EVRTA_TextCenter, FColor(0, 0, 0)); // acik mavi dugme uzerinde koyu yazi (TextRender daha acik gorunuyor, siyah kullan)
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

	const float HalfW = Width * 0.5f;
	const float HalfH = Height * 0.5f;

	SetCube(Slab, FVector(0.f, 0.f, 0.f), FVector(SlabDepth, Width, Height));
	SetCube(Frame, FVector(-2.f, 0.f, 0.f), FVector(SlabDepth, Width + 16.f, Height + 16.f));
	SetCube(LegLeft, FVector(-2.f, HalfW - 20.f, -HalfH - BottomHeight * 0.5f), FVector(SlabDepth, 10.f, BottomHeight));
	SetCube(LegRight, FVector(-2.f, -HalfW + 20.f, -HalfH - BottomHeight * 0.5f), FVector(SlabDepth, 10.f, BottomHeight));

	// Bolme cizgileri
	SetCube(LineVertMain, FVector(LineX, 0.f, 0.f), FVector(0.4f, 1.2f, Height - 10.f));
	SetCube(LineVertHistory, FVector(LineX, HalfW * 0.5f, -15.f), FVector(0.4f, 1.0f, Height - 40.f));
	SetCube(LineHorizRight, FVector(LineX, -HalfW * 0.5f, 0.f), FVector(0.4f, HalfW - 20.f, 1.2f));
	SetCube(LineHeader, FVector(LineX, HalfW * 0.5f, HalfH - 36.f), FVector(0.4f, HalfW - 20.f, 1.0f));
	SetCube(LineSettingsTitle, FVector(LineX, 0.f, HalfH - 52.f), FVector(0.4f, Width - 60.f, 1.2f));

	const float HistoryTop = HalfH - 42.f;
	if (WhiteHeader)
	{
		WhiteHeader->SetRelativeLocation(FVector(TextX, HalfW * 0.75f, HalfH - 20.f));
		WhiteHeader->SetWorldSize(16.f);
		BlackHeader->SetRelativeLocation(FVector(TextX, HalfW * 0.25f, HalfH - 20.f));
		BlackHeader->SetWorldSize(16.f);
		WhiteMovesText->SetRelativeLocation(FVector(TextX, HalfW - 12.f, HistoryTop));
		WhiteMovesText->SetWorldSize(13.f);
		BlackMovesText->SetRelativeLocation(FVector(TextX, HalfW * 0.5f - 12.f, HistoryTop));
		BlackMovesText->SetWorldSize(13.f);
	}

	if (StatusText)
	{
		StatusText->SetRelativeLocation(FVector(TextX, -HalfW * 0.5f, HalfH * 0.5f));
		StatusText->SetWorldSize(20.f);
	}

	// Ayarlar ve Yeni Oyun sayfasi basliklari
	if (SettingsTitle)
	{
		SettingsTitle->SetRelativeLocation(FVector(TextX, 0.f, HalfH - 26.f));
		SettingsTitle->SetWorldSize(24.f);
	}
	if (ChoiceTitle)
	{
		ChoiceTitle->SetRelativeLocation(FVector(TextX, 0.f, HalfH - 26.f));
		ChoiceTitle->SetWorldSize(24.f);
	}

	if (PageTitle)
	{
		PageTitle->SetRelativeLocation(FVector(TextX, 0.f, HalfH - 26.f));
		PageTitle->SetWorldSize(24.f);
	}

	// Ayarlar satirlari: etiket solda, [-] deger [+] sagda
	for (int32 r = 0; r < RowLabels.Num(); ++r)
	{
		const float Z = RowTopZ - r * RowStep;
		RowLabels[r]->SetRelativeLocation(FVector(TextX, HalfW - 30.f, Z));
		RowLabels[r]->SetWorldSize(16.f);
		RowValues[r]->SetRelativeLocation(FVector(TextX, ValueY, Z));
		RowValues[r]->SetWorldSize(16.f);
	}

	// Butonlar
	for (FChalkButton& B : Buttons)
	{
		float Y = 0.f, Z = 0.f, W = ButtonW, H = ButtonH, LabelDZ = 0.f, LabelSize = 13.f;
		if (B.Id == BtnNewGame)       { Y = NewGameY; Z = ButtonZ; }
		else if (B.Id == BtnUndo)     { Y = UndoY; Z = ButtonZ; }
		else if (B.Id == BtnSettings) { Y = SettingsY; Z = ButtonZ; LabelDZ = -28.f; }
		else if (B.Id == BtnPlayWhite) { Y = ChoiceWhiteY; Z = ChoiceZ; W = ChoiceW; H = ChoiceH; LabelSize = 28.f; }
		else if (B.Id == BtnPlayBlack) { Y = ChoiceBlackY; Z = ChoiceZ; W = ChoiceW; H = ChoiceH; LabelSize = 28.f; }
		else if (B.Id == BtnCancelNew) { Y = 0.f; Z = CancelZ; W = BackW; H = BackH; LabelSize = 16.f; }
		else if (B.Id == BtnBack)     { Y = ValueY; Z = BackZ; W = BackW; H = BackH; LabelSize = 16.f; }
		else if (B.Id >= BtnModeBot && B.Id <= BtnModeJoin)
		{
			Y = 230.f - (B.Id - BtnModeBot) * 230.f; Z = 50.f; W = 200.f; H = 80.f; LabelSize = 20.f;
		}
		else if (B.Id >= BtnRematch && B.Id <= BtnLeave)
		{
			Y = 255.f - (B.Id - BtnRematch) * 170.f; Z = -45.f; W = 150.f; H = 56.f; LabelSize = 15.f;
		}
		else if (B.Id == BtnModeBack) { Y = 0.f; Z = -128.f; W = BackW; H = 28.f; LabelSize = 16.f; }
		else if (B.Id == BtnAccept)   { Y = -95.f; Z = 25.f; W = 120.f; H = 34.f; LabelSize = 16.f; }
		else if (B.Id == BtnDecline)  { Y = -255.f; Z = 25.f; W = 120.f; H = 34.f; LabelSize = 16.f; }
		else if (B.Id >= BtnJoinSlot0 && B.Id <= BtnJoinSlot2)
		{
			Y = 0.f; Z = 50.f - (B.Id - BtnJoinSlot0) * 45.f; W = 440.f; H = 38.f; LabelSize = 16.f;
		}
		else if (B.Id >= BtnJoinRefresh && B.Id <= BtnJoinBack)
		{
			Y = 220.f - (B.Id - BtnJoinRefresh) * 220.f; Z = -120.f; W = 170.f; H = 34.f; LabelSize = 16.f;
		}
		else if (B.Id >= BtnKeyFirst && B.Id <= BtnKeyLast)
		{
			const int32 K = B.Id - BtnKeyFirst;
			Y = -60.f - (K % 3) * 90.f; Z = 85.f - (K / 3) * 50.f; W = 80.f; H = 44.f; LabelSize = 22.f;
		}
		else if (B.Id == BtnIpConnect) { Y = 170.f; Z = -65.f; W = 220.f; H = 50.f; LabelSize = 20.f; }
		else if (B.Id == BtnIpBack)    { Y = 170.f; Z = -130.f; W = 170.f; H = 28.f; LabelSize = 16.f; }
		else
		{
			const int32 Row = (B.Id - BtnRowBase) / 2;
			const bool bPlus = (B.Id - BtnRowBase) % 2 == 1;
			Y = bPlus ? PlusY : MinusY;
			Z = RowTopZ - Row * RowStep;
			W = StepperW;
			H = StepperH;
			LabelSize = 22.f;
		}
		B.Y = Y; B.Z = Z; B.W = W; B.H = H;
		if (B.Cube) SetCube(B.Cube, FVector(FrontX + ButtonDepth * 0.5f, Y, Z), FVector(ButtonDepth, W, H));
		if (B.Label)
		{
			B.Label->SetRelativeLocation(FVector(ButtonFrontX + 0.5f, Y, Z + LabelDZ));
			B.Label->SetWorldSize(LabelSize);
		}
	}

	if (GearIcon)
	{
		// Disli ikon dairesel mesh; ekseni +X'e bakacak sekilde cevrilir.
		GearIcon->SetRelativeLocation(FVector(ButtonFrontX + 0.4f, SettingsY, ButtonZ + 16.f));
		GearIcon->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
		GearIcon->SetRelativeScale3D(FVector(0.30f));
	}
}

void AChessChalkboard::ApplyPage()
{
	const bool bMain = (CurrentPage == PageMain);
	auto Show = [](UPrimitiveComponent* C, bool bShow) { if (C) C->SetVisibility(bShow); };

	Show(LineVertMain, bMain);
	Show(LineVertHistory, bMain);
	Show(LineHorizRight, bMain);
	Show(LineHeader, bMain);
	Show(StatusText, bMain);
	Show(WhiteHeader, bMain);
	Show(BlackHeader, bMain);
	Show(WhiteMovesText, bMain);
	Show(BlackMovesText, bMain);
	Show(GearIcon, bMain);

	Show(LineSettingsTitle, !bMain);
	Show(SettingsTitle, CurrentPage == PageSettings);
	Show(ChoiceTitle, CurrentPage == PageNewGame);
	for (UTextRenderComponent* T : RowLabels) Show(T, CurrentPage == PageSettings);
	for (UTextRenderComponent* T : RowValues) Show(T, CurrentPage == PageSettings);

	const bool bNetPage = CurrentPage == PageMode || CurrentPage == PageJoin || CurrentPage == PageIp;
	Show(PageTitle, bNetPage);
	Show(PageInfo, bNetPage && CurrentPage != PageMode);
	Show(PageHint, CurrentPage == PageIp || CurrentPage == PageMode);
	if (PageTitle)
	{
		const TCHAR* Title = CurrentPage == PageMode ? TEXT("YENI OYUN") : (CurrentPage == PageJoin ? TEXT("OYUNA KATIL") : TEXT("IP ILE KATIL"));
		PageTitle->SetText(FText::FromString(Title));
	}
	if (PageInfo && PageHint)
	{
		// Sayfaya gore konum / boyut.
		if (CurrentPage == PageIp)
		{
			PageInfo->SetRelativeLocation(FVector(TextX, 170.f, 60.f));
			PageInfo->SetWorldSize(28.f);
			PageHint->SetRelativeLocation(FVector(TextX, 170.f, 10.f));
			PageHint->SetWorldSize(13.f);
		}
		else if (CurrentPage == PageMode)
		{
			PageInfo->SetRelativeLocation(FVector(TextX, 0.f, 108.f));
			PageInfo->SetWorldSize(14.f);
			PageHint->SetRelativeLocation(FVector(TextX, 0.f, 0.f));
			PageHint->SetWorldSize(13.f);
		}
		else
		{
			PageInfo->SetRelativeLocation(FVector(TextX, 0.f, 98.f));
			PageInfo->SetWorldSize(16.f);
		}
	}
	RefreshNetTexts();

	for (FChalkButton& B : Buttons)
	{
		const bool bShow = (B.Page == CurrentPage) && !B.bHidden;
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
	if (GConfig->GetBool(ConfigSection, TEXT("Throw"), BoolVal, GGameUserSettingsIni)) Settings.bThrow = BoolVal;
	if (GConfig->GetBool(ConfigSection, TEXT("Sound"), BoolVal, GGameUserSettingsIni)) Settings.bSound = BoolVal;
	if (GConfig->GetInt(ConfigSection, TEXT("BotLevel"), IntVal, GGameUserSettingsIni)) Settings.BotLevel = FMath::Clamp(IntVal, 0, 2);
}

void AChessChalkboard::SaveSettings() const
{
	if (!GConfig) return;
	GConfig->SetInt(ConfigSection, TEXT("WalkSpeed"), Settings.WalkSpeed, GGameUserSettingsIni);
	GConfig->SetInt(ConfigSection, TEXT("VignettePct"), Settings.VignettePct, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("SnapTurn"), Settings.bSnapTurn, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Haptics"), Settings.bHaptics, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Teleport"), Settings.bTeleport, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Throw"), Settings.bThrow, GGameUserSettingsIni);
	GConfig->SetBool(ConfigSection, TEXT("Sound"), Settings.bSound, GGameUserSettingsIni);
	GConfig->SetInt(ConfigSection, TEXT("BotLevel"), Settings.BotLevel, GGameUserSettingsIni);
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
	case 7: Settings.BotLevel = FMath::Clamp(Settings.BotLevel + Dir, 0, 2); break;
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
	auto OnOff = [](bool b) { return b ? FString(TEXT("Acik")) : FString(TEXT("Kapali")); };
	const FString Values[NumRows] = {
		FString::Printf(TEXT("%d cm/sn"), S.WalkSpeed),
		S.bTeleport ? FString(TEXT("Isinlanma")) : FString(TEXT("Kayarak")),
		S.VignettePct == 0 ? FString(TEXT("Kapali")) : FString::Printf(TEXT("%%%d"), S.VignettePct),
		S.bSnapTurn ? FString(TEXT("Kademeli")) : FString(TEXT("Yumusak")),
		OnOff(S.bHaptics),
		OnOff(S.bThrow),
		OnOff(S.bSound),
		FString(Levels[FMath::Clamp(S.BotLevel, 0, 2)]),
	};
	for (int32 r = 0; r < NumRows; ++r)
	{
		if (RowValues[r]) RowValues[r]->SetText(FText::FromString(Values[r]));
	}
}

void AChessChalkboard::SetStatus(const FString& Text, FColor Color)
{
	if (!StatusText) return;
	StatusText->SetText(FText::FromString(Text));
	StatusText->SetTextRenderColor(Color);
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

	const int32 Rows = WhiteMoves.Num();
	const int32 Start = FMath::Max(0, Rows - FMath::Max(1, MaxHistoryRows));

	FString WhiteLines, BlackLines;
	for (int32 i = Start; i < Rows; ++i)
	{
		WhiteLines += FString::Printf(TEXT("%d. %s\n"), i + 1, *WhiteMoves[i]);
		BlackLines += (BlackMoves.IsValidIndex(i) ? BlackMoves[i] : FString()) + TEXT("\n");
	}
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
			B.Label->SetText(FText::FromString(bHighlight ? TEXT("Tekrar Oyna") : TEXT("Yeni Oyun")));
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
		const bool bLit = (i == HoveredButton) || (i == PointerButton) || (B.Id == BtnNewGame && bNewGameHighlight);
		UMaterialInterface* Mat = bLit ? MatButtonHover.Get() : MatButton.Get();
		if (B.Cube->GetMaterial(0) != Mat) B.Cube->SetMaterial(0, Mat);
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

	if (ClickSound && GetSettings().bSound) UGameplayStatics::PlaySound2D(this, ClickSound, 0.8f);
	RunAction(B.Id);
}

void AChessChalkboard::RunAction(int32 Id)
{
	UChessNetSubsystem* Net = GetNet();
	if (Id == BtnNewGame) GotoPage(PageMode);
	else if (Id == BtnModeBot || Id == BtnModeHost)
	{
		ChoiceMode = (Id == BtnModeHost) ? 1 : 0;
		if (ChoiceTitle) ChoiceTitle->SetText(FText::FromString(ChoiceMode == 1 ? TEXT("OYUN KUR - RENGINI SEC") : TEXT("BOTA KARSI - RENK SEC")));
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

void AChessChalkboard::SetNetUi(bool bNetGame, bool bIncomingOffer)
{
	bool bChanged = bNetUi != bNetGame;
	bNetUi = bNetGame;
	for (int32 Id = BtnRematch; Id <= BtnLeave; ++Id) SetButtonHidden(Id, !bNetGame, bChanged);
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
		PageHint->SetText(FText::FromString(bNetUi ? TEXT("Ag oyunu") : TEXT("Ayni Wi-Fi agindaki iki gozluk birlikte oynayabilir")));
	}
	else if (CurrentPage == PageJoin)
	{
		FString Status = Net ? Net->GetStatusText() : FString(TEXT("Ag kullanilamiyor"));
		if (Status.IsEmpty()) Status = TEXT("Oyun aramak icin Yenile");
		PageInfo->SetText(FText::FromString(Status.Replace(TEXT("\n"), TEXT(" - "))));

		const TArray<FChessFoundGame> Empty;
		const TArray<FChessFoundGame>& Found = Net ? Net->GetFoundGames() : Empty;
		bool bChanged = false;
		for (int32 i = 0; i < 3; ++i)
		{
			const bool bHas = Found.IsValidIndex(i);
			SetButtonHidden(BtnJoinSlot0 + i, !bHas, bChanged);
			if (bHas) SetButtonLabel(BtnJoinSlot0 + i, FString::Printf(TEXT("Katil: %s"), *Found[i].Name));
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
		if (Status.IsEmpty() || !Status.StartsWith(TEXT("Baglan"))) Status = TEXT("Rakibin kara tahtasinda\nyazan IP'yi girin");
		PageHint->SetText(FText::FromString(Status));
	}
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
