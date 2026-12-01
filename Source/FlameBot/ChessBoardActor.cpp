#include "ChessBoardActor.h"

#include "ChessChalkboard.h"
#include "ChessNetSubsystem.h"
#include "ChessVRPawn.h"
#include "Engine/GameInstance.h"
#include "Net/UnrealNetwork.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Camera/CameraComponent.h"
#include "FlameBotWrapper.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"
#include "CoreGlobals.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/EngineTypes.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr const TCHAR* SavedSection = TEXT("FlameBotGame");

	constexpr float PieceModelSquare = 5.f; // taslar 5 cm'lik kareye gore modellendi

	template <typename T>
	T* FindAsset(const TCHAR* Path)
	{
		ConstructorHelpers::FObjectFinder<T> Finder(Path);
		return Finder.Succeeded() ? Finder.Object : nullptr;
	}
}

AChessBoardActor::AChessBoardActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;      // ag oyununda hamle listesi host'tan gelir
	bAlwaysRelevant = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	CubeMesh = FindAsset<UStaticMesh>(TEXT("/Engine/BasicShapes/Cube.Cube"));

	PieceMeshes.SetNum(7);
	PieceMeshes[(int32)EFlameChessPiece::Pawn]   = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Pawn.SM_Pawn"));
	PieceMeshes[(int32)EFlameChessPiece::Knight] = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Knight.SM_Knight"));
	PieceMeshes[(int32)EFlameChessPiece::Bishop] = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Bishop.SM_Bishop"));
	PieceMeshes[(int32)EFlameChessPiece::Rook]   = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Rook.SM_Rook"));
	PieceMeshes[(int32)EFlameChessPiece::Queen]  = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_Queen.SM_Queen"));
	PieceMeshes[(int32)EFlameChessPiece::King]   = FindAsset<UStaticMesh>(TEXT("/Game/Chess/Meshes/SM_King.SM_King"));

	MatWhite    = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_PieceWhite.MI_PieceWhite"));
	MatBlack    = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_PieceBlack.MI_PieceBlack"));
	MatLight    = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_SquareLight.MI_SquareLight"));
	MatDark     = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_SquareDark.MI_SquareDark"));
	MatFrame    = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_BoardFrame.MI_BoardFrame"));
	MatHint     = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_MoveHint.MI_MoveHint"));
	MatSelected = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Selected.MI_Selected"));
	MatLastMove = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_LastMove.MI_LastMove"));
	MatCheck    = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Check.MI_Check"));
	MatHover    = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Hover.MI_Hover"));
	MatFelt     = FindAsset<UMaterialInterface>(TEXT("/Game/Chess/Materials/MI_Felt.MI_Felt"));

	SndGrab    = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Grab.S_Grab"));
	SndPlace   = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Place.S_Place"));
	SndHit     = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Hit.S_Hit"));
	SndCapture = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Capture.S_Capture"));
	SndCheck   = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Check.S_Check"));
	SndMate    = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Mate.S_Mate"));
	SndPromote = FindAsset<USoundBase>(TEXT("/Game/Chess/Sounds/S_Promote.S_Promote"));

	Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
	Frame->SetupAttachment(Root);
	Frame->SetStaticMesh(CubeMesh);
	Frame->SetMaterial(0, MatFrame);
	Frame->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Frame->SetCollisionResponseToAllChannels(ECR_Block);

	SquareComps.SetNum(64);
	for (int32 i = 0; i < 64; ++i)
	{
		UStaticMeshComponent* Sq = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Sq_%d"), i));
		Sq->SetupAttachment(Root);
		Sq->SetStaticMesh(CubeMesh);
		Sq->SetMaterial(0, BaseSquareMaterial(i));
		Sq->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); // firlatilan taslar karelere carpar
		Sq->SetCollisionResponseToAllChannels(ECR_Block);
		Sq->SetCastShadow(false);
		SquareComps[i] = Sq;
	}

	auto MakeTrayMat = [&](const TCHAR* Name)
	{
		UStaticMeshComponent* M = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		M->SetupAttachment(Root);
		M->SetStaticMesh(CubeMesh);
		M->SetMaterial(0, MatFrame);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(false);
		return M;
	};
	TrayMatWhite = MakeTrayMat(TEXT("TrayMatWhite"));
	TrayMatBlack = MakeTrayMat(TEXT("TrayMatBlack"));

	// Tahta koordinatlari (A-H ve 1-8): cerceve uzerine yatay yazilir
	for (int32 i = 0; i < 32; ++i)
	{
		UTextRenderComponent* T = CreateDefaultSubobject<UTextRenderComponent>(*FString::Printf(TEXT("Coord_%d"), i));
		T->SetupAttachment(Root);
		T->SetHorizontalAlignment(EHTA_Center);
		T->SetVerticalAlignment(EVRTA_TextCenter);
		T->SetTextRenderColor(FColor(235, 220, 185));
		T->SetCastShadow(false);
		T->SetText(FText::FromString(i < 16 ? FString::Chr(TEXT('A') + (i % 8)) : FString::FromInt(i % 8 + 1)));
		CoordLabels.Add(T);
	}

	StatusText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("StatusText"));
	StatusText->SetupAttachment(Root);
	StatusText->SetHorizontalAlignment(EHTA_Center);
	StatusText->SetVerticalAlignment(EVRTA_TextBottom);
	StatusText->SetTextRenderColor(FColor(255, 240, 200));
	StatusText->SetText(FText::FromString(TEXT("FlameBot")));

	LayoutBoard();
}

void AChessBoardActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	LayoutBoard();
}

UMaterialInterface* AChessBoardActor::BaseSquareMaterial(int32 Index) const
{
	const int32 File = Index % 8 + 1;
	const int32 Rank = Index / 8 + 1;
	return ((File + Rank) % 2 == 0) ? MatDark : MatLight; // a1 koyu
}

FVector AChessBoardActor::SquareLocation(int32 Index) const
{
	const int32 File = Index % 8 + 1;
	const int32 Rank = Index / 8 + 1;
	return FVector((Rank - 4.5f) * SquareSize, (File - 4.5f) * SquareSize, 0.f);
}

int32 AChessBoardActor::IndexFromName(const FString& Name)
{
	if (Name.Len() < 2) return INDEX_NONE;
	const int32 File = Name[0] - TEXT('a') + 1;
	const int32 Rank = Name[1] - TEXT('0');
	if (File < 1 || File > 8 || Rank < 1 || Rank > 8) return INDEX_NONE;
	return ToIndex(File, Rank);
}

FString AChessBoardActor::NameFromIndex(int32 Index)
{
	return FString::Printf(TEXT("%c%c"), TEXT('a') + (Index % 8), TEXT('1') + (Index / 8));
}

void AChessBoardActor::LayoutBoard()
{
	const float K = SquareSize / PieceModelSquare;
	const float Thickness = 0.04f * SquareSize;
	const float Border = 0.4f * SquareSize;
	const float Span = 8.f * SquareSize;

	for (int32 i = 0; i < SquareComps.Num(); ++i)
	{
		if (!SquareComps[i]) continue;
		FVector Loc = SquareLocation(i);
		Loc.Z = -Thickness * 0.5f;
		SquareComps[i]->SetRelativeLocation(Loc);
		SquareComps[i]->SetRelativeScale3D(FVector(SquareSize / 100.f, SquareSize / 100.f, Thickness / 100.f));
	}

	if (Frame)
	{
		Frame->SetRelativeLocation(FVector(0.f, 0.f, -0.65f * Thickness));
		Frame->SetRelativeScale3D(FVector((Span + 2.f * Border) / 100.f, (Span + 2.f * Border) / 100.f, 0.7f * Thickness / 100.f));
	}

	// Yakalanan taslar icin iki sira, tahtanin karsi (+X) yaninda: Beyaz'in kaybettikleri (-Y), Siyah'in (+Y).
	// (Oda ortasindan bakinca ileride; duvar golgesine dusmeyen aydinlik tarafta.)
	const float Step = SquareSize * 0.52f;
	const float TrayLen = 8.f * Step + 10.f;   // Y boyunca
	const float TrayWid = 2.f * Step + 10.f;   // X boyunca
	const float TrayCenterX = SquareSize * 5.9f + Step * 0.5f;
	const float TrayCenterY = SquareSize * 0.15f + 4.f * Step;
	if (TrayMatWhite)
	{
		TrayMatWhite->SetRelativeLocation(FVector(TrayCenterX, -TrayCenterY, -3.5f));
		TrayMatWhite->SetRelativeScale3D(FVector(TrayWid / 100.f, TrayLen / 100.f, 0.01f));
	}
	if (TrayMatBlack)
	{
		TrayMatBlack->SetRelativeLocation(FVector(TrayCenterX, TrayCenterY, -3.5f));
		TrayMatBlack->SetRelativeScale3D(FVector(TrayWid / 100.f, TrayLen / 100.f, 0.01f));
	}

	if (StatusText)
	{
		StatusText->SetRelativeLocation(FVector(Span * 0.5f + Border + SquareSize * 0.5f, 0.f, SquareSize * 2.2f));
		StatusText->SetWorldSize(SquareSize * 0.35f);
	}

	UpdateCoordinateLabels();
}

void AChessBoardActor::UpdateCoordinateLabels()
{
	if (CoordLabels.Num() < 32) return;
	const float Edge = 4.2f * SquareSize;   // cerceve seridinin ortasi
	const float Z = -0.9f;                   // cerceve ust yuzunun hemen ustu
	// Yazi yatay; oyuncunun oturdugu taraftan dogru okunacak sekilde cevrilir.
	// Beyaz (-X tarafinda): ust = +X, okuma yonu -Y.  Siyah (+X tarafinda): ust = -X, okuma yonu +Y.
	const FRotator Rot(90.f, bPlayerWhite ? 180.f : 0.f, 0.f);
	const float Size = SquareSize * 0.32f;

	for (int32 i = 0; i < 32; ++i)
	{
		UTextRenderComponent* T = CoordLabels[i];
		if (!T) continue;
		const int32 N = i % 8;                       // 0-7
		const float Along = (N - 3.5f) * SquareSize; // kare merkezi
		FVector Loc;
		if (i < 8)        Loc = FVector(-Edge, Along, Z);       // A-H, Beyaz kenari
		else if (i < 16)  Loc = FVector(Edge, Along, Z);        // A-H, karsi kenar
		else if (i < 24)  Loc = FVector(Along, -Edge, Z);       // 1-8, sol kenar
		else              Loc = FVector(Along, Edge, Z);        // 1-8, sag kenar
		T->SetRelativeLocation(Loc);
		T->SetRelativeRotation(Rot);
		T->SetWorldSize(Size);
	}
}

void AChessBoardActor::BeginPlay()
{
	Super::BeginPlay();

	Bot = NewObject<UFlameBotWrapper>(this);
	Bot->OnBotMoveReady.AddDynamic(this, &AChessBoardActor::HandleBotMove);

	Chalkboard = Cast<AChessChalkboard>(UGameplayStatics::GetActorOfClass(this, AChessChalkboard::StaticClass()));
	if (Chalkboard)
	{
		Chalkboard->OnNewGameChosen.AddDynamic(this, &AChessBoardActor::StartNewGameAs);
		Chalkboard->OnUndoPressed.AddDynamic(this, &AChessBoardActor::UndoMove);
		Chalkboard->OnSettingsChanged.AddDynamic(this, &AChessBoardActor::ApplySettings);
		ApplySettings(Chalkboard->GetSettings());
		if (StatusText) StatusText->SetVisibility(false); // durum artik kara tahtada
	}

	// Tas / tahta yuzeyi: surtunme yuksek, ziplama dusuk (agir tas hissi).
	PieceMaterial = NewObject<UPhysicalMaterial>(this);
	PieceMaterial->Friction = 0.8f;
	PieceMaterial->Restitution = 0.12f;
	if (Frame) Frame->SetPhysMaterialOverride(PieceMaterial);
	for (UStaticMeshComponent* Sq : SquareComps)
	{
		if (Sq) Sq->SetPhysMaterialOverride(PieceMaterial);
	}

	UFlameBotWrapper::InitEngine();
	if (Chalkboard) Chalkboard->OnPvpAction.AddDynamic(this, &AChessBoardActor::HandlePvpAction);

	const ENetMode NetMode = GetNetMode();
	if (NetMode == NM_ListenServer)
	{
		// Host: bos tahtayla baslar, ikinci oyuncuyu bekler.
		NetState = FChessNetState();
		NetState.bHostWhite = GetNet() ? GetNet()->GetHostPlaysWhite() : true;
		NetState.Epoch = 1;
		bPlayerWhite = NetState.bHostWhite;
		UpdateCoordinateLabels();
		RebuildFromLog(TArray<FString>());
		ApplyNetState();
		ForceNetUpdate();
	}
	else if (NetMode == NM_Client)
	{
		// Istemci: durum host'tan gelir.
		RebuildFromLog(TArray<FString>());
		if (bPendingNetApply)
		{
			bPendingNetApply = false;
			ApplyNetState();
		}
		else
		{
			UpdateStatus();
		}
	}
	else
	{
		if (!TryResumeSavedGame()) StartNewGame();
		ShowStartupMessage();
	}
}

void AChessBoardActor::StartNewGame()
{
	if (IsNetGame())
	{
		LocalOffer(EChessOffer::NewGame); // ag oyununda rakibin onayi gerekir
		return;
	}
	StartNewGameAs(bPlayerWhite);
}

void AChessBoardActor::StartNewGameAs(bool bPlayerIsWhite)
{
	if (IsNetGame())
	{
		// Kara tahtadan "Bota karsi" secildi: ag oyunundan cik.
		if (UChessNetSubsystem* Net = GetNet()) Net->LeaveToBot(bPlayerIsWhite);
		return;
	}
	if (bBotThinking) return;
	bPlayerWhite = bPlayerIsWhite;
	UpdateCoordinateLabels();
	UndoStack.Reset();
	CapturedLog.Reset();
	MoveLog.Reset();
	CancelPromotion();
	ResetMovingPieces();
	ClearCaptured();

	UFlameBotWrapper::NewGame();

	bGameOver = false;
	GameOverText.Reset();
	SelectedSquare = INDEX_NONE;
	LastFrom = INDEX_NONE;
	LastTo = INDEX_NONE;
	LegalTargets.Reset();
	if (Chalkboard) Chalkboard->ClearHistory();

	SyncPieces(false);
	PositionCounts.Reset();
	HalfmoveClock = 0;
	PositionCounts.Add(PositionKey(), 1);
	RefreshSquareVisuals();

	// Oyuncu Siyah ise ilk hamleyi bot (Beyaz) yapar.
	if (!bPlayerWhite)
	{
		bBotThinking = true;
		Bot->MakeBotMoveAsync(BotThinkTimeMs);
	}
	UpdateStatus();
	SaveGameProgress();
}

void AChessBoardActor::ApplySettings(const FChessSettings& NewSettings)
{
	static const int32 ThinkMs[] = { 200, 1000, 3000 };
	BotThinkTimeMs = ThinkMs[FMath::Clamp(NewSettings.BotLevel, 0, 2)];
	bThrowEnabled = NewSettings.bThrow;
	bSoundEnabled = NewSettings.bSound;
}

FRotator AChessBoardActor::PieceBaseRotation(EFlameChessSide Side)
{
	return FRotator(0.f, Side == EFlameChessSide::White ? 0.f : 180.f, 0.f);
}

void AChessBoardActor::SetPieceIdleCollision(UStaticMeshComponent* Comp)
{
	// Tahtada dururken: kinematik, firlatilan taslar buna carpar; fare isini de engeller.
	Comp->SetSimulatePhysics(false);
	Comp->SetNotifyRigidBodyCollision(false);
	Comp->SetCollisionObjectType(ECC_WorldDynamic);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
	Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Comp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
}

void AChessBoardActor::SetupPieceComponent(UStaticMeshComponent* Comp, EFlameChessPiece Piece, EFlameChessSide Side)
{
	const float K = SquareSize / PieceModelSquare;
	Comp->SetStaticMesh(PieceMeshes[(int32)Piece]);
	Comp->SetMaterial(0, Side == EFlameChessSide::White ? MatWhite.Get() : MatBlack.Get());
	Comp->SetMaterial(1, MatFelt.Get());
	Comp->SetRelativeScale3D(FVector(K));
	Comp->SetRelativeRotation(PieceBaseRotation(Side));
	SetPieceIdleCollision(Comp);
	Comp->SetCastShadow(true);
	Comp->OnComponentHit.AddUniqueDynamic(this, &AChessBoardActor::OnPieceHit);
	if (PieceMaterial) Comp->SetPhysMaterialOverride(PieceMaterial);
}

void AChessBoardActor::SyncPieces(bool bAnimate)
{
	// Not: Bot dusunurken bu fonksiyon cagrilmamali (motor kilidi oyun thread'ini bloklar).
	const TArray<FFlameSquareInfo> Board = UFlameBotWrapper::GetBoardState();
	BoardCache.Reset();
	BoardCache.SetNum(64);
	for (const FFlameSquareInfo& Info : Board)
	{
		if (Info.File >= 1 && Info.File <= 8 && Info.Rank >= 1 && Info.Rank <= 8)
		{
			BoardCache[ToIndex(Info.File, Info.Rank)] = Info;
		}
	}

	// Mevcut gorselleri yeni pozisyonla eslestir.
	TMap<int32, FChessPieceVis> NewPieces;
	TArray<TPair<int32, FChessPieceVis>> Pool;
	for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
	{
		const FFlameSquareInfo& D = BoardCache[Pair.Key];
		if (D.Piece == Pair.Value.Piece && D.Side == Pair.Value.Side)
		{
			NewPieces.Add(Pair.Key, Pair.Value);
		}
		else
		{
			Pool.Emplace(Pair.Key, Pair.Value);
		}
	}

	for (int32 Idx = 0; Idx < 64; ++Idx)
	{
		const FFlameSquareInfo& D = BoardCache[Idx];
		if (D.Piece == EFlameChessPiece::Empty || NewPieces.Contains(Idx)) continue;

		auto Distance = [&](int32 OldIdx)
		{
			const float Dx = float(OldIdx % 8 - Idx % 8);
			const float Dy = float(OldIdx / 8 - Idx / 8);
			float S = FMath::Sqrt(Dx * Dx + Dy * Dy);
			if (OldIdx == LastFrom) S -= 100.f; // hamleyi yapan tasi tercih et (en passant vb.)
			return S;
		};

		int32 Best = INDEX_NONE;
		float BestScore = TNumericLimits<float>::Max();
		for (int32 p = 0; p < Pool.Num(); ++p)
		{
			if (Pool[p].Value.Piece == D.Piece && Pool[p].Value.Side == D.Side)
			{
				const float S = Distance(Pool[p].Key);
				if (S < BestScore) { BestScore = S; Best = p; }
			}
		}

		bool bPromotion = false;
		if (Best == INDEX_NONE)
		{
			for (int32 p = 0; p < Pool.Num(); ++p) // terfi: ayni taraftan piyon
			{
				if (Pool[p].Value.Piece == EFlameChessPiece::Pawn && Pool[p].Value.Side == D.Side)
				{
					const float S = Distance(Pool[p].Key);
					if (S < BestScore) { BestScore = S; Best = p; bPromotion = true; }
				}
			}
		}

		FChessPieceVis Vis;
		int32 FromIdx = Idx;
		if (Best != INDEX_NONE)
		{
			Vis = Pool[Best].Value;
			FromIdx = Pool[Best].Key;
			Pool.RemoveAtSwap(Best);
		}
		else
		{
			UStaticMeshComponent* NewComp = NewObject<UStaticMeshComponent>(this);
			NewComp->SetupAttachment(Root);
			NewComp->SetMobility(EComponentMobility::Movable);
			NewComp->RegisterComponent();
			Vis.Comp = NewComp;
			SetupPieceComponent(NewComp, D.Piece, D.Side);
			NewComp->SetRelativeLocation(SquareLocation(Idx));
		}

		Vis.Piece = D.Piece;
		Vis.Side = D.Side;
		if (bPromotion)
		{
			Vis.Comp->SetStaticMesh(PieceMeshes[(int32)D.Piece]);
		}
		NewPieces.Add(Idx, Vis);

		Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == Vis.Comp; });
		if (bAnimate && FromIdx != Idx)
		{
			FPieceAnim Anim;
			Anim.Comp = Vis.Comp;
			Anim.Start = Vis.Comp->GetRelativeLocation();
			Anim.End = SquareLocation(Idx);
			Anim.Duration = FMath::Max(MoveAnimDuration, 0.01f);
			Anim.Arc = SquareSize * 0.4f;
			if (Vis.Comp == LastDroppedComp.Get()) // oyuncu zaten tasidi: kisa kayis
			{
				Anim.Arc = 0.f;
				Anim.Duration = 0.12f;
			}
			Anims.Add(Anim);
		}
		else
		{
			Vis.Comp->SetRelativeLocation(SquareLocation(Idx));
		}
	}

	// Eslesmeyen gorseller yakalanmis taslardir.
	for (const TPair<int32, FChessPieceVis>& Left : Pool)
	{
		if (!Left.Value.Comp) continue;
		Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == Left.Value.Comp; });
		Left.Value.Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (bUndoSync)
		{
			Left.Value.Comp->DestroyComponent(); // geri alma: tepsiye gitmez
			continue;
		}
		if (bAnimate)
		{
			FCapturedRec Rec;
			Rec.Piece = Left.Value.Piece;
			Rec.Side = Left.Value.Side;
			CapturedLog.Add(Rec);
			FPendingDestroy P;
			P.Comp = Left.Value.Comp;
			P.Side = Left.Value.Side;
			P.Piece = Left.Value.Piece;
			P.TimeLeft = MoveAnimDuration * 0.9f;
			PendingDestroy.Add(P);
		}
		else
		{
			Left.Value.Comp->DestroyComponent();
		}
	}

	Pieces = MoveTemp(NewPieces);

	// Sahta olan sah karesi
	CheckSquare = INDEX_NONE;
	if (UFlameBotWrapper::IsInCheck())
	{
		const EFlameChessSide Turn = UFlameBotWrapper::GetTurn();
		for (int32 Idx = 0; Idx < 64; ++Idx)
		{
			if (BoardCache[Idx].Piece == EFlameChessPiece::King && BoardCache[Idx].Side == Turn)
			{
				CheckSquare = Idx;
				break;
			}
		}
	}
}

void AChessBoardActor::RefreshSquareVisuals()
{
	for (int32 Idx = 0; Idx < 64; ++Idx)
	{
		UMaterialInterface* Mat = BaseSquareMaterial(Idx);
		if (Idx == LastFrom || Idx == LastTo) Mat = MatLastMove;
		if (Idx == CheckSquare) Mat = MatCheck;
		if (LegalTargets.Contains(Idx)) Mat = MatHint;
		if (Idx == SelectedSquare) Mat = MatSelected;
		else if (Idx == HoveredSquare && !LegalTargets.Contains(Idx)) Mat = MatHover;

		if (SquareComps[Idx] && SquareComps[Idx]->GetMaterial(0) != Mat)
		{
			SquareComps[Idx]->SetMaterial(0, Mat);
		}
	}
}

void AChessBoardActor::UpdateStatus()
{
	FString Text;
	FColor Color(245, 245, 230);

	if (IsNetGame())
	{
		const bool bMyTurn = UFlameBotWrapper::GetTurn() == PlayerSide();
		if (bGameOver)
		{
			Text = GameOverText;
			if (LastGameState == EFlameGameState::Checkmate)
			{
				Color = bMyTurn ? FColor(255, 110, 110) : FColor(130, 255, 150);
			}
			else if (NetState.Result == 1 || NetState.Result == 2)
			{
				const bool bWon = (NetState.Result == 1) == bPlayerWhite;
				Color = bWon ? FColor(130, 255, 150) : FColor(255, 110, 110);
			}
			else
			{
				Color = FColor(150, 200, 255);
			}
		}
		else if (!NetState.bOpponentPresent)
		{
			UChessNetSubsystem* Net = GetNet();
			Text = HasAuthority()
				? FString::Printf(TEXT("Rakip bekleniyor\nIP: %s"), Net ? *Net->GetLocalIp() : TEXT("?"))
				: FString(TEXT("Rakip ayrildi"));
			Color = FColor(190, 215, 255);
		}
		else if (IsOfferIncoming())
		{
			Text = OfferText(NetState.Offer);
			Color = FColor(255, 215, 80);
		}
		else if (NetState.Offer != EChessOffer::None)
		{
			Text = TEXT("Teklif gonderildi\nCevap bekleniyor");
			Color = FColor(190, 215, 255);
		}
		else if (bAwaitingPromotion)
		{
			Text = TEXT("TERFI!\nBir tas sec");
			Color = FColor(255, 215, 80);
		}
		else if (bAwaitingServer)
		{
			Text = TEXT("Hamle gonderiliyor...");
			Color = FColor(190, 215, 255);
		}
		else if (bMyTurn)
		{
			if (CheckSquare != INDEX_NONE)
			{
				Text = TEXT("SAH!\nHamle sende");
				Color = FColor(255, 215, 80);
			}
			else
			{
				Text = bPlayerWhite ? TEXT("Hamle sende\n(Beyaz)") : TEXT("Hamle sende\n(Siyah)");
			}
		}
		else
		{
			Text = TEXT("Rakip dusunuyor...");
			Color = FColor(190, 215, 255);
		}

		DebugLastStatus = Text;
		if (Chalkboard)
		{
			Chalkboard->SetStatus(Text, Color);
			Chalkboard->SetNewGameHighlight(bGameOver);
			Chalkboard->SetNetUi(true, IsOfferIncoming());
		}
		return;
	}

	if (bGameOver)
	{
		Text = GameOverText;
		Color = (LastGameState == EFlameGameState::Checkmate)
			? (UFlameBotWrapper::GetTurn() == PlayerSide() ? FColor(255, 110, 110) : FColor(130, 255, 150))
			: FColor(150, 200, 255);
	}
	else if (bAwaitingPromotion)
	{
		Text = TEXT("TERFI!\nBir tas sec");
		Color = FColor(255, 215, 80);
	}
	else if (bBotThinking)
	{
		Text = TEXT("Bot oynuyor...");
		Color = FColor(190, 215, 255);
	}
	else if (CheckSquare != INDEX_NONE)
	{
		Text = TEXT("SAH!\nHamle sende");
		Color = FColor(255, 215, 80);
	}
	else
	{
		Text = bPlayerWhite ? TEXT("Hamle sende\n(Beyaz)") : TEXT("Hamle sende\n(Siyah)");
	}

	DebugLastStatus = Text;
	if (Chalkboard)
	{
		Chalkboard->SetStatus(Text, Color);
		Chalkboard->SetNewGameHighlight(bGameOver);
		Chalkboard->SetNetUi(false, false);
	}
	if (StatusText && !Chalkboard)
	{
		StatusText->SetText(FText::FromString(Text));
	}
}

FString AChessBoardActor::PositionKey() const
{
	// FEN'in tahta + sira + rok + en passant alanlari (hamle sayaclari haric) tekrar tespiti icin yeterli.
	TArray<FString> Parts;
	UFlameBotWrapper::SaveGame().ParseIntoArrayWS(Parts);
	FString Key;
	for (int32 i = 0; i < 4 && i < Parts.Num(); ++i) Key += Parts[i] + TEXT(" ");
	return Key;
}

bool AChessBoardActor::IsInsufficientMaterial() const
{
	int32 Others = 0;
	bool bMinor = false;
	for (const FFlameSquareInfo& Info : BoardCache)
	{
		if (Info.Piece == EFlameChessPiece::Empty || Info.Piece == EFlameChessPiece::King) continue;
		++Others;
		bMinor = (Info.Piece == EFlameChessPiece::Knight || Info.Piece == EFlameChessPiece::Bishop);
	}
	return Others == 0 || (Others == 1 && bMinor); // Sah-Sah veya Sah + tek hafif tas
}

void AChessBoardActor::CheckGameEnd(bool bTrackDraws, bool bResetClock)
{
	const EFlameGameState State = UFlameBotWrapper::GetGameState();
	LastGameState = State;
	const EFlameChessSide Turn = UFlameBotWrapper::GetTurn();
	if (State == EFlameGameState::Checkmate)
	{
		bGameOver = true;
		if (IsNetGame())
		{
			GameOverText = (Turn == PlayerSide()) ? TEXT("SAH MAT!\nRakip kazandi") : TEXT("SAH MAT!\nTebrikler, kazandin!");
		}
		else
		{
			GameOverText = (Turn == PlayerSide()) ? TEXT("SAH MAT!\nBot yendi") : TEXT("SAH MAT!\nTebrikler, yendin!");
		}
	}
	else if (State == EFlameGameState::Stalemate)
	{
		bGameOver = true;
		GameOverText = TEXT("Pat - Berabere");
	}
	else if (bTrackDraws)
	{
		// Motor 50 hamle / tekrar / yetersiz materyal beraberligini izlemez; burada izlenir.
		HalfmoveClock = bResetClock ? 0 : HalfmoveClock + 1;
		const int32 Repeats = ++PositionCounts.FindOrAdd(PositionKey());
		if (Repeats >= 3)
		{
			bGameOver = true;
			GameOverText = TEXT("Berabere\n(uc kez tekrar)");
		}
		else if (HalfmoveClock >= 100)
		{
			bGameOver = true;
			GameOverText = TEXT("Berabere\n(50 hamle kurali)");
		}
		else if (IsInsufficientMaterial())
		{
			bGameOver = true;
			GameOverText = TEXT("Berabere\n(yetersiz materyal)");
		}
	}
}

void AChessBoardActor::HoverSquare(int32 File, int32 Rank)
{
	const int32 NewHover = (File >= 1 && File <= 8 && Rank >= 1 && Rank <= 8) ? ToIndex(File, Rank) : INDEX_NONE;
	if (NewHover != HoveredSquare)
	{
		HoveredSquare = NewHover;
		RefreshSquareVisuals();
	}
}

void AChessBoardActor::ClickSquare(int32 File, int32 Rank)
{
	if (bBotThinking || bGameOver || bAwaitingPromotion || MotionState != EPieceMotion::None || HeldComp.IsValid()) return;
	if (IsNetGame() && !CanLocalPlayerMove()) return;
	if (File < 1 || File > 8 || Rank < 1 || Rank > 8) return;

	const int32 Idx = ToIndex(File, Rank);

	// Hedef kareye tiklandiysa hamleyi yap.
	if (SelectedSquare != INDEX_NONE && LegalTargets.Contains(Idx))
	{
		if (TryPlayerMove(SelectedSquare, Idx)) return;
	}

	// Kendi tasini sec.
	if (BoardCache.IsValidIndex(Idx) && BoardCache[Idx].Side == PlayerSide())
	{
		SelectedSquare = Idx;
		LegalTargets.Reset();
		for (const FString& Target : UFlameBotWrapper::GetLegalMovesForSquare(NameFromIndex(Idx)))
		{
			const int32 T = IndexFromName(Target);
			if (T != INDEX_NONE) LegalTargets.AddUnique(T);
		}
	}
	else
	{
		SelectedSquare = INDEX_NONE;
		LegalTargets.Reset();
	}
	RefreshSquareVisuals();
}

bool AChessBoardActor::TryPlayerMove(int32 FromIdx, int32 ToIdx)
{
	const FString Notation = BuildNotation(FromIdx, ToIdx); // tahta onbellegi hamle oncesi

	// Piyon son siraya gidiyorsa once hangi tasa terfi edecegi sorulur.
	if (BoardCache.IsValidIndex(FromIdx) && BoardCache[FromIdx].Piece == EFlameChessPiece::Pawn
		&& BoardCache[FromIdx].Side == PlayerSide() && ToIdx / 8 == (bPlayerWhite ? 7 : 0) && LegalTargets.Contains(ToIdx))
	{
		return BeginPromotionChoice(FromIdx, ToIdx, Notation);
	}

	if (IsNetGame())
	{
		// Ag oyunu: hamle host'ta dogrulanir; onay gelene kadar tas yerinde bekler.
		PendingFrom = FromIdx;
		PendingTo = ToIdx;
		SubmitLocalMove(NameFromIndex(FromIdx) + NameFromIndex(ToIdx));
		return true;
	}

	PendingUndo = CaptureUndoState(); // hamle oncesi durum (geri al icin)
	const FFlameMove Move = UFlameBotWrapper::MakePlayerMove(NameFromIndex(FromIdx), NameFromIndex(ToIdx));
	if (!Move.bIsValid) return false;

	AfterPlayerMove(FromIdx, ToIdx, Notation, NameFromIndex(FromIdx) + NameFromIndex(ToIdx));
	return true;
}

void AChessBoardActor::AfterPlayerMove(int32 FromIdx, int32 ToIdx, const FString& Notation, const FString& Uci)
{
	// 50 hamle sayaci: piyon hamlesi ya da tas alma sayaci sifirlar (tahta onbellegi hamle oncesi).
	const bool bResetClock = BoardCache.IsValidIndex(FromIdx) && BoardCache.IsValidIndex(ToIdx)
		&& (BoardCache[FromIdx].Piece == EFlameChessPiece::Pawn || BoardCache[ToIdx].Piece != EFlameChessPiece::Empty);

	const bool bCapture = BoardCache.IsValidIndex(FromIdx) && BoardCache.IsValidIndex(ToIdx)
		&& (BoardCache[ToIdx].Piece != EFlameChessPiece::Empty
			|| (BoardCache[FromIdx].Piece == EFlameChessPiece::Pawn && FromIdx % 8 != ToIdx % 8)); // en passant dahil

	UndoStack.Add(PendingUndo);
	if (UndoStack.Num() > 300) UndoStack.RemoveAt(0);
	MoveLog.Add(Uci);

	LastFrom = FromIdx;
	LastTo = ToIdx;
	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();

	SyncPieces(true);
	CheckGameEnd(true, bResetClock);
	RecordMove(bPlayerWhite, Notation);
	RefreshSquareVisuals();
	PlayMoveSounds(ToIdx, bCapture);
	if (bGameOver) ClearSavedGame(); else SaveGameProgress();

	if (!bGameOver)
	{
		bBotThinking = true;
		Bot->MakeBotMoveAsync(BotThinkTimeMs);
	}
	UpdateStatus();
}

// ---------------- Piyon terfisi ----------------

bool AChessBoardActor::BeginPromotionChoice(int32 FromIdx, int32 ToIdx, const FString& Notation)
{
	if (!Pieces.Contains(FromIdx) || !Pieces[FromIdx].Comp) return false;

	bAwaitingPromotion = true;
	PendingUndo = CaptureUndoState();
	PromoFrom = FromIdx;
	PromoTo = ToIdx;
	PromoNotation = Notation;

	// Piyon hedef kareye oturur (motor hamlesi secimden sonra yapilir).
	UStaticMeshComponent* PawnComp = Pieces[FromIdx].Comp;
	Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == PawnComp; });
	const FVector Dest = SquareLocation(ToIdx);
	if (!PawnComp->GetRelativeLocation().Equals(Dest, 1.f))
	{
		FPieceAnim A;
		A.Comp = PawnComp;
		A.Start = PawnComp->GetRelativeLocation();
		A.End = Dest;
		A.Duration = 0.2f;
		Anims.Add(A);
	}

	SelectedSquare = ToIdx;
	LegalTargets.Reset();
	HoveredSquare = INDEX_NONE;

	// Dort secenek: tahtanin son sirasinin onunde, sira boyunca dizili ve yavasca doner.
	static const EFlameChessPiece Options[4] = { EFlameChessPiece::Queen, EFlameChessPiece::Rook, EFlameChessPiece::Bishop, EFlameChessPiece::Knight };
	const float K = SquareSize / PieceModelSquare;
	for (int32 i = 0; i < 4; ++i)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetupAttachment(Root);
		C->SetMobility(EComponentMobility::Movable);
		C->RegisterComponent();
		C->SetStaticMesh(PieceMeshes[(int32)Options[i]]);
		C->SetMaterial(0, bPlayerWhite ? MatWhite.Get() : MatBlack.Get());
		C->SetMaterial(1, MatFelt.Get());
		C->SetRelativeScale3D(FVector(K * 0.7f));
		C->SetRelativeRotation(PieceBaseRotation(PlayerSide()));
		// Oynanan karenin hemen onunde (tahta kenarinin ardinda): ilk secenek karenin tam onunde, digerleri yanina dizilir.
		const float OutDir = (ToIdx / 8 == 7) ? 1.f : -1.f;
		const float SideDir = (Dest.Y <= 0.f) ? 1.f : -1.f; // ilk secenek karenin tam onunde, digerleri tahtanin ortasina dogru
		C->SetRelativeLocation(FVector(Dest.X + OutDir * SquareSize * 1.35f, Dest.Y + SideDir * i * SquareSize * 0.9f, -3.f)); // zemin ust yuzu Z=-4
		C->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		C->SetCollisionObjectType(ECC_WorldDynamic);
		C->SetCollisionResponseToAllChannels(ECR_Ignore);
		C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		C->SetCastShadow(true);
		PromoChoices.Add(C);
		PromoChoicePieces.Add(Options[i]);
	}

	RefreshSquareVisuals();
	UpdateStatus();
	return true;
}

bool AChessBoardActor::TrySelectPromotion(const UPrimitiveComponent* Comp)
{
	if (!bAwaitingPromotion || !Comp) return false;
	for (int32 i = 0; i < PromoChoices.Num(); ++i)
	{
		if (PromoChoices[i] == Comp)
		{
			FinishPromotion(PromoChoicePieces[i]);
			return true;
		}
	}
	return false;
}

bool AChessBoardActor::TrySelectPromotionNear(const FVector& WorldLocation, float Radius)
{
	if (!bAwaitingPromotion) return false;
	int32 Best = INDEX_NONE;
	float BestDistSq = FMath::Square(Radius);
	for (int32 i = 0; i < PromoChoices.Num(); ++i)
	{
		if (!PromoChoices[i]) continue;
		const float DistSq = PromoChoices[i]->Bounds.GetBox().ComputeSquaredDistanceToPoint(WorldLocation);
		if (DistSq <= BestDistSq) { BestDistSq = DistSq; Best = i; }
	}
	if (Best == INDEX_NONE) return false;
	FinishPromotion(PromoChoicePieces[Best]);
	return true;
}

void AChessBoardActor::FinishPromotion(EFlameChessPiece Choice)
{
	if (!bAwaitingPromotion) return;
	const int32 From = PromoFrom;
	const int32 To = PromoTo;
	FString Notation = PromoNotation;

	for (UStaticMeshComponent* C : PromoChoices) { if (C) C->DestroyComponent(); }
	PromoChoices.Reset();
	PromoChoicePieces.Reset();
	bAwaitingPromotion = false;
	PromoFrom = PromoTo = INDEX_NONE;

	if (IsNetGame())
	{
		const TCHAR* NetPromo = TEXT("q");
		switch (Choice)
		{
		case EFlameChessPiece::Rook: NetPromo = TEXT("r"); break;
		case EFlameChessPiece::Bishop: NetPromo = TEXT("b"); break;
		case EFlameChessPiece::Knight: NetPromo = TEXT("n"); break;
		default: break;
		}
		PendingFrom = From;
		PendingTo = To;
		PlaySfx(SndPromote, GetActorTransform().TransformPosition(SquareLocation(To)));
		SubmitLocalMove(NameFromIndex(From) + NameFromIndex(To) + NetPromo);
		return;
	}

	const FFlameMove Move = UFlameBotWrapper::PromotePawn(NameFromIndex(From), NameFromIndex(To), Choice);
	if (!Move.bIsValid)
	{
		// Beklenmedik: piyon eski karesine donsun.
		if (Pieces.Contains(From) && Pieces[From].Comp) Pieces[From].Comp->SetRelativeLocation(SquareLocation(From));
		SelectedSquare = INDEX_NONE;
		RefreshSquareVisuals();
		UpdateStatus();
		return;
	}

	// Notasyondaki "=V" secilen tasa gore degisir.
	if (Notation.EndsWith(TEXT("=V")))
	{
		const TCHAR* Letter = TEXT("V");
		switch (Choice)
		{
		case EFlameChessPiece::Rook: Letter = TEXT("K"); break;
		case EFlameChessPiece::Bishop: Letter = TEXT("F"); break;
		case EFlameChessPiece::Knight: Letter = TEXT("A"); break;
		default: break;
		}
		Notation.LeftChopInline(1);
		Notation += Letter;
	}
	PlaySfx(SndPromote, GetActorTransform().TransformPosition(SquareLocation(To)));
	const TCHAR* UciPromo = TEXT("q");
	switch (Choice)
	{
	case EFlameChessPiece::Rook: UciPromo = TEXT("r"); break;
	case EFlameChessPiece::Bishop: UciPromo = TEXT("b"); break;
	case EFlameChessPiece::Knight: UciPromo = TEXT("n"); break;
	default: break;
	}
	AfterPlayerMove(From, To, Notation, NameFromIndex(From) + NameFromIndex(To) + UciPromo);
}

void AChessBoardActor::CancelPromotion()
{
	for (UStaticMeshComponent* C : PromoChoices) { if (C) C->DestroyComponent(); }
	PromoChoices.Reset();
	PromoChoicePieces.Reset();
	if (bAwaitingPromotion && Pieces.Contains(PromoFrom) && Pieces[PromoFrom].Comp)
	{
		UStaticMeshComponent* PawnComp = Pieces[PromoFrom].Comp;
		Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == PawnComp; });
		PawnComp->SetRelativeLocation(SquareLocation(PromoFrom));
	}
	bAwaitingPromotion = false;
	PromoFrom = PromoTo = INDEX_NONE;
}

// ---------------- Yakalanan taslar ----------------

FVector AChessBoardActor::TrayLocation(EFlameChessSide Side, int32 Slot) const
{
	const float Step = SquareSize * 0.52f;
	const int32 Col = Slot % 8;
	const int32 Row = Slot / 8;
	// Sutunlar a-h sirasiyla (Y artar); her tepsi kendi yarisinin ortasina oturur.
	const float CenterY = SquareSize * 0.15f + 4.f * Step;
	const float Y = (Side == EFlameChessSide::White ? -CenterY : CenterY) + (Col - 3.5f) * Step;
	const float RowX = (Row == 0) ? 0.f : (Row == 1 ? Step : -Step);   // 0: piyonlar, 1: ana taslar, 2: tasma (tahtaya dogru)
	return FVector(SquareSize * 5.9f + RowX, Y, -3.f); // zemin ust yuzu Z=-4
}

int32 AChessBoardActor::AllocTraySlot(EFlameChessSide Side, EFlameChessPiece Piece)
{
	bool* Occ = TrayOcc[Side == EFlameChessSide::White ? 0 : 1];

	// Tahtadaki dizilis: R N B Q K B N R
	int32 Cols[2] = { -1, -1 };
	int32 Row = 1;
	switch (Piece)
	{
	case EFlameChessPiece::Pawn:   Row = 0; break;
	case EFlameChessPiece::Rook:   Cols[0] = 0; Cols[1] = 7; break;
	case EFlameChessPiece::Knight: Cols[0] = 1; Cols[1] = 6; break;
	case EFlameChessPiece::Bishop: Cols[0] = 2; Cols[1] = 5; break;
	case EFlameChessPiece::Queen:  Cols[0] = 3; break;
	case EFlameChessPiece::King:   Cols[0] = 4; break;
	default: break;
	}

	if (Row == 0)
	{
		for (int32 Col = 0; Col < 8; ++Col)
		{
			if (!Occ[Col]) { Occ[Col] = true; return Col; }
		}
	}
	else
	{
		for (int32 Col : Cols)
		{
			if (Col >= 0 && !Occ[8 + Col]) { Occ[8 + Col] = true; return 8 + Col; }
		}
	}

	// Yer kalmadiysa (terfi eden fazladan tas): tasma sirasi
	for (int32 Col = 0; Col < 8; ++Col)
	{
		if (!Occ[16 + Col]) { Occ[16 + Col] = true; return 16 + Col; }
	}
	return 16;
}

void AChessBoardActor::SendToTray(UStaticMeshComponent* Comp, EFlameChessSide Side, EFlameChessPiece Piece)
{
	if (!Comp) return;
	const int32 Slot = AllocTraySlot(Side, Piece);
	CapturedComps.Add(Comp);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == Comp; });
	FPieceAnim A;
	A.Comp = Comp;
	A.Start = Comp->GetRelativeLocation();
	A.End = TrayLocation(Side, Slot);
	A.Duration = 0.8f;
	A.Arc = SquareSize * 1.2f;
	A.bScale = true;
	A.StartScale = Comp->GetRelativeScale3D();
	A.EndScale = FVector(SquareSize / PieceModelSquare * 0.45f);
	Anims.Add(A);
}

void AChessBoardActor::ClearCaptured()
{
	for (UStaticMeshComponent* C : CapturedComps) { if (C) C->DestroyComponent(); }
	CapturedComps.Reset();
	for (FPendingDestroy& P : PendingDestroy) { if (UStaticMeshComponent* C = P.Comp.Get()) C->DestroyComponent(); }
	PendingDestroy.Reset();
	for (int32 s = 0; s < 2; ++s) for (int32 i = 0; i < 24; ++i) TrayOcc[s][i] = false;
}

int32 AChessBoardActor::SquareIndexFromWorld(const FVector& WorldLocation) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(WorldLocation);
	const int32 FileIdx = FMath::FloorToInt(Local.Y / SquareSize + 4.f);
	const int32 RankIdx = FMath::FloorToInt(Local.X / SquareSize + 4.f);
	if (FileIdx < 0 || FileIdx > 7 || RankIdx < 0 || RankIdx > 7) return INDEX_NONE;
	return RankIdx * 8 + FileIdx;
}

bool AChessBoardActor::BeginGrab(const FTransform& HandTransform, float GrabRadius)
{
	if (bAwaitingPromotion)
	{
		// Terfi secimi: grip'e basilan elin yakinindaki secenegi secer (tas tutulmaz).
		TrySelectPromotionNear(HandTransform.GetLocation(), GrabRadius);
		return false;
	}
	if (HeldComp.IsValid() || MotionState != EPieceMotion::None || bBotThinking || bGameOver) return false;
	if (IsNetGame() && !CanLocalPlayerMove()) return false;
	const FVector HandLocation = HandTransform.GetLocation();

	// Ele en yakin beyaz tas (sinir kutusuna olan mesafe).
	int32 BestIdx = INDEX_NONE;
	float BestDistSq = FMath::Square(GrabRadius);
	for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
	{
		const FChessPieceVis& Vis = Pair.Value;
		if (!Vis.Comp || Vis.Side != PlayerSide()) continue;
		const float DistSq = Vis.Comp->Bounds.GetBox().ComputeSquaredDistanceToPoint(HandLocation);
		if (DistSq <= BestDistSq)
		{
			BestDistSq = DistSq;
			BestIdx = Pair.Key;
		}
	}
	if (BestIdx == INDEX_NONE) return false;

	UStaticMeshComponent* Comp = Pieces[BestIdx].Comp;
	HeldComp = Comp;
	HeldFrom = BestIdx;
	PlaySfx(SndGrab, HandLocation, 0.8f);
	// Tas elin yerel uzayinda sabit kalir: el donunce tas da doner.
	GrabRelative = Comp->GetComponentTransform().GetRelativeTransform(HandTransform);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == Comp; });

	SelectedSquare = BestIdx;
	LegalTargets.Reset();
	for (const FString& Target : UFlameBotWrapper::GetLegalMovesForSquare(NameFromIndex(BestIdx)))
	{
		const int32 T = IndexFromName(Target);
		if (T != INDEX_NONE) LegalTargets.AddUnique(T);
	}
	RefreshSquareVisuals();
	return true;
}

void AChessBoardActor::UpdateGrab(const FTransform& HandTransform)
{
	UStaticMeshComponent* Comp = HeldComp.Get();
	if (!Comp) return;

	Comp->SetWorldTransform(GrabRelative * HandTransform);

	const int32 Under = SquareIndexFromWorld(Comp->GetComponentLocation());
	if (Under != HoveredSquare)
	{
		HoveredSquare = Under;
		RefreshSquareVisuals();
	}
}

bool AChessBoardActor::EndGrab(const FVector& LinearVelocity, const FVector& AngularVelocityDeg)
{
	UStaticMeshComponent* Comp = HeldComp.Get();
	if (!Comp) return false;

	const int32 FromIdx = HeldFrom;
	HeldComp.Reset();
	HeldFrom = INDEX_NONE;
	HoveredSquare = INDEX_NONE;

	if (!bThrowEnabled)
	{
		// Firlatma kapali: tas oynanabilir bir karenin ustundeyse oraya, degilse eski yerine suzulur.
		const int32 Under = SquareIndexFromWorld(Comp->GetComponentLocation());
		MovingComp = Comp;
		MovingFrom = FromIdx;
		ThrowTarget = INDEX_NONE;
		BeginGlide((Under != INDEX_NONE && Under != FromIdx && LegalTargets.Contains(Under)) ? Under : INDEX_NONE);
		return true;
	}

	StartFlight(Comp, FromIdx, LinearVelocity, AngularVelocityDeg);
	return true;
}

void AChessBoardActor::StartFlight(UStaticMeshComponent* Comp, int32 FromIdx, const FVector& LinearVelocity, const FVector& AngularVelocityDeg)
{
	MovingComp = Comp;
	MovingFrom = FromIdx;
	ThrowTarget = INDEX_NONE;
	HitSoundsThisFlight = 0;
	FlightTime = 0.f;
	RestTimer = 0.f;
	MotionState = EPieceMotion::Flying;

	// Fizik: tas tahtadan ayrilir, yercekimi ve carpismalarla hareket eder.
	Comp->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Comp->SetCollisionObjectType(ECC_PhysicsBody);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetCollisionResponseToAllChannels(ECR_Ignore);
	Comp->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Comp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Comp->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Comp->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Comp->SetNotifyRigidBodyCollision(true); // carptigi kareleri OnPieceHit ile ogreniriz
	Comp->SetSimulatePhysics(true);
	Comp->SetEnableGravity(true);
	Comp->SetMassOverrideInKg(NAME_None, PieceMassKg, true);
	Comp->SetLinearDamping(0.3f);
	Comp->SetAngularDamping(1.2f);
	Comp->SetUseCCD(true);
	Comp->SetPhysicsLinearVelocity(LinearVelocity);
	Comp->SetPhysicsAngularVelocityInDegrees(AngularVelocityDeg);
}

void AChessBoardActor::OnPieceHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (MotionState != EPieceMotion::Flying || HitComponent != MovingComp.Get()) return;

	// Carpma sesi: darbe gucune gore siddet, sik tekrar yok.
	// Sadece belirgin darbeler ses cikarir (kucuk sekmeler / yuvarlanma sessiz), ucus basina en fazla 3 kez, aralikli.
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const float Impulse = NormalImpulse.Size();
	if (HitSoundsThisFlight < 3 && Impulse > 1200.f && Now - LastHitSoundTime > 0.3)
	{
		LastHitSoundTime = Now;
		++HitSoundsThisFlight;
		PlaySfx(SndHit, Hit.ImpactPoint, FMath::Clamp((Impulse - 1200.f) / 3000.f + 0.25f, 0.25f, 1.f), FMath::RandRange(0.92f, 1.08f));
	}
	if (ThrowTarget != INDEX_NONE) return;

	// Degdigi kare (kareye ya da uzerindeki tasa degmesi fark etmez); ilk OYNANABILIR olan hedef olur.
	int32 File = 0, Rank = 0;
	if (ResolveSquare(OtherComp, File, Rank))
	{
		const int32 Idx = ToIndex(File, Rank);
		if (LegalTargets.Contains(Idx)) ThrowTarget = Idx;
	}
}

void AChessBoardActor::BeginGlide(int32 DestIdx)
{
	UStaticMeshComponent* Comp = MovingComp.Get();
	if (!Comp) { MotionState = EPieceMotion::None; return; }

	bGlideToTarget = (DestIdx != INDEX_NONE);
	CurrentGlideDuration = bThrowEnabled ? GlideDuration : 0.55f; // firlatmasiz modda biraz daha cevik
	GlideDest = bGlideToTarget ? DestIdx : MovingFrom;

	Comp->SetSimulatePhysics(false);
	Comp->SetNotifyRigidBodyCollision(false);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);

	GlideStartLoc = Comp->GetRelativeLocation();
	GlideStartRot = Comp->GetRelativeRotation().Quaternion();
	GlideEndLoc = SquareLocation(GlideDest);
	const EFlameChessSide Side = Pieces.Contains(MovingFrom) ? Pieces[MovingFrom].Side : PlayerSide();
	GlideEndRot = PieceBaseRotation(Side).Quaternion();
	GlideElapsed = 0.f;
	MotionState = EPieceMotion::Gliding;
}

void AChessBoardActor::FinishGlide()
{
	UStaticMeshComponent* Comp = MovingComp.Get();
	const int32 FromIdx = MovingFrom;
	const int32 Dest = GlideDest;
	const bool bToTarget = bGlideToTarget;

	MotionState = EPieceMotion::None;
	MovingComp.Reset();
	MovingFrom = INDEX_NONE;
	if (!Comp) return;

	Comp->SetRelativeLocationAndRotation(GlideEndLoc, GlideEndRot);
	SetPieceIdleCollision(Comp);

	if (!bToTarget) PlaySfx(SndPlace, Comp->GetComponentLocation(), 0.7f); // eski yerine donus
	if (bToTarget)
	{
		LastDroppedComp = Comp;
		if (TryPlayerMove(FromIdx, Dest)) return; // bot sirasi
		// Beklenmedik: hamle gecersiz cikti, eski yerine suzul.
		MovingComp = Comp;
		MovingFrom = FromIdx;
		BeginGlide(INDEX_NONE);
		return;
	}

	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();
	RefreshSquareVisuals();
}

void AChessBoardActor::TickMotion(float DeltaSeconds)
{
	if (MotionState == EPieceMotion::None) return;
	UStaticMeshComponent* Comp = MovingComp.Get();
	if (!Comp) { MotionState = EPieceMotion::None; return; }

	if (MotionState == EPieceMotion::Flying)
	{
		FlightTime += DeltaSeconds;
		const bool bSlow = Comp->GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(15.f)
			&& Comp->GetPhysicsAngularVelocityInDegrees().SizeSquared() < FMath::Square(25.f);
		RestTimer = bSlow ? RestTimer + DeltaSeconds : 0.f;

		const bool bRested = FlightTime > 0.4f && RestTimer > 0.6f;
		const bool bTimeout = FlightTime > 10.f || Comp->GetComponentLocation().Z < -500.f;
		if (bRested || bTimeout)
		{
			// Durdu: ilk degdigi oynanabilir kareye suzul; hic degmediyse eski yerine don.
			BeginGlide(ThrowTarget);
		}
		return;
	}

	// Suzulme
	GlideElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(GlideElapsed / FMath::Max(CurrentGlideDuration, 0.05f), 0.f, 1.f);
	const float Eased = FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);
	FVector Loc = FMath::Lerp(GlideStartLoc, GlideEndLoc, Eased);
	Loc.Z += FMath::Sin(Alpha * PI) * SquareSize * 0.12f; // hafif havada suzulme
	Comp->SetRelativeLocationAndRotation(Loc, FQuat::Slerp(GlideStartRot, GlideEndRot, Eased));
	if (Alpha >= 1.f) FinishGlide();
}

void AChessBoardActor::ResetMovingPieces()
{
	UStaticMeshComponent* Comp = HeldComp.IsValid() ? HeldComp.Get() : MovingComp.Get();
	const int32 HomeIdx = HeldComp.IsValid() ? HeldFrom : MovingFrom;
	HeldComp.Reset();
	HeldFrom = INDEX_NONE;
	MovingComp.Reset();
	MovingFrom = INDEX_NONE;
	MotionState = EPieceMotion::None;
	ThrowTarget = INDEX_NONE;
	HoveredSquare = INDEX_NONE;
	if (!Comp || HomeIdx == INDEX_NONE) return;

	Comp->SetSimulatePhysics(false);
	Comp->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform);
	const EFlameChessSide Side = Pieces.Contains(HomeIdx) ? Pieces[HomeIdx].Side : PlayerSide();
	Comp->SetRelativeLocationAndRotation(SquareLocation(HomeIdx), PieceBaseRotation(Side));
	SetPieceIdleCollision(Comp);
}

void AChessBoardActor::RefreshBoardCache()
{
	const TArray<FFlameSquareInfo> Board = UFlameBotWrapper::GetBoardState();
	BoardCache.Reset();
	BoardCache.SetNum(64);
	for (const FFlameSquareInfo& Info : Board)
	{
		if (Info.File >= 1 && Info.File <= 8 && Info.Rank >= 1 && Info.Rank <= 8)
		{
			BoardCache[ToIndex(Info.File, Info.Rank)] = Info;
		}
	}
}

void AChessBoardActor::SaveGameProgress() const
{
	if (!GConfig || IsNetGame()) return;
	GConfig->SetBool(SavedSection, TEXT("Active"), true, GGameUserSettingsIni);
	GConfig->SetBool(SavedSection, TEXT("PlayerWhite"), bPlayerWhite, GGameUserSettingsIni);
	GConfig->SetString(SavedSection, TEXT("Moves"), *FString::Join(MoveLog, TEXT(" ")), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AChessBoardActor::ClearSavedGame() const
{
	if (!GConfig || IsNetGame()) return;
	GConfig->SetBool(SavedSection, TEXT("Active"), false, GGameUserSettingsIni);
	GConfig->SetString(SavedSection, TEXT("Moves"), TEXT(""), GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

bool AChessBoardActor::TryResumeSavedGame()
{
	if (!GConfig) return false;
	bool bActive = false;
	bool bWhite = true;
	FString Moves;
	GConfig->GetBool(SavedSection, TEXT("Active"), bActive, GGameUserSettingsIni);
	if (!bActive) return false;
	GConfig->GetBool(SavedSection, TEXT("PlayerWhite"), bWhite, GGameUserSettingsIni);
	GConfig->GetString(SavedSection, TEXT("Moves"), Moves, GGameUserSettingsIni);

	TArray<FString> Ucis;
	Moves.ParseIntoArrayWS(Ucis);

	// Oyunu bastan oynatarak durumu, hamle gecmisini, tepsiyi ve geri alma yigitini yeniden kur.
	bPlayerWhite = bWhite;
	UpdateCoordinateLabels();
	CancelPromotion();
	ResetMovingPieces();
	ClearCaptured();
	UndoStack.Reset();
	CapturedLog.Reset();
	MoveLog.Reset();
	PositionCounts.Reset();
	HalfmoveClock = 0;
	bGameOver = false;
	GameOverText.Reset();
	LastFrom = INDEX_NONE;
	LastTo = INDEX_NONE;
	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();

	UFlameBotWrapper::NewGame();
	if (Chalkboard) Chalkboard->ClearHistory();
	RefreshBoardCache();
	PositionCounts.Add(PositionKey(), 1);

	bool bOk = true;
	for (int32 i = 0; i < Ucis.Num() && bOk; ++i)
	{
		const FString& U = Ucis[i];
		const int32 From = U.Len() >= 4 ? IndexFromName(U.Left(2)) : INDEX_NONE;
		const int32 To = U.Len() >= 4 ? IndexFromName(U.Mid(2, 2)) : INDEX_NONE;
		if (From == INDEX_NONE || To == INDEX_NONE) { bOk = false; break; }

		const EFlameChessSide Mover = (i % 2 == 0) ? EFlameChessSide::White : EFlameChessSide::Black;
		const bool bPlayerMove = (Mover == PlayerSide());
		if (bPlayerMove) PendingUndo = CaptureUndoState();

		FString Notation = BuildNotation(From, To);
		const FFlameSquareInfo FromInfo = BoardCache[From];
		const FFlameSquareInfo ToInfo = BoardCache[To];
		const bool bCapture = ToInfo.Piece != EFlameChessPiece::Empty || (FromInfo.Piece == EFlameChessPiece::Pawn && From % 8 != To % 8);
		const bool bReset = FromInfo.Piece == EFlameChessPiece::Pawn || ToInfo.Piece != EFlameChessPiece::Empty;

		FFlameMove Mv;
		if (U.Len() >= 5)
		{
			EFlameChessPiece Promo = EFlameChessPiece::Queen;
			const TCHAR* Letter = TEXT("V");
			switch (FChar::ToLower(U[4]))
			{
			case 'r': Promo = EFlameChessPiece::Rook; Letter = TEXT("K"); break;
			case 'b': Promo = EFlameChessPiece::Bishop; Letter = TEXT("F"); break;
			case 'n': Promo = EFlameChessPiece::Knight; Letter = TEXT("A"); break;
			default: break;
			}
			Mv = UFlameBotWrapper::PromotePawn(U.Left(2), U.Mid(2, 2), Promo);
			if (Notation.EndsWith(TEXT("=V")))
			{
				Notation.LeftChopInline(1);
				Notation += Letter;
			}
		}
		else
		{
			Mv = UFlameBotWrapper::MakePlayerMove(U.Left(2), U.Mid(2, 2));
		}
		if (!Mv.bIsValid) { bOk = false; break; }

		if (bCapture)
		{
			FCapturedRec Rec;
			Rec.Piece = ToInfo.Piece != EFlameChessPiece::Empty ? ToInfo.Piece : EFlameChessPiece::Pawn;
			Rec.Side = (Mover == EFlameChessSide::White) ? EFlameChessSide::Black : EFlameChessSide::White;
			CapturedLog.Add(Rec);
		}
		if (bPlayerMove) UndoStack.Add(PendingUndo);
		MoveLog.Add(U);

		RefreshBoardCache();
		HalfmoveClock = bReset ? 0 : HalfmoveClock + 1;
		++PositionCounts.FindOrAdd(PositionKey());
		const EFlameGameState GS = UFlameBotWrapper::GetGameState();
		if (GS == EFlameGameState::Checkmate) Notation += TEXT("#");
		else if (UFlameBotWrapper::IsInCheck()) Notation += TEXT("+");
		if (Chalkboard) Chalkboard->AddMove(Mover == EFlameChessSide::White, Notation);
		LastFrom = From;
		LastTo = To;
	}
	if (!bOk) return false; // cagiran StartNewGame() ile temiz baslar

	for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
	{
		if (Pair.Value.Comp) Pair.Value.Comp->DestroyComponent();
	}
	Pieces.Reset();
	Anims.Reset();
	SyncPieces(false);
	RebuildTray();
	CheckGameEnd(false, false);
	RefreshSquareVisuals();

	if (bGameOver)
	{
		ClearSavedGame();
	}
	else if (UFlameBotWrapper::GetTurn() != PlayerSide())
	{
		bBotThinking = true;
		Bot->MakeBotMoveAsync(BotThinkTimeMs);
	}
	UpdateStatus();

	if (!bPlayerWhite)
	{
		// Pawn BeginPlay'de dinlemeye baslayana kadar bir kare bekle.
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]() { OnPlayerSideChanged.Broadcast(false); }));
	}
	return true;
}

AChessBoardActor::FUndoState AChessBoardActor::CaptureUndoState() const
{
	FUndoState S;
	S.Fen = UFlameBotWrapper::SaveGame();
	S.CapturedNum = CapturedLog.Num();
	S.Halfmove = HalfmoveClock;
	S.PositionCounts = PositionCounts;
	S.LastFrom = LastFrom;
	S.LastTo = LastTo;
	S.MoveLogCount = MoveLog.Num();
	if (Chalkboard) Chalkboard->GetHistoryCounts(S.WhiteRows, S.BlackRows);
	return S;
}

void AChessBoardActor::UndoMove()
{
	if (IsNetGame())
	{
		LocalOffer(EChessOffer::Undo);
		return;
	}
	if (bBotThinking || bAwaitingPromotion || HeldComp.IsValid() || MotionState != EPieceMotion::None || UndoStack.Num() == 0) return;

	const FUndoState S = UndoStack.Pop();
	UFlameBotWrapper::LoadGame(S.Fen);

	// Gorseller eski pozisyona suzulur; alinan taslar geri gelir (tepsi yeniden kurulur).
	bUndoSync = true;
	SyncPieces(true);
	bUndoSync = false;

	CapturedLog.SetNum(S.CapturedNum);
	RebuildTray();

	HalfmoveClock = S.Halfmove;
	PositionCounts = S.PositionCounts;
	LastFrom = S.LastFrom;
	LastTo = S.LastTo;
	LastGameState = EFlameGameState::Ongoing;
	bGameOver = false;
	GameOverText.Reset();
	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();
	if (Chalkboard) Chalkboard->TruncateHistory(S.WhiteRows, S.BlackRows);
	MoveLog.SetNum(S.MoveLogCount);

	RefreshSquareVisuals();
	UpdateStatus();
	PlaySfx(SndPlace, GetActorLocation() + FVector(0.f, 0.f, 20.f), 0.6f, 0.85f);
	SaveGameProgress();
}

void AChessBoardActor::RebuildTray()
{
	ClearCaptured();
	for (const FCapturedRec& Rec : CapturedLog) SpawnTrayPiece(Rec.Piece, Rec.Side);
}

void AChessBoardActor::SpawnTrayPiece(EFlameChessPiece Piece, EFlameChessSide Side)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetupAttachment(Root);
	C->SetMobility(EComponentMobility::Movable);
	C->RegisterComponent();
	SetupPieceComponent(C, Piece, Side);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const int32 Slot = AllocTraySlot(Side, Piece);
	C->SetRelativeLocation(TrayLocation(Side, Slot));
	C->SetRelativeScale3D(FVector(SquareSize / PieceModelSquare * 0.45f));
	CapturedComps.Add(C);
}

void AChessBoardActor::PlaySfx(USoundBase* Sound, const FVector& Location, float Volume, float Pitch) const
{
	if (!bSoundEnabled || !Sound) return;
	UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume, Pitch);
}

void AChessBoardActor::PlayMoveSounds(int32 ToIdx, bool bCapture)
{
	const FVector Loc = GetActorTransform().TransformPosition(SquareLocation(ToIdx));
	PlaySfx(bCapture ? SndCapture.Get() : SndPlace.Get(), Loc, 1.f, FMath::RandRange(0.95f, 1.05f));

	USoundBase* Follow = nullptr;
	if (bGameOver && LastGameState == EFlameGameState::Checkmate) Follow = SndMate;
	else if (!bGameOver && CheckSquare != INDEX_NONE) Follow = SndCheck;
	if (Follow)
	{
		GetWorldTimerManager().SetTimer(SfxTimer, FTimerDelegate::CreateWeakLambda(this, [this, Loc, Follow]() { PlaySfx(Follow, Loc, 1.f); }), 0.35f, false);
	}
}

void AChessBoardActor::DebugLoadPosition(const FString& Fen)
{
	if (bBotThinking) return;
	CancelPromotion();
	ResetMovingPieces();
	ClearCaptured();
	UndoStack.Reset();
	CapturedLog.Reset();
	MoveLog.Reset();

	UFlameBotWrapper::LoadGame(Fen);

	for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
	{
		if (Pair.Value.Comp) Pair.Value.Comp->DestroyComponent();
	}
	Pieces.Reset();
	Anims.Reset();

	bGameOver = false;
	GameOverText.Reset();
	SelectedSquare = INDEX_NONE;
	LastFrom = INDEX_NONE;
	LastTo = INDEX_NONE;
	LegalTargets.Reset();
	if (Chalkboard) Chalkboard->ClearHistory();

	SyncPieces(false);
	PositionCounts.Reset();
	HalfmoveClock = 0;
	PositionCounts.Add(PositionKey(), 1);
	RefreshSquareVisuals();
	UpdateStatus();
}

void AChessBoardActor::DebugThrow(int32 File, int32 Rank, FVector Velocity)
{
	const int32 Idx = ToIndex(File, Rank);
	if (!Pieces.Contains(Idx) || !Pieces[Idx].Comp) return;
	const FTransform T(FQuat::Identity, Pieces[Idx].Comp->GetComponentLocation() + FVector(0.f, 0.f, 10.f));
	if (BeginGrab(T, 80.f))
	{
		UpdateGrab(T);
		EndGrab(Velocity, FVector::ZeroVector);
	}
}

FString AChessBoardActor::BuildNotation(int32 FromIdx, int32 ToIdx) const
{
	if (!BoardCache.IsValidIndex(FromIdx) || !BoardCache.IsValidIndex(ToIdx)) return TEXT("?");
	const FFlameSquareInfo& From = BoardCache[FromIdx];
	const FFlameSquareInfo& To = BoardCache[ToIdx];

	// Rok: sah iki kare gider.
	if (From.Piece == EFlameChessPiece::King && FMath::Abs(FromIdx % 8 - ToIdx % 8) == 2)
	{
		return (ToIdx % 8 > FromIdx % 8) ? TEXT("O-O") : TEXT("O-O-O");
	}

	// Bos, Piyon, At, Fil, Kale, Vezir, Sah (Turkce bas harfler; Sah icin S)
	static const TCHAR* Letters[] = { TEXT(""), TEXT(""), TEXT("A"), TEXT("F"), TEXT("K"), TEXT("V"), TEXT("S") };
	const bool bCapture = To.Piece != EFlameChessPiece::Empty
		|| (From.Piece == EFlameChessPiece::Pawn && FromIdx % 8 != ToIdx % 8); // en passant dahil

	FString S = FString(Letters[(int32)From.Piece]) + NameFromIndex(FromIdx) + (bCapture ? TEXT("x") : TEXT("-")) + NameFromIndex(ToIdx);
	if (From.Piece == EFlameChessPiece::Pawn && (ToIdx / 8 == 7 || ToIdx / 8 == 0)) S += TEXT("=V");
	return S;
}

void AChessBoardActor::RecordMove(bool bWhite, const FString& BaseNotation)
{
	if (!Chalkboard) return;
	FString S = BaseNotation;
	if (LastGameState == EFlameGameState::Checkmate) S += TEXT("#");
	else if (CheckSquare != INDEX_NONE) S += TEXT("+");
	Chalkboard->AddMove(bWhite, S);
}

void AChessBoardActor::HandleBotMove(FFlameMove Move)
{
	bBotThinking = false;
	if (IsNetGame()) return;

	FString Notation;
	bool bBotCapture = false;
	bool bResetClock = false;
	if (Move.bIsValid)
	{
		LastFrom = IndexFromName(Move.FromSquare);
		LastTo = IndexFromName(Move.ToSquare);
		Notation = BuildNotation(LastFrom, LastTo); // tahta onbellegi hamle oncesi
		FString BotUci = Move.FromSquare + Move.ToSquare;
		if (Move.MoveType == EFlameMoveType::Promotion)
		{
			const TCHAR* Letter = TEXT("V");
			const TCHAR* Lower = TEXT("q");
			switch (Move.PromotedTo)
			{
			case EFlameChessPiece::Rook: Letter = TEXT("K"); Lower = TEXT("r"); break;
			case EFlameChessPiece::Bishop: Letter = TEXT("F"); Lower = TEXT("b"); break;
			case EFlameChessPiece::Knight: Letter = TEXT("A"); Lower = TEXT("n"); break;
			default: break;
			}
			if (Notation.EndsWith(TEXT("=V")))
			{
				Notation.LeftChopInline(1);
				Notation += Letter;
			}
			BotUci += Lower;
		}
		MoveLog.Add(BotUci);
		bResetClock = BoardCache.IsValidIndex(LastFrom) && BoardCache.IsValidIndex(LastTo)
			&& (BoardCache[LastFrom].Piece == EFlameChessPiece::Pawn || BoardCache[LastTo].Piece != EFlameChessPiece::Empty);
		bBotCapture = BoardCache.IsValidIndex(LastFrom) && BoardCache.IsValidIndex(LastTo)
			&& (BoardCache[LastTo].Piece != EFlameChessPiece::Empty
				|| (BoardCache[LastFrom].Piece == EFlameChessPiece::Pawn && LastFrom % 8 != LastTo % 8));
		SyncPieces(true);
	}
	CheckGameEnd(Move.bIsValid, bResetClock);
	if (Move.bIsValid) PlayMoveSounds(LastTo, bBotCapture);
	if (Move.bIsValid) RecordMove(!bPlayerWhite, Notation);
	RefreshSquareVisuals();
	UpdateStatus();
	if (bGameOver) ClearSavedGame(); else SaveGameProgress();
}

bool AChessBoardActor::ResolveSquare(const UPrimitiveComponent* Comp, int32& OutFile, int32& OutRank) const
{
	if (!Comp) return false;

	int32 Idx = INDEX_NONE;
	for (int32 i = 0; i < SquareComps.Num(); ++i)
	{
		if (SquareComps[i] == Comp) { Idx = i; break; }
	}
	if (Idx == INDEX_NONE)
	{
		for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
		{
			if (Pair.Value.Comp == Comp) { Idx = Pair.Key; break; }
		}
	}
	if (Idx == INDEX_NONE) return false;

	OutFile = Idx % 8 + 1;
	OutRank = Idx / 8 + 1;
	return true;
}

void AChessBoardActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Durum yazisi her zaman oyuncuya baksin.
	if (StatusText)
	{
		if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				const FVector ToCam = PC->PlayerCameraManager->GetCameraLocation() - StatusText->GetComponentLocation();
				StatusText->SetWorldRotation(FRotator(0.f, ToCam.Rotation().Yaw, 0.f));
			}
		}
	}

	TickMotion(DeltaSeconds);
	TickTestHarness(DeltaSeconds);

	// Terfi secenekleri yavasca doner.
	for (UStaticMeshComponent* C : PromoChoices)
	{
		if (C) C->AddRelativeRotation(FRotator(0.f, 45.f * DeltaSeconds, 0.f));
	}

	for (int32 i = Anims.Num() - 1; i >= 0; --i)
	{
		FPieceAnim& A = Anims[i];
		UStaticMeshComponent* Comp = A.Comp.Get();
		if (!Comp)
		{
			Anims.RemoveAtSwap(i);
			continue;
		}

		A.Elapsed += DeltaSeconds;
		const float Alpha = FMath::Clamp(A.Elapsed / A.Duration, 0.f, 1.f);
		const float Eased = FMath::InterpEaseInOut(0.f, 1.f, Alpha, 2.f);
		FVector Loc = FMath::Lerp(A.Start, A.End, Eased);
		Loc.Z += FMath::Sin(Alpha * PI) * A.Arc; // tas havaya kalkip iner
		Comp->SetRelativeLocation(Loc);
		if (A.bScale) Comp->SetRelativeScale3D(FMath::Lerp(A.StartScale, A.EndScale, Eased));

		if (Alpha >= 1.f)
		{
			Comp->SetRelativeLocation(A.End);
			if (A.bScale) Comp->SetRelativeScale3D(A.EndScale);
			Anims.RemoveAtSwap(i);
		}
	}

	for (int32 i = PendingDestroy.Num() - 1; i >= 0; --i)
	{
		FPendingDestroy& P = PendingDestroy[i];
		P.TimeLeft -= DeltaSeconds;
		if (P.TimeLeft <= 0.f)
		{
			SendToTray(P.Comp.Get(), P.Side, P.Piece);
			PendingDestroy.RemoveAtSwap(i);
		}
	}
}

// =====================================================================
// Ag oyunu (LAN, insana karsi). Host yetkilidir; her cihaz motoru yerelde
// calistirir ve tahtayi replike edilen UCI hamle listesinden kurar.
// =====================================================================

bool AChessBoardActor::IsNetGame() const
{
	const ENetMode NetMode = GetNetMode();
	return NetMode == NM_ListenServer || NetMode == NM_Client;
}

void AChessBoardActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AChessBoardActor, NetState);
}

UChessNetSubsystem* AChessBoardActor::GetNet() const
{
	const UGameInstance* GI = GetGameInstance();
	return GI ? GI->GetSubsystem<UChessNetSubsystem>() : nullptr;
}

AChessVRPawn* AChessBoardActor::GetLocalChessPawn() const
{
	return Cast<AChessVRPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
}

void AChessBoardActor::ShowStartupMessage()
{
	UChessNetSubsystem* Net = GetNet();
	if (!Net || !Chalkboard || !Net->ConsumeDisconnectMessage(StartupMessage)) return;
	Chalkboard->SetStatus(StartupMessage, FColor(255, 215, 80));
	GetWorldTimerManager().SetTimer(StartupMessageTimer, FTimerDelegate::CreateUObject(this, &AChessBoardActor::UpdateStatus), 5.f, false);
}

bool AChessBoardActor::ExecuteMove(const FString& Uci, bool bEngineApplied, bool bAnimate)
{
	if (Uci.Len() < 4) return false;
	const int32 From = IndexFromName(Uci.Left(2));
	const int32 To = IndexFromName(Uci.Mid(2, 2));
	if (From == INDEX_NONE || To == INDEX_NONE || !BoardCache.IsValidIndex(From) || !BoardCache.IsValidIndex(To)) return false;

	// Tahta onbellegi hamle oncesi.
	const FFlameSquareInfo FromInfo = BoardCache[From];
	const FFlameSquareInfo ToInfo = BoardCache[To];
	if (FromInfo.Piece == EFlameChessPiece::Empty) return false;
	const bool bWhiteMover = (FromInfo.Side == EFlameChessSide::White);
	const bool bCapture = ToInfo.Piece != EFlameChessPiece::Empty || (FromInfo.Piece == EFlameChessPiece::Pawn && From % 8 != To % 8);
	const bool bResetClock = FromInfo.Piece == EFlameChessPiece::Pawn || ToInfo.Piece != EFlameChessPiece::Empty;
	FString Notation = BuildNotation(From, To);

	EFlameChessPiece Promo = EFlameChessPiece::Queen;
	const TCHAR* Letter = TEXT("V");
	if (Uci.Len() >= 5)
	{
		switch (FChar::ToLower(Uci[4]))
		{
		case 'r': Promo = EFlameChessPiece::Rook; Letter = TEXT("K"); break;
		case 'b': Promo = EFlameChessPiece::Bishop; Letter = TEXT("F"); break;
		case 'n': Promo = EFlameChessPiece::Knight; Letter = TEXT("A"); break;
		default: break;
		}
	}

	if (!bEngineApplied)
	{
		const FFlameMove Mv = (Uci.Len() >= 5)
			? UFlameBotWrapper::PromotePawn(Uci.Left(2), Uci.Mid(2, 2), Promo)
			: UFlameBotWrapper::MakePlayerMove(Uci.Left(2), Uci.Mid(2, 2));
		if (!Mv.bIsValid) return false;
	}
	if (Uci.Len() >= 5 && Notation.EndsWith(TEXT("=V")))
	{
		Notation.LeftChopInline(1);
		Notation += Letter;
	}

	MoveLog.Add(Uci);
	LastFrom = From;
	LastTo = To;
	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();

	if (bAnimate)
	{
		SyncPieces(true); // alinan tas tepsiye gider (CapturedLog dahil)
	}
	else
	{
		RefreshBoardCache();
		if (bCapture)
		{
			FCapturedRec Rec;
			Rec.Piece = ToInfo.Piece != EFlameChessPiece::Empty ? ToInfo.Piece : EFlameChessPiece::Pawn;
			Rec.Side = bWhiteMover ? EFlameChessSide::Black : EFlameChessSide::White;
			CapturedLog.Add(Rec);
		}
	}

	CheckGameEnd(true, bResetClock);
	if (LastGameState == EFlameGameState::Checkmate) Notation += TEXT("#");
	else if (UFlameBotWrapper::IsInCheck()) Notation += TEXT("+");
	if (Chalkboard) Chalkboard->AddMove(bWhiteMover, Notation);

	if (bAnimate)
	{
		RefreshSquareVisuals();
		PlayMoveSounds(To, bCapture);
	}
	return true;
}

void AChessBoardActor::RebuildFromLog(const TArray<FString>& Log)
{
	CancelPromotion();
	ResetMovingPieces();
	ClearCaptured();
	UndoStack.Reset();
	CapturedLog.Reset();
	MoveLog.Reset();
	PositionCounts.Reset();
	HalfmoveClock = 0;
	bGameOver = false;
	GameOverText.Reset();
	LastGameState = EFlameGameState::Ongoing;
	LastFrom = INDEX_NONE;
	LastTo = INDEX_NONE;
	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();
	bAwaitingServer = false;
	PendingFrom = PendingTo = INDEX_NONE;
	RemoteHeldComp.Reset();
	RemoteHeldSquare = INDEX_NONE;

	UFlameBotWrapper::NewGame();
	if (Chalkboard) Chalkboard->ClearHistory();
	RefreshBoardCache();
	PositionCounts.Add(PositionKey(), 1);

	for (const FString& U : Log)
	{
		if (!ExecuteMove(U, false, false))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Chess] Gecersiz hamle listesi: %s"), *U);
			break;
		}
	}

	for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
	{
		if (Pair.Value.Comp) Pair.Value.Comp->DestroyComponent();
	}
	Pieces.Reset();
	Anims.Reset();
	SyncPieces(false);
	RebuildTray();
	RefreshSquareVisuals();
}

void AChessBoardActor::OnRep_NetState()
{
	if (!HasActorBegunPlay())
	{
		bPendingNetApply = true;
		return;
	}
	ApplyNetState();
}

void AChessBoardActor::ApplyNetState()
{
	const bool bServer = HasAuthority();
#if !UE_BUILD_SHIPPING
	UE_LOG(LogTemp, Log, TEXT("[NetTime] apply n=%d t=%.4f"), NetState.Moves.Num(), FPlatformTime::Seconds());
#endif
	const bool bWhiteNow = bServer ? NetState.bHostWhite : !NetState.bHostWhite;
	if (bWhiteNow != bPlayerWhite)
	{
		bPlayerWhite = bWhiteNow;
		bSideAnnounced = false;
	}
	if (!bSideAnnounced)
	{
		bSideAnnounced = true;
		UpdateCoordinateLabels();
		OnPlayerSideChanged.Broadcast(bPlayerWhite);
	}

	if (!bServer)
	{
		const int32 PrevCount = MoveLog.Num();
		bool bIncremental = (NetState.Epoch == AppliedEpoch) && NetState.Moves.Num() >= MoveLog.Num();
		for (int32 i = 0; bIncremental && i < MoveLog.Num(); ++i)
		{
			if (MoveLog[i] != NetState.Moves[i]) bIncremental = false;
		}
		if (bIncremental)
		{
			for (int32 i = MoveLog.Num(); i < NetState.Moves.Num(); ++i)
			{
				if (!ExecuteMove(NetState.Moves[i], false, true))
				{
					bIncremental = false;
					break;
				}
			}
		}
		if (!bIncremental)
		{
			RebuildFromLog(NetState.Moves);
		}
		AppliedEpoch = NetState.Epoch;
		if (MoveLog.Num() != PrevCount)
		{
			bAwaitingServer = false; // hamlemiz onaylandi (ya da tahta yeniden kuruldu)
			PendingFrom = PendingTo = INDEX_NONE;
		}
	}

	if (NetState.Result != 0)
	{
		bGameOver = true;
		if (NetState.Result == 3)
		{
			GameOverText = TEXT("Berabere\n(anlasma)");
		}
		else
		{
			const bool bIWon = (NetState.Result == 1) == bPlayerWhite;
			GameOverText = bIWon ? TEXT("Rakip teslim oldu\nKazandin!") : TEXT("Teslim oldun\nRakip kazandi");
		}
	}

	RefreshSquareVisuals();
	UpdateStatus();
}

bool AChessBoardActor::CanLocalPlayerMove() const
{
	return NetState.bOpponentPresent
		&& NetState.Result == 0
		&& !bGameOver
		&& !bAwaitingServer
		&& UFlameBotWrapper::GetTurn() == PlayerSide();
}

bool AChessBoardActor::IsOfferIncoming() const
{
	return NetState.Offer != EChessOffer::None && NetState.bOfferByWhite != bPlayerWhite;
}

FString AChessBoardActor::OfferText(EChessOffer Offer) const
{
	switch (Offer)
	{
	case EChessOffer::Undo:    return TEXT("Rakip son hamleyi\ngeri almak istiyor");
	case EChessOffer::NewGame: return TEXT("Rakip yeni oyun\nistiyor");
	case EChessOffer::Draw:    return TEXT("Rakip beraberlik\nteklif ediyor");
	default:                   return FString();
	}
}

void AChessBoardActor::SubmitLocalMove(const FString& Uci)
{
	SelectedSquare = INDEX_NONE;
	LegalTargets.Reset();
	RefreshSquareVisuals();
#if !UE_BUILD_SHIPPING
	UE_LOG(LogTemp, Log, TEXT("[NetTime] submit n=%d t=%.4f"), MoveLog.Num() + 1, FPlatformTime::Seconds());
#endif

	if (HasAuthority())
	{
		if (!ServerHandleMove(Uci, bPlayerWhite)) OnMoveRejected();
		return;
	}

	bAwaitingServer = true;
	if (AChessVRPawn* LocalPawn = GetLocalChessPawn())
	{
		LocalPawn->ServerSubmitMove(Uci);
	}
	else
	{
		OnMoveRejected();
	}
	UpdateStatus();
}

void AChessBoardActor::OnMoveRejected()
{
	bAwaitingServer = false;
	if (Pieces.Contains(PendingFrom) && Pieces[PendingFrom].Comp)
	{
		UStaticMeshComponent* Comp = Pieces[PendingFrom].Comp;
		Anims.RemoveAll([&](const FPieceAnim& A) { return A.Comp == Comp; });
		FPieceAnim A;
		A.Comp = Comp;
		A.Start = Comp->GetRelativeLocation();
		A.End = SquareLocation(PendingFrom);
		A.Duration = 0.4f;
		A.Arc = SquareSize * 0.3f;
		Anims.Add(A);
		Comp->SetRelativeRotation(PieceBaseRotation(Pieces[PendingFrom].Side));
		SetPieceIdleCollision(Comp);
	}
	PendingFrom = PendingTo = INDEX_NONE;
	RefreshSquareVisuals();
	UpdateStatus();
}

bool AChessBoardActor::ServerHandleMove(const FString& Uci, bool bByWhite)
{
	if (!HasAuthority() || !IsNetGame()) return false;
	if (NetState.Result != 0 || bGameOver || !NetState.bOpponentPresent) return false;
	const bool bWhiteTurn = UFlameBotWrapper::GetTurn() == EFlameChessSide::White;
	if (bWhiteTurn != bByWhite) return false;

	if (!ExecuteMove(Uci, false, true)) return false;

	NetState.Moves.Add(Uci);
	NetState.Offer = EChessOffer::None; // hamle yapilinca bekleyen teklif duser
	ForceNetUpdate();
	PendingFrom = PendingTo = INDEX_NONE;
	UpdateStatus();
	return true;
}

void AChessBoardActor::ServerHandleOffer(EChessOffer Offer, bool bByWhite)
{
	if (!HasAuthority() || Offer == EChessOffer::None) return;

	if (Offer == EChessOffer::Undo)
	{
		bool bHasOwnMove = false;
		for (int32 i = 0; i < NetState.Moves.Num(); ++i)
		{
			if ((i % 2 == 0) == bByWhite) { bHasOwnMove = true; break; }
		}
		if (!bHasOwnMove) return;
	}
	if (Offer == EChessOffer::Draw && (NetState.Result != 0 || bGameOver)) return;

	NetState.Offer = Offer;
	NetState.bOfferByWhite = bByWhite;

	if (!NetState.bOpponentPresent)
	{
		// Rakip yok: onay beklenmez.
		ServerHandleOfferResponse(true, !bByWhite);
		return;
	}
	ForceNetUpdate();
	ApplyNetState();
}

void AChessBoardActor::ServerHandleOfferResponse(bool bAccept, bool bByWhite)
{
	if (!HasAuthority() || NetState.Offer == EChessOffer::None) return;
	if (bByWhite == NetState.bOfferByWhite) return; // kendi teklifine cevap verilemez

	const EChessOffer Offer = NetState.Offer;
	const bool bRequesterWhite = NetState.bOfferByWhite;
	NetState.Offer = EChessOffer::None;

	if (bAccept)
	{
		switch (Offer)
		{
		case EChessOffer::Undo:
			// Isteyenin son hamlesi (ve ondan sonra rakibin yaptigi) geri alinir.
			while (NetState.Moves.Num() > 0)
			{
				const bool bLastByWhite = ((NetState.Moves.Num() - 1) % 2 == 0);
				NetState.Moves.Pop();
				if (bLastByWhite == bRequesterWhite) break;
			}
			NetState.Result = 0;
			++NetState.Epoch;
			break;
		case EChessOffer::NewGame:
			NetState.Moves.Reset();
			NetState.Result = 0;
			++NetState.Epoch;
			break;
		case EChessOffer::Draw:
			NetState.Result = 3;
			break;
		default:
			break;
		}
		if (Offer == EChessOffer::Undo || Offer == EChessOffer::NewGame)
		{
			RebuildFromLog(NetState.Moves);
		}
	}
	ForceNetUpdate();
	ApplyNetState();
}

void AChessBoardActor::ServerHandleResign(bool bByWhite)
{
	if (!HasAuthority() || NetState.Result != 0 || bGameOver) return;
	NetState.Result = bByWhite ? 2 : 1;
	NetState.Offer = EChessOffer::None;
	ForceNetUpdate();
	ApplyNetState();
}

void AChessBoardActor::SetOpponentPresent(bool bPresent)
{
	if (!HasAuthority()) return;
	NetState.bOpponentPresent = bPresent;
	if (!bPresent) NetState.Offer = EChessOffer::None;
	if (!bPresent) SetRemoteHeldPiece(INDEX_NONE, FTransform::Identity);
	ForceNetUpdate();
	if (HasActorBegunPlay()) ApplyNetState();
}

void AChessBoardActor::LocalOffer(EChessOffer Offer)
{
	if (!IsNetGame()) return;
	if (HasAuthority())
	{
		ServerHandleOffer(Offer, bPlayerWhite);
	}
	else if (AChessVRPawn* LocalPawn = GetLocalChessPawn())
	{
		LocalPawn->ServerOffer(static_cast<uint8>(Offer));
	}
}

void AChessBoardActor::LocalRespond(bool bAccept)
{
	if (!IsNetGame() || !IsOfferIncoming()) return;
	if (HasAuthority())
	{
		ServerHandleOfferResponse(bAccept, bPlayerWhite);
	}
	else if (AChessVRPawn* LocalPawn = GetLocalChessPawn())
	{
		LocalPawn->ServerRespond(bAccept);
	}
}

void AChessBoardActor::LocalResign()
{
	if (!IsNetGame() || bGameOver) return;
	if (HasAuthority())
	{
		ServerHandleResign(bPlayerWhite);
	}
	else if (AChessVRPawn* LocalPawn = GetLocalChessPawn())
	{
		LocalPawn->ServerResign();
	}
}

void AChessBoardActor::HandlePvpAction(int32 Action)
{
	if (!IsNetGame()) return;
	switch (Action)
	{
	case 1: LocalOffer(EChessOffer::NewGame); break;
	case 2: LocalOffer(EChessOffer::Draw); break;
	case 3: LocalResign(); break;
	case 4: LocalRespond(true); break;
	case 5: LocalRespond(false); break;
	default: break;
	}
}

bool AChessBoardActor::GetActivePiece(int32& OutSquare, FTransform& OutWorld) const
{
	const UStaticMeshComponent* Comp = nullptr;
	int32 Square = INDEX_NONE;
	if (HeldComp.IsValid())
	{
		Comp = HeldComp.Get();
		Square = HeldFrom;
	}
	else if (MotionState != EPieceMotion::None && MovingComp.IsValid())
	{
		Comp = MovingComp.Get();
		Square = MovingFrom;
	}
	else if ((bAwaitingServer || bAwaitingPromotion) && Pieces.Contains(PendingFrom != INDEX_NONE ? PendingFrom : PromoFrom))
	{
		Square = PendingFrom != INDEX_NONE ? PendingFrom : PromoFrom;
		Comp = Pieces[Square].Comp;
	}
	if (!Comp || Square == INDEX_NONE) return false;
	OutSquare = Square;
	OutWorld = Comp->GetComponentTransform();
	return true;
}

void AChessBoardActor::SetRemoteHeldPiece(int32 Square, const FTransform& World)
{
	auto Release = [this]()
	{
		UStaticMeshComponent* Comp = RemoteHeldComp.Get();
		RemoteHeldComp.Reset();
		RemoteHeldSquare = INDEX_NONE;
		if (!Comp) return;
		for (const TPair<int32, FChessPieceVis>& Pair : Pieces)
		{
			if (Pair.Value.Comp != Comp) continue;
			// Tas su an hangi karedeyse (hamle onaylandiysa yeni karesi) oraya suzulur.
			FPieceAnim A;
			A.Comp = Comp;
			A.Start = Comp->GetRelativeLocation();
			A.End = SquareLocation(Pair.Key);
			A.Duration = 0.35f;
			Anims.Add(A);
			Comp->SetRelativeRotation(PieceBaseRotation(Pair.Value.Side));
			Comp->SetRelativeScale3D(FVector(SquareSize / PieceModelSquare));
			SetPieceIdleCollision(Comp);
			return;
		}
	};

	if (Square < 0)
	{
		Release();
		return;
	}

	if (Square != RemoteHeldSquare || !RemoteHeldComp.IsValid())
	{
		Release();
		const FChessPieceVis* Vis = Pieces.Find(Square);
		if (!Vis || !Vis->Comp) return;
		RemoteHeldComp = Vis->Comp;
		RemoteHeldSquare = Square;
		Vis->Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (UStaticMeshComponent* Comp = RemoteHeldComp.Get())
	{
		Anims.RemoveAll([Comp](const FPieceAnim& A) { return A.Comp == Comp; });
		Comp->SetWorldLocationAndRotation(World.GetLocation(), World.GetRotation()); // olcek tasin kendi olcegi kalir
	}
}

// ---------------- Gelistirme test kancasi ----------------

void AChessBoardActor::TickTestHarness(float DeltaSeconds)
{
#if !UE_BUILD_SHIPPING
	if (TestCmdPath.IsEmpty())
	{
		static bool bChecked = false;
		static FString Path;
		if (!bChecked)
		{
			bChecked = true;
			FParse::Value(FCommandLine::Get(), TEXT("ChessTest="), Path);
		}
		if (Path.IsEmpty()) return;
		TestCmdPath = Path;
	}
	TestTimer += DeltaSeconds;
	if (TestTimer < 0.5f) return;
	TestTimer = 0.f;

	TArray<FString> Lines;
	if (FFileHelper::LoadFileToStringArray(Lines, *TestCmdPath))
	{
		// Islenen satir sayisi surec boyunca korunur (harita yeniden yuklenince komutlar tekrar calismasin).
		static int32 GTestCmdsDone = 0;
		for (; GTestCmdsDone < Lines.Num(); ++GTestCmdsDone)
		{
			const int32 TestCmdsDone = GTestCmdsDone;
			TArray<FString> Tok;
			Lines[TestCmdsDone].ParseIntoArrayWS(Tok);
			if (Tok.Num() == 0) continue;
			const FString& Cmd = Tok[0];
			auto Arg = [&](int32 i) { return Tok.IsValidIndex(i) ? FCString::Atoi(*Tok[i]) : 0; };
			UE_LOG(LogTemp, Log, TEXT("[ChessTest] %s"), *Lines[TestCmdsDone]);
			if (Cmd == TEXT("click")) ClickSquare(Arg(1), Arg(2));
			else if (Cmd == TEXT("pvp")) HandlePvpAction(Arg(1));
			else if (Cmd == TEXT("undo")) UndoMove();
			else if (Cmd == TEXT("newgame")) StartNewGame();
			else if (Cmd == TEXT("chalk") && Chalkboard) { const bool bOk = Chalkboard->DebugPressId(Arg(1)); UE_LOG(LogTemp, Log, TEXT("[ChessTest] chalk %d -> %d (sayfa %d)"), Arg(1), bOk ? 1 : 0, Chalkboard->DebugGetPage()); }
			else if (Cmd == TEXT("promo")) TrySelectPromotion(PromoChoices.IsValidIndex(Arg(1)) ? PromoChoices[Arg(1)].Get() : nullptr);
			else if (Cmd == TEXT("panelcam") && Chalkboard)
			{
				// Kamerayi kara tahtanin onune al (ekran goruntusu icin).
				if (APawn* P = UGameplayStatics::GetPlayerPawn(this, 0))
				{
					if (UCameraComponent* Cam = P->FindComponentByClass<UCameraComponent>())
					{
						const FVector Center = Chalkboard->GetActorLocation();
						const FVector Front = Chalkboard->GetActorForwardVector();
						Cam->SetWorldLocationAndRotation(Center + Front * 520.f, (-Front).Rotation());
						Cam->SetFieldOfView(90.f);
					}
				}
			}
			else if (Cmd == TEXT("shot") && Tok.Num() > 1) FScreenshotRequest::RequestScreenshot(Tok[1], false, false);
			else if (Cmd == TEXT("fen")) DebugLoadPosition(Lines[TestCmdsDone].Mid(4).TrimStartAndEnd());
			else if (Cmd == TEXT("halfmove")) HalfmoveClock = Arg(1);
			else if (Cmd == TEXT("exec"))
			{
				if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
				{
					PC->ConsoleCommand(Lines[TestCmdsDone].Mid(5));
				}
			}
		}
	}

	FString Out;
	const ENetMode NM = GetNetMode();
	Out += FString::Printf(TEXT("netmode=%s\n"), NM == NM_ListenServer ? TEXT("listen") : (NM == NM_Client ? TEXT("client") : TEXT("standalone")));
	Out += FString::Printf(TEXT("white=%d turn=%s awaiting=%d gameover=%d\n"), bPlayerWhite ? 1 : 0,
		UFlameBotWrapper::GetTurn() == EFlameChessSide::White ? TEXT("w") : TEXT("b"), bAwaitingServer ? 1 : 0, bGameOver ? 1 : 0);
	Out += FString::Printf(TEXT("fen=%s\n"), *UFlameBotWrapper::SaveGame());
	Out += FString::Printf(TEXT("moves=%s\n"), *FString::Join(MoveLog, TEXT(" ")));
	Out += FString::Printf(TEXT("net epoch=%d present=%d result=%d offer=%d offerByWhite=%d hostWhite=%d netmoves=%d\n"),
		NetState.Epoch, NetState.bOpponentPresent ? 1 : 0, NetState.Result, (int32)NetState.Offer, NetState.bOfferByWhite ? 1 : 0,
		NetState.bHostWhite ? 1 : 0, NetState.Moves.Num());
	Out += FString::Printf(TEXT("captured=%d pieces=%d remoteHeld=%d\n"), CapturedComps.Num() + PendingDestroy.Num(), Pieces.Num(), RemoteHeldSquare);
	Out += FString::Printf(TEXT("status=%s\n"), *DebugLastStatus.Replace(TEXT("\n"), TEXT(" | ")));
	if (const APawn* P = UGameplayStatics::GetPlayerPawn(this, 0))
	{
		Out += FString::Printf(TEXT("pawn=%s yaw=%.0f\n"), *P->GetActorLocation().ToString(), P->GetActorRotation().Yaw);
	}
	FFileHelper::SaveStringToFile(Out, *(TestCmdPath + TEXT(".out")));
#endif
}
