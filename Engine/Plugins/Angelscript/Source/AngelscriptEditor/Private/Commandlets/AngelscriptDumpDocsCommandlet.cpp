#include "Commandlets/AngelscriptDumpDocsCommandlet.h"
#include "AngelscriptManager.h"
#include "AngelscriptDocs.h"

int32 UAngelscriptDumpDocsCommandlet::Main(const FString& Params)
{
	FAngelscriptDocs::DumpDocumentation(FAngelscriptManager::Get().GetScriptEngine());
	return 0;
}
