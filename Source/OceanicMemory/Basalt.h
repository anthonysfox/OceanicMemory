#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TidalMonolith.h"
#include "Basalt.generated.h"

struct FBasaltShared;
struct FBasaltFrame;
class FBasaltView;

// One moment of the rock. A pure function of the time, the seed and the blend between the forms.
struct FBasaltPose
{
	FQuat Cluster = FQuat::Identity;
	TArray<FTransform, TInlineAllocator<16>> Chunks;
	TArray<FVector4f, TInlineAllocator<16>> Sides;   // in each chunk's own space, see FBasaltFrame::Side
	float Rift = 0, RiftSpeed = 0, Spread = 0;       // canyon, how fast it moves, and how far the whole body has come apart
	FVector PlaneN = FVector::RightVector; double PlaneD = 0;   // where the canyon opens
	int32 Gesture = 0;
};

// v3: the monolith and the bedrock as real rock. Holds the scene, the clock and the sound of om.Mode 9.
UCLASS()
class ABasaltStage : public AActor
{
	GENERATED_BODY()
public:
	ABasaltStage();
	virtual void BeginPlay() override;
	virtual void Tick(float Delta) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void DrawOverlay(class UCanvas* Canvas);          // called by the HUD

	UPROPERTY(Transient) TObjectPtr<class ACameraActor> Camera;

private:
	struct FChunk { FVector Centre, Site; };
	FBasaltPose Pose(double T, float W) const;
	float Shedding(double T, float W) const;
	void Tumble(const FBasaltPose& Now);
	void Light(double T, float W, FBasaltFrame& F);
	bool Load();
	bool Score();
	class UStaticMeshComponent* Piece(const TCHAR* Name, USceneComponent* Parent);

	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Rock;
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Slab;
	UPROPERTY(Transient) TArray<TObjectPtr<class UInstancedStaticMeshComponent>> Shards;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Melt;
	UPROPERTY(Transient) TObjectPtr<class USceneComponent> Bed;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Key;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Rim;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Wash;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> Shared;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> StateImage;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> FlowImage;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> WispImage;
	UPROPERTY(Transient) TObjectPtr<class UNocturneComponent> Music;

	TSharedPtr<FBasaltShared, ESPMode::ThreadSafe> State;
	TSharedPtr<FBasaltView, ESPMode::ThreadSafe> View;
	TArray<FChunk> Layout;
	TArray<TArray<FVector4f>> Walls;                  // per chunk: places on its inner walls, and their normals
	double Clock = 0, Shown = 0, PulseAt = -1000;
	float Monolith = -1;
	int32 Frame = 0;
	bool bReady = false, bReview = false, bProfile = false, bPaused = false, bOverlay = false, bRestart = true;
	TArray<FTransform> Placed;
	TArray<FString> Lines;
	FString LogTo;
	TSharedPtr<class FBasaltPumpWatch> Pump;
};
