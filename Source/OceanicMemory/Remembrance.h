#pragma once

#include "CoreMinimal.h"

// 018: when a shape is kept, when it returns and what it becomes. A pure function of simulated
// time and seed, so the picture and the music read the same score without asking the GPU.
struct FRemembrance
{
	static constexpr int32 Slots = 5;
	static constexpr double First = 40.0;

	int32 Cycle = 0;
	double Centre = 0;         // middle of this cycle's return
	double X = 0;              // seconds from it
	int32 From = 0, Into = 1;  // memory numbers. A memory lives in slot number % Slots.
	int32 Event = 0;           // 0 open water, 1 surge, 2 contours, 3 whirlpool, 4 parting
	float Strength = 0;        // of the event
	float Return = 0, Drift = 0, Thin = 0, Rest = 0, Omen = 0, Leave = 0;
	int32 OmenOf = 0;
	FVector4f Stage = FVector4f(0, 0, 1, 0);

	FRemembrance(double T, double Period, uint32 Seed, int32 Act = -1);

	static double CentreOf(int32 K, double Period, uint32 Seed);
	static int32 FromOf(int32 K, uint32 Seed);
	static int32 EventOf(int32 K, uint32 Seed);
	// The memory number being chosen at this moment, or -1. bLast marks the final look of a window.
	int32 Choosing(double T) const;
	double ChoiceEnds(int32 Number) const;
	// How many times a memory has come back before this cycle's return.
	static int32 TimesReturned(int32 Number, int32 K, uint32 Seed);
};

// A coarse picture of the water, read back so the CPU can decide whether a shape is worth keeping.
struct FSilhouette
{
	static constexpr int32 W = 64, H = 36;
	TArray<float> Mask;              // W*H, feathered
	TArray<uint8> Outline;           // 24*24, centred and scaled, for comparing shapes
	FVector2f Centre = FVector2f(.5f, .5f), Extent = FVector2f(.25f, .25f);
	float Score = 0, Clarity = 0, Area = 0, Solidity = 1, Novelty = 1;

	// Finds the strongest single body in the water. With Follow, finds the body nearest to that one.
	static FSilhouette Judge(const float* Column, TConstArrayView<const FSilhouette*> Others, const FSilhouette* Follow = nullptr);
	float Likeness(const FSilhouette& Other) const;
};
