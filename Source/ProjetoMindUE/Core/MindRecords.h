#pragma once

#include "CoreMinimal.h"

/** A melhor partida num portão. */
struct FMindRecord
{
	/** Hordas vencidas. */
	int32 Waves = 0;
	bool bWon = false;
	double Seconds = 0.0;
	/** O maior combo de todas as partidas, e não só da melhor. */
	int32 Combo = 0;
};

/** Os recordes de cada dificuldade, guardados com as opções do jogador (scripts/core/settings.gd, record_run). */
namespace MindRecords
{
	/** Nada se o portão ainda não foi desafiado. */
	PROJETOMINDUE_API TOptional<FMindRecord> Get(int32 Level);
	/** Uma partida terminou: fica a melhor. */
	PROJETOMINDUE_API void Add(int32 Level, const FMindRecord& Run);

	/** Vencer vale mais que perder; depois, mais hordas; e, entre as vencidas, menos tempo. */
	PROJETOMINDUE_API FMindRecord Merge(const TOptional<FMindRecord>& Old, const FMindRecord& Run);
	PROJETOMINDUE_API TOptional<FMindRecord> Parse(const FString& Text);
	PROJETOMINDUE_API FString Print(const FMindRecord& Record);
}
