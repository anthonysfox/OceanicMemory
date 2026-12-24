#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"

// v2: what the render thread needs to know about one displayed frame.
struct FTidalFrame
{
	float TimeScale = 1, WeightOverride = -1, SplatScale = .5f, BedLuminance = .005f;
	float Exposure = 1, Grain = 1, Sheen = 1, NewFrame = .14f;
	int32 Epoch = 3, Count = 1400000;
	uint32 Seed = 71;
	double Clock = 0, Delta = 0;
	float Weight = 1;      // 1 Abyssal Monolith, 0 Tidal Relief
	float Impulse = 0;     // a test swell, 0-1
	float Fade = 1;        // only as the program opens
	bool bSkipImage = false;

	static FTidalFrame Read();
	// The hour-long plateau between the two epochs.
	static float Breath(double Seconds);
};

// Kept between frames. Render thread only.
struct FTidalState
{
	TRefCountPtr<FRDGPooledBuffer> Grains;
	TRefCountPtr<IPooledRenderTarget> Coarse, FieldKept, History;
	uint32 Seed = 0, Frames = 0;
	int32 Count = 0;
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FTidalFrame& Frame);
};
