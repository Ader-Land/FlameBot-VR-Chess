#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/TextRenderComponent.h"
#include "ChessUiStyle.h"
#include "ChessChalkboard.generated.h"

class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UTextRenderComponent;
class UPrimitiveComponent;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnChalkboardButton);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnNewGameChosen, bool, bPlayerIsWhite);
/** Ag oyunu dugmeleri: 1 yeni oyun teklifi, 2 beraberlik, 3 teslim, 4 teklifi kabul, 5 reddet. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChalkboardPvpAction, int32, Action);

/** Oyuncunun degistirebildigi konfor / oyun ayarlari (kara tahta Ayarlar sayfasi). Cihazda saklanir. */
USTRUCT(BlueprintType)
struct FChessSettings
{
	GENERATED_BODY()

	/** Yuruyus hizi (cm/sn). */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	int32 WalkSpeed = 140;

	/** Vinyet (tunel) siddeti, yuzde. 0 = kapali. */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	int32 VignettePct = 80;

	/** true: kademeli donus, false: yumusak donus. */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	bool bSnapTurn = true;

	UPROPERTY(BlueprintReadWrite, Category="Settings")
	bool bHaptics = true;

	/** true: sol thumbstick ileri itilince isaretlenen yere isinlanir; false: kayarak yurur. */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	bool bTeleport = false;

	/** true: birakilan tas firlatilir (fizik). false: birakinca oynanabilir kareye ya da eski yerine suzulur. */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	bool bThrow = false;

	UPROPERTY(BlueprintReadWrite, Category="Settings")
	bool bSound = true;

	/** 0 = Kolay, 1 = Orta, 2 = Zor (botun dusunme suresi ve derinligi). */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	int32 BotLevel = 1;

	/** Bot motoru: 0 = Ignis (varsayilan), 1 = FlameBot. Yalnizca bota karsi oyunlarda gecerli. */
	UPROPERTY(BlueprintReadWrite, Category="Settings")
	int32 BotEngine = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChessSettingsChanged, const FChessSettings&, Settings);

/** Kara tahtadaki bir buton (kup + etiket). */
USTRUCT()
struct FChalkButton
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cube = nullptr;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Label = nullptr;
	UPROPERTY() int32 Id = 0;
	UPROPERTY() int32 Page = 0;
	UPROPERTY() float Y = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() float W = 0.f;
	UPROPERTY() float H = 0.f;
	UPROPERTY() bool bLatched = false;   // el butondan uzaklasana kadar tekrar basmaz
	UPROPERTY() double Cooldown = 0.0;
	UPROPERTY() bool bHidden = false;    // sayfasi acik olsa da gizli (ag oyunu dugmeleri vb.)
};

/**
 * Kara tahta panosu (yesil kulup tahtasi). On yuz = yerel +X.
 * Ana sayfa: ustte iki saat plakasi (Beyaz | Siyah), ortada solda oyun durumu, sagda hamle listesi, altta dugme seridi.
 * Yeni Oyun sayfasi: Beyaz ya da Siyah olarak baslama secimi.
 * Ayarlar sayfasi: "Oyun" ve "Hareket" sekmeleri, ([-] deger [+]) satirlari ve Geri butonu.
 * Butonlara el yaklastirilarak (VR), lazer + trigger ile ya da fare ile (PC) basilir.
 * Yerel +Y = izleyicinin soluna dogrudur.
 */
UCLASS()
class FLAMEBOT_API AChessChalkboard : public AActor
{
	GENERATED_BODY()

public:
	AChessChalkboard();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Ag oyunu dugmeleri (rovans, beraberlik, teslim, teklif kabul/ret). */
	UPROPERTY(BlueprintAssignable, Category="Chalkboard")
	FOnChalkboardPvpAction OnPvpAction;

	/** Test: verilen kimlikteki dugmeye bas (sayfasi acik ve gorunur olmali). */
	bool DebugPressId(int32 Id);
	int32 DebugGetPage() const { return CurrentPage; }
	/** Tanitim videosu: acik sayfadaki dugmenin dunya konumu. */
	bool DemoButtonLocation(int32 Id, FVector& Out) const;

	/**
	 * Ag oyunu dugmelerini goster/gizle; gelen teklif varsa Kabul/Reddet gorunur.
	 * BroadcastMode: 0 normal, 1 yayin modunda oyuncu (sadece Beraberlik / Teslim), 2 yayin hostu (ag dugmeleri yok).
	 */
	void SetNetUi(bool bNetGame, bool bIncomingOffer, int32 BroadcastMode = 0);

	/** Yayin ekrani (HUD) icin: hamle gecmisi (Beyaz ve Siyah sutunlari, satir satir). */
	/** Yaziyi verilen boyda yazar; MaxWidth'e sigmiyorsa kucultur. */
	static void FitText(UTextRenderComponent* T, const FString& Text, float Size, float MaxWidth);
	/** Ustteki iki saat plakasi ([0] Beyaz, [1] Siyah). */
	void SetPlates(const FChessPlate& White, const FChessPlate& Black);
	const TArray<FString>& GetWhiteMoves() const { return WhiteMoves; }
	const TArray<FString>& GetBlackMoves() const { return BlackMoves; }

	/** Pano genisligi / yuksekligi (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chalkboard")
	float Width = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chalkboard")
	float Height = 320.f;

	/** Panonun zeminden yuksekligi (alt kenar, cm). Ayaklar bu kadar uzar. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chalkboard")
	float BottomHeight = 50.f;

	/** Buton basma mesafesi (cm): el butonun on yuzune bu kadar yaklasinca basilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chalkboard")
	float PokeDistance = 6.f;

	/** Yeni Oyun sayfasindan renk secilince yayinlanir (true = oyuncu Beyaz). */
	UPROPERTY(BlueprintAssignable, Category="Chalkboard")
	FOnNewGameChosen OnNewGameChosen;

	/** Geri Al butonuna basilinca yayinlanir. */
	UPROPERTY(BlueprintAssignable, Category="Chalkboard")
	FOnChalkboardButton OnUndoPressed;

	/** Ayarlardan biri degisince (ve ilk yuklemede degil) yayinlanir. */
	UPROPERTY(BlueprintAssignable, Category="Chalkboard")
	FOnChessSettingsChanged OnSettingsChanged;

	/** Kayitli ayarlar (ilk cagrida cihazdan yuklenir). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	const FChessSettings& GetSettings();

	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void SetStatus(const FString& Text, FColor Color);

	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void AddMove(bool bWhite, const FString& Notation);

	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void ClearHistory();

	/** Hamle gecmisi satir sayilari (geri alma icin). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void GetHistoryCounts(int32& OutWhite, int32& OutBlack) const;

	/** Hamle gecmisini verilen sayilara keser (geri alma). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void TruncateHistory(int32 WhiteCount, int32 BlackCount);

	/** Oyun bitince Yeni Oyun butonunu vurgular ("Tekrar Oyna"). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void SetNewGameHighlight(bool bHighlight);

	/** El konumu butona yeterince yaklastiysa basar. Basildiysa true. */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	bool TryPoke(const FVector& HandLocation);

	/** El yaklastiginda butonu vurgular (hover). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void UpdateHover(const FVector& HandA, const FVector& HandB);

	/** Fare tiklamasi: bilesen bir butonsa basar. Basildiysa true. */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	bool PressComponent(const UPrimitiveComponent* Comp);

	/** Lazer isaretci: bilesen bir butonsa vurgular (null = vurgu yok). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void SetPointerHover(const UPrimitiveComponent* Comp);

	/** Bilesen gecerli sayfadaki bir buton mu? */
	UFUNCTION(BlueprintPure, Category="Chalkboard")
	bool IsButtonComponent(const UPrimitiveComponent* Comp) const;

	/** Ayarlar sayfasini ac / kapat (kapatinca ana sayfaya doner). */
	UFUNCTION(BlueprintCallable, Category="Chalkboard")
	void SetSettingsOpen(bool bOpen);

private:
	enum { PageMain = 0, PageSettings = 1, PageNewGame = 2, PageMode = 3, PageJoin = 4, PageIp = 5 };
	enum
	{
		BtnNewGame = 0, BtnSettings = 1, BtnUndo = 2,
		BtnPlayWhite = 10, BtnPlayBlack = 11, BtnCancelNew = 12,
		BtnModeBot = 20, BtnModeHost = 21, BtnModeJoin = 22, BtnRematch = 23, BtnDraw = 24, BtnResign = 25, BtnLeave = 26, BtnModeBack = 27,
		BtnAccept = 30, BtnDecline = 31,
		BtnJoinSlot0 = 40, BtnJoinSlot1 = 41, BtnJoinSlot2 = 42, BtnJoinRefresh = 43, BtnJoinIp = 44, BtnJoinBack = 45,
		BtnKeyFirst = 50, BtnKeyLast = 61, BtnIpConnect = 62, BtnIpBack = 63,
		BtnRowBase = 100, BtnBack = 200, BtnTabGame = 210, BtnTabMove = 211
	};
	void RefreshNetTexts();
	/** Buton / satir tablolarini bilesen adlarindan yeniden kurar (haritadaki eski kayitli diziye bagli kalmaz). */
	void RebuildComponentTables();
	int32 PageForId(int32 Id) const;
	bool IsInitiallyHidden(int32 Id) const;
	class UChessNetSubsystem* GetNet() const;
	void SetButtonHidden(int32 Id, bool bHide, bool& bChanged);
	void SetButtonLabel(int32 Id, const FString& Text);
	static constexpr int32 NumRows = 9;
	static constexpr int32 HistoryRows = 7;

	void Layout();
	void ApplyPage();
	void GotoPage(int32 NewPage);
	void RebuildHistory();
	void RefreshSettingsTexts();
	void RefreshButtonMaterials();
	void StyleText(UTextRenderComponent* T);
	void RefreshRowVisibility();
	void RefreshPlates();
	UStaticMeshComponent* MakeCube(const TCHAR* Name, UMaterialInterface* Mat, bool bCollision = false);
	UTextRenderComponent* MakeText(const TCHAR* Name, EHorizTextAligment HAlign, EVerticalTextAligment VAlign, FColor Color);
	void AddButton(int32 Id, int32 Page, const TCHAR* LabelText);
	void PressButton(int32 ButtonIdx, bool bUseLatch);
	void RunAction(int32 Id);
	void ChangeSetting(int32 Row, int32 Dir);
	int32 ButtonAt(const FVector& WorldLocation, float MaxDistance) const;
	void LoadSettings();
	void SaveSettings() const;

	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Slab;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LegLeft;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LegRight;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LineVertMain;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LineHeader;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LineFooter;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LineSettingsTitle;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PlateWhiteBg;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PlateBlackBg;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PlateWhiteFlag;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> PlateBlackFlag;

	UPROPERTY() TObjectPtr<UTextRenderComponent> StatusDetail;
	UPROPERTY() TObjectPtr<UTextRenderComponent> MoveNumText;
	UPROPERTY() TObjectPtr<UTextRenderComponent> WhiteValue;
	UPROPERTY() TObjectPtr<UTextRenderComponent> BlackValue;
	UPROPERTY() TObjectPtr<UTextRenderComponent> WhiteSide;
	UPROPERTY() TObjectPtr<UTextRenderComponent> BlackSide;
	UPROPERTY() TObjectPtr<UTextRenderComponent> StatusText;
	UPROPERTY() TObjectPtr<UTextRenderComponent> WhiteHeader;
	UPROPERTY() TObjectPtr<UTextRenderComponent> BlackHeader;
	UPROPERTY() TObjectPtr<UTextRenderComponent> WhiteMovesText;
	UPROPERTY() TObjectPtr<UTextRenderComponent> BlackMovesText;
	UPROPERTY() TObjectPtr<UTextRenderComponent> SettingsTitle;
	UPROPERTY() TObjectPtr<UTextRenderComponent> ChoiceTitle;
	UPROPERTY() TObjectPtr<UTextRenderComponent> PageTitle;
	UPROPERTY() TObjectPtr<UTextRenderComponent> PageInfo;
	UPROPERTY() TObjectPtr<UTextRenderComponent> PageHint;

	UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> RowLabels;
	UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> RowValues;

	UPROPERTY() TArray<FChalkButton> Buttons;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> GearIcon;

	UPROPERTY() TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY() TObjectPtr<UStaticMesh> GearMesh;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBoard;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatDeep;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatRaised;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatChalk;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatDim;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBrass;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatBrassLit;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatFlag;
	UPROPERTY() TObjectPtr<UMaterialInterface> MatFrame;
	UPROPERTY() TObjectPtr<class UFont> UiFont;
	UPROPERTY() TObjectPtr<UMaterialInterface> TextMat;
	UPROPERTY() TObjectPtr<USoundBase> ClickSound;

	UPROPERTY() FChessSettings Settings;

	TArray<FString> WhiteMoves;
	TArray<FString> BlackMoves;
	int32 CurrentPage = PageMain;
	int32 HoveredButton = INDEX_NONE;
	int32 PointerButton = INDEX_NONE;
	bool bNewGameHighlight = false;
	bool bSettingsLoaded = false;
	int32 SettingsTab = 0;   // 0 Oyun, 1 Hareket
	FChessPlate Plates[2];
	int32 PressedButton = INDEX_NONE;
	float PressTime = 0.f;
	bool bNetUi = false;
	int32 BroadcastUiMode = 0;
	int32 ChoiceMode = 0;   // renk sayfasi: 0 bota karsi, 1 oyun kur
	FString IpEntry;
	FDelegateHandle NetChangedHandle;
};
