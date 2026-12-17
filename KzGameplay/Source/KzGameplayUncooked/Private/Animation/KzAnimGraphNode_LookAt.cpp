// Copyright 2026 kirzo

#include "Animation/KzAnimGraphNode_LookAt.h"

#define LOCTEXT_NAMESPACE "KzAnimGraphNode_LookAt"

FText UKzAnimGraphNode_LookAt::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return GetControllerDescription();
}

FText UKzAnimGraphNode_LookAt::GetTooltipText() const
{
	return LOCTEXT("Tooltip", "Turns a chain of bones, such as spine, neck and head, to look at a point, each by its share, and rolls them upright as they turn. Location and Alpha usually come from a Look At component.");
}

FText UKzAnimGraphNode_LookAt::GetControllerDescription() const
{
	return LOCTEXT("Title", "Kz Look At");
}

#undef LOCTEXT_NAMESPACE