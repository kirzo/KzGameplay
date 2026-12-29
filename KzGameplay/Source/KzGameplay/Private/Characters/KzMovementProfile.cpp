// Copyright 2026 kirzo

#include "Characters/KzMovementProfile.h"

float UKzMovementProfile::Evaluate(const FRuntimeFloatCurve& Curve, float X, float Default)
{
	const FRichCurve* Keys = Curve.GetRichCurveConst();
	return Keys && !Keys->IsEmpty() ? Keys->Eval(X) : Default;
}