#pragma once

#include "CoreMinimal.h"
#include "RenderTargetPool.h"
#include "SceneViewExtension.h"
#include "TidalMonolith.h"

// The way one current takes across the bed.
struct FSandCourse
{
	static constexpr int32 Points = 40;
	FVector4f P[Points];     // right, down, unused, distance along (cm, from the middle of the bed)
	float Wide = 130, Number = 0, Length = 0;
};

// v3: what the render thread needs for one frame. The body and the bed are drawn by the engine; this is the sea, what is shed, and the finish.
struct FSandFrame
{
	static constexpr int32 Ribbons = 16, Before = 6;
	double Clock = 0;
	float Delta = 0, Weight = 1, Fade = 1, Grayscale = 0, Exposure = 1, Backdrop = 1, Fog = 0, FogDepth = 3000;
	uint32 Seed = 71, FrameIndex = 0;
	FVector3f Eye = FVector3f::ZeroVector, Ahead = FVector3f::ForwardVector, Right = FVector3f::RightVector, Up = FVector3f::UpVector, ToKey = FVector3f::UpVector, BedAt, KeyOnBed = FVector3f::ZeroVector;
	float TanHalf = .4245f;
	FLinearColor Amber, Copper, Teal;
	// The body.
	FVector4f Rows[3], Front = FVector4f(0, 0, 0, 0), Shed = FVector4f(0, 0, 0, 0), Drift = FVector4f(0, 0, 0, 1);
	FUintVector4 Inner = FUintVector4(0, 0, 0, 0);
	FVector4f Source[Ribbons], SourceN[Ribbons];
	float Grit = 1, Smoke = 1;
	// The sea.
	FSandCourse Course;
	TArray<FSandCourse> Earlier;            // filled only when the bed has to be made: the waves that would have passed by now, oldest first
	float Head = 0, Tail = -1e4f, Surge = 0, Eddies = 1, Drain = 0, Press = 1, Stir = 1;
	bool bSea = true, bReset = false;
	// Readings for the sound.
	float Strain = 0, Rift = 0, Crest = 0;
	int32 Measure = 1;
	bool bSimulateOnly = false;
};

struct FSandShared
{
	FSandFrame Now;
	TArray<FVector4f> EmitterData;          // two per point, four lists of 65,536 in the order the fronts arrive
	TRefCountPtr<FRDGPooledBuffer> Emitters, Grains;
	TRefCountPtr<IPooledRenderTarget> Course, Velocity, State, Pressure, Topo;
	float Number = -1;
	FTidalTelemetry Telemetry;
	FTextureRHIRef Body, Wisps, StateOut, TopoOut;

	void Simulate(FRDGBuilder& Graph);
};

class FSandView : public FSceneViewExtensionBase
{
public:
	FSandView(const FAutoRegister& Auto, TSharedRef<FSandShared, ESPMode::ThreadSafe> InShared, UWorld* InWorld) : FSceneViewExtensionBase(Auto), Shared(InShared), World(InWorld) {}
	virtual void SetupViewFamily(FSceneViewFamily& Family) override;
	virtual void SetupView(FSceneViewFamily& Family, FSceneView& View) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily& Family) override {}
	virtual void PrePostProcessPass_RenderThread(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessingInputs& Inputs) override;
	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View, FPostProcessingPassDelegateArray& Callbacks, bool bEnabled) override;
protected:
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;
private:
	FScreenPassTexture Finish(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessMaterialInputs& Inputs);
	TSharedRef<FSandShared, ESPMode::ThreadSafe> Shared;
	TWeakObjectPtr<UWorld> World;
};
