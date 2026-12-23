#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"
#include "Remembrance.h"
#include "RHIGPUReadback.h"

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
	float ReturnPeriod;
	float Hour;
	static FPigmentControls Read();
	// 019: the landscape and pose of the picture at a moment, for the music to follow.
	void Mood(double Time, uint32 Seed, int32& Landscape, FVector4f& Motion, FVector4f& Variation) const;
};

// 018: one body of water worth keeping.
struct FKeptShape
{
	int32 Number = -1;
	double Seen = 0;
	bool bNew = true;
	FSilhouette Body;
	// Held only until the shape is laid into its slot.
	TRefCountPtr<IPooledRenderTarget> Volume;
	TRefCountPtr<FRDGPooledBuffer> Grains;
	void Forget() { Volume.SafeRelease(); Grains.SafeRelease(); }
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
	TRefCountPtr<FRDGPooledBuffer> Kept;
	FKeptShape Shapes[FRemembrance::Slots], Chosen;
	TArray<FKeptShape> Altered;
	struct { TUniquePtr<FRHIGPUBufferReadback> Readback; int64 Due = 0; FKeptShape Shape; } Look;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const struct FLiquidControls& Liquid,
		const struct FLivingMatter& Matter, const FPigmentControls& Pigment, uint32 RandomSeed,
		float Delta, FVector3f Camera, FVector4f Grade);
};
