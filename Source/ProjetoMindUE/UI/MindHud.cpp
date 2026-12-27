#include "UI/MindHud.h"

#include "CanvasItem.h"
#include "Combat/MindCombat.h"
#include "Combat/MindTarget.h"
#include "Core/MindLoading.h"
#include "Core/MindMath.h"
#include "Core/MindVideo.h"
#include "Data/MindCatalog.h"
#include "Data/MindData.h"
#include "Data/MindEnemyData.h"
#include "Data/MindRules.h"
#include "Enemies/MindEnemy.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Fx/MindEffects.h"
#include "Horde/MindSkirmish.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Player/MindHero.h"
#include "Player/MindPlayerController.h"

namespace
{
	/** Uma casa decimal, com vírgula. */
	FString Decimal(double Value)
	{
		return FString::Printf(TEXT("%.1f"), Value).Replace(TEXT("."), TEXT(","));
	}

	const FLinearColor Ivory = MindEffects::Hex(TEXT("f1e6cf"));
	const FLinearColor Muted = MindEffects::Hex(TEXT("9c8f80"));
	const FLinearColor Crimson = MindEffects::Hex(TEXT("b01c34"));
	const FLinearColor CrimsonHot = MindEffects::Hex(TEXT("ee4459"));
	const FLinearColor Gold = MindEffects::Hex(TEXT("d3a75d"));
	const FLinearColor Panel(0.004f, 0.0025f, 0.003f, 0.72f);
	constexpr double LifeWidth = 400.0;
	/** Altura da parte cheia das barras. */
	constexpr double BarTall = 18.0;

	/** Tecla e o que ela faz. */
	const TCHAR* const Help[][2] = {
		{ TEXT("W A S D"), TEXT("andar") }, { TEXT("Shift"), TEXT("correr") }, { TEXT("Espaço"), TEXT("pular, duas vezes no ar") }, { TEXT("E"), TEXT("esquivar") },
		{ TEXT("Mouse esq."), TEXT("combo de três golpes") }, { TEXT("E + mouse"), TEXT("golpe de entrada") }, { TEXT("1"), TEXT("lançar para o alto") }, { TEXT("2"), TEXT("giro") },
		{ TEXT("Ctrl ou C"), TEXT("agachar") }, { TEXT("G"), TEXT("chamar ou dispensar goblins") }, { TEXT("L"), TEXT("pés no relevo") }, { TEXT("F3"), TEXT("quadros por segundo") }, { TEXT("F4"), TEXT("imagem cheia ou leve") },
		{ TEXT("F11"), TEXT("tela cheia") }, { TEXT("Esc"), TEXT("pausa") }, { TEXT("Alt + F4"), TEXT("sair") }, { TEXT("F1"), TEXT("esconder esta lista") } };

	/** As dicas do original que já valem nesta fase. */
	const TCHAR* const Tips[] = {
		TEXT("Esquiva seguida de golpe dispara o Iniciador, que lança o alvo e já conta como primeiro passo do combo."),
		TEXT("Um golpe forte derrubou você? A esquiva levanta o personagem mais cedo."),
		TEXT("Esquivar no último instante atravessa o golpe.") };
}

void AMindHud::BeginPlay()
{
	Super::BeginPlay();
	for (const TCHAR* File : { TEXT("NewRocker"), TEXT("Grenze"), TEXT("GrenzeGotisch"), TEXT("UnifrakturCook") })
	{
		UFont* Font = NewObject<UFont>(this);
		Font->FontCacheType = EFontCacheType::Runtime;
		Font->GetMutableInternalCompositeFont().DefaultTypeface.AppendFont(NAME_None, FPaths::ProjectContentDir() / TEXT("Mind/UI/Fonts") / File + TEXT(".ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		Fonts.Add(Font);
	}
	const UMindCatalog& Art = MindData::Catalog(TEXT("Ui"));
	Bar = Art.Find<UTexture2D>(TEXT("bar"));
	Rule = Art.Find<UTexture2D>(TEXT("rule"));
	Plaza = Art.Find<UTexture2D>(TEXT("plaza"));
	Tip = FMath::RandHelper(UE_ARRAY_COUNT(Tips));
}

FSlateFontInfo AMindHud::MakeFont(EFont Font, double Size) const
{
	// Slate mede em pontos: 72 por polegada, contra 96 pixels
	return FSlateFontInfo(Fonts[static_cast<int32>(Font)], Size * Scale * 0.75);
}

void AMindHud::Write(const FString& Text, FVector2D At, EFont Font, double Size, const FLinearColor& Color, double Anchor)
{
	const FSlateFontInfo Face = MakeFont(Font, Size);
	FVector2D Place = At * Scale;
	if (Anchor > 0.0)
	{
		Place.X -= Anchor * FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Face).X;
	}
	FCanvasTextItem Item(Place, FText::FromString(Text), Face, Color);
	Item.EnableShadow(FLinearColor(0.0f, 0.0f, 0.0f, 0.8f * Color.A), FVector2D(1.5, 1.5) * Scale);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AMindHud::Fill(FVector2D At, FVector2D Size, const FLinearColor& Color)
{
	FCanvasTileItem Item(At * Scale, Size * Scale, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AMindHud::Picture(const UTexture2D& Texture, FVector2D At, FVector2D Size, const FLinearColor& Color, double FromU, double ToU)
{
	FCanvasTileItem Item(At * Scale, Texture.GetResource(), Size * Scale, FVector2D(FromU, 0.0), FVector2D(ToU, 1.0), Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AMindHud::Shade(double Top, double Bottom, const FLinearColor& Color)
{
	const FVector2D Corners[] = { FVector2D(0.0, Top) * Scale, FVector2D(GetWide(), Top) * Scale, FVector2D(GetWide(), Bottom) * Scale, FVector2D(0.0, Bottom) * Scale };
	TArray<FCanvasUVTri> Triangles;
	for (const auto& [A, B, C] : { TTuple<int32, int32, int32>(0, 1, 2), TTuple<int32, int32, int32>(0, 2, 3) })
	{
		FCanvasUVTri& Triangle = Triangles.AddDefaulted_GetRef();
		Triangle.V0_Pos = Corners[A];
		Triangle.V1_Pos = Corners[B];
		Triangle.V2_Pos = Corners[C];
		Triangle.V0_Color = A < 2 ? Color.CopyWithNewOpacity(0.0f) : Color;
		Triangle.V1_Color = B < 2 ? Color.CopyWithNewOpacity(0.0f) : Color;
		Triangle.V2_Color = C < 2 ? Color.CopyWithNewOpacity(0.0f) : Color;
	}
	FCanvasTriangleItem Item(Triangles, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AMindHud::Metal(FVector2D At, double Width, float Alpha)
{
	constexpr double Edge = 42.0;
	const double Tall = Bar->GetSizeY();
	const double U = Edge / Bar->GetSizeX();
	const double Y = At.Y - (Tall - BarTall) / 2.0;
	const FLinearColor Color(1.0f, 1.0f, 1.0f, Alpha);
	Picture(*Bar, { At.X - Edge + 5.0, Y }, { Edge, Tall }, Color, 0.0, U);
	Picture(*Bar, { At.X + 5.0, Y }, { Width - 10.0, Tall }, Color, U, 1.0 - U);
	Picture(*Bar, { At.X + Width - 5.0, Y }, { Edge, Tall }, Color, 1.0 - U, 1.0);
}

void AMindHud::DrawHUD()
{
	Super::DrawHUD();
	const UMindLoading& Loading = *GetWorld()->GetSubsystem<UMindLoading>();
	const AMindPlayerController* Player = Cast<AMindPlayerController>(PlayerOwner);
	const AMindHero* Hero = Player ? Player->GetHero() : nullptr;
	Scale = Canvas->SizeY / 1080.0;
	const double Real = FApp::GetDeltaTime();
	if (!Loading.IsOver())
	{
		DrawLoading(Loading);
		return;
	}
	if (Hero && Player->bShowHud)
	{
		DrawBlood(*Hero, Real);
		DrawTargets(*Hero);
		DrawAim(*Hero, Real);
		DrawLife(*Hero, Real);
		DrawSkills(*Hero);
		DrawCombo(*Hero, Real);
		DrawFallen(*Hero, Real);
		if (Player->bShowHelp)
		{
			DrawHelp();
		}
	}
	CountFrames(Real);
	if (Player && Player->bShowFps)
	{
		Write(FString::Printf(TEXT("imagem em %.0f%%    %.0f quadros por segundo    %s ms    pior %s ms"), MindVideo::GetImageScale() * 100.0, Fps, *Decimal(Fps > 0.0 ? 1000.0 / Fps : 0.0), *Decimal(SlowestShown * 1000.0)), { GetWide() - 28.0, 1044.0 }, EFont::Body, 22.0, Ivory.CopyWithNewOpacity(0.7f), 1.0);
	}
	if (Player && Player->IsPaused())
	{
		Fill({ 0.0, 0.0 }, { GetWide(), 1080.0 }, FLinearColor(0.0f, 0.0f, 0.0f, 0.55f));
		Write(TEXT("Pausa"), { GetWide() / 2.0, 440.0 }, EFont::Title, 110.0, Ivory, 0.5);
		Write(TEXT("Esc continua"), { GetWide() / 2.0, 570.0 }, EFont::Body, 30.0, Muted, 0.5);
	}
	if (Loading.GetCover() > 0.0)
	{
		DrawLoading(Loading);
	}
}

void AMindHud::DrawLoading(const UMindLoading& Loading)
{
	const float Alpha = Loading.GetCover();
	const double Wide = GetWide();
	const double Middle = Wide / 2.0;
	Fill({ 0.0, 0.0 }, { Wide, 1080.0 }, MindEffects::Hex(TEXT("080406")).CopyWithNewOpacity(Alpha));
	// a imagem cobre a tela inteira, sem deformar
	const FVector2D Size(Plaza->GetSizeX(), Plaza->GetSizeY());
	const FVector2D Grown = Size * FMath::Max(Wide / Size.X, 1080.0 / Size.Y);
	Picture(*Plaza, (FVector2D(Wide, 1080.0) - Grown) / 2.0, Grown, MindEffects::Hex(TEXT("7c6a70")).CopyWithNewOpacity(Alpha));
	Shade(380.0, 1080.0, FLinearColor(0.0015f, 0.0f, 0.0004f, 0.94f * Alpha));

	Write(TEXT("Mind"), { Middle, 470.0 }, EFont::Logo, 190.0, Ivory.CopyWithNewOpacity(Alpha), 0.5);
	Picture(*Rule, { Middle - 105.0, 690.0 }, { 210.0, 90.0 }, FLinearColor(1.0f, 1.0f, 1.0f, Alpha));

	constexpr double Width = 620.0;
	const FVector2D At(Middle - Width / 2.0, 822.0);
	Fill(At - FVector2D(2.0, 2.0), { Width + 4.0, BarTall + 4.0 }, Panel.CopyWithNewOpacity(0.8f * Alpha));
	Fill(At, { Width * Loading.GetProgress(), BarTall }, Crimson.CopyWithNewOpacity(Alpha));
	Fill(At, { Width * Loading.GetProgress(), BarTall * 0.45 }, CrimsonHot.CopyWithNewOpacity(0.55f * Alpha));
	Metal(At, Width, Alpha);

	Write(Tips[Tip], { Middle, 884.0 }, EFont::Body, 30.0, MindEffects::Hex(TEXT("dacfbb")).CopyWithNewOpacity(Alpha), 0.5);
	if (Loading.IsFirstTime())
	{
		Write(TEXT("Preparando os efeitos para a sua placa de vídeo. Só demora na primeira vez."), { Middle, 1010.0 }, EFont::Body, 24.0, Muted.CopyWithNewOpacity(Alpha), 0.5);
	}
}

double AMindHud::GetWide() const
{
	return Canvas->SizeX / Scale;
}

void AMindHud::DrawLife(const AMindHero& Hero, double Real)
{
	const double Life = Hero.GetHp() / Hero.GetMaxHp();
	Shaken = Hero.GetHp() < LastHp ? 1.0 : FMath::Max(0.0, Shaken - 2.4 * Real);
	LastHp = Hero.GetHp();
	Chip = FMath::Max(Life, Shaken < 0.7 ? MindMath::Approach(Chip, Life, 3.2, Real) : Chip);

	const double Left = 62.0 + FMath::Sin(Shaken * 40.0) * 5.0 * Shaken;
	constexpr double Top = 92.0;
	Write(TEXT("Guerreiro"), { Left + 2.0, Top - 58.0 }, EFont::Title, 34.0, Ivory);
	Fill({ Left - 2.0, Top - 2.0 }, { LifeWidth + 4.0, BarTall + 4.0 }, Panel);
	Fill({ Left, Top }, { LifeWidth * Chip, BarTall }, FLinearColor(1.0f, 0.60f, 0.26f, 0.85f));
	Fill({ Left, Top }, { LifeWidth * Life, BarTall }, FMath::Lerp(Crimson, FLinearColor::White, Shaken * 0.6));
	Fill({ Left, Top }, { LifeWidth * Life, BarTall * 0.45 }, CrimsonHot.CopyWithNewOpacity(0.55f));
	Metal({ Left, Top }, LifeWidth);
}

void AMindHud::DrawSkills(const AMindHero& Hero)
{
	const TMap<FName, float>& Times = MindData::Rules().Warrior.Skills;
	const TTuple<const TCHAR*, const TCHAR*, EMindSkill, FName> Skills[] = { { TEXT("1"), TEXT("Lançar"), EMindSkill::Launcher, TEXT("s1") }, { TEXT("2"), TEXT("Giro"), EMindSkill::Spin, TEXT("s2") } };
	double X = 62.0;
	for (const auto& [Key, Name, Skill, Id] : Skills)
	{
		constexpr double Size = 58.0;
		constexpr double Y = 958.0;
		const double Left = Hero.Combat().GetCooldown(Skill);
		const double Ready = 1.0 - FMath::Clamp(Left / Times[Id], 0.0, 1.0);
		Fill({ X - 2.0, Y - 2.0 }, { Size + 4.0, Size + 4.0 }, Gold.CopyWithNewOpacity(Left > 0.0 ? 0.25f : 0.8f));
		Fill({ X, Y }, { Size, Size }, FLinearColor(0.004f, 0.0025f, 0.003f, 0.94f));
		Fill({ X, Y + Size * (1.0 - Ready) }, { Size, Size * Ready }, Crimson.CopyWithNewOpacity(Left > 0.0 ? 0.35f : 0.75f));
		Write(Left > 0.0 ? Decimal(Left) : FString(Key), { X + Size / 2.0, Y + 8.0 }, EFont::Number, 34.0, Left > 0.0 ? Muted : Ivory, 0.5);
		Write(Name, { X + Size / 2.0, Y + Size + 6.0 }, EFont::Body, 22.0, Ivory.CopyWithNewOpacity(0.85f), 0.5);
		X += Size + 26.0;
	}
}

void AMindHud::DrawCombo(const AMindHero& Hero, double Real)
{
	const int32 Now = Hero.Combat().GetCombo();
	Punch = Now > Hits ? 1.0 : FMath::Max(0.0, Punch - 6.5 * Real);
	Hits = Now > 0 ? Now : Hits;
	HitsAlpha = MindMath::MoveToward(HitsAlpha, Now > 0 ? 1.0 : 0.0, Real * (Now > 0 ? 9.0 : 2.2));
	if (HitsAlpha <= 0.0)
	{
		Hits = 0;
		return;
	}
	const double Size = 92.0 * (1.0 + 0.35 * Punch * Punch);
	Write(FString::FromInt(Hits), { GetWide() - 70.0, 60.0 - (Size - 92.0) / 2.0 }, EFont::Number, Size, FMath::Lerp(Ivory, CrimsonHot, Punch).CopyWithNewOpacity(HitsAlpha), 1.0);
	Write(Hits == 1 ? TEXT("acerto") : TEXT("acertos"), { GetWide() - 72.0, 166.0 }, EFont::Body, 28.0, Gold.CopyWithNewOpacity(HitsAlpha), 1.0);
}

void AMindHud::DrawAim(const AMindHero& Hero, double Real)
{
	const FVector2D Middle(GetWide() / 2.0, 540.0);
	const FLinearColor Color = FMath::Lerp(Ivory.CopyWithNewOpacity(0.55f), CrimsonHot, Punch);
	const double Gap = 7.0 + 5.0 * Punch;
	Fill(Middle + FVector2D(-1.0, -Gap - 9.0), { 2.0, 9.0 }, Color);
	Fill(Middle + FVector2D(-1.0, Gap), { 2.0, 9.0 }, Color);
	Fill(Middle + FVector2D(-Gap - 9.0, -1.0), { 9.0, 2.0 }, Color);
	Fill(Middle + FVector2D(Gap, -1.0), { 9.0, 2.0 }, Color);
}

void AMindHud::DrawTargets(const AMindHero& Hero)
{
	for (const AMindEnemy* Enemy : GetWorld()->GetSubsystem<UMindSkirmish>()->Living)
	{
		const UMindTarget& Target = Enemy->GetTarget();
		const FVector Place = Canvas->Project(Target.GetTop() + FVector(0.0, 0.0, 22.0), false);
		if (Place.Z <= 0.0 || Target.Hp >= Target.MaxHp || FVector::Dist(Target.GetTop(), Hero.GetFeet()) > 2500.0)
		{
			continue;
		}
		constexpr double Wide = 84.0;
		const FVector2D At(Place.X / Scale - Wide / 2.0, Place.Y / Scale);
		Fill(At - FVector2D(1.5, 1.5), { Wide + 3.0, 8.0 }, Panel);
		Fill(At, { Wide * Target.Hp / Target.MaxHp, 5.0 }, CrimsonHot);
	}
}

/** Véu de sangue nas bordas: pisca ao apanhar e pulsa com pouca vida. */
void AMindHud::DrawBlood(const AMindHero& Hero, double Real)
{
	const double Life = Hero.GetHp() / Hero.GetMaxHp();
	const double Low = Life < 0.3 && Hero.IsAlive() ? 0.22 + 0.10 * FMath::Sin(FApp::GetCurrentTime() * 5.0) : 0.0;
	const double Alpha = FMath::Max(Shaken * 0.5, Low);
	if (Alpha <= 0.01)
	{
		return;
	}
	const FVector2D Size(Canvas->SizeX, Canvas->SizeY);
	const FVector2D Inset = Size * 0.24;
	const FLinearColor Rim(0.30f, 0.004f, 0.012f, Alpha);
	const FVector2D Outer[] = { { 0.0, 0.0 }, { Size.X, 0.0 }, Size, { 0.0, Size.Y } };
	const FVector2D Inner[] = { Inset, { Size.X - Inset.X, Inset.Y }, Size - Inset, { Inset.X, Size.Y - Inset.Y } };
	TArray<FCanvasUVTri> Triangles;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const int32 Next = (Side + 1) % 4;
		FCanvasUVTri& First = Triangles.AddDefaulted_GetRef();
		First.V0_Pos = Outer[Side];
		First.V1_Pos = Outer[Next];
		First.V2_Pos = Inner[Next];
		First.V0_Color = First.V1_Color = Rim;
		First.V2_Color = Rim.CopyWithNewOpacity(0.0f);
		FCanvasUVTri& Second = Triangles.AddDefaulted_GetRef();
		Second.V0_Pos = Outer[Side];
		Second.V1_Pos = Inner[Next];
		Second.V2_Pos = Inner[Side];
		Second.V0_Color = Rim;
		Second.V1_Color = Second.V2_Color = Rim.CopyWithNewOpacity(0.0f);
	}
	FCanvasTriangleItem Item(Triangles, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AMindHud::DrawFallen(const AMindHero& Hero, double Real)
{
	FallenTime = Hero.IsAlive() ? 0.0 : FallenTime + Real;
	const float Alpha = MindMath::SmoothStep(1.2, 2.4, FallenTime);
	if (Alpha > 0.0f)
	{
		Fill({ 0.0, 440.0 }, { GetWide(), 170.0 }, FLinearColor(0.0f, 0.0f, 0.0f, 0.6f * Alpha));
		Write(TEXT("Você caiu"), { GetWide() / 2.0, 456.0 }, EFont::Title, 112.0, CrimsonHot.CopyWithNewOpacity(Alpha), 0.5);
	}
}

void AMindHud::DrawHelp()
{
	double Y = 300.0;
	constexpr double Line = 33.0;
	Fill({ 40.0, Y - 16.0 }, { 430.0, Line * UE_ARRAY_COUNT(Help) + 30.0 }, Panel);
	for (const auto& [Key, What] : Help)
	{
		Write(Key, { 62.0, Y }, EFont::Body, 24.0, Gold);
		Write(What, { 200.0, Y }, EFont::Body, 24.0, Ivory);
		Y += Line;
	}
}

void AMindHud::CountFrames(double Real)
{
	FpsTime += Real;
	++FpsFrames;
	Slowest = FMath::Max(Slowest, Real);
	if (FpsTime >= 0.5)
	{
		Fps = FpsFrames / FpsTime;
		SlowestShown = Slowest;
		FpsTime = Slowest = 0.0;
		FpsFrames = 0;
	}
}
