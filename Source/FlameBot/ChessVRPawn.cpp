#include "ChessVRPawn.h"

#include "ChessBoardActor.h"
#include "ChessBroadcastHUD.h"
#include "ChessChalkboard.h"
#include "ChessDemoDirector.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IHeadMountedDisplay.h"
#include "IXRTrackingSystem.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "MotionControllerComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AChessVRPawn::AChessVRPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	// Pawn'i GameMode (DefaultPawnClass) her oyuncu icin olusturur ve sahiplendirir.
	// Otomatik sahiplenme ag oyununda host'un istemcinin pawn'ini almasina yol acardi.
	AutoPossessPlayer = EAutoReceiveInput::Disabled;
	bReplicates = true;
	SetReplicateMovement(false); // konum oyuncunun kendi cihazinda; rakibe poz (RepPose) gider
	bAlwaysRelevant = true;

	VROrigin = CreateDefaultSubobject<USceneComponent>(TEXT("VROrigin"));
	SetRootComponent(VROrigin);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(VROrigin);

	ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> HandMat(TEXT("/Game/Chess/Materials/MI_Selected.MI_Selected"));

	auto MakeHand = [&](const TCHAR* Name, const TCHAR* BallName, const TCHAR* ModelName, const TCHAR* ModelPath, FName Source, TObjectPtr<UMotionControllerComponent>& OutController, TObjectPtr<UStaticMeshComponent>& OutModel, TObjectPtr<UStaticMeshComponent>& OutBall)
	{
		OutController = CreateDefaultSubobject<UMotionControllerComponent>(Name);
		OutController->SetupAttachment(VROrigin);
		OutController->MotionSource = Source;

		// Gercek kontrolcu modeli: Meta eklentisinin Touch Plus mesh'i, ek donusturme olmadan kontrolcu bilesenine baglanir
		// (Meta'nin kendi asset yoneticisi de aynisini yapar). Bulunamazsa yedek olarak kucuk kure gorunur.
		ConstructorHelpers::FObjectFinder<UStaticMesh> ModelMesh(ModelPath);
		OutModel = CreateDefaultSubobject<UStaticMeshComponent>(ModelName);
		OutModel->SetupAttachment(OutController);
		OutModel->SetRelativeLocation(FVector(5.f, 0.f, 0.f));      // editorde ayarlanan hiza (iki el icin ayni)
		OutModel->SetRelativeRotation(FRotator(-48.f, 0.f, 0.f));   // Pitch -48
		OutModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutModel->SetCastShadow(false);
		if (ModelMesh.Succeeded()) OutModel->SetStaticMesh(ModelMesh.Object);

		UStaticMeshComponent* Ball = CreateDefaultSubobject<UStaticMeshComponent>(BallName);
		OutBall = Ball;
		Ball->SetupAttachment(OutController);
		Ball->SetStaticMesh(Sphere.Object);
		if (HandMat.Succeeded()) Ball->SetMaterial(0, HandMat.Object);
		Ball->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ball->SetCastShadow(false);
		Ball->SetRelativeScale3D(FVector(0.04f)); // yedek: ~4 cm
		Ball->SetVisibility(!ModelMesh.Succeeded());
	};

	// Konfor vinyeti: kameraya bagli, ortasi acik siyah halka (yururken / donerken gorus alanini daraltir).
	ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> VignetteMat(TEXT("/Game/Chess/Materials/M_Vignette.M_Vignette"));
	VignetteMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Vignette"));
	VignetteMesh->SetupAttachment(Camera);
	VignetteMesh->SetStaticMesh(Plane.Object);
	if (VignetteMat.Succeeded()) VignetteMesh->SetMaterial(0, VignetteMat.Object);
	VignetteMesh->SetRelativeLocation(FVector(20.f, 0.f, 0.f));
	VignetteMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f)); // duzlem kameraya baksin
	VignetteMesh->SetRelativeScale3D(FVector(1.2f));              // 120 cm, 20 cm onde
	VignetteMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VignetteMesh->SetCastShadow(false);
	VignetteMesh->SetTranslucentSortPriority(1000);
	VignetteMesh->SetVisibility(false);

	// Lazer isaretci: OpenXR aim pozu (grip pozundan ayri), ince silindir cizgi.
	ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	auto MakeAim = [&](const TCHAR* Name, const TCHAR* LaserName, FName Source, TObjectPtr<UMotionControllerComponent>& OutAim, TObjectPtr<UStaticMeshComponent>& OutLaser)
	{
		OutAim = CreateDefaultSubobject<UMotionControllerComponent>(Name);
		OutAim->SetupAttachment(VROrigin);
		OutAim->MotionSource = Source;

		OutLaser = CreateDefaultSubobject<UStaticMeshComponent>(LaserName);
		OutLaser->SetupAttachment(OutAim);
		if (Cylinder.Succeeded()) OutLaser->SetStaticMesh(Cylinder.Object);
		if (HandMat.Succeeded()) OutLaser->SetMaterial(0, HandMat.Object);
		OutLaser->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutLaser->SetCastShadow(false);
		OutLaser->SetRelativeRotation(FRotator(90.f, 0.f, 0.f)); // silindir ekseni (Z) ileri (X) baksin
		OutLaser->SetVisibility(false);
	};
	TeleportMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TeleportMarker"));
	TeleportMarker->SetupAttachment(VROrigin);
	if (Cylinder.Succeeded()) TeleportMarker->SetStaticMesh(Cylinder.Object);
	if (HandMat.Succeeded()) TeleportMarker->SetMaterial(0, HandMat.Object);
	TeleportMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TeleportMarker->SetCastShadow(false);
	TeleportMarker->SetRelativeScale3D(FVector(0.6f, 0.6f, 0.01f)); // 60 cm disk
	TeleportMarker->SetVisibility(false);

	MakeAim(TEXT("LeftAim"), TEXT("LeftLaser"), FName(TEXT("LeftAim")), LeftAim, LeftLaser);
	MakeAim(TEXT("RightAim"), TEXT("RightLaser"), FName(TEXT("RightAim")), RightAim, RightLaser);

	// Rakip avatari: kure bas + koyu vizor + Touch Plus elleri. Sadece baskasinin pawn'inda gorunur.
	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMeshFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> HeadMat(TEXT("/Game/Chess/Materials/MI_PieceWhite.MI_PieceWhite"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> VisorMat(TEXT("/Game/Chess/Materials/MI_PieceBlack.MI_PieceBlack"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> LeftTouch(TEXT("/OculusXR/Meshes/LeftMetaQuestTouchPlus.LeftMetaQuestTouchPlus"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> RightTouch(TEXT("/OculusXR/Meshes/RightMetaQuestTouchPlus.RightMetaQuestTouchPlus"));
	auto MakeProxy = [&](const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Mat, USceneComponent* Parent)
	{
		UStaticMeshComponent* P = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		P->SetupAttachment(Parent);
		P->SetStaticMesh(Mesh);
		if (Mat) P->SetMaterial(0, Mat);
		P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		P->SetCastShadow(false);
		P->SetVisibility(false);
		return P;
	};
	HeadProxy = MakeProxy(TEXT("HeadProxy"), Sphere.Object, HeadMat.Succeeded() ? HeadMat.Object : nullptr, VROrigin);
	HeadProxy->SetRelativeScale3D(FVector(0.22f));
	VisorProxy = MakeProxy(TEXT("VisorProxy"), CubeMeshFinder.Object, VisorMat.Succeeded() ? VisorMat.Object : nullptr, HeadProxy);
	VisorProxy->SetRelativeLocation(FVector(38.f, 0.f, 8.f));      // basin (kure 100 birim) onunde
	VisorProxy->SetRelativeScale3D(FVector(0.3f, 0.85f, 0.32f));
	LeftHandProxy = MakeProxy(TEXT("LeftHandProxy"), LeftTouch.Succeeded() ? LeftTouch.Object : Sphere.Object, nullptr, VROrigin);
	RightHandProxy = MakeProxy(TEXT("RightHandProxy"), RightTouch.Succeeded() ? RightTouch.Object : Sphere.Object, nullptr, VROrigin);

	MakeHand(TEXT("LeftController"), TEXT("LeftHand"), TEXT("LeftModel"), TEXT("/OculusXR/Meshes/LeftMetaQuestTouchPlus.LeftMetaQuestTouchPlus"), FName(TEXT("Left")), LeftController, LeftDeviceModel, LeftBall);
	MakeHand(TEXT("RightController"), TEXT("RightHand"), TEXT("RightModel"), TEXT("/OculusXR/Meshes/RightMetaQuestTouchPlus.RightMetaQuestTouchPlus"), FName(TEXT("Right")), RightController, RightDeviceModel, RightBall);
}

void AChessVRPawn::BeginPlay()
{
	Super::BeginPlay();
	VignetteMID = VignetteMesh->CreateAndSetMaterialInstanceDynamic(0);
	// Yerel oyuncuya ozel kurulum, pawn sahiplenildikten sonra (LocalInit) yapilir.
}

void AChessVRPawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AChessVRPawn, RepPose, COND_SkipOwner);
	DOREPLIFETIME(AChessVRPawn, Seat);
}

void AChessVRPawn::OnRep_Seat()
{
	// Koltuk (renk) degisti: tahta tarafi yeniden uygulanir (rovans ya da ilk atama).
	if (AChessBoardActor* Board = GetBoard()) Board->NotifySeatChanged();
}

bool AChessVRPawn::ResolveNetSide(bool& bOutWhite)
{
	AChessBoardActor* Board = GetBoard();
	if (!Board) return false;
	if (Board->IsBroadcast())
	{
		if (Seat == 0) return false; // koltuk atanmamis (izleyici): hamle / istek yok
		bOutWhite = (Seat == 1);
		return true;
	}
	bOutWhite = !Board->GetHostWhite();
	return true;
}

bool AChessVRPawn::IsBroadcastHostLocal()
{
	AChessBoardActor* Board = GetBoard();
	return Board && Board->IsSpectatorHost() && IsLocallyControlled();
}

void AChessVRPawn::SetOwnHandModelsVisible(bool bVisible)
{
	auto Apply = [bVisible](UStaticMeshComponent* Model, UStaticMeshComponent* Ball)
	{
		const bool bHasModel = Model && Model->GetStaticMesh() != nullptr;
		if (Model) Model->SetVisibility(bVisible && bHasModel);
		if (Ball) Ball->SetVisibility(bVisible && !bHasModel);
	};
	Apply(LeftDeviceModel, LeftBall);
	Apply(RightDeviceModel, RightBall);
}

void AChessVRPawn::LocalInit()
{
	bLocalInitDone = true;
	HeadProxy->SetVisibility(false, true);
	LeftHandProxy->SetVisibility(false);
	RightHandProxy->SetVisibility(false);

	if (AChessChalkboard* Chalkboard = GetChalkboard())
	{
		ApplySettings(Chalkboard->GetSettings());
		Chalkboard->OnSettingsChanged.AddDynamic(this, &AChessVRPawn::ApplySettings);
		Chalkboard->OnNewGameChosen.AddDynamic(this, &AChessVRPawn::ApplyPlayerSide);
	}
	if (AChessBoardActor* Board = GetBoard())
	{
		Board->OnPlayerSideChanged.AddDynamic(this, &AChessVRPawn::ApplyPlayerSide);
	}

	IXRTrackingSystem* XR = GEngine ? GEngine->XRSystem.Get() : nullptr;
	IHeadMountedDisplay* HMD = XR ? XR->GetHMDDevice() : nullptr;
	bUseHMD = HMD && HMD->IsHMDEnabled();
	if (bUseHMD)
	{
		XR->SetTrackingOrigin(EHMDTrackingOrigin::LocalFloor);
	}
	else if (AChessDemoDirector::IsActive() && !IsBroadcastHostLocal())
	{
		// Tanitim videosu: gozluk yolu calisir, pozlar yonetmenden gelir.
		bUseHMD = true;
		Camera->bLockToHmd = false;
	}
	else
	{
		// PC testi: fare imleci acik; Tab ile tahta / kara tahta gorunumu arasinda gecilir.
		Camera->bLockToHmd = false;
		ApplyDesktopView();
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(1001, 30.f, FColor::Yellow, TEXT("TAB: gorunum degistir (tahta / kara tahta)  |  N: yeni oyun"));
		}
		LeftController->SetVisibility(false, true);
		RightController->SetVisibility(false, true);
		if (APlayerController* PC = Cast<APlayerController>(GetController()))
		{
			PC->bShowMouseCursor = true;
		}
	}
	if (bUseHMD) SetOwnHandModelsVisible(true);

	// Tarafi uygula (ag oyunu ya da kayitli Siyah oyun).
	if (AChessBoardActor* Board = GetBoard())
	{
		if (Board->IsBroadcast()) Board->NotifySeatChanged(); // koltuk bu pawn'a atandiysa taraf hemen uygulanir
		if (IsBroadcastHostLocal())
		{
			// Yayin hostu: oynamaz, sabit ustten gorunum.
			ApplyDesktopView();
			if (GEngine) GEngine->RemoveOnScreenDebugMessage(1001); // seyirci ekraninda tus yazisi yok; tuslar M menusunde
		}
		else if (Board->IsNetGame() || !Board->IsPlayerWhite())
		{
			ApplyPlayerSide(Board->IsPlayerWhite());
		}
	}
}

void AChessVRPawn::ApplySettings(const FChessSettings& NewSettings)
{
	WalkSpeed = NewSettings.WalkSpeed;
	bVignetteEnabled = NewSettings.VignettePct > 0;
	VignetteIntensity = NewSettings.VignettePct / 100.f;
	bSnapTurn = NewSettings.bSnapTurn;
	bTeleportMove = NewSettings.bTeleport;
	bHapticsEnabled = NewSettings.bHaptics;
}

void AChessVRPawn::ApplyPlayerSide(bool bPlayerIsWhite)
{
	if (!IsLocallyControlled()) return;
	if (IsBroadcastHostLocal()) return; // yayin hostunun tarafi yok
	if (!bUseHMD)
	{
		// PC: tahtanin ilgili kenarina gec, ustten bak.
		SetActorLocationAndRotation(FVector(bPlayerIsWhite ? -550.f : 550.f, 0.f, 0.f), FRotator(0.f, bPlayerIsWhite ? 0.f : 180.f, 0.f));
		ApplyDesktopView();
		return;
	}

	// Kamerayi once tahtaya (Beyaz: +X'e, Siyah: -X'e) cevir, sonra ilgili tarafin ardina yerlestir.
	const float TargetYaw = bPlayerIsWhite ? 0.f : 180.f;
	const float Delta = FMath::FindDeltaAngleDegrees(Camera->GetComponentRotation().Yaw, TargetYaw);
	const FQuat Rot(FVector::UpVector, FMath::DegreesToRadians(Delta));
	const FVector Pivot = Camera->GetComponentLocation();
	const FVector Rotated = Rot.RotateVector(GetActorLocation() - Pivot);
	SetActorLocation(FVector(Pivot.X + Rotated.X, Pivot.Y + Rotated.Y, GetActorLocation().Z));
	AddActorWorldRotation(Rot);

	const FVector Cam = Camera->GetComponentLocation();
	AddActorWorldOffset(FVector((bPlayerIsWhite ? -550.f : 550.f) - Cam.X, -Cam.Y, 0.f));
	CurrentVelocity = FVector::ZeroVector;
}

void AChessVRPawn::ApplyDesktopView()
{
	if (bDesktopPanelView)
	{
		// Kara tahtanin tam karsisinda, ortada, gogus hizasinin biraz ustunde.
		if (const AChessChalkboard* Chalkboard = GetChalkboard())
		{
			const FVector Center = Chalkboard->GetActorLocation();
			const FVector Front = Chalkboard->GetActorForwardVector();
			const FVector CamLoc = Center + Front * 520.f;
			Camera->SetWorldLocationAndRotation(CamLoc, (-Front).Rotation());
			Camera->SetFieldOfView(90.f);
			return;
		}
	}

	if (IsBroadcastHostLocal())
	{
		// Yayin gorunumu: tahtanin tam ustunden, Beyaz altta. Bilgi paneli HUD'da cizilir.
		SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Camera->SetRelativeLocation(FVector(BroadcastCameraOffset.X, BroadcastCameraOffset.Y, BroadcastCameraHeight));
		Camera->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
		Camera->SetFieldOfView(90.f);
		// Proje +1 stop pozlama veriyor; tepeden bakista beyaz taslar patliyor.
		Camera->PostProcessSettings.bOverride_AutoExposureBias = true;
		Camera->PostProcessSettings.AutoExposureBias = 0.f;
		return;
	}

	// Tahta gorunumu: ustten, tum tahta + kara tahtanin kenari gorunur.
	Camera->SetRelativeLocation(FVector(0.f, 0.f, DesktopCameraHeight));
	Camera->SetRelativeRotation(FRotator(DesktopCameraPitch, 0.f, 0.f));
	Camera->SetFieldOfView(100.f);
}

void AChessVRPawn::SetBroadcastFraming(const FVector& CameraLocal)
{
	BroadcastCameraOffset = FVector2D(CameraLocal.X, CameraLocal.Y);
	BroadcastCameraHeight = CameraLocal.Z;
	ApplyDesktopView();
}

void AChessVRPawn::ToggleDesktopView()
{
	if (bUseHMD) return;
	bDesktopPanelView = !bDesktopPanelView;
	ApplyDesktopView();
}

AChessBoardActor* AChessVRPawn::GetBoard()
{
	if (!CachedBoard.IsValid())
	{
		CachedBoard = Cast<AChessBoardActor>(UGameplayStatics::GetActorOfClass(this, AChessBoardActor::StaticClass()));
	}
	return CachedBoard.Get();
}

AChessChalkboard* AChessVRPawn::GetChalkboard()
{
	if (!CachedChalkboard.IsValid())
	{
		CachedChalkboard = Cast<AChessChalkboard>(UGameplayStatics::GetActorOfClass(this, AChessChalkboard::StaticClass()));
	}
	return CachedChalkboard.Get();
}

void AChessVRPawn::GripPressed(UMotionControllerComponent* Hand)
{
	if (!Hand || HoldingHand.IsValid()) return;
	if (AChessBoardActor* Board = GetBoard())
	{
		if (Board->BeginGrab(Hand->GetComponentTransform(), GrabRadius))
		{
			HoldingHand = Hand;
			Pulse(Hand, 0.5f, 0.06f); // tasi tuttun
		}
	}
}

void AChessVRPawn::GripReleased(UMotionControllerComponent* Hand)
{
	if (!Hand || HoldingHand.Get() != Hand) return;
	HoldingHand.Reset();
	if (AChessBoardActor* Board = GetBoard())
	{
		// Elin hizi ve donusu tasa verilir: tas firlatilir.
		FVector Linear, AngularDeg;
		GetHandVelocity(Hand, Linear, AngularDeg);
		Linear = (Linear * ThrowVelocityScale).GetClampedToMaxSize(MaxThrowSpeed);
		AngularDeg = AngularDeg.GetClampedToMaxSize(720.f);
		if (Board->EndGrab(Linear, AngularDeg))
		{
			Pulse(Hand, 0.4f, 0.06f);
		}
	}
}

void AChessVRPawn::UpdateTurn(float DeltaSeconds)
{
	const float Abs = FMath::Abs(TurnAxis);
	float Degrees = 0.f;

	if (bSnapTurn)
	{
		if (Abs < 0.3f) { bSnapTurnReady = true; return; }
		if (Abs < 0.7f || !bSnapTurnReady) return;
		bSnapTurnReady = false;
		Degrees = SnapTurnDegrees * FMath::Sign(TurnAxis);
		VignetteBlink = 0.6f; // donus aninda gorus alani kisa sureligine daralir
	}
	else
	{
		if (Abs < 0.2f) return;
		Degrees = TurnAxis * SmoothTurnSpeed * DeltaSeconds;
	}

	// Kameranin (kafanin) etrafinda don; oyuncunun bulundugu nokta degismesin.
	const FQuat Rot(FVector::UpVector, FMath::DegreesToRadians(Degrees));
	const FVector Pivot = Camera->GetComponentLocation();
	const FVector Rotated = Rot.RotateVector(GetActorLocation() - Pivot);
	SetActorLocation(FVector(Pivot.X + Rotated.X, Pivot.Y + Rotated.Y, GetActorLocation().Z));
	AddActorWorldRotation(Rot);
}

void AChessVRPawn::UpdateTeleport(float DeltaSeconds)
{
	CurrentVelocity = FVector::ZeroVector;
	const bool bPushing = MoveInput.Y > 0.65f;
	if (bPushing)
	{
		bAimingTeleport = true;
		bTeleportValid = false;
		if (LeftAim)
		{
			// Sol kontrolcunun isini zemin duzlemiyle kesistir (zemin = pawn tabani).
			const FVector Start = LeftAim->GetComponentLocation();
			const FVector Dir = LeftAim->GetForwardVector();
			const float FloorZ = GetActorLocation().Z;
			if (Dir.Z < -0.05f)
			{
				const float T = (FloorZ - Start.Z) / Dir.Z;
				if (T > 40.f && T < PointerRange * 1.5f)
				{
					const FVector P = Start + Dir * T;
					if (FMath::Abs(P.X) <= RoomHalfExtent && FMath::Abs(P.Y) <= RoomHalfExtent)
					{
						TeleportTarget = P;
						bTeleportValid = true;
						if (LeftLaser)
						{
							LeftLaser->SetRelativeLocation(FVector(T * 0.5f, 0.f, 0.f));
							LeftLaser->SetRelativeScale3D(FVector(0.004f, 0.004f, T / 100.f));
							LeftLaser->SetVisibility(true);
						}
					}
				}
			}
		}
	}
	else if (bAimingTeleport)
	{
		bAimingTeleport = false;
		if (bTeleportValid)
		{
			const FVector Cam = Camera->GetComponentLocation();
			AddActorWorldOffset(FVector(TeleportTarget.X - Cam.X, TeleportTarget.Y - Cam.Y, 0.f));
			VignetteBlink = 1.f; // kisa karartma: sicrama daha yumusak
			Pulse(LeftController, 0.5f, 0.06f);
		}
		bTeleportValid = false;
	}

	if (TeleportMarker)
	{
		const bool bShow = bAimingTeleport && bTeleportValid;
		if (TeleportMarker->IsVisible() != bShow) TeleportMarker->SetVisibility(bShow);
		if (bShow) TeleportMarker->SetWorldLocation(TeleportTarget + FVector(0.f, 0.f, 1.f));
	}

	float Target = bVignetteEnabled ? VignetteBlink * VignetteIntensity : 0.f;
	VignetteBlink = FMath::FInterpConstantTo(VignetteBlink, 0.f, DeltaSeconds, 3.5f);
	VignetteCurrent = FMath::FInterpTo(VignetteCurrent, Target, DeltaSeconds, Target > VignetteCurrent ? 12.f : 4.f);
	SetVignetteStrength(VignetteCurrent);
}

void AChessVRPawn::UpdateLocomotion(float DeltaSeconds)
{
	if (bTeleportMove)
	{
		UpdateTeleport(DeltaSeconds);
		return;
	}
	bAimingTeleport = false;
	if (TeleportMarker && TeleportMarker->IsVisible()) TeleportMarker->SetVisibility(false);

	// Hedef hiz: analog girdi, olu bolge disinda 0..1'e ayarlanir.
	FVector TargetVelocity = FVector::ZeroVector;
	const float InputSize = MoveInput.Size();
	if (InputSize > 0.15f)
	{
		const float Scale = FMath::Clamp((InputSize - 0.15f) / 0.85f, 0.f, 1.f);
		const FRotator Yaw(0.f, Camera->GetComponentRotation().Yaw, 0.f);
		const FVector Dir = Yaw.RotateVector(FVector(MoveInput.Y, MoveInput.X, 0.f)).GetSafeNormal();
		TargetVelocity = Dir * WalkSpeed * Scale;
	}

	// Yumusak hizlanma / yavaslama: ani hiz degisimi (sarsinti) yok.
	const float Rate = TargetVelocity.IsNearlyZero() ? Deceleration : Acceleration;
	CurrentVelocity = FMath::VInterpConstantTo(CurrentVelocity, TargetVelocity, DeltaSeconds, Rate);

	if (!CurrentVelocity.IsNearlyZero(1.f))
	{
		FVector NewLoc = GetActorLocation() + CurrentVelocity * DeltaSeconds;
		NewLoc.X = FMath::Clamp(NewLoc.X, -RoomHalfExtent, RoomHalfExtent);
		NewLoc.Y = FMath::Clamp(NewLoc.Y, -RoomHalfExtent, RoomHalfExtent);
		SetActorLocation(NewLoc);
	}
	else
	{
		CurrentVelocity = FVector::ZeroVector;
	}

	// Vinyet siddeti: hareket hizina, donuse (kademeli donusta kisa an) baglidir.
	float Target = 0.f;
	if (bVignetteEnabled)
	{
		Target = FMath::Clamp(CurrentVelocity.Size() / FMath::Max(WalkSpeed, 1.f), 0.f, 1.f);
		Target = FMath::Max(Target, VignetteBlink);
		if (!bSnapTurn) Target = FMath::Max(Target, FMath::Abs(TurnAxis) * 0.9f);
		Target *= VignetteIntensity;
	}
	VignetteBlink = FMath::FInterpConstantTo(VignetteBlink, 0.f, DeltaSeconds, 3.5f);
	// Hizli kapanir (konfor), yavas acilir (ani degisim olmasin).
	VignetteCurrent = FMath::FInterpTo(VignetteCurrent, Target, DeltaSeconds, Target > VignetteCurrent ? 12.f : 4.f);
	SetVignetteStrength(VignetteCurrent);
}

void AChessVRPawn::SetVignetteStrength(float Strength)
{
	const float S = FMath::Clamp(Strength, 0.f, 1.f);
	if (!VignetteMesh) return;

	const bool bShow = S > 0.01f;
	if (VignetteMesh->IsVisible() != bShow) VignetteMesh->SetVisibility(bShow);
	if (!bShow || !VignetteMID) return;

	// Quad 120 cm, 20 cm onde: UV yaricapi 1 ~ 71 derece. Inner kuculdukce gorus alani daralir.
	// Quest 3 gorus alani ~110x96 derece: kenar UV ~0.47 (yatay) / ~0.37 (dikey), kose ~0.60.
	const float Inner = FMath::Lerp(0.80f, 0.22f, S);
	VignetteMID->SetScalarParameterValue(TEXT("Inner"), Inner);
	VignetteMID->SetScalarParameterValue(TEXT("Outer"), Inner + 0.20f);
	VignetteMID->SetScalarParameterValue(TEXT("Fade"), FMath::Clamp(S * 2.5f, 0.f, 1.f));
}

void AChessVRPawn::RecordHandSample(UMotionControllerComponent* Hand, TArray<FHandSample>& Samples)
{
	if (!Hand) return;
	FHandSample S;
	S.Time = GetWorld()->GetTimeSeconds();
	S.Location = Hand->GetComponentLocation();
	S.Rotation = Hand->GetComponentQuat();
	Samples.Add(S);
	// Son ~0.2 sn tutulur.
	while (Samples.Num() > 2 && S.Time - Samples[0].Time > 0.2f) Samples.RemoveAt(0);
}

void AChessVRPawn::GetHandVelocity(UMotionControllerComponent* Hand, FVector& OutLinear, FVector& OutAngularDeg) const
{
	OutLinear = FVector::ZeroVector;
	OutAngularDeg = FVector::ZeroVector;
	const TArray<FHandSample>& Samples = (Hand == LeftController) ? LeftSamples : RightSamples;
	if (Samples.Num() < 2) return;

	// Son ~0.1 sn'deki ortalama hiz: tek kare titremesinden etkilenmez.
	const FHandSample& Newest = Samples.Last();
	int32 OldIdx = Samples.Num() - 2;
	while (OldIdx > 0 && Newest.Time - Samples[OldIdx - 1].Time <= 0.1f) --OldIdx;
	const FHandSample& Oldest = Samples[OldIdx];
	const float Dt = Newest.Time - Oldest.Time;
	if (Dt < 0.01f) return;

	OutLinear = (Newest.Location - Oldest.Location) / Dt;

	FQuat Delta = Newest.Rotation * Oldest.Rotation.Inverse();
	Delta.Normalize();
	FVector Axis;
	float Angle;
	Delta.ToAxisAndAngle(Axis, Angle);
	if (Angle > PI) Angle -= 2.f * PI;
	OutAngularDeg = Axis * FMath::RadiansToDegrees(Angle / Dt);
}

void AChessVRPawn::Pulse(UMotionControllerComponent* Hand, float Amplitude, float Duration)
{
	if (!bHapticsEnabled || !Hand) return;
	APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC) return;

	const bool bLeft = (Hand == LeftController);
	const EControllerHand Which = bLeft ? EControllerHand::Left : EControllerHand::Right;
	PC->SetHapticsByValue(1.f, FMath::Clamp(Amplitude, 0.f, 1.f), Which);

	GetWorldTimerManager().SetTimer(bLeft ? HapticTimerLeft : HapticTimerRight,
		FTimerDelegate::CreateWeakLambda(this, [PC, Which]() { PC->SetHapticsByValue(0.f, 0.f, Which); }),
		FMath::Max(Duration, 0.02f), false);
}

bool AChessVRPawn::TracePointer(const UMotionControllerComponent* Aim, FHitResult& OutHit) const
{
	if (!Aim) return false;
	const FVector Start = Aim->GetComponentLocation();
	const FVector End = Start + Aim->GetForwardVector() * PointerRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChessPointer), false, this);
	return GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_Visibility, Params);
}

const UPrimitiveComponent* AChessVRPawn::UpdateLaser(const UMotionControllerComponent* Aim, UStaticMeshComponent* Laser)
{
	const UPrimitiveComponent* Interactive = nullptr;
	FHitResult Hit;
	if (TracePointer(Aim, Hit))
	{
		const AChessBoardActor* Board = Cast<AChessBoardActor>(Hit.GetActor());
		if (Cast<AChessChalkboard>(Hit.GetActor()) || (Board && Board->IsPromotionChoice(Hit.GetComponent())))
		{
			Interactive = Hit.GetComponent();
		}
	}
	if (Laser)
	{
		if (Interactive)
		{
			Laser->SetRelativeLocation(FVector(Hit.Distance * 0.5f, 0.f, 0.f));
			Laser->SetRelativeScale3D(FVector(0.004f, 0.004f, Hit.Distance / 100.f));
			if (!Laser->IsVisible()) Laser->SetVisibility(true);
		}
		else if (Laser->IsVisible())
		{
			Laser->SetVisibility(false);
		}
	}
	return Interactive;
}

void AChessVRPawn::TriggerPressed(UMotionControllerComponent* Aim, UMotionControllerComponent* Hand)
{
	FHitResult Hit;
	if (!TracePointer(Aim, Hit)) return;

	if (AChessChalkboard* Chalkboard = Cast<AChessChalkboard>(Hit.GetActor()))
	{
		if (Chalkboard->PressComponent(Hit.GetComponent())) Pulse(Hand, 0.7f, 0.08f);
	}
	else if (AChessBoardActor* Board = Cast<AChessBoardActor>(Hit.GetActor()))
	{
		if (Board->TrySelectPromotion(Hit.GetComponent())) Pulse(Hand, 0.7f, 0.08f); // terfi secenegi
	}
}

bool AChessVRPawn::GetMouseSquare(int32& OutFile, int32& OutRank) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	FVector Origin, Dir;
	if (!PC || !PC->DeprojectMousePositionToWorld(Origin, Dir)) return false;

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChessPick), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Dir * 20000.f, ECC_Visibility, Params)) return false;

	const AChessBoardActor* Board = Cast<AChessBoardActor>(Hit.GetActor());
	return Board && Board->ResolveSquare(Hit.GetComponent(), OutFile, OutRank);
}

void AChessVRPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!IsLocallyControlled())
	{
		UpdateRemoteAvatar(DeltaSeconds);
		return;
	}
	if (!bLocalInitDone) LocalInit();

	AChessBoardActor* Board = GetBoard();
	if (Board && Board->IsNetGame() && !Board->IsSpectatorHost()) SendPose(DeltaSeconds); // hakem avatar gondermez

	if (bUseHMD)
	{
		UpdateTurn(DeltaSeconds);
		UpdateLocomotion(DeltaSeconds);

		RecordHandSample(LeftController, LeftSamples);
		RecordHandSample(RightController, RightSamples);


		if (Board && HoldingHand.IsValid())
		{
			Board->UpdateGrab(HoldingHand->GetComponentTransform());
		}

		// Kara tahtadaki butonlara elle dokun.
		if (AChessChalkboard* Chalkboard = GetChalkboard())
		{
			const FVector LeftLoc = LeftController->GetComponentLocation();
			const FVector RightLoc = RightController->GetComponentLocation();
			Chalkboard->UpdateHover(LeftLoc, RightLoc);
			if (Chalkboard->TryPoke(LeftLoc)) Pulse(LeftController, 0.7f, 0.08f);
			if (Chalkboard->TryPoke(RightLoc)) Pulse(RightController, 0.7f, 0.08f);

			// Lazer isaretci: hedeflenen butonu vurgula (sag el oncelikli).
			const UPrimitiveComponent* PointedLeft = bAimingTeleport ? nullptr : UpdateLaser(LeftAim, LeftLaser);
			const UPrimitiveComponent* PointedRight = UpdateLaser(RightAim, RightLaser);
			Chalkboard->SetPointerHover(PointedRight ? PointedRight : PointedLeft);
		}
		else
		{
			UpdateLaser(LeftAim, LeftLaser);
			UpdateLaser(RightAim, RightLaser);
		}
	}
	else if (Board)
	{
		int32 File = 0, Rank = 0;
		if (!GetMouseSquare(File, Rank)) { File = 0; Rank = 0; }
		if (!AChessDemoDirector::IsActive()) Board->HoverSquare(File, Rank);
	}
}

void AChessVRPawn::DemoSetPose(const FTransform& Head, const FTransform& Left, const FTransform& Right, const FTransform& LeftAimPose, const FTransform& RightAimPose, float Fov, bool bShowHands)
{
	if (!bUseHMD) return;
	Camera->SetWorldLocationAndRotation(Head.GetLocation(), Head.GetRotation());
	Camera->SetFieldOfView(Fov);
	LeftController->SetWorldLocationAndRotation(Left.GetLocation(), Left.GetRotation());
	RightController->SetWorldLocationAndRotation(Right.GetLocation(), Right.GetRotation());
	LeftAim->SetWorldLocationAndRotation(LeftAimPose.GetLocation(), LeftAimPose.GetRotation());
	RightAim->SetWorldLocationAndRotation(RightAimPose.GetLocation(), RightAimPose.GetRotation());
	SetOwnHandModelsVisible(bShowHands);
}

void AChessVRPawn::DemoGrip(bool bLeft, bool bPressed)
{
	UMotionControllerComponent* Hand = bLeft ? LeftController : RightController;
	if (bPressed) GripPressed(Hand); else GripReleased(Hand);
}

void AChessVRPawn::DemoTrigger(bool bLeft)
{
	if (bLeft) LeftTriggerPressed(); else RightTriggerPressed();
}

void AChessVRPawn::ClickMouse()
{
	if (bUseHMD) return;

	// Once kara tahtadaki butonlari dene.
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		FVector Origin, Dir;
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ChessUiPick), false, this);
		if (PC->DeprojectMousePositionToWorld(Origin, Dir) &&
			GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Dir * 20000.f, ECC_Visibility, Params))
		{
				if (AChessChalkboard* Chalkboard = Cast<AChessChalkboard>(Hit.GetActor()))
				{
					Chalkboard->PressComponent(Hit.GetComponent());
					return;
				}
			if (AChessBoardActor* Board = Cast<AChessBoardActor>(Hit.GetActor()))
			{
				if (Board->TrySelectPromotion(Hit.GetComponent())) return; // terfi secenegi
			}
		}
	}

	int32 File = 0, Rank = 0;
	if (GetMouseSquare(File, Rank))
	{
		if (AChessBoardActor* Board = GetBoard()) Board->ClickSquare(File, Rank);
	}
}

void AChessVRPawn::UndoPressed()
{
	if (AChessBoardActor* Board = GetBoard()) Board->UndoMove();
}

void AChessVRPawn::NewGamePressed()
{
	if (AChessBoardActor* Board = GetBoard()) Board->StartNewGame();
}

void AChessVRPawn::HostRematchPressed()
{
	if (!IsBroadcastHostLocal()) return;
	if (AChessBoardActor* Board = GetBoard()) Board->HostNewGame(true);
}

void AChessVRPawn::HostAcceptPressed()
{
	if (!IsBroadcastHostLocal()) return;
	if (AChessBoardActor* Board = GetBoard()) Board->HostResolveRequest(true);
}

void AChessVRPawn::HostDeclinePressed()
{
	if (!IsBroadcastHostLocal()) return;
	if (AChessBoardActor* Board = GetBoard()) Board->HostResolveRequest(false);
}

AChessBoardActor* AChessVRPawn::HostBoard()
{
	return IsBroadcastHostLocal() ? GetBoard() : nullptr;
}

void AChessVRPawn::HostClockToggle() { if (AChessBoardActor* B = HostBoard()) B->HostToggleClock(); }
void AChessVRPawn::HostBaseUp()      { if (AChessBoardActor* B = HostBoard()) B->HostAdjustBaseSeconds(60); }
void AChessVRPawn::HostBaseDown()    { if (AChessBoardActor* B = HostBoard()) B->HostAdjustBaseSeconds(-60); }
void AChessVRPawn::HostIncUp()       { if (AChessBoardActor* B = HostBoard()) B->HostAdjustIncrement(1); }
void AChessVRPawn::HostIncDown()     { if (AChessBoardActor* B = HostBoard()) B->HostAdjustIncrement(-1); }
void AChessVRPawn::HostWhiteMinus()  { if (AChessBoardActor* B = HostBoard()) B->HostAdjustPlayerTime(true, -60); }
void AChessVRPawn::HostWhitePlus()   { if (AChessBoardActor* B = HostBoard()) B->HostAdjustPlayerTime(true, 60); }
void AChessVRPawn::HostBlackMinus()  { if (AChessBoardActor* B = HostBoard()) B->HostAdjustPlayerTime(false, -60); }
void AChessVRPawn::HostBlackPlus()   { if (AChessBoardActor* B = HostBoard()) B->HostAdjustPlayerTime(false, 60); }

void AChessVRPawn::ToggleBroadcastHud()
{
	if (!IsBroadcastHostLocal()) return;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (AChessBroadcastHUD* Hud = Cast<AChessBroadcastHUD>(PC->GetHUD())) Hud->bShowPanel = !Hud->bShowPanel;
	}
}

void AChessVRPawn::ToggleRefereeMenu()
{
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (AChessBroadcastHUD* Hud = Cast<AChessBroadcastHUD>(PC->GetHUD())) Hud->ToggleRefereeMenu();
	}
}

void AChessVRPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// Grip (ic taraftaki tetik): tut / birak
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Left_Grip_Click, IE_Pressed, this, &AChessVRPawn::LeftGripPressed);
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Left_Grip_Click, IE_Released, this, &AChessVRPawn::LeftGripReleased);
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Right_Grip_Click, IE_Pressed, this, &AChessVRPawn::RightGripPressed);
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Right_Grip_Click, IE_Released, this, &AChessVRPawn::RightGripReleased);

	// Sol thumbstick: yuru, sag thumbstick X: donus
	PlayerInputComponent->BindAxisKey(EKeys::OculusTouch_Left_Thumbstick_X, this, &AChessVRPawn::MoveRight);
	PlayerInputComponent->BindAxisKey(EKeys::OculusTouch_Left_Thumbstick_Y, this, &AChessVRPawn::MoveForward);
	PlayerInputComponent->BindAxisKey(EKeys::OculusTouch_Right_Thumbstick_X, this, &AChessVRPawn::TurnInput);

	// Trigger: lazer isaretci ile uzaktan buton / terfi secenegi
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Left_Trigger_Click, IE_Pressed, this, &AChessVRPawn::LeftTriggerPressed);
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Right_Trigger_Click, IE_Pressed, this, &AChessVRPawn::RightTriggerPressed);

	// Sol X / klavye N: yeni oyun
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Left_X_Click, IE_Pressed, this, &AChessVRPawn::NewGamePressed);
	PlayerInputComponent->BindKey(EKeys::N, IE_Pressed, this, &AChessVRPawn::NewGamePressed);

	// Sol Y / klavye U: son hamleyi geri al
	PlayerInputComponent->BindKey(EKeys::OculusTouch_Left_Y_Click, IE_Pressed, this, &AChessVRPawn::UndoPressed);
	PlayerInputComponent->BindKey(EKeys::U, IE_Pressed, this, &AChessVRPawn::UndoPressed);

	// Yayin hostu (hakem): R rovans, K kabul, X reddet, H bilgi paneli. N / U yukaridaki ortak tuslar (host'ta onaysiz uygulanir).
	PlayerInputComponent->BindKey(EKeys::R, IE_Pressed, this, &AChessVRPawn::HostRematchPressed);
	PlayerInputComponent->BindKey(EKeys::K, IE_Pressed, this, &AChessVRPawn::HostAcceptPressed);
	PlayerInputComponent->BindKey(EKeys::X, IE_Pressed, this, &AChessVRPawn::HostDeclinePressed);
	PlayerInputComponent->BindKey(EKeys::H, IE_Pressed, this, &AChessVRPawn::ToggleBroadcastHud);

	PlayerInputComponent->BindKey(EKeys::M, IE_Pressed, this, &AChessVRPawn::ToggleRefereeMenu);

	// Yayin hostu satranc saati: Bosluk baslat/duraklat, oklar sure / ek sure, 1-2 Beyaz, 3-4 Siyah (-/+ 1 dk).
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AChessVRPawn::HostClockToggle);
	PlayerInputComponent->BindKey(EKeys::Up, IE_Pressed, this, &AChessVRPawn::HostBaseUp);
	PlayerInputComponent->BindKey(EKeys::Down, IE_Pressed, this, &AChessVRPawn::HostBaseDown);
	PlayerInputComponent->BindKey(EKeys::Right, IE_Pressed, this, &AChessVRPawn::HostIncUp);
	PlayerInputComponent->BindKey(EKeys::Left, IE_Pressed, this, &AChessVRPawn::HostIncDown);
	PlayerInputComponent->BindKey(EKeys::One, IE_Pressed, this, &AChessVRPawn::HostWhiteMinus);
	PlayerInputComponent->BindKey(EKeys::Two, IE_Pressed, this, &AChessVRPawn::HostWhitePlus);
	PlayerInputComponent->BindKey(EKeys::Three, IE_Pressed, this, &AChessVRPawn::HostBlackMinus);
	PlayerInputComponent->BindKey(EKeys::Four, IE_Pressed, this, &AChessVRPawn::HostBlackPlus);

	// PC testi: gorunum degistir
	PlayerInputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &AChessVRPawn::ToggleDesktopView);

	// PC testi
	PlayerInputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AChessVRPawn::ClickMouse);
}

// =====================================================================
// Ag oyunu: RPC'ler ve avatar
// =====================================================================

void AChessVRPawn::ServerSubmitMove_Implementation(const FString& Uci)
{
	AChessBoardActor* Board = GetBoard();
	bool bWhite = false;
	if (!Board || !ResolveNetSide(bWhite) || !Board->ServerHandleMove(Uci, bWhite))
	{
		ClientMoveRejected();
	}
}

void AChessVRPawn::ServerOffer_Implementation(uint8 Offer)
{
	AChessBoardActor* Board = GetBoard();
	bool bWhite = false;
	if (!Board || !ResolveNetSide(bWhite)) return;
	if (Offer < 1 || Offer > (Board->IsBroadcast() ? 4 : 3)) return; // 4 (pes) sadece yayin modunda
	Board->ServerHandleOffer(static_cast<EChessOffer>(Offer), bWhite);
}

void AChessVRPawn::ServerRespond_Implementation(bool bAccept)
{
	AChessBoardActor* Board = GetBoard();
	bool bWhite = false;
	if (!Board || Board->IsBroadcast() || !ResolveNetSide(bWhite)) return; // yayin modunda cevabi sadece host verir
	Board->ServerHandleOfferResponse(bAccept, bWhite);
}

void AChessVRPawn::ServerResign_Implementation()
{
	AChessBoardActor* Board = GetBoard();
	bool bWhite = false;
	if (!Board || Board->IsBroadcast() || !ResolveNetSide(bWhite)) return; // yayin modunda pes istegi ServerOffer ile gelir
	Board->ServerHandleResign(bWhite);
}

void AChessVRPawn::ClientMoveRejected_Implementation()
{
	if (AChessBoardActor* Board = GetBoard()) Board->OnMoveRejected();
}

void AChessVRPawn::ServerSetPose_Implementation(const FChessAvatarPose& Pose)
{
	RepPose = Pose;
}

void AChessVRPawn::SendPose(float DeltaSeconds)
{
	PoseSendTimer += DeltaSeconds;
	if (PoseSendTimer < 0.05f) return; // ~20 Hz
	PoseSendTimer = 0.f;

	FChessAvatarPose P;
	P.bValid = true;
	if (bUseHMD)
	{
		P.HeadLoc = Camera->GetComponentLocation();
		P.HeadRot = Camera->GetComponentRotation();
		P.bHands = true;
		P.LeftLoc = LeftController->GetComponentLocation();
		P.LeftRot = LeftController->GetComponentRotation();
		P.RightLoc = RightController->GetComponentLocation();
		P.RightRot = RightController->GetComponentRotation();
	}
	else
	{
		// PC: kamera tahtanin ustunde; avatar oyuncunun durdugu yerde ayakta gorunur.
		P.HeadLoc = GetActorLocation() + FVector(0.f, 0.f, 165.f);
		P.HeadRot = FRotator(0.f, GetActorRotation().Yaw, 0.f);
		P.bHands = false;
	}

	int32 Square = INDEX_NONE;
	FTransform PieceT;
	if (AChessBoardActor* Board = GetBoard())
	{
		if (Board->GetActivePiece(Square, PieceT))
		{
			P.HeldSquare = Square;
			P.HeldLoc = PieceT.GetLocation();
			P.HeldRot = PieceT.Rotator();
		}
	}

	if (HasAuthority())
	{
		RepPose = P; // host'un kendi pawn'i: dogrudan replike edilir
	}
	else
	{
		ServerSetPose(P);
	}
}

void AChessVRPawn::UpdateRemoteAvatar(float DeltaSeconds)
{
	// Baskasinin pawn'i: kendi kontrolcu modelleri / lazer / vinyet gorunmez.
	SetOwnHandModelsVisible(false);
	if (LeftLaser && LeftLaser->IsVisible()) LeftLaser->SetVisibility(false);
	if (RightLaser && RightLaser->IsVisible()) RightLaser->SetVisibility(false);
	if (VignetteMesh && VignetteMesh->IsVisible()) VignetteMesh->SetVisibility(false);
	if (TeleportMarker && TeleportMarker->IsVisible()) TeleportMarker->SetVisibility(false);

	AChessBoardActor* Board = GetBoard();
	if (!RepPose.bValid || !Board || !Board->IsNetGame())
	{
		HeadProxy->SetVisibility(false, true);
		LeftHandProxy->SetVisibility(false);
		RightHandProxy->SetVisibility(false);
		return;
	}

	const FTransform TargetHead(RepPose.HeadRot, RepPose.HeadLoc);
	const FTransform TargetLeft(RepPose.LeftRot, RepPose.LeftLoc);
	const FTransform TargetRight(RepPose.RightRot, RepPose.RightLoc);
	const float Alpha = bSmoothInit ? 1.f - FMath::Exp(-15.f * DeltaSeconds) : 1.f;
	auto Blend = [Alpha](FTransform& Cur, const FTransform& Target)
	{
		Cur.SetLocation(FMath::Lerp(Cur.GetLocation(), Target.GetLocation(), Alpha));
		Cur.SetRotation(FQuat::Slerp(Cur.GetRotation(), Target.GetRotation(), Alpha));
	};
	Blend(SmoothHead, TargetHead);
	Blend(SmoothLeft, TargetLeft);
	Blend(SmoothRight, TargetRight);
	bSmoothInit = true;

	HeadProxy->SetWorldLocationAndRotation(SmoothHead.GetLocation(), SmoothHead.GetRotation());
	if (!HeadProxy->IsVisible()) HeadProxy->SetVisibility(true, true);

	// Kontrolcu modeli, yerel ellerle ayni hizalama (5 cm ileri, pitch -48).
	const FTransform ModelOffset(FRotator(-48.f, 0.f, 0.f), FVector(5.f, 0.f, 0.f));
	LeftHandProxy->SetVisibility(RepPose.bHands);
	RightHandProxy->SetVisibility(RepPose.bHands);
	if (RepPose.bHands)
	{
		const FTransform L = ModelOffset * SmoothLeft;
		const FTransform R = ModelOffset * SmoothRight;
		LeftHandProxy->SetWorldLocationAndRotation(L.GetLocation(), L.GetRotation());
		RightHandProxy->SetWorldLocationAndRotation(R.GetLocation(), R.GetRotation());
	}

	// Rakibin elindeki tas.
	if (RepPose.HeldSquare >= 0)
	{
		const FTransform TargetHeld(RepPose.HeldRot, RepPose.HeldLoc);
		if (LastRemoteHeld != RepPose.HeldSquare)
		{
			SmoothHeld = TargetHeld; // yeni tas: atlamadan basla
		}
		else
		{
			SmoothHeld.SetLocation(FMath::Lerp(SmoothHeld.GetLocation(), TargetHeld.GetLocation(), Alpha));
			SmoothHeld.SetRotation(FQuat::Slerp(SmoothHeld.GetRotation(), TargetHeld.GetRotation(), Alpha));
		}
		Board->SetRemoteHeldPiece(RepPose.HeldSquare, SmoothHeld);
	}
	else if (LastRemoteHeld >= 0 && (Board->GetRemoteHeldSquare() == LastRemoteHeld || Board->GetRemoteHeldSquare() == INDEX_NONE))
	{
		// Iki uzak oyuncu varken baskasinin tuttugu tasi birakma.
		Board->SetRemoteHeldPiece(INDEX_NONE, FTransform::Identity);
	}
	LastRemoteHeld = RepPose.HeldSquare;
}
