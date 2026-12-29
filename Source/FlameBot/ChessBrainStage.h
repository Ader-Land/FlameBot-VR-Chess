#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ChessBrainStage.generated.h"

class UFont;
class UMaterialInterface;
class UMeshComponent;
class UStaticMesh;

/**
 * Tanitim videosundaki "botun beyni" sahnesi. Gercek arama kaydindan uretilen sahne dosyasini oynatir
 * (nesneler + zaman anahtarlari). Yalnizca AChessDemoDirector dogurur.
 *
 * Dosya:  M <mesh> <malzeme>                     yeni nesne
 *         T <boy> <RRGGBB> <L|C|R> <metin>       yeni yazi
 *         K <t> <x y z> <pitch yaw roll> <sx sy sz>   son nesneye anahtar
 */
UCLASS(NotPlaceable, Transient)
class FLAMEBOT_API AChessBrainStage : public AActor
{
	GENERATED_BODY()

public:
	AChessBrainStage();
	bool Load(const FString& File);
	void SetTime(double T);

private:
	struct FKey { float T; FVector P; FQuat Q; FVector S; };
	struct FItem
	{
		int32 Mesh = INDEX_NONE;    // INDEX_NONE: yazi
		int32 Mat = INDEX_NONE;
		float Size = 10.f;
		FColor Color = FColor::White;
		uint8 Align = 1;
		FString Text;
		TArray<FKey> Keys;
		int32 Cur = 0;
		bool bDone = false;
		TWeakObjectPtr<UMeshComponent> MeshComp;
		TWeakObjectPtr<class UTextRenderComponent> TextComp;
	};

	void Apply(FItem& Item, const FVector& P, const FQuat& Q, const FVector& S);

	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Meshes;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Mats;
	UPROPERTY() TObjectPtr<UFont> Font;
	UPROPERTY() TObjectPtr<UMaterialInterface> TextMat;
	TArray<FItem> Items;
	TArray<int32> Live;    // o anda anahtarlari arasinda olanlar
	int32 NextStart = 0;   // baslangic zamanina gore siradaki nesne
};
