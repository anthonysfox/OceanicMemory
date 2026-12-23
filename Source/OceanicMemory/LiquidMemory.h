#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"

struct FLiquidControls
{
	int32 Grid, DyeGrid, Iterations;
	FVector4f Dynamics;
	int32 View = 0;
	bool SkipImage = false;
	static FLiquidControls Read();
};

// Render-thread state. Ocean modes also keep short chains of passive tracers.
struct FLiquidState
{
	TRefCountPtr<IPooledRenderTarget> Velocity, Pressure, Dye, CyanMass;
	TRefCountPtr<FRDGPooledBuffer> Tracers;
	uint32 Seed = 0;
	bool Ocean = false;
	int32 Grid = 0, DyeGrid = 0;
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FLiquidControls& Controls,
		const struct FLivingMatter& Matter, uint32 RandomSeed, float Delta, FVector3f Camera, FVector4f Grade);
};
