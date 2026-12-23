#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"

struct FPigmentControls
{
	int32 Count;
	int32 Biome;
	float BiomePeriod;
	float GrainSize;
	float Relief;
	float DepthOfField;
	float Cohesion;
	float BoxStrength;
	float BoxTone;
	float Glass;
	float Bloom;
	int32 HDR;
	static FPigmentControls Read();
};

// Render-thread state for Prototype 003 (fluid-advected granular pigment & landscape metamorphosis).
struct FPigmentState
{
	TRefCountPtr<IPooledRenderTarget> Velocity, Pressure, Density, History;
	TRefCountPtr<FRDGPooledBuffer> Particles;
	uint32 Seed = 0;
	int32 Grid = 0;
	uint32 Population = 0;
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const struct FLiquidControls& Liquid,
		const struct FLivingMatter& Matter, const FPigmentControls& Pigment, uint32 RandomSeed,
		float Delta, FVector3f Camera, FVector4f Grade);
};
