#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "LivingCurrent.generated.h"

UCLASS()
class ACurrentGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ACurrentGameMode();
};

UCLASS()
class ACurrentHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void DrawTidal(int32 W, int32 H);

	UPROPERTY(Transient)
	TObjectPtr<class ASandstoneStage> Stage;   // v3

	UPROPERTY(Transient)
	TObjectPtr<class UTextureRenderTarget2D> Image;

	UPROPERTY(Transient)
	TObjectPtr<class UNocturneComponent> Music;
	TSharedPtr<class FLiveKeys> Keys;   // 023 played by another computer
	FIntVector MusicFor = FIntVector(0, 0, 0);
	double MusicTime = 0;
	double SkipTo = 0, Skipped = 0;

	TSharedPtr<struct FCurrentState, ESPMode::ThreadSafe> State;
	double Elapsed = 0;

	// v2
	TArray<FString> TidalLines;
	double TidalClock = 0, PulseAt = -1000, TidalShown = 0;
	float MonolithWeight = -1;
	bool bPaused = false, bOverlay = false;

	double Accumulator = 0;
	double ReviewStart = 0;
	float FocalRatio = 0;
	float CameraDistance = 0;
	int32 Frame = 0;
	bool bReview = false;
	bool bProfile = false;
	bool bCsvProfile = false;
	bool bCadence = false;
	int32 CadenceFps = 60;
	int32 CadenceWarmup = 240;
	int32 CadenceCount = 12;
	bool bLoggedStartupRes = false;
	bool bRequestedFullscreen = false;
	int32 RequestedResX = 0;
	int32 RequestedResY = 0;
	int32 LastLoggedPass = -1;
	FIntPoint LastCanvasSize = FIntPoint::ZeroValue;
	FIntPoint LastTargetSize = FIntPoint::ZeroValue;
	FIntPoint LastViewportSize = FIntPoint::ZeroValue;
};
