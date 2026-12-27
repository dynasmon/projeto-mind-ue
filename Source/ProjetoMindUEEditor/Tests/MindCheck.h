#pragma once

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Tests/MindLeaves.h"

/** Base dos testes que comparam assets e nível com os JSON: junta os erros, cada um com o nome do que estava sendo conferido. */
class FMindCheck
{
public:
	/**
	 * Teste do teste: troca um valor do JSON por vez e confere de novo. `Check` tem de reclamar todas as vezes.
	 * `Skip` diz quais valores não têm o que conferir. Devolve quantos foram trocados.
	 */
	int32 TryEachValue(FAutomationTestBase& Test, const FString& What, const FMindLeaves& Intact, TFunctionRef<void(const FMindLeaves&)> Check, TFunctionRef<bool(const FString&)> Skip)
	{
		int32 Changed = 0;
		for (const FString& Key : Intact.Keys())
		{
			if (Skip(Key))
			{
				continue;
			}
			FMindLeaves Wrong = Intact;
			Wrong.Corrupt(Key);
			Errors.Reset();
			Check(Wrong);
			if (Errors.IsEmpty())
			{
				Test.AddError(FString::Printf(TEXT("%s: trocar %s não foi percebido"), *What, *Key));
			}
			++Changed;
		}
		return Changed;
	}

	void Report(FAutomationTestBase& Test) const
	{
		for (const FString& Error : Errors)
		{
			Test.AddError(Error);
		}
	}

	TArray<FString> Errors;
	int32 NumValues = 0;
	int32 NumSkipped = 0;

protected:
	void Fail(const FString& Reason) { Errors.Add(Name + TEXT(": ") + Reason); }

	void True(const FString& What, bool bValue)
	{
		if (!bValue)
		{
			Fail(What);
		}
	}

	void Same(const FString& What, const FString& Actual, const FString& Expected)
	{
		if (Actual != Expected)
		{
			Fail(FString::Printf(TEXT("%s: %s, esperado %s"), *What, *Actual, *Expected));
		}
	}

	void Near(const FString& What, double Actual, double Expected, double Tolerance)
	{
		if (!(FMath::Abs(Actual - Expected) <= Tolerance))
		{
			Fail(FString::Printf(TEXT("%s: %.6g, esperado %.6g"), *What, Actual, Expected));
		}
	}

	void Near(const FString& What, const FVector& Actual, const FVector& Expected, double Tolerance)
	{
		if (!Actual.Equals(Expected, Tolerance))
		{
			Fail(FString::Printf(TEXT("%s: %s, esperado %s"), *What, *Actual.ToString(), *Expected.ToString()));
		}
	}

	/** Componente por componente: comparar só o ângulo deixaria passar um quaternion fora do tamanho. */
	void Near(const FString& What, const FQuat& Actual, const FQuat& Expected, double Tolerance)
	{
		if (!Actual.Equals(Expected, Tolerance))
		{
			Fail(FString::Printf(TEXT("%s: %s, esperado %s"), *What, *Actual.ToString(), *Expected.ToString()));
		}
	}

	void Near(const FString& What, const FLinearColor& Actual, const FLinearColor& Expected, double Tolerance)
	{
		if (!Actual.Equals(Expected, float(Tolerance)))
		{
			Fail(FString::Printf(TEXT("%s: %s, esperado %s"), *What, *Actual.ToString(), *Expected.ToString()));
		}
	}

	/** Conta o que foi conferido e reclama do que sobrou. */
	void Finish(const FMindLeaves& Leaves)
	{
		NumValues += Leaves.NumTaken();
		for (const FString& Problem : Leaves.Problems())
		{
			Fail(Problem);
		}
	}

	/** O que está sendo conferido agora. */
	FString Name;
};
