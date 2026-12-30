// Copyright 2026 kirzo

#include "Validation/KzLevelGraphValidators.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelGraphModel.h"
#include "Levels/KzLevelSettings.h"

#define LOCTEXT_NAMESPACE "KzLevelGraphValidators"

bool UKzLevelGraphValidator::CanValidate_Implementation(const UObject* Asset) const
{
	return Asset && Asset->IsA<UKzLevelGraph>();
}

void UKzLevelGraphValidator::Validate_Implementation(const UObject* Asset, TArray<FKzValidationIssue>& OutIssues) const
{
	const UKzLevelGraph* Graph = Cast<UKzLevelGraph>(Asset);
	if (!Graph) { return; }

	const FName Id = GetValidatorId();
	const auto Add = [&OutIssues, Id](EKzValidationSeverity Severity, const FText& Message, const FGuid& Context)
	{
		OutIssues.Add(FKzValidationIssue::WithContextId(Severity, Message, Id, Context));
	};

	const bool bHasStart = Graph->FindLevel(Graph->StartLevel) != nullptr;
	if (!bHasStart && !Graph->Levels.IsEmpty())
	{
		Add(EKzValidationSeverity::Error, LOCTEXT("NoStart", "There is no Start Level."), FGuid());
	}

	const UKzLevelSettings* Settings = UKzLevelSettings::Get();
	if (Settings->Graph.ToSoftObjectPath() == FSoftObjectPath(Graph) && Settings->PersistentMap.IsNull())
	{
		Add(EKzValidationSeverity::Warning, LOCTEXT("NoPersistentMap", "The game has no Persistent Map to load its levels in: pick it in Project Settings -> Kz Levels."), FGuid());
	}

	// Only reads it: the model is what knows where everything is
	const TSharedRef<FKzLevelGraphModel> Model = MakeShared<FKzLevelGraphModel>(const_cast<UKzLevelGraph*>(Graph));

	TMap<FString, const FKzLevelNode*> Labels;
	TMap<FString, const FKzLevelNode*> Maps;
	for (const FKzLevelNode& Level : Graph->Levels)
	{
		const FText Name = Level.GetPlaceName();
		if (Level.Label.IsEmpty())
		{
			Add(EKzValidationSeverity::Warning, LOCTEXT("NoLabel", "A level has no Label."), Level.ID);
		}
		else if (Labels.Contains(Level.Label))
		{
			Add(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("SameLabel", "Two levels have the Label {0}."), FText::FromString(Level.Label)), Level.ID);
		}
		Labels.Add(Level.Label, &Level);

		const FKzLevelMapInfo& Info = Model->FindLevelSpot(Level.ID)->Map;
		const FString Map = Level.Map.GetLongPackageName();
		if (Map.IsEmpty())
		{
			Add(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("NoMap", "{0} has no map."), Name), Level.ID);
			continue;
		}
		if (!Info.bExists)
		{
			Add(EKzValidationSeverity::Error, FText::Format(LOCTEXT("MissingMap", "{0}: its map {1} doesn't exist."), Name, FText::FromString(Map)), Level.ID);
			continue;
		}
		if (const FKzLevelNode* const* Other = Maps.Find(Map))
		{
			Add(EKzValidationSeverity::Error, FText::Format(LOCTEXT("SameMap", "{0} has the same map as {1}. A map goes in one level only."), Name, (*Other)->GetPlaceName()), Level.ID);
		}
		Maps.Add(Map, &Level);

		for (const FKzLevelGateEntry& Gate : Level.Gates)
		{
			if (!Info.Gates.Contains(Gate.ID))
			{
				Add(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("NotPlaced", "{0}: the gate {1} isn't placed in its map."), Name, FText::FromString(Gate.Name)), Gate.ID);
			}
		}
	}

	for (const FKzLevelConnection& Connection : Graph->Connections)
	{
		const FKzLevelGateSpot* From = Model->FindGateSpot(Connection.From);
		const FKzLevelGateSpot* To = Model->FindGateSpot(Connection.To);
		const FText Name = Model->Describe(FKzLevelItem::Connection(Connection.ID));
		if (!From || !To)
		{
			Add(EKzValidationSeverity::Error, FText::Format(LOCTEXT("MissingGate", "{0}: one of its gates is gone."), Name), Connection.ID);
			continue;
		}

		// Where a gate that isn't placed is drawn is a guess
		const double Gap = Model->GetGap(Connection);
		if (Connection.Transition == EKzLevelTransition::Seamless && From->bPlaced && To->bPlaced && Gap > FKzLevelGraphModel::MeetDistance)
		{
			FNumberFormattingOptions Format;
			Format.SetMaximumFractionalDigits(1);
			Add(EKzValidationSeverity::Error, FText::Format(LOCTEXT("Apart", "{0} is seamless, but its gates are {1} m apart."), Name, FText::AsNumber(Gap / 100.0, &Format)), Connection.ID);
		}
	}

	if (!bHasStart)
	{
		return;
	}

	TSet<FGuid> Reached = { Graph->StartLevel };
	TArray<FGuid> Pending = { Graph->StartLevel };
	while (!Pending.IsEmpty())
	{
		const FGuid Level = Pending.Pop();
		for (const FKzLevelConnection& Connection : Graph->Connections)
		{
			const FKzLevelGateSpot* From = Model->FindGateSpot(Connection.From);
			const FKzLevelGateSpot* To = Model->FindGateSpot(Connection.To);
			if (From && To && From->Level == Level && !Reached.Contains(To->Level))
			{
				Reached.Add(To->Level);
				Pending.Add(To->Level);
			}
		}
	}
	for (const FKzLevelNode& Level : Graph->Levels)
	{
		if (!Reached.Contains(Level.ID))
		{
			Add(EKzValidationSeverity::Warning, FText::Format(LOCTEXT("Unreachable", "{0} can't be reached from the Start Level."), Level.GetPlaceName()), Level.ID);
		}
	}
}

#undef LOCTEXT_NAMESPACE