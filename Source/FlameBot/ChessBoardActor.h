#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FlameBotTypes.h"
#include "ChessChalkboard.h"
#include "ChessUiStyle.h"
#include "ChessBoardActor.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UTextRenderComponent;
class UPrimitiveComponent;
class UFlameBotWrapper;
class AChessChalkboard;
class UPhysicalMaterial;
class USoundBase;

USTRUCT()
struct FChessPieceVis
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Comp = nullptr;

	EFlameChessPiece Piece = EFlameChessPiece::Empty;
	EFlameChessSide Side = EFlameChessSide::None;
};

/**
 * Satranc tahtasi + taslar. Oyun mantigi FlameBotPlugin'den gelir (UFlameBotWrapper).
 * Oyuncu Beyaz, bot Siyah. Koordinatlar: File 1-8 (a-h), Rank 1-8.
 * Yerel eksenler: +X = rank artisi (oyuncudan uzaga), +Y = file artisi (saga). Z=0 kare ust yuzeyi.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnPlayerSideChanged, bool, bPlayerIsWhite);

/** Ag oyununda teklifler (karsi tarafin onayi gerekir). */
UENUM()
enum class EChessOffer : uint8
{
	None = 0,
	Undo = 1,      // son hamleyi geri al (yayin modunda hakem onaylar)
	NewGame = 2,   // ayni rakiple yeni oyun
	Draw = 3,      // beraberlik
	Resign = 4     // yayin modunda: oyuncu pes etmek istiyor (hakem onaylar)
};

/** Ag oyununda yetkili (host) durum: tum cihazlar tahtayi bu hamle listesinden kurar. */
USTRUCT()
struct FChessNetState
{
	GENERATED_BODY()

	/** UCI hamleleri ("e2e4", "a7a8n"). */
	UPROPERTY() TArray<FString> Moves;

	/** Yeni oyun / geri almada artar: istemci tahtayi bastan kurar. */
	UPROPERTY() int32 Epoch = 0;

	UPROPERTY() bool bHostWhite = true;
	UPROPERTY() bool bOpponentPresent = false;

	/** 0 devam, 1 Beyaz kazandi (teslim), 2 Siyah kazandi (teslim), 3 berabere (anlasma). Mat / pat her cihazda yerelde hesaplanir. */
	UPROPERTY() uint8 Result = 0;

	UPROPERTY() EChessOffer Offer = EChessOffer::None;
	UPROPERTY() bool bOfferByWhite = false;

	/** Yayin modu: host (PC) oynamaz, iki oyuncu da istemcidir. Kararlari (geri al, rovans...) host verir. */
	UPROPERTY() bool bBroadcast = false;

	/** Yayin modu: bit0 Beyaz koltuk dolu, bit1 Siyah koltuk dolu. */
	UPROPERTY() uint8 SeatMask = 0;
};

/** Yayin modu satranc saati (host isletir). Hamle listesinden ayri replike edilir: her saniye tahtayi yeniden uygulamamak icin. */
USTRUCT()
struct FChessClock
{
	GENERATED_BODY()

	UPROPERTY() int32 WhiteMs = 600000;
	UPROPERTY() int32 BlackMs = 600000;
	/** Oyuncu basi sure (sn); 0 = saatsiz. */
	UPROPERTY() int32 BaseSec = 600;
	/** Her hamleden sonra eklenen sure (sn). */
	UPROPERTY() int32 IncrementSec = 0;
	UPROPERTY() bool bRunning = false;
	/** Bu oyunda saat en az bir kez baslatildi. */
	UPROPERTY() bool bStarted = false;

	bool IsEnabled() const { return BaseSec > 0; }
};

/** Yayin modu: oyuncu adlari ve mac skoru (yarim puan). Renge gore tutulur; rovansta birlikte yer degistirir. */
USTRUCT()
struct FChessMatchInfo
{
	GENERATED_BODY()
	UPROPERTY() FString WhiteName;
	UPROPERTY() FString BlackName;
	UPROPERTY() int32 WhiteHalfPoints = 0;
	UPROPERTY() int32 BlackHalfPoints = 0;
};

UCLASS()
class FLAMEBOT_API AChessBoardActor : public AActor
{
	GENERATED_BODY()

public:
	AChessBoardActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// ---------------- Ag oyunu (LAN, insana karsi) ----------------

	/** Listen server ya da istemci: insana karsi oyun (bot kapali). */
	UFUNCTION(BlueprintPure, Category="Chess|Net")
	bool IsNetGame() const;

	bool GetHostWhite() const { return NetState.bHostWhite; }

	/** Host: hamleyi dogrula ve uygula (bByWhite: hamleyi yapan oyuncunun rengi). Gecersizse false. */
	bool ServerHandleMove(const FString& Uci, bool bByWhite);
	void ServerHandleOffer(EChessOffer Offer, bool bByWhite);
	/** Yayin modunda oyuncunun hakeme iletebildigi istekler: geri alma, beraberlik, pes. */
	static bool IsRefereeRequest(EChessOffer Offer);
	/** "Beyaz ..." devami: istegin ekranda gorunen metni. */
	static const TCHAR* RefereeRequestText(EChessOffer Offer);
	void ServerHandleOfferResponse(bool bAccept, bool bByWhite);
	void ServerHandleResign(bool bByWhite);

	/** Host: ikinci oyuncu geldi / gitti (GameMode bildirir). */
	void SetOpponentPresent(bool bPresent);

	// ---------------- Yayin modu (PC host hakem / izleyici, iki gozluk istemci) ----------------

	/** Yayin modu acik mi (host bayragi istemcilere replike edilir). */
	bool IsBroadcast() const { return NetState.bBroadcast; }

	/** Bu cihaz yayin hostu: oynamaz, sadece izler ve kararlari verir. */
	bool IsSpectatorHost() const { return NetState.bBroadcast && HasAuthority(); }

	const FChessNetState& GetNetState() const { return NetState; }

	// --- Tanitim videosu (yalniz -ChessDemo) ---
	bool DemoPieceBounds(const FString& Square, FBox& Out) const;
	FVector DemoSquare(const FString& Square) const;
	/** Motorun ilk kosuda sectigi hamleyi, senaryonun istedigi anda tahtaya uygular. */
	void DemoBotMove(const FString& Uci);
	/** Hamle listesiyle konumu kurar (bot dusunmez). */
	void DemoSetup(const TArray<FString>& Uci);
	/** true: oyuncu hamlesinden sonra bot aranmaz, DemoBotMove beklenir. */
	bool bDemoHoldBot = false;
	void DemoLoadFen(const FString& Fen);
	/** Ag cekimi: bu cihazin oyuncusu hamleyi eliyle degil dogrudan gonderir (sunucu yine dogrular). */
	bool DemoNetMove(const FString& Uci);
	void DemoRequest(int32 Offer); // EChessOffer: 1 geri al, 2 yeni oyun, 3 beraberlik, 4 pes
	/** Acik terfi seceneginin konumu. */
	bool DemoPromoLocation(int32 Index, FVector& Out) const;

	/** Host: hangi koltuklar dolu (GameMode bildirir). Mask 3 ise iki oyuncu da hazir. */
	void SetSeatMask(uint8 Mask);

	/** Istemci: yerel pawn'in koltugu degisti; tahta tarafi yeniden uygulanir. */
	void NotifySeatChanged();

	/** Host: hamleleri sifirla (bSwapColors: koltuklarin renkleri degisir = rovans). */
	void HostNewGame(bool bSwapColors);

	/** Host: son hamleyi (tek yarim hamle) geri al. */
	void HostUndoPly();

	/** Host: bekleyen geri alma / beraberlik / pes istegini kabul et ya da reddet. */
	void HostResolveRequest(bool bAccept);

	// ---- Satranc saati (yayin modu) ----
	const FChessClock& GetClock() const { return Clock; }
	/** "dd:ss" (yukari yuvarlanmis saniye). */
	static FString FormatClock(int32 Ms);
	/** Host: baslat / duraklat. */
	void HostToggleClock();
	/** Host (oyun baslamadan): oyuncu basi sure / ek sure degistir. */
	void HostAdjustBaseSeconds(int32 DeltaSec);
	void HostAdjustIncrement(int32 DeltaSec);
	/** Host: tek oyuncunun kalan suresine ekle / cikar. */
	void HostAdjustPlayerTime(bool bWhite, int32 DeltaSec);

	/** Yayin HUD'i icin: son durum satiri ve rengi. */
	const FString& GetStatusLine() const { return DebugLastStatus; }
	FColor GetStatusColor() const { return LastStatusColor; }
	const AChessChalkboard* GetChalkboard() const { return Chalkboard; }

	/** Yayin HUD'i icin: sirada kim (sadece oyun surerken anlamli). */
	bool IsGameOver() const { return bGameOver; }
	const FString& GetGameOverText() const { return GameOverText; }
	int32 GetRemoteHeldSquare() const { return RemoteHeldSquare; }

	// ---- Arayuz verisi (yesil tahta, yayin katmani, havadaki saat) ----
	const FChessMatchInfo& GetMatchInfo() const { return MatchInfo; }
	/** Iki saat plakasi: [0] Beyaz, [1] Siyah. */
	void GetPlates(FChessPlate& White, FChessPlate& Black) const;
	/** Oyun bittiyse true. Winner: 0 berabere, 1 Beyaz, 2 Siyah. Reason: kisa neden. */
	bool GetResultInfo(int32& Winner, FString& Reason) const;
	/** "1,5 – 0,5" (Beyaz – Siyah). */
	FString GetScoreText() const;
	/** Host: oyuncu adi (en fazla 16 karakter, cihazda saklanir). */
	void HostSetPlayerName(bool bWhite, const FString& Name);
	void HostResetScore();

	/** Istemci: host hamleyi reddetti; tas eski yerine doner. */
	void OnMoveRejected();

	/** Yerel oyuncunun elinde (ya da ucusta) olan tas: kare ve dunya donusumu (avatar replikasyonu icin). */
	bool GetActivePiece(int32& OutSquare, FTransform& OutWorld) const;

	/** Rakibin elindeki tasi goster (her karede). Square < 0: birakti. */
	void SetRemoteHeldPiece(int32 Square, const FTransform& World);

	/** Kara tahtadaki ag oyunu dugmeleri (1 yeni oyun teklifi, 2 beraberlik, 3 teslim, 4 kabul, 5 ret). */
	UFUNCTION()
	void HandlePvpAction(int32 Action);

	/** Bir karenin kenar uzunlugu (cm). Taslar 5 cm kareye gore modellendi, otomatik olceklenir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float SquareSize = 100.f;

	/** Botun bir hamle icin dusunme suresi (ms). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	int32 BotThinkTimeMs = 1000;

	/** Botun arama derinligi tavani (seviyeye gore). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	int32 BotMaxDepth = 6;

	/** Tasin kareler arasi gecis suresi (sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float MoveAnimDuration = 0.35f;

	/** El konumuna en yakin, oyuncuya ait tasi tutar (grip basildi). Basarili ise true. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	bool BeginGrab(const FTransform& HandTransform, float GrabRadius = 30.f);

	/** Tutulan tasi elle birlikte tasir (her karede cagrilir). */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void UpdateGrab(const FTransform& HandTransform);

	/** Grip birakildi: tas gecerli bir kareye birakildiysa hamle yapilir (true), degilse yerine doner (false). */
	/** Birakma: tas elin hizi ve donusuyle firlatilir (fizik). Durunca gecerli kareye suzulur ya da yerine doner. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	bool EndGrab(const FVector& LinearVelocity, const FVector& AngularVelocityDeg);

	/** Test: verilen FEN pozisyonunu yukler (yeni oyun gibi, gorseller sifirlanir). */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void DebugLoadPosition(const FString& Fen);

	/** Test: (File, Rank) karesindeki beyaz tasi verilen hizla firlatir. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void DebugThrow(int32 File, int32 Rank, FVector Velocity);

	/** Firlatilan tasin kutlesi (kg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float PieceMassKg = 3.f;

	/** Tas durduktan sonra hedef kareye suzulme suresi (sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float GlideDuration = 0.9f;

	UFUNCTION(BlueprintPure, Category="Chess")
	bool IsHolding() const { return HeldComp.IsValid(); }

	/** Bir kareyi vurgula (1-8). 0 = hicbiri. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void HoverSquare(int32 File, int32 Rank);

	/** Oyuncu bir kareye tikladi (1-8). */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void ClickSquare(int32 File, int32 Rank);

	/** Mevcut renkle yeni oyun (sol X / N). */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void StartNewGame();

	/** Yeni oyun: oyuncu Beyaz ya da Siyah. Siyah secilirse bot ilk hamleyi yapar. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void StartNewGameAs(bool bPlayerIsWhite);

	/** Oyuncunun son hamlesini (ve botun cevabini) geri alir. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	void UndoMove();

	UFUNCTION(BlueprintPure, Category="Chess")
	bool IsPlayerWhite() const { return bPlayerWhite; }

	/** Kayitli oyun yuklenince oyuncunun tarafi bildirilir (Siyah ise oyuncu karsi kenara tasinir). */
	UPROPERTY(BlueprintAssignable, Category="Chess")
	FOnPlayerSideChanged OnPlayerSideChanged;

	/** Kara tahta ayarlari degisince (bot seviyesi). */
	UFUNCTION()
	void ApplySettings(const FChessSettings& NewSettings);

	/** Terfi secimi bekleniyor mu (piyon son siraya ulasti). */
	UFUNCTION(BlueprintPure, Category="Chess")
	bool IsAwaitingPromotion() const { return bAwaitingPromotion; }

	/** PC: tiklanan bilesen terfi taslarindan biriyse secer. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	bool TrySelectPromotion(const UPrimitiveComponent* Comp);

	/** Bilesen terfi secenegi mi? (lazer isaretci icin) */
	UFUNCTION(BlueprintPure, Category="Chess")
	bool IsPromotionChoice(const UPrimitiveComponent* Comp) const { return Comp && PromoChoices.Contains(Comp); }

	/** VR: el konumuna yakin terfi tasini secer. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	bool TrySelectPromotionNear(const FVector& WorldLocation, float Radius);

	/** Isinin vurdugu bilesenden (kare ya da tas) kare koordinati bulur. */
	UFUNCTION(BlueprintCallable, Category="Chess")
	bool ResolveSquare(const UPrimitiveComponent* Comp, int32& OutFile, int32& OutRank) const;

	UFUNCTION(BlueprintPure, Category="Chess")
	bool IsBotThinking() const { return bBotThinking; }

private:
	// --- Yardimcilar ---
	static int32 ToIndex(int32 File, int32 Rank) { return (Rank - 1) * 8 + (File - 1); }
	static int32 IndexFromName(const FString& Name);
	static FString NameFromIndex(int32 Index);
	FVector SquareLocation(int32 Index) const;
	UMaterialInterface* BaseSquareMaterial(int32 Index) const;

	void LayoutBoard();
	void UpdateCoordinateLabels();
	void SyncPieces(bool bAnimate);
	void RefreshSquareVisuals();
	void UpdateStatus();
	void CheckGameEnd(bool bTrackDraws = false, bool bResetClock = false);
	FString PositionKey() const;
	bool IsInsufficientMaterial() const;
	void AfterPlayerMove(int32 FromIdx, int32 ToIdx, const FString& Notation, const FString& Uci);
	void RefreshBoardCache();
	void SaveGameProgress() const;
	void ClearSavedGame() const;
	bool TryResumeSavedGame();
	bool BeginPromotionChoice(int32 FromIdx, int32 ToIdx, const FString& Notation);
	void FinishPromotion(EFlameChessPiece Choice);
	void CancelPromotion();
	void SendToTray(UStaticMeshComponent* Comp, EFlameChessSide Side, EFlameChessPiece Piece);
	FVector TrayLocation(EFlameChessSide Side, int32 Slot) const;
	int32 AllocTraySlot(EFlameChessSide Side, EFlameChessPiece Piece);
	void ClearCaptured();
	FString BuildNotation(int32 FromIdx, int32 ToIdx) const;
	void RecordMove(bool bWhite, const FString& BaseNotation);
	int32 SquareIndexFromWorld(const FVector& WorldLocation) const;
	bool TryPlayerMove(int32 FromIdx, int32 ToIdx);
	void SetupPieceComponent(UStaticMeshComponent* Comp, EFlameChessPiece Piece, EFlameChessSide Side);
	static void SetPieceIdleCollision(UStaticMeshComponent* Comp);
	static FRotator PieceBaseRotation(EFlameChessSide Side);

	// --- Firlatma / suzulme ---
	enum class EPieceMotion : uint8 { None, Flying, Gliding };
	void StartFlight(UStaticMeshComponent* Comp, int32 FromIdx, const FVector& LinearVelocity, const FVector& AngularVelocityDeg);
	void BeginGlide(int32 DestIdx);
	void FinishGlide();
	void TickMotion(float DeltaSeconds);
	void ResetMovingPieces();

	UFUNCTION()
	void OnPieceHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UFUNCTION()
	void HandleBotMove(FFlameMove Move);

	// --- Ag oyunu ---
	UFUNCTION()
	void OnRep_NetState();
	void ApplyNetState();
	/** Hamleyi uygular: motor (bEngineApplied=false ise), notasyon, beraberlik sayaclari, gecmis; bAnimate ile gorseller + ses. */
	bool ExecuteMove(const FString& Uci, bool bEngineApplied, bool bAnimate);
	/** Tahtayi bastan kurar ve hamleleri animasyonsuz uygular. */
	void RebuildFromLog(const TArray<FString>& Log);
	void SubmitLocalMove(const FString& Uci);
	void LocalOffer(EChessOffer Offer);
	void LocalRespond(bool bAccept);
	void LocalResign();
	bool CanLocalPlayerMove() const;
	bool IsOfferIncoming() const;
	FString OfferText(EChessOffer Offer) const;
	bool HasOwnMove(bool bWhite) const;
	void PopLastMoveOf(bool bWhite);
	FString NeutralGameOverText() const;
	void ShowStartupMessage();
	class AChessVRPawn* GetLocalChessPawn() const;
	class UChessNetSubsystem* GetNet() const;

	// --- Oyuncu tarafi, geri alma, ses ---
	EFlameChessSide PlayerSide() const { return bPlayerWhite ? EFlameChessSide::White : EFlameChessSide::Black; }

	struct FUndoState
	{
		FString Fen;
		int32 CapturedNum = 0;
		int32 Halfmove = 0;
		TMap<FString, int32> PositionCounts;
		int32 LastFrom = INDEX_NONE;
		int32 LastTo = INDEX_NONE;
		int32 WhiteRows = 0;
		int32 BlackRows = 0;
		int32 MoveLogCount = 0;
	};
	FUndoState CaptureUndoState() const;
	void RebuildTray();
	void SpawnTrayPiece(EFlameChessPiece Piece, EFlameChessSide Side);
	void PlaySfx(USoundBase* Sound, const FVector& Location, float Volume = 1.f, float Pitch = 1.f) const;
	void PlayMoveSounds(int32 ToIdx, bool bCapture);

	// --- Bilesenler ---
	UPROPERTY(VisibleAnywhere, Category="Chess")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category="Chess")
	TObjectPtr<UStaticMeshComponent> Frame;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> SquareComps;

	UPROPERTY(VisibleAnywhere, Category="Chess")
	TObjectPtr<UTextRenderComponent> StatusText;

	/** Tahta cercevesindeki koordinatlar: 0-7 A-H (Beyaz kenari), 8-15 A-H (karsi kenar), 16-23 ve 24-31 1-8 (sol / sag kenar). */
	UPROPERTY()
	TArray<TObjectPtr<UTextRenderComponent>> CoordLabels;

	// --- Varliklar (kurucuda yuklenir) ---
	UPROPERTY()
	TArray<TObjectPtr<UStaticMesh>> PieceMeshes; // EFlameChessPiece indeksli

	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatWhite;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBlack;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatLight;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatDark;
	// Yalniz yayin ekrani: beyaz taslar zeminden ayrilsin diye koyu kare renkleri.
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBroadcastLight;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBroadcastDark;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatFrame;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatHint;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatSelected;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatLastMove;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatCheck;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatHover;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatFelt;

	UPROPERTY() TObjectPtr<UPhysicalMaterial> PieceMaterial;

	UPROPERTY() TObjectPtr<USoundBase> SndGrab;
	UPROPERTY() TObjectPtr<USoundBase> SndPlace;
	UPROPERTY() TObjectPtr<USoundBase> SndHit;
	UPROPERTY() TObjectPtr<USoundBase> SndCapture;
	UPROPERTY() TObjectPtr<USoundBase> SndCheck;
	UPROPERTY() TObjectPtr<USoundBase> SndMate;
	UPROPERTY() TObjectPtr<USoundBase> SndPromote;

	// --- Durum ---
	UPROPERTY()
	TMap<int32, FChessPieceVis> Pieces; // kare indeksi -> gorsel tas

	UPROPERTY()
	TObjectPtr<UFlameBotWrapper> Bot;

	UPROPERTY()
	TObjectPtr<AChessChalkboard> Chalkboard;

	EFlameGameState LastGameState = EFlameGameState::Ongoing;

	TArray<FFlameSquareInfo> BoardCache;
	TArray<int32> LegalTargets;
	int32 SelectedSquare = INDEX_NONE;
	int32 HoveredSquare = INDEX_NONE;
	int32 LastFrom = INDEX_NONE;
	int32 LastTo = INDEX_NONE;
	int32 CheckSquare = INDEX_NONE;
	TWeakObjectPtr<UStaticMeshComponent> HeldComp;
	TWeakObjectPtr<UStaticMeshComponent> LastDroppedComp;
	int32 HeldFrom = INDEX_NONE;
	FTransform GrabRelative = FTransform::Identity; // tas, elin yerel uzayinda (konum + donus)

	EPieceMotion MotionState = EPieceMotion::None;
	TWeakObjectPtr<UStaticMeshComponent> MovingComp;
	int32 MovingFrom = INDEX_NONE;
	int32 ThrowTarget = INDEX_NONE;   // firlatilan tasin hedefi: ilk dustugu (ya da durdugu) oynanabilir kare
	bool bThrowLanded = false;
	float FlightTime = 0.f;
	float RestTimer = 0.f;
	int32 GlideDest = INDEX_NONE;
	bool bGlideToTarget = false;
	float GlideElapsed = 0.f;
	FVector GlideStartLoc = FVector::ZeroVector;
	FVector GlideEndLoc = FVector::ZeroVector;
	FQuat GlideStartRot = FQuat::Identity;
	FQuat GlideEndRot = FQuat::Identity;
	bool bBotThinking = false;
	bool bGameOver = false;
	FString GameOverText;

	struct FPieceAnim
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		float Elapsed = 0.f;
		float Duration = 0.35f;
		float Arc = 0.f;
		bool bScale = false;
		FVector StartScale = FVector::OneVector;
		FVector EndScale = FVector::OneVector;
	};
	TArray<FPieceAnim> Anims;

	struct FPendingDestroy
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		EFlameChessSide Side = EFlameChessSide::None;
		EFlameChessPiece Piece = EFlameChessPiece::Empty;
		float TimeLeft = 0.f;
	};
	TArray<FPendingDestroy> PendingDestroy; // yakalanan taslar: sure dolunca kenardaki alana gider

	// --- Yakalanan taslar (tahtanin yaninda iki sira) ---
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TrayMatWhite;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> TrayMatBlack;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> CapturedComps;
	// Tepsi: tahtadaki dizilise gore. Satir 0 = piyonlar (tahtaya yakin), satir 1 = R N B Q K B N R, satir 2 = tasma (terfi taslari).
	bool TrayOcc[2][24] = {};  // 0: Beyaz'in kaybettikleri, 1: Siyah'in kaybettikleri

	// --- Piyon terfisi ---
	bool bAwaitingPromotion = false;
	int32 PromoFrom = INDEX_NONE;
	int32 PromoTo = INDEX_NONE;
	FString PromoNotation;
	FString PendingUciBase;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> PromoChoices;
	TArray<EFlameChessPiece> PromoChoicePieces;

	// --- Oyuncu tarafi / ayarlar ---
	bool bPlayerWhite = true;
	bool bThrowEnabled = false;

	// --- Bot motoru secimi (aynı anda tek motor) ---
	int32 DesiredEngine = 0;       // ayarlardan: 0 Ignis, 1 FlameBot
	bool bEngineReady = false;     // BeginPlay'de motor kurulduktan sonra true
	bool bEnginePending = false;   // bot dusunurken gelen degisiklik, hamleden sonra uygulanir
	/** Ag / yayin oyununda her zaman FlameBot kurallari; bota karsi oyunda secilen motor. */
	EFlameBackend EffectiveEngine() const;
	/** Etkin motoru gerekirse degistirir. bKeepGame: oyun suruyor, konum yeni motora aktarilir (bot dusunuyorsa ertelenir). */
	void ApplyEngineChoice(bool bKeepGame);
	bool bSoundEnabled = true;
	float CurrentGlideDuration = 0.9f;
	double LastHitSoundTime = 0.0;
	FTimerHandle SfxTimer;

	// --- Geri alma ---
	TArray<FUndoState> UndoStack;
	FUndoState PendingUndo;
	struct FCapturedRec { EFlameChessPiece Piece = EFlameChessPiece::Empty; EFlameChessSide Side = EFlameChessSide::None; };
	TArray<FCapturedRec> CapturedLog;
	bool bUndoSync = false;
	TArray<FString> MoveLog; // UCI hamleleri (kaydet / devam et icin)
	int32 HitSoundsThisFlight = 0;

	// --- Gelistirme test kancasi (-ChessTest=<dosya>): komut dosyasini okur, durumu <dosya>.out'a yazar ---
	void TickTestHarness(float DeltaSeconds);
	FString TestCmdPath;
	float TestTimer = 0.f;
	FString DebugLastStatus;
	FColor LastStatusColor = FColor(245, 245, 230);

	// --- Satranc saati ---
	UPROPERTY(ReplicatedUsing=OnRep_Clock)
	FChessClock Clock;
	UFUNCTION()
	void OnRep_Clock();
	/** Host: gecen sureyi sirasi olandan dus; sure bittiyse sonucu yaz. */
	void TickClock();
	/** Host: saati bastan kur (durmus). */
	void ResetClock();
	/** Host: degisikligi istemcilere gonder ve ekrani tazele. */
	void PushClock();
	void LoadClockSettings();
	void SaveClockSettings() const;
	/** Kara tahta basliklari ve (istemcide) havadaki saat yazilari. */
	void UpdateClockDisplay();
	UPROPERTY() TObjectPtr<UTextRenderComponent> AirClockOpponent;
	UPROPERTY() TObjectPtr<UTextRenderComponent> AirClockSelf;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AirClockBack; // plakalarin arkasindaki cerceve
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AirPlateOpponent;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AirPlateSelf;
	UPROPERTY() TObjectPtr<UTextRenderComponent> AirNameOpponent;
	UPROPERTY() TObjectPtr<UTextRenderComponent> AirNameSelf;
	UPROPERTY() TObjectPtr<UTextRenderComponent> AirResult;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> AirResultBack;
	UPROPERTY() TObjectPtr<class UFont> UiFont;
	UPROPERTY() TObjectPtr<UMaterialInterface> UiTextMat;
	UPROPERTY() TObjectPtr<UMaterialInterface> UiDeep;
	UPROPERTY() TObjectPtr<UMaterialInterface> UiBrass;
	UPROPERTY() TObjectPtr<UMaterialInterface> UiFlag;
	UPROPERTY() TObjectPtr<UMaterialInterface> UiWood;

	UPROPERTY(ReplicatedUsing=OnRep_MatchInfo)
	FChessMatchInfo MatchInfo;
	UFUNCTION()
	void OnRep_MatchInfo();
	void PushMatchInfo();
	/** Biten oyunu skora isle (hakem yeni oyun baslatirken). */
	void CommitScore();
	/** 3 tekrar / 50 hamle / yetersiz materyal nedeni. */
	FString DrawReason;
	double ClockLeftMs[2] = { 600000.0, 600000.0 }; // host: [0] Beyaz, [1] Siyah
	double ClockStamp = 0.0;
	bool bShownClockRunning = false;
	bool bShownClockStarted = false;

	// --- Ag oyunu durumu ---
	UPROPERTY(ReplicatedUsing=OnRep_NetState)
	FChessNetState NetState;

	int32 AppliedEpoch = -1;        // istemci: uygulanan son durum
	bool bAwaitingServer = false;   // yerel hamle host onayini bekliyor
	int32 PendingFrom = INDEX_NONE; // onay bekleyen hamlenin kareleri
	int32 PendingTo = INDEX_NONE;
	bool bPendingNetApply = false;  // BeginPlay'den once gelen replikasyon
	bool bSideAnnounced = false;
	FString StartupMessage;
	FTimerHandle StartupMessageTimer;
	TWeakObjectPtr<UStaticMeshComponent> RemoteHeldComp;
	int32 RemoteHeldSquare = INDEX_NONE;

	// --- Beraberlik kurallari (motor izlemiyor) ---
	TMap<FString, int32> PositionCounts;
	int32 HalfmoveClock = 0;
};
