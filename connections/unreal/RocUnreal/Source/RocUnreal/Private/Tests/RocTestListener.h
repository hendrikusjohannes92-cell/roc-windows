// A listener for the tests: what a Blueprint bound to On Message would be.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RocTestListener.generated.h"

UCLASS()
class URocTestListener : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void Handle(const TArray<double>& Numbers, const TArray<FString>& Texts)
	{
		LastNumbers = Numbers;
		LastTexts = Texts;
		++Count;
	}

	TArray<double> LastNumbers;
	TArray<FString> LastTexts;
	int32 Count = 0;
};
