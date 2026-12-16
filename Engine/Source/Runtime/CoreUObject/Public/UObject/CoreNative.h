// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

/*=============================================================================
	CoreNative.h: Native function lookup table.
=============================================================================*/

#pragma once

// IWYU pragma: begin_exports

#include "HAL/Platform.h"
#include "UObject/Object.h"
#include "UObject/Script.h"

class UObject;
struct FFrame;

// HAZE FIX(LV): Expose type-erased method pointers to native C++ methods
/*
* These are type-erasure templates for method pointer-to-member function pointers.
* This code is literally copied in from angelscript.h and renamed so unreal can
* generate the code needed to save these, so they can be bound to angelscript.
*/
#define ERASE_ARGUMENT_PACK(...) __VA_ARGS__
#define ERASE_NO_FUNCTION() ASAutoCaller::FReflectedFunctionPointers{nullptr, nullptr}
#define ERASE_METHOD_PTR(c,m,p,r) ASAutoCaller::GetReflectedFunctionPointers<decltype(static_cast<r(c::*)p>(&c::m)), static_cast<r(c::*)p>(&c::m)>(static_cast<r(c::*)p>(&c::m))
#define ERASE_FUNCTION_PTR(f,p,r) ASAutoCaller::GetReflectedFunctionPointers<decltype(static_cast<r(*)p>(f)), static_cast<r(*)p>(f)>(static_cast<r(*)p>(f))

class asCUnknownClass;

namespace ASAutoCaller
{
PRAGMA_DISABLE_DEPRECATION_WARNINGS

	using TMethodPtr = void(::asCUnknownClass::*)();

	template <typename T> struct TReferenceToPtr { typedef T Type; };
	template <typename T> struct TReferenceToPtr<T& > { typedef T* Type; };
	template <typename T> struct TReferenceToPtr<T&&> { typedef T* Type; };

	template<typename T>
	FORCEINLINE typename TEnableIf<TIsReferenceType<T>::Value, typename TRemoveReference<T>::Type*>::Type GetAddressIfReference(const T& Value)
	{
		return (typename TRemoveReference<T>::Type*) & Value;
	}

	template<typename T>
	FORCEINLINE typename TEnableIf<!TIsReferenceType<T>::Value, const T&>::Type GetAddressIfReference(const T& Value)
	{
		return Value;
	}

	template<typename T>
	FORCEINLINE typename TEnableIf<TIsPointer<T>::Value, T>::Type PassArgument(void* Value)
	{
		return *(T*)Value;
	}

	template<typename T>
	FORCEINLINE typename TEnableIf<!TIsPointer<T>::Value, typename TRemoveReference<T>::Type&>::Type PassArgument(void* Value)
	{
		return **(typename TRemoveReference<T>::Type**)Value;
	}

	template<typename ReturnType, typename... ParamTypes, int... TIndices>
	FORCEINLINE void IndexedFunctionCallerRaw(TFunctionPtr FunctionPtr, void** Arguments, void* ReturnValue, TIntegerSequence<int, TIndices...>)
	{
		union
		{
			TFunctionPtr Function;
			ReturnType(*Casted)(ParamTypes...);
		} CastedFunctionPtr;
		CastedFunctionPtr.Casted = nullptr;
		CastedFunctionPtr.Function = FunctionPtr;

		if constexpr (std::is_void_v<ReturnType>)
		{
			(CastedFunctionPtr.Casted)(
				(PassArgument<ParamTypes>(Arguments + TIndices))...
			);
		}
		else
		{
			new(ReturnValue) (typename TReferenceToPtr<ReturnType>::Type)(
				GetAddressIfReference<ReturnType>(
					(CastedFunctionPtr.Casted)(
						(PassArgument<ParamTypes>(Arguments + TIndices))...
						)
					)
				);
		}
	}

	template<typename ReturnType, typename... ParamTypes>
	void RedirectFunctionCallerRaw(TFunctionPtr FunctionPtr, void** Arguments, void* ReturnValue)
	{
		IndexedFunctionCallerRaw<ReturnType, ParamTypes...>(FunctionPtr, Arguments, ReturnValue, TMakeIntegerSequence<int, sizeof...(ParamTypes)>());
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename... ParamTypes, int... TIndices>
	FORCEINLINE void IndexedFunctionCallerThunk(void** Arguments, void* ReturnValue, TIntegerSequence<int, TIndices...>)
	{
		if constexpr (std::is_void_v<ReturnType>)
		{
			(FunctionPointer)(
				(PassArgument<ParamTypes>(Arguments + TIndices))...
			);
		}
		else
		{
			new(ReturnValue) (typename TReferenceToPtr<ReturnType>::Type)(
				GetAddressIfReference<ReturnType>(
					(FunctionPointer)(
						(PassArgument<ParamTypes>(Arguments + TIndices))...
						)
					)
				);
		}
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename... ParamTypes>
	void RedirectFunctionCallerThunk(TFunctionPtr FunctionPtr, void** Arguments, void* ReturnValue)
	{
		IndexedFunctionCallerThunk<FunctionPointerType, FunctionPointer, ReturnType, ParamTypes...>(Arguments, ReturnValue, TMakeIntegerSequence<int, sizeof...(ParamTypes)>());
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename ObjectType, typename... ParamTypes, int... TIndices>
	FORCEINLINE void IndexedMethodCallerThunk(void** Arguments, void* ReturnValue, TIntegerSequence<int, TIndices...>)
	{
		if constexpr (std::is_void_v<ReturnType>)
		{
			(((ObjectType*)Arguments[0])->*FunctionPointer)(
				(PassArgument<ParamTypes>(Arguments + TIndices + 1))...
			);
		}
		else
		{
			new(ReturnValue) (typename TReferenceToPtr<ReturnType>::Type)(
				GetAddressIfReference<ReturnType>(
					(((ObjectType*)Arguments[0])->*FunctionPointer)
						(
						(PassArgument<ParamTypes>(Arguments + TIndices + 1))...
						)
					)
				);
		}
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename ObjectType, typename... ParamTypes>
	void RedirectMethodCallerThunk(TFunctionPtr FunctionPtr, void** Arguments, void* ReturnValue)
	{
		IndexedMethodCallerThunk<FunctionPointerType, FunctionPointer, ReturnType, ObjectType, ParamTypes...>(Arguments, ReturnValue, TMakeIntegerSequence<int, sizeof...(ParamTypes)>());
	}

	template<typename ReturnType, typename ObjectType, typename... ParamTypes, int... TIndices>
	FORCEINLINE void IndexedMethodCallerRaw(TMethodPtr MethodPtr, void** Arguments, void* ReturnValue, TIntegerSequence<int, TIndices...>)
	{
		union
		{
			TMethodPtr Method;
			ReturnType(ObjectType::*Casted)(ParamTypes...);
		} CastedMethodPtr;
		CastedMethodPtr.Casted = nullptr;
		CastedMethodPtr.Method = MethodPtr;

		if constexpr (std::is_void_v<ReturnType>)
		{
			(((ObjectType*)Arguments[0])->*CastedMethodPtr.Casted)(
				(PassArgument<ParamTypes>(Arguments + TIndices + 1))...
			);
		}
		else
		{
			new(ReturnValue) (typename TReferenceToPtr<ReturnType>::Type)(
				GetAddressIfReference<ReturnType>(
					(((ObjectType*)Arguments[0])->*CastedMethodPtr.Casted)
						(
						(PassArgument<ParamTypes>(Arguments + TIndices + 1))...
						)
					)
				);
		}
	}

	template<typename ReturnType, typename ObjectType, typename... ParamTypes>
	void RedirectMethodCallerRaw(TMethodPtr MethodPtr, void** Arguments, void* ReturnValue)
	{
		IndexedMethodCallerRaw<ReturnType, ObjectType, ParamTypes...>(MethodPtr, Arguments, ReturnValue, TMakeIntegerSequence<int, sizeof...(ParamTypes)>());
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer>
	void StaticFunctionPointerRetriever(void* DestPtr)
	{
		FunctionPointerType SourcePtr = FunctionPointer;
		memcpy(DestPtr, &SourcePtr, sizeof(FunctionPointerType));
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer>
	void MethodPointerRetriever(void* DestPtr)
	{
		FunctionPointerType SourcePtr = FunctionPointer;
		memcpy(DestPtr, &SourcePtr, sizeof(FunctionPointerType));
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename... ParamTypes>
	constexpr FReflectedFunctionPointers GetReflectedFunctionPointers(ReturnType(*FunctionPtr)(ParamTypes...))
	{
		return FReflectedFunctionPointers{
			&StaticFunctionPointerRetriever<FunctionPointerType, FunctionPointer>,
			&RedirectFunctionCallerThunk<FunctionPointerType, FunctionPointer, ReturnType, ParamTypes...>
		};
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename... ParamTypes, typename ObjectType>
	constexpr FReflectedFunctionPointers GetReflectedFunctionPointers(ReturnType(ObjectType::*FunctionPtr)(ParamTypes...))
	{
		return FReflectedFunctionPointers{
			&MethodPointerRetriever<FunctionPointerType, FunctionPointer>,
			&RedirectMethodCallerThunk<FunctionPointerType, FunctionPointer, ReturnType, ObjectType, ParamTypes...>
		};
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename... ParamTypes, typename ObjectType>
	constexpr FReflectedFunctionPointers GetReflectedFunctionPointers(ReturnType(ObjectType::*FunctionPtr)(ParamTypes...) const)
	{
		return FReflectedFunctionPointers{
			&MethodPointerRetriever<FunctionPointerType, FunctionPointer>,
			&RedirectMethodCallerThunk<FunctionPointerType, FunctionPointer, ReturnType, ObjectType, ParamTypes...>
		};
	}

	template<typename FunctionPointerType, FunctionPointerType FunctionPointer, typename ReturnType, typename... ParamTypes, typename ObjectType>
	constexpr FReflectedFunctionPointers GetReflectedFunctionPointers(ReturnType(ObjectType::*FunctionPtr)(ParamTypes...) const&)
	{
		return FReflectedFunctionPointers{
			&MethodPointerRetriever<FunctionPointerType, FunctionPointer>,
			&RedirectMethodCallerThunk<FunctionPointerType, FunctionPointer, ReturnType, ObjectType, ParamTypes...>
		};
	}

PRAGMA_ENABLE_DEPRECATION_WARNINGS
}
// END HAZE FIX

/** The type of a native function callable by script */
typedef void (*FNativeFuncPtr)(UObject* Context, FFrame& TheStack, RESULT_DECL);

// This class is deliberately simple (i.e. POD) to keep generated code size down.
struct FNameNativePtrPair
{
	const char* NameUTF8;
	FNativeFuncPtr Pointer;
};

namespace UE::CodeGen
{
	struct FClassNativeFunction;
}

// IWYU pragma: end_exports


/** A struct that maps a string name to a native function */
struct FNativeFunctionRegistrar
{
	FNativeFunctionRegistrar(class UClass* Class, const ANSICHAR* InName, FNativeFuncPtr InPointer)
	{
		RegisterFunction(Class, InName, InPointer);
	}
	static COREUOBJECT_API void RegisterFunction(class UClass* Class, const ANSICHAR* InName, FNativeFuncPtr InPointer);
	// overload for types generated from blueprints, which can have unicode names:
	static COREUOBJECT_API void RegisterFunction(class UClass* Class, const WIDECHAR* InName, FNativeFuncPtr InPointer);

#if !UE_WITH_CONSTINIT_UOBJECT
	static COREUOBJECT_API void RegisterFunctions(class UClass* Class, TConstArrayView<UE::CodeGen::FClassNativeFunction> InFunctions);
	static COREUOBJECT_API void RegisterFunctions(class UClass* Class, const FNameNativePtrPair* InArray, int32 NumFunctions);
#endif // !UE_WITH_CONSTINIT_UOBJECT
};
