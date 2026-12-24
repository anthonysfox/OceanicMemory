#pragma once

#include "CoreMinimal.h"
#include "RenderGraphFwd.h"
#include "RenderTargetPool.h"
#include "RHIGPUReadback.h"

// One slow physical gesture and the rest that follows it. Both depend only on the clock and the seed.
struct FTidalGesture
{
	int32 Index = 0;
	float Age = 0, Active = 136, Rest = 75;   // seconds
	float Stir = 1;                           // 1 moving, 0.2 at rest
	float Rift = 0, RiftSpeed = 0;            // how far the canyon is open, and how fast that changes
	float Front = 0, Crest = 1, Imprint = 0;  // the tidal front, its height, and how fast it presses into the bed
	float Heading = 0;                        // the way the front travels, radians
	float Flow = 0;                           // how fast the front moves, 0-1. Satin and color follow it
	float Heal = 0;                           // 1 once the canyon is closing and suspended silt goes home

	static FTidalGesture At(double Seconds, uint32 Seed, bool bTide = false);
	bool Resting() const { return Age > Active; }
};

// Every slow cycle of the piece, read from one double-precision clock. The six periods share no common multiple
// within a lifetime, so no combination returns. Each is a pure function of the time, so nothing accumulates.
struct FOceanicChronometer
{
	static constexpr double GestureSeconds = 211, TideSeconds = 149, KeySeconds = 1151, RegimeSeconds = 1877, PaletteSeconds = 2837, EpochSeconds = 3613;
	double Seconds = 0;

	void Advance(double Delta) { Seconds += Delta; }
	FTidalGesture Gesture(uint32 Seed) const { return FTidalGesture::At(Seconds, Seed); }
	FTidalGesture Tide(uint32 Seed) const { return FTidalGesture::At(Seconds, Seed, true); }
	FVector4f Shape(uint32 Seed) const;                                                           // lean of the stone, a slow roll, and two phases for its lobes
	double Key() const { return Turn(KeySeconds) * 2.0 * UE_DOUBLE_PI; }                          // azimuth of the light, radians
	float Regime() const { return float(.5 + .5 * FMath::Sin(Turn(RegimeSeconds) * 2.0 * UE_DOUBLE_PI)); } // 0 thick water with small eddies, 1 thin water with large ones
	float Palette() const { return float(Turn(PaletteSeconds) * 4.0); }
	float Epoch() const;                                                                          // 1 stone, 0 water
private:
	double Turn(double Period) const { return FMath::Fmod(Seconds, Period) / Period; }
};

// Numbers measured on the graphics card, a few frames after the fact.
struct FTidalReading
{
	double Clock = 0;
	float Weight = 1, Stir = 1, Rift = 0, Crest = 0;
	float MeanKineticEnergy = 0, PeakShear = 0, MeanShear = 0, CrestCoverage = 0;
	// The rest is filled in only for a strict reading.
	bool bStrict = false;
	uint32 BadGrains = 0, BadSilt = 0, BadWater = 0, BadBed = 0, BadImage = 0, Outside = 0;
	float GrainReach = 0, SiltReach = 0, Framed = 0, Carried = 0, BedPeak = 0, BedMean = 0;
	float Luminance = 0, Dark = 0, Mid = 0, High = 0; // display levels 0-255, then shares
	uint32 Clipped = 0;
	int32 FramesLate = 0;
	float LockMs = 0;
};

// Copies wait in a small ring and are read only once the card says they are done. Nothing ever waits for them.
class FTidalTelemetry
{
public:
	static constexpr int32 Slots = 32;
	void Poll();                                                                  // render thread
	void Ask(FRDGBuilder& Graph, FRDGBufferRef Tally, const FTidalReading& Now, FIntPoint Out, uint32 Grains);  // render thread
	bool Latest(FTidalReading& Out);                                              // game thread
	TArray<FTidalReading> Take();                                                 // game thread: all since the last call
private:
	struct FCopy { TUniquePtr<FRHIGPUBufferReadback> Data; FTidalReading Asked; uint32 Frame = 0, Grains = 1, Pixels = 1; bool bBusy = false; };
	FCopy Ring[6];
	uint32 Frame = 0;
	FCriticalSection Lock;
	FTidalReading Last;
	bool bAny = false;
	TArray<FTidalReading> Fresh;
};

// v2: what the render thread needs to know about one displayed frame.
struct FTidalFrame
{
	float TimeScale = 1, WeightOverride = -1, BedLuminance = .005f;
	float GrainSize = 1, MacroNormalBlend = .5f, ShadowDensity = 1, ContactShadow = .6f;
	float Exposure = 1, Sheen = .15f, NewFrame = .12f;
	float Grayscale = 0, Palette = -1;
	int32 Epoch = 3, Count = 1400000, SiltCount = 300000;
	uint32 Seed = 71;
	float HalfLife = 1200;   // seconds for a buried ridge to lose half its height
	double Clock = 0, Delta = 0;
	float Weight = 1;      // 1 Abyssal Monolith, 0 Tidal Relief
	float Impulse = 0;     // a test swell, 0-1
	float Fade = 1;        // only as the program opens
	float CameraDistance = 4.2f, FocalRatio = 1.178f;
	bool bSkipImage = false;
	int32 Measure = 1;     // 0 nothing, 1 what the sound listens to, 2 every value, for the soak test

	static FTidalFrame Read();
	// Seconds a requested change between the epochs takes.
	static float MorphSeconds();
};

// Kept between frames. Render thread only.
struct FTidalState
{
	TRefCountPtr<FRDGPooledBuffer> Grains[2], Homes[2];   // body, silt
	TRefCountPtr<IPooledRenderTarget> Water, Pressure, Carried, Form, Bathymetry, Seabed, History;
	uint32 Seed = 0, Frames = 0, Drawn = 0, Slab = 0;
	bool bSlabOwed = false;
	int32 Count[2] = { 0, 0 };
	int32 Canyon = -1;   // the gesture whose canyon is showing. It may not move while it is open
	double Clock = 0, Remainder = 0;

	void Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FTidalFrame& Frame, FTidalTelemetry& Telemetry);
};
