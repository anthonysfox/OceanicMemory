#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"

// One slow physical gesture and the rest that follows it. Both depend only on the clock and the seed.
struct FTidalGesture
{
	int32 Index = 0;
	float Age = 0, Active = 136, Rest = 75;   // seconds
	float Stir = 1;                           // 1 moving, 0.2 at rest
	float Rift = 0, RiftSpeed = 0;            // how far the canyon is open, and how fast that changes
	float Front = 0, Crest = 1, Imprint = 0;  // the tidal front, its height, and how fast it presses into the bed

	static FTidalGesture At(double Seconds, uint32 Seed);
	bool Resting() const { return Age > Active; }
};

// v2: what the render thread needs to know about one displayed frame.
struct FTidalFrame
{
	float TimeScale = 1, WeightOverride = -1, BedLuminance = .005f;
	float GrainSize = 1, MacroNormalBlend = .5f, ShadowDensity = 1, ContactShadow = .6f;
	float Exposure = 1, Sheen = .15f, NewFrame = .12f;
	float Grayscale = 0, Palette = -1;
	int32 Epoch = 3, Count = 1400000, SiltCount = 200000;
	uint32 Seed = 71;
	float HalfLife = 1200;   // seconds for a buried ridge to lose half its height
	double Clock = 0, Delta = 0;
	float Weight = 1;      // 1 Abyssal Monolith, 0 Tidal Relief
	float Impulse = 0;     // a test swell, 0-1
	float Fade = 1;        // only as the program opens
	float CameraDistance = 4.2f, FocalRatio = 1.178f;
	bool bSkipImage = false;

	static FTidalFrame Read();
	// The hour-long plateau between the two epochs.
	static float Breath(double Seconds);
	// Seconds a requested change between the epochs takes.
	static float MorphSeconds();
};

// Kept between frames. Render thread only.
struct FTidalState
{
	TRefCountPtr<FRDGPooledBuffer> Grains[2], Homes[2];   // body, silt
	TRefCountPtr<IPooledRenderTarget> Water, Pressure, Carried, Form, Bathymetry, Seabed, History;
	uint32 Seed = 0, Frames = 0, Drawn = 0;
	int32 Count[2] = { 0, 0 };
	int32 Canyon = -1;   // the gesture whose canyon is showing. It may not move while it is open
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FTidalFrame& Frame);
};
