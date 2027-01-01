#include "UI/MindLessonBoard.h"

#include "Audio/MindAudio.h"
#include "Core/MindLessons.h"
#include "Core/MindMatch.h"
#include "Core/MindMath.h"
#include "Core/MindOptions.h"
#include "Engine/World.h"
#include "Player/MindHero.h"
#include "UI/MindInk.h"
#include "UI/MindKeys.h"
#include "UI/MindPainter.h"

using namespace MindInk;

namespace
{
	constexpr int32 MostRows = 4;
	constexpr double RowStep = 36.0;
	constexpr double LetterSize = 26.0;
	constexpr double KeyLetter = 19.0;
	/** Segundos riscada antes de sumir, e quanto o risco leva para atravessar o texto. */
	constexpr double DoneTime = 1.3;
	constexpr double StrikeTime = 0.25;
	constexpr double BarWide = 300.0;

	/** As teclas de cada lição. As que dependem só de lutar bem não têm nenhuma. */
	TArray<FString> GetKeys(FName Lesson, bool bPad)
	{
		static const TMap<FName, TArray<FName>> Actions = {
			{ TEXT("combo"), { TEXT("Attack") } }, { TEXT("dash"), { TEXT("Dash") } }, { TEXT("starter"), { TEXT("Dash"), TEXT("Attack") } }, { TEXT("shoot"), { TEXT("Shoot") } }, { TEXT("launch"), { TEXT("Skill1") } },
			{ TEXT("juggle"), { TEXT("Attack"), TEXT("Shoot") } }, { TEXT("wave"), { TEXT("SkillQ") } }, { TEXT("double"), { TEXT("Jump"), TEXT("Jump") } }, { TEXT("wall"), { TEXT("Jump") } }, { TEXT("special"), { TEXT("Special") } },
			{ TEXT("m_combo"), { TEXT("Attack") } }, { TEXT("m_starter"), { TEXT("Dash"), TEXT("Attack") } }, { TEXT("m_shoot"), { TEXT("Shoot") } }, { TEXT("m_focus"), { TEXT("WeaponNext") } } };
		if (Lesson == TEXT("move"))
		{
			return MindKeys::GetMoveLabels(bPad);
		}
		TArray<FString> Keys;
		if (const TArray<FName>* Found = Actions.Find(Lesson))
		{
			for (const FName Action : *Found)
			{
				Keys.Add(MindKeys::GetLabel(Action, bPad));
			}
		}
		return Keys;
	}
}

void FMindLessonBoard::Listen()
{
	UMindLessons& Lessons = UMindLessons::Get(*Hero.GetWorld());
	Lessons.OnDone.AddSP(this, &FMindLessonBoard::HandleDone);
	Lessons.OnReset.AddSP(this, &FMindLessonBoard::Restart);
	Restart();
}

bool FMindLessonBoard::IsOn() const
{
	return MindOptions::Get().bGameTraining && UMindMatch::Get(*Hero.GetWorld()).GetScene() == EMindScene::Practice;
}

void FMindLessonBoard::HandleDone(FName Id)
{
	FRow* Row = Rows.FindByPredicate([Id](const FRow& Each) { return Each.Id == Id; });
	if (Row && IsOn())
	{
		Row->DoneAge = 0.0;
		Hero.GetWorld()->GetSubsystem<UMindAudio>()->Play(TEXT("task"));
	}
}

void FMindLessonBoard::Fill()
{
	const UMindLessons& Lessons = UMindLessons::Get(*Hero.GetWorld());
	for (const FMindTask& Task : Lessons.GetTasks())
	{
		if (Rows.Num() < MostRows && !Lessons.IsDone(Task.Id) && !Rows.ContainsByPredicate([&](const FRow& Row) { return Row.Id == Task.Id; }))
		{
			Rows.Add({ .Id = Task.Id, .Text = Task.Text.ToString(), .Line = Rows.Num() + 0.6 });
		}
	}
}

void FMindLessonBoard::Restart()
{
	Class = Hero.GetHeroClass();
	Rows.Reset();
	Fill();
}

void FMindLessonBoard::Advance(double Delta)
{
	if (Class != Hero.GetHeroClass())
	{
		Restart();
	}
	for (int32 Index = 0; Index < Rows.Num(); ++Index)
	{
		FRow& Row = Rows[Index];
		Row.DoneAge += Row.DoneAge >= 0.0 ? Delta : 0.0;
		Row.Line = MindMath::Approach(Row.Line, static_cast<double>(Index), 10.0, Delta);
		Row.Alpha = MindMath::MoveToward(Row.Alpha, Row.DoneAge < DoneTime ? 1.0 : 0.0, 4.0 * Delta);
		// as que foram cumpridas com o painel desligado também saem
		const bool bMissed = Row.DoneAge < 0.0 && UMindLessons::Get(*Hero.GetWorld()).IsDone(Row.Id);
		if (bMissed || (Row.DoneAge >= DoneTime && Row.Alpha <= 0.0))
		{
			Rows.RemoveAt(Index--);
			Fill();
		}
	}
}

TArray<FName> FMindLessonBoard::GetShown() const
{
	TArray<FName> Shown;
	for (const FRow& Row : Rows)
	{
		Shown.Add(Row.Id);
	}
	return Shown;
}

void FMindLessonBoard::DrawRow(FMindPainter& Painter, const FRow& Row) const
{
	const bool bDone = Row.DoneAge >= 0.0;
	const double Y = 78.0 + Row.Line * RowStep;
	const FLinearColor Color = Clear(bDone ? Kit().Moss : Kit().Text, Row.Alpha);
	Painter.Picture(bDone ? TEXT("gem_on") : TEXT("gem_off"), { -3.0, Y - 21.0 }, { 26.0, 26.0 }, White(Row.Alpha));
	Painter.Write(Row.Text, { 30.0, Y }, { .Font = EMindFont::Body, .Size = LetterSize, .Color = Color, .Outline = 2.0, .OutlineColor = Black(0.5 * Row.Alpha) });
	double X = 30.0 + Painter.Measure(Row.Text, EMindFont::Body, LetterSize) + 12.0;
	for (const FString& Key : GetKeys(Row.Id, bPad))
	{
		const double Wide = Painter.GetKeyWidth(Key, KeyLetter);
		Painter.Key(Key, { X, Y - 21.0 }, { Wide, 27.0 }, KeyLetter, Row.Alpha);
		X += Wide + 6.0;
	}
	if (bDone)
	{
		Painter.Line({ 26.0, Y - 8.0 }, { 26.0 + (X - 34.0) * FMath::Min(Row.DoneAge / StrikeTime, 1.0), Y - 8.0 }, Clear(Color, 0.8 * Row.Alpha), 1.6);
	}
}

void FMindLessonBoard::Draw(FMindPainter& Painter) const
{
	if (Rows.IsEmpty() || !IsOn())
	{
		return;
	}
	const UMindLessons& Lessons = UMindLessons::Get(*Hero.GetWorld());
	const int32 Count = Lessons.CountDone();
	const int32 Total = Lessons.GetTasks().Num();
	const FMindPainter::FAt Here(Painter, { 48.0, 40.0 });
	Painter.Shade({ -210.0, -150.0 }, { 820.0, 470.0 });
	Painter.Write(TEXT("Treino"), { 0.0, 26.0 }, { .Font = EMindFont::Strong, .Size = 36.0, .Color = Kit().Ivory, .Outline = 2.0 });
	Painter.Write(FString::Printf(TEXT("%d/%d"), Count, Total), { Painter.Measure(TEXT("Treino"), EMindFont::Strong, 36.0) + 16.0, 26.0 }, { .Font = EMindFont::Number, .Size = 25.0, .Color = Kit().Gold, .Outline = 2.0 });
	Painter.Fade({ 0.0, 42.0 }, { 330.0, 42.0 }, Clear(Kit().Gold, 0.55), Clear(Kit().Gold, 0.0), 1.4);
	const double Tip = BarWide * Count / Total;
	if (Count > 0)
	{
		Painter.Shape(TArray<FVector2D>{ { 0.0, 40.0 }, { Tip, 41.0 }, { Tip, 43.0 }, { 0.0, 44.0 } }, Kit().CrimsonHot);
	}
	Painter.Picture(TEXT("gem_on"), { Tip - 13.0, 29.0 }, { 26.0, 26.0 });
	for (const FRow& Row : Rows)
	{
		DrawRow(Painter, Row);
	}
}
