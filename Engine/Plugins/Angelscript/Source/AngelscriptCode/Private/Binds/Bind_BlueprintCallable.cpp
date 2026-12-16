#include "AngelscriptBinds.h"
#include "AngelscriptManager.h"
#include "AngelscriptType.h"
#include "AngelscriptDocs.h"

#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

#include "Helper_FunctionSignature.h"

extern void RegisterBlueprintEventByScriptName(UClass* Class, const FString& ScriptName, UFunction* Function);

// Bind a native function to angelscript, provided all
// argument and return types are known as FAngelscriptTypes.
static const FName NAME_Function_NotInAngelscript("NotInAngelscript");
static const FName NAME_Function_BlueprintInternalUseOnly("BlueprintInternalUseOnly");
static const FName NAME_Function_UsableInAngelscript("UsableInAngelscript");
void BindBlueprintCallable(
	const FAngelscriptTypeUsage& InType,
	UFunction* Function,
	FAngelscriptMethodBind& DBBind
#if !AS_USE_BIND_DB
	, const TCHAR* OverrideName
#endif
)
{
#if !AS_USE_BIND_DB
	// Don't bind functions that aren't native
	if (!Function->HasAnyFunctionFlags(FUNC_Native))
		return;

	// Specifically excluded functions are not bound
	if (Function->HasMetaData(NAME_Function_NotInAngelscript))
		return;

	// BlueprintInternalUseOnly functions are not bound
	if (Function->HasMetaData(NAME_Function_BlueprintInternalUseOnly) && !Function->HasMetaData(NAME_Function_UsableInAngelscript))
		return;
#endif

	UClass* OwningClass = CastChecked<UClass>(Function->GetOuter());
	auto* FuncInMap = OwningClass->ASReflectedFunctionPointers.Find(Function->GetFName());

	// Don't bind functions without a native pointer
	if (FuncInMap == nullptr)
		return;
	if (FuncInMap->CallerPtr == nullptr)
		return;

#if AS_USE_BIND_DB
	FAngelscriptFunctionSignature Signature;
	Signature.InitFromDB(InType, Function, DBBind, /* bInitTypes= */ false);

#elif !AS_USE_BIND_DB
	FAngelscriptFunctionSignature Signature(InType, Function, OverrideName);

	// Don't bind things that have types that are unknown to us
	if (!Signature.bAllTypesValid)
		return;
#endif

	FASBindFunctionPointers FunctionPointers;
	FunctionPointers.FunctionCaller = asFunctionCaller((asFunctionCaller::FunctionCallerPtr)FuncInMap->CallerPtr);

	if (Function->HasAnyFunctionFlags(FUNC_Static))
	{
		// Static functions have a pointer to a retriever function in the map
		void* RawFuncPtr = nullptr;
		FuncInMap->FunctionPointerOrRetriever(&RawFuncPtr);
		FunctionPointers.FunctionPointer = asFUNCTION(RawFuncPtr);
	}
	else
	{
		// Member methods have a pointer to a retriever function in the map
		FuncInMap->FunctionPointerOrRetriever(&FunctionPointers.FunctionPointer);
		FunctionPointers.FunctionPointer.flag = 3;
	}

	// Actually bind into angelscript engine
	if (Signature.TargetType == FAngelscriptFunctionSignature::EBindTargetType::Method)
	{
		// Member methods should be bound as THISCALL
		int FunctionId = FAngelscriptBinds::BindMethodDirect(
			InType.GetAngelscriptTypeName(),
			Signature.Declaration, FunctionPointers.FunctionPointer, asCALL_THISCALL, FunctionPointers);
		Signature.ModifyScriptFunction(FunctionId);
	}
	else if (Signature.TargetType == FAngelscriptFunctionSignature::EBindTargetType::GlobalFunction)
	{
		// Static functions should be bound as a global function in a namespace
		FAngelscriptBinds::FNamespace ns(Signature.ClassName);
		int FunctionId = FAngelscriptBinds::BindGlobalFunction(Signature.Declaration, FunctionPointers);
		Signature.ModifyScriptFunction(FunctionId);
	}
	else if (Signature.TargetType == FAngelscriptFunctionSignature::EBindTargetType::MixinMethod)
	{
		// This is a static function converted through mixin to a script member function
		int FunctionId = FAngelscriptBinds::BindMethodDirect(
			Signature.ClassName,
			Signature.Declaration, FunctionPointers.FunctionPointer,
			asCALL_CDECL_OBJFIRST, FunctionPointers);
		Signature.ModifyScriptFunction(FunctionId);
	}
	else if (Signature.TargetType == FAngelscriptFunctionSignature::EBindTargetType::MixinConstructor)
	{
		// This is a static function converted through mixin to a script member function
		int FunctionId = FAngelscriptBinds::BindBehaviourDirect(
			Signature.ClassName, asEBehaviours::asBEHAVE_CONSTRUCT,
			Signature.Declaration, FunctionPointers.FunctionPointer,
			asCALL_CDECL_OBJFIRST, FunctionPointers);
		Signature.ModifyScriptFunction(FunctionId);
	}
	else if (Signature.TargetType == FAngelscriptFunctionSignature::EBindTargetType::MixinImplicitConstructor)
	{
		// This is a static function converted through mixin to a script member function
		int FunctionId = FAngelscriptBinds::BindBehaviourDirect(
			Signature.ClassName, asEBehaviours::asBEHAVE_CONSTRUCT,
			Signature.Declaration, FunctionPointers.FunctionPointer,
			asCALL_CDECL_OBJFIRST, FunctionPointers);
		Signature.ModifyScriptFunction(FunctionId);
		FAngelscriptBinds::MarkAsImplicitConstructor();
	}
	else if (Signature.TargetType == FAngelscriptFunctionSignature::EBindTargetType::GlobalScopeFunction)
	{
		// Some functions have a meta tag to put them in global scope
		int GlobalFunctionId = FAngelscriptBinds::BindGlobalFunction(Signature.Declaration, FunctionPointers);
		Signature.ModifyScriptFunction(GlobalFunctionId);
	}
	else
	{
		checkf(false, TEXT("Unknown bind target type"));
		return;
	}

#if AS_CAN_GENERATE_JIT
#if AS_USE_BIND_DB
	SCRIPT_NATIVE_UFUNCTION(Function, FPackageName::ObjectPathToObjectName(DBBind.UnrealPath), Signature.bTrivial);
#else
	SCRIPT_NATIVE_UFUNCTION(Function, Function->GetName(), Signature.bTrivial);
#endif
#endif

#if !AS_USE_BIND_DB
	Signature.WriteToDB(DBBind);
#endif
}