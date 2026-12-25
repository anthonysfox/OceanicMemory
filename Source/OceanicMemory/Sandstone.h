#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TidalMonolith.h"
#include "Sandstone.generated.h"

struct FSandShared;
struct FSandFrame;
struct FSandCourse;
class FSandView;

// How far the two erosion fronts have come, in cm of travel. A pure function of the time and the blend between the forms.
struct FSandErosion
{
	float Travel[2] = { 0, 0 }, Fresh[2] = { 0, 0 };
	float Open = 0;          // 0 whole, 1 as far as this movement goes
	int32 Index = 0;
};

// v3: a body of pressed volcanic sand, and the sea of sand it comes from. Holds the scene, the clock and the sound of om.Mode 9.
UCLASS()
class ASandstoneStage : public AActor
{
	GENERATED_BODY()
public:
	ASandstoneStage();
	virtual void BeginPlay() override;
	virtual void Tick(float Delta) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void DrawOverlay(class UCanvas* Canvas);          // called by the HUD

	UPROPERTY(Transient) TObjectPtr<class ACameraActor> Camera;

private:
	static FSandErosion Erosion(double T, float W);
	static FTransform Place(double T);
	void Ribbons(const FSandErosion& Now, const FTransform& At, float Going, float Home, float Delta, FSandFrame& F);
	void Light(double T, float W, const FSandErosion& Now, const FTransform& At, FSandFrame& F);
	bool Load();
	bool Score();
	class UStaticMeshComponent* Piece(const TCHAR* Name, USceneComponent* Parent);

	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Body;
	UPROPERTY(Transient) TObjectPtr<class UStaticMeshComponent> Sea;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Key;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Rim;
	UPROPERTY(Transient) TObjectPtr<class UDirectionalLightComponent> Wash;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> Shared;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> StateImage;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> TopoImage;
	UPROPERTY(Transient) TObjectPtr<class UVolumeTexture> BodyImage;
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> WispImage;
	UPROPERTY(Transient) TObjectPtr<class UNocturneComponent> Music;

	TSharedPtr<FSandShared, ESPMode::ThreadSafe> State;
	TSharedPtr<FSandView, ESPMode::ThreadSafe> View;
	double Clock = 0, Shown = 0, PulseAt = -1000;
	float Monolith = -1, Homing = 0;
	int32 Frame = 0, Drawn = 0, RibbonsOf = -1;
	FVector4f Ribbon[16], RibbonN[16];                // where each ribbon leaves the body, in its own space, and the way out
	bool bReady = false, bReview = false, bProfile = false, bPaused = false, bOverlay = false, bRestart = true;
	TArray<FString> Lines;
	FString LogTo;
	TSharedPtr<class FSandPumpWatch> Pump;
};
