#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"

// Game-thread snapshot. All presets share the current's simulation and camera.
struct FLivingMatter
{
	int32 Mode, Resolution, Samples;
	float Radius, Smoothing;
	FVector4f Medium; // density, absorption, scattering, pigment
	FVector4f Sun;    // direction towards source, shadow strength
	FVector2f Detail; // filaments, bioluminescence

	static FLivingMatter ReadControls();
	void Render(FRDGBuilder& Graph, FRDGBufferRef Data, uint32 Count, FRDGTextureRef Film,
		FRDGTextureRef Target, FVector3f Camera, FVector4f Grade) const;
};
