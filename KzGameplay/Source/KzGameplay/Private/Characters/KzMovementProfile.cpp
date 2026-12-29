// Copyright 2026 kirzo

#include "Characters/KzMovementProfile.h"
#include "Characters/KzCharacterTags.h"

UKzMovementProfile::UKzMovementProfile()
	: PivotCue(KzTags::Character::GameplayCue_Pivot)
{
}

float UKzMovementProfile::Evaluate(const FRuntimeFloatCurve& Curve, float X, float Default)
{
	const FRichCurve* Keys = Curve.GetRichCurveConst();
	return Keys && !Keys->IsEmpty() ? Keys->Eval(X) : Default;
}