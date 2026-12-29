#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ChessChalkboard.h"
#include "ChessVRPawn.generated.h"

class UCameraComponent;
class UMotionControllerComponent;
class UStaticMeshComponent;
class AChessBoardActor;
class AChessChalkboard;
class UMaterialInstanceDynamic;

/** Ag oyununda oyuncunun basi, elleri ve tuttugu tas (dunya uzayi). ~20 Hz gonderilir. */
USTRUCT()
struct FChessAvatarPose
{
	GENERATED_BODY()

	UPROPERTY() bool bValid = false;
	UPROPERTY() FVector_NetQuantize10 HeadLoc;
	UPROPERTY() FRotator HeadRot = FRotator::ZeroRotator;
	UPROPERTY() bool bHands = false;
	UPROPERTY() FVector_NetQuantize10 LeftLoc;
	UPROPERTY() FRotator LeftRot = FRotator::ZeroRotator;
	UPROPERTY() FVector_NetQuantize10 RightLoc;
	UPROPERTY() FRotator RightRot = FRotator::ZeroRotator;
	/** Tutulan / ucan tasin kalktigi kare; -1 = yok. */
	UPROPERTY() int32 HeldSquare = -1;
	UPROPERTY() FVector_NetQuantize10 HeldLoc;
	UPROPERTY() FRotator HeldRot = FRotator::ZeroRotator;
};

/**
 * Quest 3 (Meta XR / OpenXR) icin oda olcekli VR pawn.
 *  - Grip (ic taraftaki tetik): elin yakinindaki tasi tutar, birakinca hamle yapilir.
 *  - Sol thumbstick: yuruyus, sag thumbstick: 45 derece donus. Fiziksel olarak da yurunebilir.
 *  - Sol X dugmesi: yeni oyun.
 * HMD yoksa (PC testi): ustten kamera, fare ile tikla-sec / tikla-oyna, N = yeni oyun.
 */
UCLASS()
class FLAMEBOT_API AChessVRPawn : public APawn
{
	GENERATED_BODY()

public:
	AChessVRPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Ag oyunu RPC'leri (pawn istemciye ait oldugundan istemci -> host cagrilari buradan gecer) ---
	UFUNCTION(Server, Reliable)
	void ServerSubmitMove(const FString& Uci);

	UFUNCTION(Server, Reliable)
	void ServerOffer(uint8 Offer);

	UFUNCTION(Server, Reliable)
	void ServerRespond(bool bAccept);

	UFUNCTION(Server, Reliable)
	void ServerResign();

	UFUNCTION(Client, Reliable)
	void ClientMoveRejected();

	UFUNCTION(Server, Unreliable)
	void ServerSetPose(const FChessAvatarPose& Pose);

	/** Yayin modu koltugu: 0 yok (izleyici / host), 1 Beyaz, 2 Siyah. Host atar, istemciye replike edilir. */
	uint8 GetSeat() const { return Seat; }
	void SetSeat(uint8 NewSeat) { Seat = NewSeat; }

	UFUNCTION()
	void OnRep_Seat();

	// --- Tanitim videosu (yalniz -ChessDemo): poz yonetmenden gelir, tutma / basma oyunun kendi kodudur ---
	void DemoSetPose(const FTransform& Head, const FTransform& Left, const FTransform& Right, const FTransform& LeftAimPose, const FTransform& RightAimPose, float Fov, bool bShowHands);
	void DemoGrip(bool bLeft, bool bPressed);
	void DemoTrigger(bool bLeft);

	/** Firlatma hizi carpani ve ust siniri (cm/sn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float ThrowVelocityScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float MaxThrowSpeed = 1200.f;

	/** Elin tas tutabilecegi mesafe (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float GrabRadius = 30.f;

	/** Lazer isaretcinin menzili (cm): kara tahta butonlari ve terfi secenekleri trigger ile uzaktan secilir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float PointerRange = 900.f;

	/** Yuruyus hizi (cm/sn). Yavas tutmak mide bulantisini azaltir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	float WalkSpeed = 140.f;

	/** Hizlanma / yavaslama (cm/sn^2): ani hiz degisimi (sarsinti) bulantinin ana nedenidir. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	float Acceleration = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	float Deceleration = 800.f;

	/** Yururken / donerken gorus alanini daraltan tunel efekti (vinyet). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	bool bVignetteEnabled = true;

	/** Vinyet siddeti: 0 = yok, 1 = tam. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort", meta=(ClampMin="0.0", ClampMax="1.0"))
	float VignetteIntensity = 0.85f;

	/** true: kademeli (snap) donus, false: yumusak donus (daha cok bulanti yapabilir). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	bool bSnapTurn = true;

	/** Yumusak donus hizi (derece/sn), bSnapTurn kapaliyken. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	float SmoothTurnSpeed = 60.f;

	/** Kontrolcu titresimi (tutma, birakma, dokunma). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	bool bHapticsEnabled = true;

	/** Kara tahtadaki Ayarlar sayfasindan gelen degerleri uygular (hiz, vinyet, donus tipi, titresim). */
	UFUNCTION()
	void ApplySettings(const FChessSettings& NewSettings);

	/** Isinlanma ile hareket: sol thumbstick ileri itilince isaretlenen yere gider. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Comfort")
	bool bTeleportMove = false;

	/** Yeni oyunda renk secilince oyuncuyu ilgili tarafa (Beyaz: -X, Siyah: +X) gotur. */
	UFUNCTION()
	void ApplyPlayerSide(bool bPlayerIsWhite);

	/** Vinyeti elle ayarla (0-1). Ayarlar menusu ve test icin. */
	UFUNCTION(BlueprintCallable, Category="Comfort")
	void SetVignetteStrength(float Strength);

	/** Donus acisi (derece). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float SnapTurnDegrees = 45.f;

	/** Odanin yari genisligi (cm); pawn bu sinirlarin disina cikamaz. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float RoomHalfExtent = 650.f;

	/** HMD yokken kamera yuksekligi (cm) ve egimi. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float DesktopCameraHeight = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float DesktopCameraPitch = -55.f;

	/** Yayin hostu (PC hakem ekrani) kamera yuksekligi (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Chess")
	float BroadcastCameraHeight = 1000.f;

public:
	/** Yayin kamerasinin yatay kaymasi (cm); katman tahtayi ortmesin diye HUD ayarlar. */
	FVector2D BroadcastCameraOffset = FVector2D::ZeroVector;
	void SetBroadcastFraming(const FVector& CameraLocal);
	bool IsPanelView() const { return bDesktopPanelView; }
	void ToggleRefereeMenu();


protected:
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<USceneComponent> VROrigin;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UMotionControllerComponent> LeftController;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UMotionControllerComponent> RightController;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UStaticMeshComponent> VignetteMesh;

	/** Nisan (aim) pozlari ve lazer cizgileri. */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UMotionControllerComponent> LeftAim;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UMotionControllerComponent> RightAim;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LeftLaser;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> TeleportMarker;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RightLaser;

	/** Gercek kontrolcu modelleri: Meta Quest Touch Plus (OculusXR eklentisinin mesh'leri). */
	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UStaticMeshComponent> LeftDeviceModel;

	UPROPERTY(VisibleAnywhere, Category="Components")
	TObjectPtr<UStaticMeshComponent> RightDeviceModel;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LeftBall;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RightBall;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> VignetteMID;

	/** Rakibin avatari (sadece baskasinin pawn'inda gorunur). */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HeadProxy;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> VisorProxy;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> LeftHandProxy;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RightHandProxy;

	UPROPERTY(Replicated)
	FChessAvatarPose RepPose;

	UPROPERTY(ReplicatedUsing=OnRep_Seat)
	uint8 Seat = 0;

private:
	/** Ag oyununda bu pawn'in oyuncu rengi (true: Beyaz). Yayin modunda koltuktan; yoksa false. */
	bool ResolveNetSide(bool& bOutWhite);
	void HostRematchPressed();
	void HostAcceptPressed();
	void HostDeclinePressed();
	void ToggleBroadcastHud();
	// Yayin hostu satranc saati tuslari.
	void HostClockToggle();
	void HostBaseUp();
	void HostBaseDown();
	void HostIncUp();
	void HostIncDown();
	void HostWhiteMinus();
	void HostWhitePlus();
	void HostBlackMinus();
	void HostBlackPlus();
	AChessBoardActor* HostBoard();
	bool IsBroadcastHostLocal();
	void LocalInit();
	void SetOwnHandModelsVisible(bool bVisible);
	void SendPose(float DeltaSeconds);
	void UpdateRemoteAvatar(float DeltaSeconds);

	bool bLocalInitDone = false;
	float PoseSendTimer = 0.f;
	bool bSmoothInit = false;
	FTransform SmoothHead;
	FTransform SmoothLeft;
	FTransform SmoothRight;
	FTransform SmoothHeld;
	int32 LastRemoteHeld = -1;

	AChessBoardActor* GetBoard();
	AChessChalkboard* GetChalkboard();

	void GripPressed(UMotionControllerComponent* Hand);
	void GripReleased(UMotionControllerComponent* Hand);
	void LeftGripPressed() { GripPressed(LeftController); }
	void LeftGripReleased() { GripReleased(LeftController); }
	void RightGripPressed() { GripPressed(RightController); }
	void RightGripReleased() { GripReleased(RightController); }

	void LeftTriggerPressed() { TriggerPressed(LeftAim, LeftController); }
	void RightTriggerPressed() { TriggerPressed(RightAim, RightController); }
	void TriggerPressed(UMotionControllerComponent* Aim, UMotionControllerComponent* Hand);
	bool TracePointer(const UMotionControllerComponent* Aim, FHitResult& OutHit) const;
	/** Lazeri gunceller; vurulan etkilesimli bilesen (kara tahta / terfi secenegi) doner. */
	const UPrimitiveComponent* UpdateLaser(const UMotionControllerComponent* Aim, UStaticMeshComponent* Laser);

	void MoveRight(float Value) { MoveInput.X = Value; }
	void MoveForward(float Value) { MoveInput.Y = Value; }
	void TurnInput(float Value) { TurnAxis = Value; }
	void UpdateTurn(float DeltaSeconds);
	void UpdateLocomotion(float DeltaSeconds);
	void UpdateTeleport(float DeltaSeconds);
	void Pulse(UMotionControllerComponent* Hand, float Amplitude, float Duration);
	void NewGamePressed();
	void UndoPressed();
	void ClickMouse();
	void ToggleDesktopView();
	void ApplyDesktopView();

	bool GetMouseSquare(int32& OutFile, int32& OutRank) const;

	struct FHandSample
	{
		float Time = 0.f;
		FVector Location = FVector::ZeroVector;
		FQuat Rotation = FQuat::Identity;
	};
	TArray<FHandSample> LeftSamples;
	TArray<FHandSample> RightSamples;
	void RecordHandSample(UMotionControllerComponent* Hand, TArray<FHandSample>& Samples);
	void GetHandVelocity(UMotionControllerComponent* Hand, FVector& OutLinear, FVector& OutAngularDeg) const;

	FVector2D MoveInput = FVector2D::ZeroVector;
	float TurnAxis = 0.f;
	FVector CurrentVelocity = FVector::ZeroVector;
	float VignetteBlink = 0.f;   // donus aninda kisa vinyet
	float VignetteCurrent = 0.f;
	FTimerHandle HapticTimerLeft;
	FTimerHandle HapticTimerRight;
	bool bSnapTurnReady = true;
	bool bAimingTeleport = false;
	bool bTeleportValid = false;
	FVector TeleportTarget = FVector::ZeroVector;
	bool bUseHMD = false;
	bool bDesktopPanelView = false; // PC: true = kara tahtayi karsidan goster
	TWeakObjectPtr<UMotionControllerComponent> HoldingHand;
	TWeakObjectPtr<AChessBoardActor> CachedBoard;
	TWeakObjectPtr<AChessChalkboard> CachedChalkboard;
};
