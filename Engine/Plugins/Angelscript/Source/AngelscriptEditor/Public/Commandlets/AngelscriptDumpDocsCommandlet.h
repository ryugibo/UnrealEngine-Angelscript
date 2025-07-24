#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "AngelscriptDumpDocsCommandlet.generated.h"

UCLASS()
class UAngelscriptDumpDocsCommandlet : public UCommandlet
{
	GENERATED_BODY()

	//~ Begin UCommandlet Interface
public:
	virtual int32 Main(const FString& Params) override;
	//~ End UCommandlet Interface
};
