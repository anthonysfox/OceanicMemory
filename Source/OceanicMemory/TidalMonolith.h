#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"

// v2: what the render thread needs to know about one displayed frame.
struct FTidalFrame
{
	float TimeScale = 1, WeightOverride = -1, BedLuminance = .005f;
	float GrainSize = 1, MacroNormalBlend = .5f, ShadowDensity = 1, ContactShadow = .6f;
	float Exposure = 1, Sheen = .15f, NewFrame = .12f;
	int32 Epoch = 3, Count = 1400000, SiltCount = 200000;
	uint32 Seed = 71;
	double Clock = 0, Delta = 0;
	float Weight = 1;      // 1 Abyssal Monolith, 0 Tidal Relief
	float Impulse = 0;     // a test swell, 0-1
	float Fade = 1;        // only as the program opens
	float CameraDistance = 4.2f, FocalRatio = 1.178f;
	bool bSkipImage = false;

	static FTidalFrame Read();
	// The hour-long plateau between the two epochs.
	static float Breath(double Seconds);
};

// Kept between frames. Render thread only.
struct FTidalState
{
	TRefCountPtr<FRDGPooledBuffer> Grains[2], Homes[2];   // body, silt
	TRefCountPtr<IPooledRenderTarget> Shape, History;
	uint32 Seed = 0, Frames = 0, Drawn = 0;
	int32 Count[2] = { 0, 0 };
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FTidalFrame& Frame);
};
