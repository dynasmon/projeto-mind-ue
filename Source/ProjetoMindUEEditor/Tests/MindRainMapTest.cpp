#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Tests/MindPlaza.h"
#include "World/MindRain.h"

#if WITH_DEV_AUTOMATION_TESTS

/** O mapa de alturas da chuva contra as malhas do nível: o chão em zero, a tampa dos móveis na altura deles e nada mais alto que a praça. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMindRainMapTest, "ProjetoMind.Praca.MapaDaChuva", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FMindRainMapTest::RunTest(const FString&)
{
	TArray<FString> Errors;
	const TMap<FString, AActor*> Actors = MindPlaza::Actors(MindPlaza::Open(*this), Errors);
	const AMindRain* Rain = Cast<AMindRain>(Actors.FindRef(TEXT("Ambiente/Chuva")));
	if (!TestNotNull(TEXT("há chuva no nível"), Rain) || !TestNotNull(TEXT("com mapa de alturas"), Rain->Heights.Get()))
	{
		return false;
	}
	UTexture2D& Map = *Rain->Heights;
	const int32 Size = Map.Source.GetSizeX();
	TArray64<uint8> Bytes;
	TestTrue(TEXT("um número por ponto, sem perda"), Map.Source.GetFormat() == TSF_R16F && Map.CompressionSettings == TC_HalfFloat && !Map.SRGB && Map.Source.GetMipData(Bytes, 0));
	const FFloat16* Heights = reinterpret_cast<const FFloat16*>(Bytes.GetData());
	const double Cell = Rain->SideM * 100.0 / Size;
	const auto At = [&](const FVector& Place)
	{
		const int32 X = FMath::FloorToInt32(Place.X / Cell + Size / 2.0), Y = FMath::FloorToInt32(Place.Y / Cell + Size / 2.0);
		return X >= 0 && Y >= 0 && X < Size && Y < Size ? double(Heights[Y * Size + X].GetFloat()) : -1.0e9;
	};

	// estes têm tampa plana e cheia: no meio dela, o mapa marca a altura da peça ou de algo que esteja por cima
	const TSet<FString> Flat = { TEXT("SM_wooden_crate_01"), TEXT("SM_wooden_crate_02"), TEXT("SM_wine_barrel_01"), TEXT("SM_barrel_01"), TEXT("SM_utility_box_01"), TEXT("SM_pedestal"), TEXT("SM_water_manhole_cover") };
	// a caixa destes abraça a praça inteira, mas eles só ocupam a volta dela ou passam por cima; os cabos não seguram a chuva
	const TSet<FString> Around = { TEXT("SM_cables"), TEXT("SM_skyline"), TEXT("SM_walls"), TEXT("SM_sidewalk"), TEXT("SM_ground_plane"), TEXT("Plane") };
	TArray<FBox> Solid;
	int32 NumFlat = 0;
	double Tallest = 0.0;
	for (const TPair<FString, AActor*>& Pair : Actors)
	{
		const AStaticMeshActor* Actor = Cast<AStaticMeshActor>(Pair.Value);
		if (!Actor || Pair.Key.StartsWith(TEXT("Ambiente/")))
		{
			continue;
		}
		const UStaticMeshComponent& Component = *Actor->GetStaticMeshComponent();
		const FBox Bounds = Component.Bounds.GetBox();
		const FString Mesh = GetNameSafe(Component.GetStaticMesh());
		if (!Around.Contains(Mesh))
		{
			Solid.Add(Bounds);
			Tallest = FMath::Max(Tallest, Bounds.Max.Z);
		}
		if (Flat.Contains(Mesh))
		{
			const double Height = At(Bounds.GetCenter());
			TestTrue(FString::Printf(TEXT("%s: o mapa marca %.1f cm e a peça vai até %.1f"), *Pair.Key, Height, Bounds.Max.Z), Height > Bounds.Max.Z - 6.0);
			++NumFlat;
		}
	}
	TestTrue(TEXT("há peças para conferir"), NumFlat > 20);

	FRandomStream Random(7);
	int32 NumGround = 0;
	for (int32 Index = 0; Index < 4000; ++Index)
	{
		const FVector Place(Random.FRandRange(-1000.0, 1000.0), Random.FRandRange(-1200.0, 1500.0), 0.0);
		if (!Solid.ContainsByPredicate([&](const FBox& Box) { return Box.ExpandBy(Cell).IsInsideXY(Place); }))
		{
			++NumGround;
			TestNearlyEqual(FString::Printf(TEXT("chão livre em %s"), *Place.ToString()), At(Place), 0.0, 0.5);
		}
	}
	TestTrue(TEXT("há chão livre para conferir"), NumGround > 1000);
	for (int32 Index = 0; Index < Size * Size; ++Index)
	{
		if (Heights[Index].GetFloat() > Tallest + 20.0)
		{
			AddError(TEXT("o mapa passa da peça mais alta"));
			break;
		}
	}
	AddInfo(FString::Printf(TEXT("%d tampas e %d pontos de chão livre, com valores do mapa"), NumFlat, NumGround));
	return true;
}

#endif
