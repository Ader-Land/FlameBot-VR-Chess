#include "ChessBrainStage.h"

#include "ChessUiStyle.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

AChessBrainStage::AChessBrainStage()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

bool AChessBrainStage::Load(const FString& File)
{
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File)) return false;
	Font = LoadObject<UFont>(nullptr, ChessUi::FontPath);
	TextMat = LoadObject<UMaterialInterface>(nullptr, ChessUi::TextMaterialPath);

	TMap<FString, int32> MeshIds, MatIds;
	TArray<FString> Tok;
	for (const FString& Line : Lines)
	{
		if (Line.StartsWith(TEXT("K ")) && Items.Num())
		{
			Line.ParseIntoArrayWS(Tok);
			if (Tok.Num() < 11) continue;
			auto N = [&](int32 i) { return FCString::Atof(*Tok[i]); };
			Items.Last().Keys.Add({ N(1), FVector(N(2), N(3), N(4)), FRotator(N(5), N(6), N(7)).Quaternion(), FVector(N(8), N(9), N(10)) });
		}
		else if (Line.StartsWith(TEXT("M ")))
		{
			Line.ParseIntoArrayWS(Tok);
			if (Tok.Num() < 3) continue;
			FItem& It = Items.AddDefaulted_GetRef();
			auto Id = [](auto& Ids, auto& List, const FString& Path)
			{
				if (const int32* Found = Ids.Find(Path)) return *Found;
				using TObj = std::remove_pointer_t<decltype(List[0].Get())>;
				TObj* Obj = LoadObject<TObj>(nullptr, *Path);
				if (!Obj) UE_LOG(LogTemp, Error, TEXT("[Demo] bulunamadi: %s"), *Path);
				return Ids.Add(Path, List.Add(Obj));
			};
			It.Mesh = Id(MeshIds, Meshes, Tok[1]);
			It.Mat = Id(MatIds, Mats, Tok[2]);
		}
		else if (Line.StartsWith(TEXT("T ")))
		{
			Line.ParseIntoArrayWS(Tok);
			if (Tok.Num() < 5) continue;
			FItem& It = Items.AddDefaulted_GetRef();
			It.Size = FCString::Atof(*Tok[1]);
			It.Color = FColor::FromHex(Tok[2]);
			It.Align = Tok[3] == TEXT("L") ? 0 : Tok[3] == TEXT("R") ? 2 : 1;
			Tok.RemoveAt(0, 4);
			It.Text = FString::Join(Tok, TEXT(" "));
		}
	}
	Items.RemoveAll([](const FItem& I) { return I.Keys.Num() == 0; });
	Items.StableSort([](const FItem& A, const FItem& B) { return A.Keys[0].T < B.Keys[0].T; });
	UE_LOG(LogTemp, Display, TEXT("[Demo] beyin sahnesi: %d nesne"), Items.Num());
	return Items.Num() > 0;
}

void AChessBrainStage::Apply(FItem& Item, const FVector& P, const FQuat& Q, const FVector& S)
{
	const bool bText = Item.Mesh == INDEX_NONE;
	USceneComponent* Comp = bText ? static_cast<USceneComponent*>(Item.TextComp.Get()) : static_cast<USceneComponent*>(Item.MeshComp.Get());
	if (!Comp)
	{
		if (bText)
		{
			UTextRenderComponent* C = NewObject<UTextRenderComponent>(this);
			C->SetHorizontalAlignment(Item.Align == 0 ? EHTA_Left : Item.Align == 2 ? EHTA_Right : EHTA_Center);
			C->SetVerticalAlignment(EVRTA_TextCenter);
			C->SetFont(Font);
			C->SetTextMaterial(TextMat);
			C->SetTextRenderColor(ChessUi::ForText(Item.Color));
			C->SetWorldSize(Item.Size);
			C->SetText(FText::FromString(Item.Text));
			C->SetCastShadow(false);
			Item.TextComp = C;
			Comp = C;
		}
		else
		{
			UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
			C->SetStaticMesh(Meshes[Item.Mesh]);
			C->SetMaterial(0, Mats[Item.Mat]);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(false);
			Item.MeshComp = C;
			Comp = C;
		}
		Comp->SetMobility(EComponentMobility::Movable);
		Comp->SetupAttachment(RootComponent);
		Comp->SetRelativeTransform(FTransform(Q, P, S));
		Comp->RegisterComponent();
	}
	Comp->SetRelativeTransform(FTransform(Q, P, S));
	Comp->SetVisibility(S.GetAbsMin() > 1e-5);
}

void AChessBrainStage::SetTime(double T)
{
	while (NextStart < Items.Num() && Items[NextStart].Keys[0].T <= T) Live.Add(NextStart++);
	for (int32 i = Live.Num() - 1; i >= 0; --i)
	{
		FItem& It = Items[Live[i]];
		while (It.Cur + 1 < It.Keys.Num() && It.Keys[It.Cur + 1].T <= T) ++It.Cur;
		const FKey& A = It.Keys[It.Cur];
		if (It.Cur + 1 >= It.Keys.Num())
		{
			// Son anahtar: yerine otur; kucultulup yok edildiyse bileseni birak.
			if (A.S.GetAbsMin() <= 1e-5)
			{
				if (It.MeshComp.IsValid()) It.MeshComp->DestroyComponent();
				if (It.TextComp.IsValid()) It.TextComp->DestroyComponent();
			}
			else Apply(It, A.P, A.Q, A.S);
			Live.RemoveAtSwap(i);
			continue;
		}
		const FKey& B = It.Keys[It.Cur + 1];
		const float R = FMath::Clamp((float)(T - A.T) / FMath::Max(B.T - A.T, 1e-4f), 0.f, 1.f);
		const float E = R * R * R * (10.f + R * (-15.f + 6.f * R));
		Apply(It, FMath::Lerp(A.P, B.P, E), FQuat::Slerp(A.Q, B.Q, E), FMath::Lerp(A.S, B.S, E));
	}
}
