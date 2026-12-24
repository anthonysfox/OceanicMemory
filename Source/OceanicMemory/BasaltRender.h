#pragma once

#include "CoreMinimal.h"
#include "RenderTargetPool.h"
#include "SceneViewExtension.h"
#include "TidalMonolith.h"

// v3: what the render thread needs for one frame. The rock itself is drawn by the engine; this is the melt, the grit, the ash and the finish.
struct FBasaltFrame
{
	static constexpr int32 MaxChunks = 16, PastSteps = 32;
	double Clock = 0;
	float Delta = 0, Weight = 1, Fade = 1, Grayscale = 0, Exposure = 1, Backdrop = 1, Fog = 0, FogDepth = 3000;
	uint32 Seed = 71, FrameIndex = 0;
	FVector3f Eye = FVector3f::ZeroVector, Ahead = FVector3f::ForwardVector, Right = FVector3f::RightVector, Up = FVector3f::UpVector, ToKey = FVector3f::UpVector;
	float TanHalf = .4245f;
	int32 Chunks = 0;
	FVector4f Plane = FVector4f(0, 1, 0, 0); float PlaneReach = 1e6f;
	FVector4f Rows[MaxChunks * 3];          // rock to world
	FVector4f Side[MaxChunks];              // which way this chunk's half has to move to open the rift, in its own space. w: how much of it may shed
	float Past[PastSteps] = {};             // how hard the rift was shedding, every half second back
	FLinearColor Amber, Copper, Teal;
	float Grit = 1, Ash = 1;
	int32 GritCount = 40000, AshCount = 4000;
	// The melt.
	float Surge = 0, Reach = 0, Origin = .3f, Cooling = 1, Stir = 1, Swirl = 1;
	bool bMelt = true, bReset = false;
	// Readings for the sound.
	float Strain = 0, Rift = 0, Crest = 0;
	int32 Measure = 1;
	bool bSimulateOnly = false;
};

struct FBasaltShared
{
	FBasaltFrame Now;
	TArray<FVector4f> EmitterData;                    // two per point: place and bed, normal and chunk
	TRefCountPtr<FRDGPooledBuffer> Emitters;
	TRefCountPtr<IPooledRenderTarget> Velocity, State, Pressure;
	FTidalTelemetry Telemetry;
	FTextureRHIRef Flow, Wisps, StateOut;

	void Simulate(FRDGBuilder& Graph);
};

class FBasaltView : public FSceneViewExtensionBase
{
public:
	FBasaltView(const FAutoRegister& Auto, TSharedRef<FBasaltShared, ESPMode::ThreadSafe> InShared, UWorld* InWorld) : FSceneViewExtensionBase(Auto), Shared(InShared), World(InWorld) {}
	virtual void SetupViewFamily(FSceneViewFamily& Family) override;
	virtual void SetupView(FSceneViewFamily& Family, FSceneView& View) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily& Family) override {}
	virtual void PrePostProcessPass_RenderThread(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessingInputs& Inputs) override;
	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View, FPostProcessingPassDelegateArray& Callbacks, bool bEnabled) override;
protected:
	virtual bool IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const override;
private:
	FScreenPassTexture Finish(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessMaterialInputs& Inputs);
	TSharedRef<FBasaltShared, ESPMode::ThreadSafe> Shared;
	TWeakObjectPtr<UWorld> World;
};
