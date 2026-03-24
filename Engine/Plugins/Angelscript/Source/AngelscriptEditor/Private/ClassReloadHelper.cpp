#include "ClassReloadHelper.h"
#include "AngelscriptManager.h"

#include "Serialization/ArchiveReplaceObjectRef.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/StructureEditorUtils.h"
#include "BlueprintCompilationManager.h"
#include "K2Node.h"
#include "K2Node_Event.h"
#include "K2Node_MacroInstance.h"
#include "Kismet2/ReloadUtilities.h"
#include "IPlacementModeModule.h"

#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "ActorFactories/ActorFactoryVolume.h"
#include "Engine/DataAsset.h"

// The new unreal reload system is not yet up to providing for AS reloads (for example, it does not deal well with changing UFunction definitions)
// However, you can try it out with this CVar and hopefully at some point it can replace the hacked-together mess using the old reloader.
static int32 GAngelscriptUseUnrealReload = 0;
static FAutoConsoleVariableRef CVar_AngelscriptUseUnrealReload(TEXT("angelscript.UseUnrealReload"), GAngelscriptUseUnrealReload, TEXT(""));

void FClassReloadHelper::FReloadState::PerformReinstance()
{
	// We never go into the reinstance path in an initial compile, there's no point
	if (!FAngelscriptManager::Get().bIsInitialCompileFinished)
		return;

	if (GAngelscriptUseUnrealReload == 0)
	{
		TArray<UBlueprint*> DependencyBPs;
		TArray<UK2Node*> AllNodes;

		// Go through all blueprints and find any that are using a struct
		// or delegate that we have replaced, and change their pins
		// to point to the new ones instead.
		{
			TMap<UObject*, UObject*> ClassReplaceList;
			for (auto& Elem : ReloadClasses)
				ClassReplaceList.Add(Elem.Key, Elem.Value);
			for (auto& Elem : ReloadStructs)
				ClassReplaceList.Add(Elem.Key, Elem.Value);

			auto ReplacePinType = [&](FEdGraphPinType& PinType) -> bool
			{
				if (PinType.PinCategory == UEdGraphSchema_K2::PC_Struct)
				{
					UScriptStruct* Struct = Cast<UScriptStruct>(PinType.PinSubCategoryObject.Get());
					if (Struct == nullptr)
						return false;

					UScriptStruct** NewStruct = ReloadStructs.Find(Struct);
					if (NewStruct == nullptr)
						return false;

					PinType.PinSubCategoryObject = *NewStruct;
					return true;
				}
				else if (PinType.PinCategory == UEdGraphSchema_K2::PC_Enum || PinType.PinCategory == UEdGraphSchema_K2::PC_Byte)
				{
					if (ReloadEnums.Contains((UEnum*)PinType.PinSubCategoryObject.Get()))
						return true;
					else
						return false;
				}
				else
				{
					return false;
				}
			};

			for (TObjectIterator<UBlueprint> BlueprintIt; BlueprintIt; ++BlueprintIt)
			{
				UBlueprint* BP = *BlueprintIt;

				AllNodes.Reset();
				FBlueprintEditorUtils::GetAllNodesOfClass(BP, AllNodes);

				bool bHasDependency = false;
				for (UK2Node* Node : AllNodes)
				{
					TArray<UStruct*> Dependencies;
					if (Node->HasExternalDependencies(&Dependencies))
					{
						for (UStruct* Struct : Dependencies)
						{
							if (ReloadClasses.Contains((UClass*)Struct))
								bHasDependency = true;
							if (ReloadStructs.Contains((UScriptStruct*)Struct))
								bHasDependency = true;

							if (bHasDependency)
								break;
						}
					}

					for (auto* Pin : Node->Pins)
					{
						bHasDependency |= ReplacePinType(Pin->PinType);
					}

					if (auto* EditableBase = Cast<UK2Node_EditablePinBase>(Node))
					{
						for (auto Desc : EditableBase->UserDefinedPins)
						{
							bHasDependency |= ReplacePinType(Desc->PinType);
						}
					}

					if (auto* Event = Cast<UK2Node_Event>(Node))
					{
						if (auto* Function = Event->GetTiedSignatureFunction())
						{
							if (auto* DelegateFunction = Cast<UDelegateFunction>(Function))
							{
								if (NewDelegates.Contains(DelegateFunction) || ReloadDelegates.Contains(DelegateFunction))
								{
									bHasDependency = true;
								}
							}
							else if (ReloadClasses.Contains(Function->GetOwnerClass()))
							{
								bHasDependency = true;
							}
						}
					}

					if (auto* MacroInst = Cast<UK2Node_MacroInstance>(Node))
					{
						bHasDependency |= ReplacePinType(MacroInst->ResolvedWildcardType);
					}
				}

				for (auto& Variable : BP->NewVariables)
				{
					bHasDependency |= ReplacePinType(Variable.VarType);
				}

				// Check if the blueprint references any of our replacing classes at all
				FArchiveReplaceObjectRef<UObject> ReplaceObjectArch(
					BP, ClassReplaceList,
					EArchiveReplaceObjectFlags::IgnoreOuterRef | EArchiveReplaceObjectFlags::IgnoreArchetypeRef);
				if (ReplaceObjectArch.GetCount())
					bHasDependency = true;

				if (bHasDependency)
					DependencyBPs.Add(BP);
			}

			for (auto& Struct : ReloadStructs)
			{
				FStructureEditorUtils::BroadcastPreChange(Struct.Key);

				// Update struct pointers in DataTable with newly generated replacements.
				TArray<UDataTable*> Tables = GetTablesDependentOnStruct(Struct.Key);
				for (UDataTable* Table : Tables)
				{
					Table->RowStruct = Struct.Value;
				}
			}
		}

		// Do a full-on garbage collection step to make sure old stuff is gone
		// before we start reinstancing things we no longer need.
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);

		extern UNREALED_API TMap<UObject*, UObject*> GAngelscriptAdditionalReplacementObjects;
		for (auto& Elem : ReloadStructs)
		{
			if (Elem.Key != nullptr)
				GAngelscriptAdditionalReplacementObjects.Add(Elem.Key, Elem.Value);
		}
		for (auto& Elem : ReloadDelegates)
		{
			if (Elem.Key != nullptr)
				GAngelscriptAdditionalReplacementObjects.Add(Elem.Key, Elem.Value);
		}
		for (auto& Elem : ReloadAssets)
		{
			if (Elem.Key != nullptr)
				GAngelscriptAdditionalReplacementObjects.Add(Elem.Key, Elem.Value);
		}

		// Call into unreal's standard reinstancing system to
		// actually recreate objects using the old classes.
		FDelegateHandle ReinstanceHandle = FCoreUObjectDelegates::OnObjectsReinstanced.AddStatic(&FClassReloadHelper::HandleObjectReinstancing);
		FBlueprintCompilationManager::ReparentHierarchies(ReloadClasses);
		FCoreUObjectDelegates::OnObjectsReinstanced.Remove(ReinstanceHandle);

		GAngelscriptAdditionalReplacementObjects.Reset();

		// Do a full-on garbage collection step to make sure old stuff is gone
		// by the time we recompile blueprints below.
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);

		// Make sure all blueprints that had dependencies to structs or delegates
		// are now properly recompiled.
		if (DependencyBPs.Num() != 0)
		{
			TSet<UClass*> NewlyCreatedClasses;
			for (auto& Elem : ReloadClasses)
				NewlyCreatedClasses.Add(Elem.Value);
			TSet<UScriptStruct*> NewlyCreatedStructs;
			for (auto& Elem : ReloadStructs)
				NewlyCreatedStructs.Add(Elem.Value);

			// Refresh nodes in blueprint graphs that depend on stuff we've reloaded.
			// If we don't do this then we will get errors until the nodes are manually refreshed!
			auto RefreshRelevantNodesInBP = [&](UBlueprint* BP)
			{
				AllNodes.Reset();
				FBlueprintEditorUtils::GetAllNodesOfClass(BP, AllNodes);

				auto CheckRefresh = [&](FEdGraphPinType& PinType) -> bool
				{
					if (PinType.PinCategory == UEdGraphSchema_K2::PC_Struct)
					{
						UScriptStruct* Struct = Cast<UScriptStruct>(PinType.PinSubCategoryObject.Get());
						return NewlyCreatedStructs.Contains(Struct);
					}
					else if (PinType.PinCategory == UEdGraphSchema_K2::PC_Enum || PinType.PinCategory == UEdGraphSchema_K2::PC_Byte)
					{
						if (ReloadEnums.Contains((UEnum*)PinType.PinSubCategoryObject.Get()))
							return true;
						else
							return false;
					}
					else
					{
						return false;
					}
				};

				for (UK2Node* Node : AllNodes)
				{
					TArray<UStruct*> Dependencies;
					bool bShouldRefresh = false;

					if (Node->HasExternalDependencies(&Dependencies))
					{
						for (UStruct* Struct : Dependencies)
						{
							if (NewlyCreatedClasses.Contains((UClass*)Struct))
							{
								bShouldRefresh = true;
								break;
							}
							if (NewlyCreatedStructs.Contains((UScriptStruct*)Struct))
							{
								bShouldRefresh = true;
								break;
							}
						}
					}

					if (NewlyCreatedStructs.Num() != 0 && !bShouldRefresh)
					{
						for (auto* Pin : Node->Pins)
						{
							bShouldRefresh |= CheckRefresh(Pin->PinType);
						}
					}

					if (auto* EditableBase = Cast<UK2Node_EditablePinBase>(Node))
					{
						for (auto Desc : EditableBase->UserDefinedPins)
						{
							bShouldRefresh |= CheckRefresh(Desc->PinType);
						}
					}

					if (auto* Event = Cast<UK2Node_Event>(Node))
					{
						if (auto* Function = Event->GetTiedSignatureFunction())
						{
							if (auto* DelegateFunction = Cast<UDelegateFunction>(Function))
							{
								if (NewDelegates.Contains(DelegateFunction) || ReloadDelegates.Contains(DelegateFunction))
								{
									bShouldRefresh = true;
								}
							}
							else if (NewlyCreatedClasses.Contains(Function->GetOwnerClass()))
							{
								bShouldRefresh = true;
							}
						}
					}

					if (auto* MacroInst = Cast<UK2Node_MacroInstance>(Node))
					{
						bShouldRefresh |= CheckRefresh(MacroInst->ResolvedWildcardType);
					}

					if (bShouldRefresh)
					{
						const UEdGraphSchema* Schema = Node->GetGraph()->GetSchema();
						Schema->ReconstructNode(*Node, true);
					}
				}
			};

			// Trigger a compile of all blueprints that we detected dependencies to our class in
			for (UBlueprint* BP : DependencyBPs)
			{
				RefreshRelevantNodesInBP(BP);
				FBlueprintCompilationManager::QueueForCompilation(BP);
			}

			FBlueprintCompilationManager::FlushCompilationQueueAndReinstance();

			// Call PostEditChange on any actor instances of the recompiled blueprints.
			// The blueprint editor does this when recompiling a blueprint, and it's needed
			// to update certain actor state such as animations.
			for (UBlueprint* BP : DependencyBPs)
				FBlueprintEditorUtils::PostEditChangeBlueprintActors(BP, false);
		}

		for (auto& Struct : ReloadStructs)
		{
			FStructureEditorUtils::BroadcastPostChange(Struct.Value);
		}
	}
	else
	{
		// Do a full-on garbage collection step to make sure old stuff is gone
		// before we start reinstancing things we no longer need.
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, true);

		// Call into unreal's standard reinstancing system to
		// actually recreate objects using the old classes.
		auto Reload = new FReload(EActiveReloadType::Reinstancing, TEXT("Angelscript"), *GLog);

		for (auto& ReloadInfo : ReloadStructs)
			Reload->NotifyChange(ReloadInfo.Value, ReloadInfo.Key);
		for (auto& ReloadInfo : ReloadClasses)
			Reload->NotifyChange(ReloadInfo.Value, ReloadInfo.Key);
		for (UEnum* ReloadEnum : ReloadEnums)
			Reload->NotifyChange(ReloadEnum, ReloadEnum);

		Reload->Reinstance();
		Reload->Finalize();
		delete Reload;
	}

	// We want to force-update all the property editing UI now that we've done this reload.
	//  The easiest way to do that is to send this NotifyCustomizationModuleChanged, since
	//  all this does is a refresh on the UI, but there's no separate 'force refresh'.
	FPropertyEditorModule* PropertyModule = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor");
	if (PropertyModule)
		PropertyModule->NotifyCustomizationModuleChanged();

	// If we've created any new volumes, we want to make sure they have actor factories
	TArray<UClass*> NewVolumeClasses;
	for (UClass* NewClass : NewClasses)
	{
		if (NewClass != nullptr && NewClass->IsChildOf(AVolume::StaticClass()))
			NewVolumeClasses.Add(NewClass);
	}

	// If we reparented an existing class to be a volume now, we also need to create a volume actor factory for it
	for (auto ReloadElem : ReloadClasses)
	{
		UClass* OldClass = ReloadElem.Key;
		const bool bOldClassIsVolume = OldClass->IsChildOf(AVolume::StaticClass());
		UClass* NewClass = ReloadElem.Value;
		const bool bNewClassIsVolume = NewClass->IsChildOf(AVolume::StaticClass());

		if (bNewClassIsVolume && !bOldClassIsVolume)
		{
			// Create a volume actor factory for the new class
			NewVolumeClasses.Add(NewClass);
		}
		else if (!bNewClassIsVolume && bOldClassIsVolume)
		{
			// Delete the volume actor factory for the class that is no longer a volume
			for (int i = 0, Count = GEditor->ActorFactories.Num(); i < Count; ++i)
			{
				if (GEditor->ActorFactories[i]->NewActorClass == OldClass || GEditor->ActorFactories[i]->NewActorClass == NewClass)
				{
					GEditor->ActorFactories.RemoveAt(i);
					--i; --Count;
				}
			}
		}
	}

	if (NewVolumeClasses.Num() != 0)
	{
		TArray<UClass*> VolumeFactoryClasses;

		// Find all actor factories we use for volumes
		for (TObjectIterator<UClass> ObjectIt; ObjectIt; ++ObjectIt)
		{
			UClass* TestClass = *ObjectIt;
			if (TestClass->IsChildOf(UActorFactoryVolume::StaticClass()) && !TestClass->HasAnyClassFlags(CLASS_Abstract))
				VolumeFactoryClasses.Add(TestClass);
		}

		// Generate factories for the volume actor we just created
		for (UClass* VolumeFactoryClass : VolumeFactoryClasses)
		{
			for (UClass* VolumeClass : NewVolumeClasses)
			{
				UActorFactory* NewFactory = NewObject<UActorFactory>(GetTransientPackage(), VolumeFactoryClass);
				check(NewFactory);
				NewFactory->NewActorClass = VolumeClass;
				GEditor->ActorFactories.Add(NewFactory);
			}
		}
	}

	// Refresh actions for enums
	auto& Database = FBlueprintActionDatabase::Get();
	for (UEnum* ChangedEnum : ReloadEnums)
		Database.RefreshAssetActions(ChangedEnum);
	for (UEnum* ChangedEnum : NewEnums)
		Database.RefreshAssetActions(ChangedEnum);

	// If we added any new classes, reflesh the placement mode list so the actors are added right away
	if (NewClasses.Num() != 0)
	{
		IPlacementModeModule::Get().OnAllPlaceableAssetsChanged().Broadcast();
		IPlacementModeModule::Get().OnPlaceableItemFilteringChanged().Broadcast();
	}

	// Refresh struct hierarchy dropdowns if any structs were reloaded
	if (!ReloadStructs.IsEmpty())
	{
		extern STRUCTVIEWER_API void AS_RefreshStructHierarchy();
		AS_RefreshStructHierarchy();
	}
}

void FClassReloadHelper::HandleObjectReinstancing(const TMap<UObject*, UObject*>& ReinstancedObjects)
{
	// Workaround to replace references to open assets in the asset editor subsystem.
	// Without this the asset editor subsystem loses track of the asset<->editor association,
	// which can cause duplicate editor windows for the same asset.
	UAssetEditorSubsystem* AssetEditorSubsystem = GEditor->GetEditorSubsystem<UAssetEditorSubsystem>();
	for (auto Elem : ReinstancedObjects)
	{
		if (Elem.Value == nullptr)
			continue;
		if (Elem.Value->IsTemplate())
			continue;

		if (AssetEditorSubsystem != nullptr && Elem.Value->IsA<UDataAsset>())
		{
			auto Editors = AssetEditorSubsystem->FindEditorsForAsset(Elem.Key);
			for (auto* EditorInstance : Editors)
			{
				AssetEditorSubsystem->NotifyAssetClosed(Elem.Key, EditorInstance);
				AssetEditorSubsystem->NotifyAssetOpened(Elem.Value, EditorInstance);
			}
		}
	}
}
