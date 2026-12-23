#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"

struct FPigmentControls
{
	int32 Pass;
	int32 Count;
	int32 Biome;
	float BiomePeriod;
	float GrainSize;
	float Relief;
	float DepthOfField;
	float FocusResolve;
	float FocusFilm;
	float FocusStretch;
	float FocusDustSize;
	float FocusHistory;
	float Stain;
	float Recall;
	float RecallPeriod;
	float Rest;
	int32 Act;
	float ActPeriod;
	float Hour;
	static FPigmentControls Read();
};

// Render-thread state for Prototype 003 (fluid-advected granular pigment & landscape metamorphosis).
struct FPigmentState
{
	TRefCountPtr<IPooledRenderTarget> Velocity, Pressure, History, PrevDepth, LastDensity, Trace, Keepsake;
	uint32 DrawnFrames = 0;
	int32 LastSlot = -1;
	int32 Pass = 0;
	TRefCountPtr<FRDGPooledBuffer> Particles;
	uint32 Seed = 0;
	int32 Grid = 0;
	uint32 Population = 0;
	int32 LastBiome = -2;
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const struct FLiquidControls& Liquid,
		const struct FLivingMatter& Matter, const FPigmentControls& Pigment, uint32 RandomSeed,
		float Delta, FVector3f Camera, FVector4f Grade);
};
