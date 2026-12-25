#include "LivingCurrent.h"
#include "Sandstone.h"
#include "LivingMatter.h"
#include "LiquidMemory.h"
#include "PigmentMemory.h"
#include "TidalMonolith.h"
#include "Misc/FileHelper.h"
#include "LiveKeys.h"
#include "Nocturne.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GlobalShader.h"
#include "GenerateMips.h"
#include "CommonRenderResources.h"
#include "PipelineStateCache.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"
#include "UnrealClient.h"
#include "DynamicRHI.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace
{
TAutoConsoleVariable<int32> CVarCurrentCount(TEXT("om.Count"), 250000, TEXT("Particle population. Changing it reseeds the current."));
TAutoConsoleVariable<int32> CVarCurrentSeed(TEXT("om.Seed"), 71, TEXT("Initial noise and particle seed."));
TAutoConsoleVariable<float> CVarCurrentSpeed(TEXT("om.Speed"), .58f, TEXT("Time multiplier. Zero holds the current."));
TAutoConsoleVariable<float> CVarCurrentCurl(TEXT("om.Curl"), 1.f, TEXT("Large rolling currents."));
TAutoConsoleVariable<float> CVarCurrentDetail(TEXT("om.Detail"), 1.f, TEXT("Fine turbulence."));
TAutoConsoleVariable<float> CVarCurrentPull(TEXT("om.Pull"), 1.f, TEXT("Attractor strength."));
TAutoConsoleVariable<float> CVarCurrentPush(TEXT("om.Push"), 1.f, TEXT("Repeller strength."));
TAutoConsoleVariable<float> CVarCurrentLight(TEXT("om.Light"), 1.f, TEXT("Exposure of suspended pigment."));
TAutoConsoleVariable<float> CVarCurrentRadius(TEXT("om.Radius"), 1.f, TEXT("Particle width."));
TAutoConsoleVariable<float> CVarCurrentShutter(TEXT("om.Shutter"), 1.f, TEXT("Velocity streak length."));
TAutoConsoleVariable<float> CVarCurrentGlow(TEXT("om.Glow"), 1.f, TEXT("Scattered light intensity."));
TAutoConsoleVariable<float> CVarCurrentPersistence(TEXT("om.Persistence"), .088f, TEXT("Exposure decay in simulated seconds."));

TAutoConsoleVariable<float> CVarSound(TEXT("om.Sound"), .8f, TEXT("019 to 024 loudness of the music, 0-1. Zero is silent."));

class FCurrentCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FCurrentCS);
	SHADER_USE_PARAMETER_STRUCT(FCurrentCS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, Particles)
		SHADER_PARAMETER(FVector4f, Forces)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(uint32, Steps)
		SHADER_PARAMETER(uint32, Reset)
		SHADER_PARAMETER(uint32, Population)
		SHADER_PARAMETER(uint32, RandomSeed)
	END_SHADER_PARAMETER_STRUCT()
};

DECLARE_GPU_STAT(OMScatter);
DECLARE_GPU_STAT(OMDevelop);
class FMatterPass : SHADER_PERMUTATION_BOOL("MATTER_PASS");
using FFilmPermutation = TShaderPermutationDomain<FMatterPass>;

class FCurrentVS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FCurrentVS);
	SHADER_USE_PARAMETER_STRUCT(FCurrentVS, FGlobalShader);
	using FPermutationDomain = FFilmPermutation;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Tracers)
		SHADER_PARAMETER(FVector4f, Lens)
		SHADER_PARAMETER(FVector3f, Camera)
	END_SHADER_PARAMETER_STRUCT()
};

class FCurrentPS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FCurrentPS);
	SHADER_USE_PARAMETER_STRUCT(FCurrentPS, FGlobalShader);
	using FPermutationDomain = FFilmPermutation;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
	END_SHADER_PARAMETER_STRUCT()
};

BEGIN_SHADER_PARAMETER_STRUCT(FDrawCurrent, )
	SHADER_PARAMETER_STRUCT_INCLUDE(FCurrentVS::FParameters, Vertex)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

class FDevelopCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FDevelopCS);
	SHADER_USE_PARAMETER_STRUCT(FDevelopCS, FGlobalShader);
	using FPermutationDomain = FFilmPermutation;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Pigment)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Previous)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Exposure)
		SHADER_PARAMETER(float, Retention)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputImage)
		SHADER_PARAMETER(FVector4f, Grade)
	END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(FCurrentCS, "/Project/LivingCurrent.usf", "Advect", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FCurrentVS, "/Project/LivingCurrent.usf", "ProjectTracer", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FCurrentPS, "/Project/LivingCurrent.usf", "Scatter", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FDevelopCS, "/Project/LivingCurrent.usf", "Develop", SF_Compute);

struct FCurrentFrame
{
	uint32 Population, RandomSeed, Steps;
	float Time;
	FVector4f Forces, Lens, Grade;
	FVector3f Camera;
	float Retention;
	FLivingMatter Matter;
	FLiquidControls Liquid;
	FPigmentControls Pigment;
	float Delta;
};
}

// Only the render thread reads or writes the persistent allocation.
struct FCurrentState
{
	TRefCountPtr<FRDGPooledBuffer> Buffer;
	TRefCountPtr<IPooledRenderTarget> History;
	uint32 LastCount = 0, LastSeed = 0;
	bool bMatterHistory = false;
	FLiquidState Fluid;
	FPigmentState Pigment;
	FTidalState Tidal;
	FTidalTelemetry Telemetry;

	void Render(FRHICommandListImmediate& Cmd, FRHITexture* Target, const FCurrentFrame& Frame)
	{
		Tidal = FTidalState{};
		FRDGBuilder Graph(Cmd);
		auto* Destination = RegisterExternalTexture(Graph, Target, TEXT("Current.Output"));
		if (Frame.Matter.Mode == 7)
		{
			Buffer.SafeRelease();
			History.SafeRelease();
			if (Fluid.Velocity) Fluid = FLiquidState{};
			Pigment.Render(Graph, Destination, Frame.Liquid, Frame.Matter, Frame.Pigment, Frame.RandomSeed,
				Frame.Delta, Frame.Camera, Frame.Grade);
			Graph.SetTextureAccessFinal(Destination, ERHIAccess::SRVMask);
			Graph.Execute();
			return;
		}
		if (Pigment.Velocity) Pigment = FPigmentState{};
		if (Frame.Matter.Mode >= 4)
		{
			Buffer.SafeRelease();
			History.SafeRelease();
			Fluid.Render(Graph, Destination, Frame.Liquid, Frame.Matter, Frame.RandomSeed,
				Frame.Delta, Frame.Camera, Frame.Grade);
			Graph.SetTextureAccessFinal(Destination, ERHIAccess::SRVMask);
			Graph.Execute();
			return;
		}
		if (Fluid.Velocity) Fluid = FLiquidState{};
		const FIntPoint Size = Target->GetSizeXY();
		const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
		const bool bNew = !Buffer || LastCount != Frame.Population || LastSeed != Frame.RandomSeed;
		LastCount = Frame.Population;
		LastSeed = Frame.RandomSeed;
		FRDGBufferRef Data = bNew
			? Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), LastCount * 2), TEXT("Current.Tracers"))
			: Graph.RegisterExternalBuffer(Buffer);
		if (bNew)
		{
			Buffer = Graph.ConvertToExternalBuffer(Data);
		}

		auto* Sim = Graph.AllocParameters<FCurrentCS::FParameters>();
		Sim->Particles = Graph.CreateUAV(Data);
		Sim->Forces = Frame.Forces;
		Sim->Time = Frame.Time;
		Sim->Steps = Frame.Steps;
		Sim->Reset = bNew;
		Sim->Population = LastCount;
		Sim->RandomSeed = LastSeed;
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Current.Advect"), TShaderMapRef<FCurrentCS>(Shaders),
			Sim, FComputeShaderUtils::GetGroupCount(int32(LastCount), 128));

		auto* LightMap = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
			FClearValueBinding::Transparent, TexCreate_RenderTargetable | TexCreate_ShaderResource), TEXT("Current.Pigment"));
		auto* Draw = Graph.AllocParameters<FDrawCurrent>();
		Draw->Vertex.Tracers = Graph.CreateSRV(Data);
		Draw->Vertex.Lens = Frame.Lens;
		Draw->Vertex.Camera = Frame.Camera;
		Draw->RenderTargets[0] = FRenderTargetBinding(LightMap, ERenderTargetLoadAction::EClear);
		const bool bMatter = Frame.Matter.Mode != 0;
		FFilmPermutation Film;
		Film.Set<FMatterPass>(bMatter);
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMScatter, "Current.Scatter");
			Graph.AddPass(RDG_EVENT_NAME("Project"), Draw, ERDGPassFlags::Raster,
			[Draw, Size, Shaders, Film, N = LastCount](FRHICommandList& RHICmdList)
			{
				TShaderMapRef<FCurrentVS> VS(Shaders, Film);
				TShaderMapRef<FCurrentPS> PS(Shaders, Film);
				FGraphicsPipelineStateInitializer Pipeline;
				RHICmdList.ApplyCachedRenderTargets(Pipeline);
				Pipeline.BlendState = TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_One, BO_Add, BF_One, BF_One>::GetRHI();
				Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
				Pipeline.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
				Pipeline.PrimitiveType = PT_TriangleList;
				Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
				Pipeline.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
				Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
				RHICmdList.SetViewport(0, 0, 0, Size.X, Size.Y, 1);
				SetGraphicsPipelineState(RHICmdList, Pipeline, 0);
				SetShaderParameters(RHICmdList, VS, VS.GetVertexShader(), Draw->Vertex);
				RHICmdList.DrawPrimitive(0, 2, N);
			});
		}

		auto* Finish = Graph.AllocParameters<FDevelopCS::FParameters>();
		Finish->Pigment = LightMap;
		const bool bHistory = !bNew && History && History->GetDesc().Extent == Size && bMatterHistory == bMatter;
		bMatterHistory = bMatter;
		Finish->Previous = bHistory ? Graph.RegisterExternalTexture(History) : LightMap;
		Finish->Retention = bHistory ? Frame.Retention : 0.f;
		const uint8 Mips = bMatter ? FMath::Min(5u, 1u + FMath::FloorLog2(uint32(Size.GetMin()))) : 1;
		auto* Exposure = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
			FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource, Mips), TEXT("Current.Exposure"));
		Finish->Exposure = Graph.CreateUAV(Exposure);
		Finish->LinearSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp>::GetRHI();
		Finish->OutputImage = bMatter ? nullptr : Graph.CreateUAV(Destination);
		Finish->Grade = Frame.Grade;
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMDevelop, "Current.Develop");
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Exposure"), TShaderMapRef<FDevelopCS>(Shaders, Film),
				Finish, FComputeShaderUtils::GetGroupCount(Size, FIntPoint(8, 8)));
			if (Mips > 1)
			{
				FGenerateMips::Execute(Graph, GMaxRHIFeatureLevel, Exposure, FGenerateMipsParams(), EGenerateMipsPass::Compute);
			}
		}
		Graph.QueueTextureExtraction(Exposure, &History);
		if (bMatter)
		{
			Frame.Matter.Render(Graph, Data, LastCount, Exposure, Destination, Frame.Camera, Frame.Grade);
		}
		Graph.SetTextureAccessFinal(Destination, ERHIAccess::SRVMask);
		Graph.Execute();
	}
};

ACurrentGameMode::ACurrentGameMode()
{
	DefaultPawnClass = nullptr;
	HUDClass = ACurrentHUD::StaticClass();
}

void ACurrentHUD::BeginPlay()
{
	Super::BeginPlay();
	State = MakeShared<FCurrentState, ESPMode::ThreadSafe>();
	bReview = FParse::Param(FCommandLine::Get(), TEXT("CurrentReview"));
	bProfile = FParse::Param(FCommandLine::Get(), TEXT("CurrentProfile"));
	bCsvProfile = FParse::Param(FCommandLine::Get(), TEXT("ExitAfterCsvProfiling"));
	bCadence = FParse::Param(FCommandLine::Get(), TEXT("FocusCadence"));
	FParse::Value(FCommandLine::Get(), TEXT("CadenceFps="), CadenceFps);
	FParse::Value(FCommandLine::Get(), TEXT("CadenceWarmup="), CadenceWarmup);
	FParse::Value(FCommandLine::Get(), TEXT("CadenceCount="), CadenceCount);
	CadenceFps = FMath::Clamp(CadenceFps, 15, 240);
	CadenceWarmup = FMath::Clamp(CadenceWarmup, 30, 3600);
	CadenceCount = FMath::Clamp(CadenceCount, 2, 60);
	// -From=n reaches that simulated second quickly before a cadence capture or a profile begins.
	FParse::Value(FCommandLine::Get(), TEXT("From="), SkipTo);
	if (!bCadence && !bCsvProfile) SkipTo = 0;
	bRequestedFullscreen = FParse::Param(FCommandLine::Get(), TEXT("fullscreen"));
	FParse::Value(FCommandLine::Get(), TEXT("ResX="), RequestedResX);
	FParse::Value(FCommandLine::Get(), TEXT("ResY="), RequestedResY);
	auto* Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(-420,0,0), FRotator::ZeroRotator);
	Camera->GetCameraComponent()->SetFieldOfView(46.f);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	FocalRatio = .5f / FMath::Tan(FMath::DegreesToRadians(.5f * Camera->GetCameraComponent()->FieldOfView));
	CameraDistance = -Camera->GetActorLocation().X / 100.f;
	PlayerOwner->bAutoManageActiveCameraTarget = false;
	PlayerOwner->SetViewTarget(Camera);
	PlayerOwner->bShowMouseCursor = false;
	// v3 is a real scene, so it is built before the first frame and not drawn from here.
	if (FLivingMatter::ReadControls().Mode == 9 && (Stage = GetWorld()->SpawnActor<ASandstoneStage>())) Stage->Camera = Camera;
}

// 019 follows the same clock, seed and landscape as the picture.
static FScoreInput Score(const FPigmentControls& P, double Time, float Speed, uint32 Seed)
{
	FScoreInput S;
	FVector4f Motion, Variation;
	P.Mood(Time, Seed, S.Landscape, Motion, Variation);
	S.Time = Time; S.Speed = Speed; S.Period = P.ReturnPeriod; S.Seed = Seed; S.Act = P.Act;
	S.Stillness = Motion.X; S.Bloom = Motion.Y; S.Warmth = Variation.Z;
	S.Night = FMath::SmoothStep(-.10f, .55f, -FMath::Sin((P.Hour - 6.f) / 24.f * 2.f * PI));
	S.bCadence = P.Pass >= 25; S.bTheme = P.Pass == 26; S.bSpare = P.Pass == 27; S.bSolo = P.Pass >= 28; S.bLonger = P.Pass >= 29;
	if (S.bCadence)
	{
		// The key of the coming return, so the quiet can lead into it.
		FVector4f A, B;
		P.Mood(FRemembrance(Time, P.ReturnPeriod, Seed, P.Act).Centre - 4.0, Seed, S.Returning, A, B);
	}
	S.Volume = FMath::Clamp(CVarSound.GetValueOnGameThread(), 0.f, 1.f);
	return S;
}

void ACurrentHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	Keys.Reset();
	ENQUEUE_RENDER_COMMAND(ReleaseCurrent)([Keep = MoveTemp(State)](FRHICommandListImmediate&) mutable { Keep.Reset(); });
	Super::EndPlay(Reason);
}

void ACurrentHUD::DrawHUD()
{
	if (!Canvas || !State || Canvas->SizeX < 1 || Canvas->SizeY < 1) return;
	if (Stage)
	{
		Stage->DrawOverlay(Canvas);
		return;
	}
	const int32 W = Canvas->SizeX, H = Canvas->SizeY;
	if (!Image || Image->SizeX != W || Image->SizeY != H)
	{
		Image = NewObject<UTextureRenderTarget2D>(this);
		Image->bCanCreateUAV = true;
		Image->InitCustomFormat(W, H, PF_FloatRGBA, true);
		Image->UpdateResourceImmediate(true);
	}
	UGameViewportClient* GVC = GEngine ? GEngine->GameViewport : nullptr;
	// v2 draws no world, so the engine need not render its empty one.
	const bool bTidal = FLivingMatter::ReadControls().Mode == 8;
	if (GVC) GVC->bDisableWorldRendering = bTidal;
	FViewport* VP = GVC ? GVC->Viewport : nullptr;
	const FIntPoint CanvasSize(W, H);
	const FIntPoint TargetSize(Image->SizeX, Image->SizeY);
	const FIntPoint ViewportSize = VP ? VP->GetSizeXY() : FIntPoint::ZeroValue;
	const float DPIScale = GVC ? GVC->GetDPIScale() : 1.f;
	const FPigmentControls PigmentNow = FPigmentControls::Read();
	if (!bLoggedStartupRes || CanvasSize != LastCanvasSize || TargetSize != LastTargetSize || ViewportSize != LastViewportSize || PigmentNow.Pass != LastLoggedPass)
	{
		const TCHAR* Reason = !bLoggedStartupRes ? TEXT("startup") : (PigmentNow.Pass != LastLoggedPass && CanvasSize == LastCanvasSize && TargetSize == LastTargetSize && ViewportSize == LastViewportSize) ? TEXT("pass") : TEXT("resize");
		UE_LOG(LogTemp, Display,
			TEXT("Display surfaces [%s]: canvas=%dx%d, artworkRT=%dx%d, viewport=%dx%d, sysRes=%dx%d, dpiScale=%.3f, fullscreen=%d, pass=%d, grains=%d"),
			Reason, CanvasSize.X, CanvasSize.Y, TargetSize.X, TargetSize.Y, ViewportSize.X, ViewportSize.Y,
			GSystemResolution.ResX, GSystemResolution.ResY, DPIScale, bRequestedFullscreen ? 1 : 0, PigmentNow.Pass, PigmentNow.Count);
		if (VP && FCString::Strcmp(Reason, TEXT("pass")) != 0)
		{
			ENQUEUE_RENDER_COMMAND(LogBackbufferSize)([VP, Reason](FRHICommandListImmediate&)
			{
				if (FRHITexture* BackBuffer = VP->GetRenderTargetTexture())
				{
					const FIntPoint BBSize = BackBuffer->GetSizeXY();
					UE_LOG(LogTemp, Display, TEXT("Display backbuffer [%s]: backbuffer=%dx%d"), Reason, BBSize.X, BBSize.Y);
				}
			});
		}
		const bool bExpect4K = RequestedResX >= 3840 || RequestedResY >= 2160;
		const bool bShortCanvas = CanvasSize.X < 3840 || CanvasSize.Y < 2160;
		const bool bShortTarget = TargetSize.X < 3840 || TargetSize.Y < 2160;
		const bool bShortViewport = ViewportSize.X > 0 && (ViewportSize.X < 3840 || ViewportSize.Y < 2160);
		if (bExpect4K && (bShortCanvas || bShortTarget || bShortViewport))
		{
			UE_LOG(LogTemp, Warning,
				TEXT("4K resolution fallback detected [%s]: requested=%dx%d, canvas=%dx%d, artworkRT=%dx%d, viewport=%dx%d, dpiScale=%.3f"),
				Reason, RequestedResX, RequestedResY, CanvasSize.X, CanvasSize.Y, TargetSize.X, TargetSize.Y, ViewportSize.X, ViewportSize.Y, DPIScale);
		}
		bLoggedStartupRes = true;
		LastCanvasSize = CanvasSize;
		LastTargetSize = TargetSize;
		LastViewportSize = ViewportSize;
		LastLoggedPass = PigmentNow.Pass;
	}
	if (bTidal)
	{
		DrawTidal(W, H);
		return;
	}
	// Fixed steps make seed comparisons independent of presentation rate.
	// In cadence capture, use live display delta during warm-up and exact display cadence during the PNG burst so disk I/O stalls do not inflate Delta.
	const float SpeedNow = FMath::Clamp(CVarCurrentSpeed.GetValueOnGameThread(), 0.f, 3.f);
	const bool bInCadenceBurst = bCadence && Frame >= CadenceWarmup && Frame < CadenceWarmup + CadenceCount;
	const double WallDelta = bInCadenceBurst ? (1.0 / double(CadenceFps)) : double(FMath::Min(0.1f, GetWorld()->GetDeltaSeconds()));
	const bool bSkipping = Skipped < SkipTo;
	const double Delta = bReview || bSkipping ? 2.0 / 60.0 : WallDelta * SpeedNow;
	Accumulator += Delta * 60.0;
	const uint32 Steps = FMath::Min(6, int32(Accumulator));
	Accumulator = FMath::Min(1.0, Accumulator - Steps);
	const float Persistence = CVarCurrentPersistence.GetValueOnGameThread();
	FCurrentFrame Params = {
		uint32(FMath::Clamp(CVarCurrentCount.GetValueOnGameThread(), 1, 2000000)), uint32(CVarCurrentSeed.GetValueOnGameThread()), Steps, float(Elapsed),
		FVector4f{CVarCurrentCurl.GetValueOnGameThread(), CVarCurrentDetail.GetValueOnGameThread(), CVarCurrentPull.GetValueOnGameThread(), CVarCurrentPush.GetValueOnGameThread()},
		FVector4f{float(W), float(H), CVarCurrentRadius.GetValueOnGameThread(), CVarCurrentShutter.GetValueOnGameThread()},
		FVector4f{1.f/W, 1.f/H, CVarCurrentLight.GetValueOnGameThread(), CVarCurrentGlow.GetValueOnGameThread()},
		FVector3f(CameraDistance, FocalRatio, float(Accumulator / 60.0)),
		Persistence > 0 ? FMath::Exp(-float(Delta)/Persistence) : 0.f,
		FLivingMatter::ReadControls(), FLiquidControls::Read(), PigmentNow, float(Delta)
	};
	// 016: each date opens differently. Set once, so midnight does not interrupt a viewing.
	static const uint32 Today = [] { const FDateTime D = FDateTime::Now(); return uint32(D.GetYear() * 10000 + D.GetMonth() * 100 + D.GetDay()); }();
	if (PigmentNow.Pass >= 21 && Params.RandomSeed == 71 && !bReview && !bProfile && !bCsvProfile && !bCadence) Params.RandomSeed = Today;
	if (Params.Matter.Mode == 7 && PigmentNow.Pass >= 24)
	{
		// -ScoreWav=file -ScoreSeconds=n writes the music alone and closes.
		FString Path;
		if (FParse::Value(FCommandLine::Get(), TEXT("ScoreWav="), Path))
		{
			double Seconds = 240, From = 0;
			FParse::Value(FCommandLine::Get(), TEXT("ScoreSeconds="), Seconds);
			FParse::Value(FCommandLine::Get(), TEXT("ScoreFrom="), From);
			const bool bWrote = WriteScore(Path, Seconds, 0, [&](double T) { return Score(PigmentNow, From + T * SpeedNow, SpeedNow, Params.RandomSeed); });
			UE_LOG(LogTemp, Display, TEXT("Score %s %s"), bWrote ? TEXT("written to") : TEXT("could not be written to"), *Path);
			FPlatformMisc::RequestExit(false);
			return;
		}
		// The simulation starts again whenever the pass, seed or grain count changes. So does the music.
		const FIntVector Now(PigmentNow.Pass, int32(Params.RandomSeed), PigmentNow.Count);
		if (Now != MusicFor)
		{
			MusicFor = Now;
			MusicTime = 0;
			if (Music) { Music->Stop(); Music->DestroyComponent(); }
			Music = nullptr;
			// -Logic=name sends 023 to that Mac instead of playing it here.
			FString Mac;
			const bool bLive = !bReview && !bProfile && !bCsvProfile && !bCadence;
			if (bLive && PigmentNow.Pass >= 28 && FParse::Value(FCommandLine::Get(), TEXT("Logic="), Mac) && !Mac.IsEmpty())
			{
				if (Keys) Keys->Restart(); else Keys = MakeShared<FLiveKeys>(Mac);
			}
			else Keys.Reset();
			if (bLive && !Keys)
			{
				Music = NewObject<UNocturneComponent>(this);
				Music->RegisterComponent();
				Music->Tell(Score(PigmentNow, 0, SpeedNow, Params.RandomSeed));
				Music->Start();
			}
		}
		MusicTime += Delta;
		if (Keys) Keys->Tell(Score(PigmentNow, MusicTime, SpeedNow, Params.RandomSeed));
		// -LogicSeconds=n closes after that long, for the check.
		float LogicSeconds = 0;
		if (Keys && FParse::Value(FCommandLine::Get(), TEXT("LogicSeconds="), LogicSeconds) && MusicTime > LogicSeconds * SpeedNow) FPlatformMisc::RequestExit(false);
		if (Music) Music->Tell(Score(PigmentNow, MusicTime, SpeedNow, Params.RandomSeed));
	}
	else if (Music || Keys)
	{
		Keys.Reset();
		if (Music) { Music->Stop(); Music->DestroyComponent(); }
		Music = nullptr;
		MusicFor = FIntVector(0, 0, 0);
	}
	const bool bLiquid = Params.Matter.Mode >= 4;
	const bool bClip = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("LiquidClip"));
	const bool bLong = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("LiquidLong"));
	const bool bProbe = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("LiquidProbe"));
	const bool bSpot = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("FocusSpot"));
	const bool bCycle = bLong && Params.Matter.Mode == 7 && Params.Pigment.Pass >= 3;
	if ((bProfile || bCsvProfile) && Frame == 120)
	{
		UE_LOG(LogTemp, Display, TEXT("Artwork target %dx%d, pass %d, grains %d, viewport %dx%d, dpiScale %.3f"),
			W, H, Params.Pigment.Pass, Params.Pigment.Count, ViewportSize.X, ViewportSize.Y, DPIScale);
	}
	bool bCapture = false;
	if (bReview)
	{
		++Frame;
		// -Every=N captures an even contact sheet through -Until=M.
		int32 Every = 0;
		FParse::Value(FCommandLine::Get(), TEXT("Every="), Every);
		auto Captured = [&](int32 F)
		{
			if (Every > 0) return F % Every == 0;
			return bProbe ? F >= 360 && F <= 365 :
				bSpot ? F == 360 || F == 361 :
				bClip ? F >= 240 && F < 540 :
				F == 90 || F == 360 || F == 361 || F == 900 || F == 1800 ||
				(bLiquid && F == 450) || (bLong && (F == 3600 || F == 5400 || F == 9000)) ||
				(bCycle && (F == 6300 || F == 11700 || F == 14400 || F == 16800));
		};
		bCapture = Captured(Frame);
		if (bProbe && Frame > 360)
		{
			Params.Delta = 0;
			Params.Liquid.View = Frame - 360;
			if (Frame == 364) Params.Matter.Samples = 256;
		}
		// From 007 on, a still needs the frames before it, as live playback has.
		bool bDraw = bCapture;
		if (Params.Pigment.Pass >= 12) for (int32 Lead = 1; Lead <= 20 && !bDraw; ++Lead) bDraw = Captured(Frame + Lead);
		Params.Liquid.SkipImage = !bDraw;
	}
	if (bSkipping)
	{
		Skipped += Delta;
		Params.Liquid.SkipImage = true;
		if (Skipped >= SkipTo && bCsvProfile) GEngine->Exec(GetWorld(), TEXT("CsvProfile Frames=900"));
	}
	Elapsed += Steps / 60.0;
	FTextureRenderTargetResource* Resource = Image->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(DrawCurrent)([Keep = State, Resource, Params](FRHICommandListImmediate& Cmd)
	{
		Keep->Render(Cmd, Resource->GetRenderTargetTexture(), Params);
	});
	DrawTexture(Image, 0, 0, W, H, 0, 0, 1, 1, FLinearColor::White, BLEND_Opaque);
	if (Keys && !Keys->HasConnected() && MusicTime > 5 * SpeedNow)
		DrawText(TEXT("Looking for Logic on the Mac. To test the link, close this and run:  LivingCurrent.cmd logictest"), FLinearColor(.45f, .5f, .5f), W * .03f, H * .95f, GEngine->GetMediumFont(), H / 1080.f);
	if (bProfile && !bReview && !bCadence && ++Frame == 800) FPlatformMisc::RequestExit(false);
	if (bCsvProfile && !bProfile && !bReview && !bCadence && !bSkipping) ++Frame;
	if (bCadence && !bReview && !bSkipping)
	{
		if (bInCadenceBurst)
		{
			static const TCHAR* FocusNames[] = { TEXT("FocusA"), TEXT("FocusB"), TEXT("FocusC"), TEXT("FocusD"), TEXT("P007"), TEXT("P008"), TEXT("P009"), TEXT("P010"), TEXT("P011"), TEXT("P012"), TEXT("P013"), TEXT("P014"), TEXT("P015"), TEXT("P016"), TEXT("P017"), TEXT("P018"), TEXT("P019"), TEXT("P020"), TEXT("P021"), TEXT("P022"), TEXT("P023"), TEXT("P024"), TEXT("P025") };
			const TCHAR* Series = Params.Pigment.Pass >= 8 ? FocusNames[FMath::Clamp(Params.Pigment.Pass - 8, 0, 22)] : TEXT("GeoD");
			FString Name = FString::Printf(TEXT("Cadence_%s_%dfps"), Series, CadenceFps);
			FString Tag;
			if (FParse::Value(FCommandLine::Get(), TEXT("CaptureTag="), Tag) && !Tag.IsEmpty())
			{
				Name += TEXT("_") + Tag;
			}
			Name += FString::Printf(TEXT("_%dx%d_%04d.png"), W, H, Frame);
			UE_LOG(LogTemp, Display, TEXT("Cadence frame %d: simDelta=%.6f, wallDelta=%.6f, pass=%d -> %s"),
				Frame, Delta, WallDelta, Params.Pigment.Pass, *Name);
			FScreenshotRequest::RequestScreenshot(Name, false, false);
		}
		++Frame;
		if (Frame >= CadenceWarmup + CadenceCount + 6) FPlatformMisc::RequestExit(false);
	}
	if (bReview)
	{
		if (Frame == 420) ReviewStart = FPlatformTime::Seconds();
		if (Frame == 870)
		{
			UE_LOG(LogTemp, Display, TEXT("Review mode %d: 450 frames in %.3f s at %dx%d, seed %u"),
				Params.Matter.Mode, FPlatformTime::Seconds() - ReviewStart, W, H, Params.RandomSeed);
		}
		if (bCapture)
		{
			static const TCHAR* GeologyNames[] = { TEXT("GeoA"), TEXT("GeoB"), TEXT("GeoC"), TEXT("GeoD") };
			static const TCHAR* FocusNames[] = { TEXT("FocusA"), TEXT("FocusB"), TEXT("FocusC"), TEXT("FocusD"), TEXT("P007"), TEXT("P008"), TEXT("P009"), TEXT("P010"), TEXT("P011"), TEXT("P012"), TEXT("P013"), TEXT("P014"), TEXT("P015"), TEXT("P016"), TEXT("P017"), TEXT("P018"), TEXT("P019"), TEXT("P020"), TEXT("P021"), TEXT("P022"), TEXT("P023"), TEXT("P024"), TEXT("P025") };
			const bool bNativeRef = Params.Matter.Mode == 7 && Params.Pigment.Pass == 7 && FParse::Param(FCommandLine::Get(), TEXT("NativeRef"));
			const bool bCheckGeo = Params.Matter.Mode == 7 && Params.Pigment.Pass == 7 && FParse::Param(FCommandLine::Get(), TEXT("CheckGeo"));
			const bool bFocus = Params.Matter.Mode == 7 && Params.Pigment.Pass >= 8;
			const TCHAR* FluidName = Params.Matter.Mode == 7 ? (
				bFocus ? FocusNames[FMath::Clamp(Params.Pigment.Pass - 8, 0, 22)] :
				bNativeRef ? TEXT("GeoDRef") :
				bCheckGeo ? TEXT("GeoCheck") :
				Params.Pigment.Pass >= 4 ? GeologyNames[Params.Pigment.Pass - 4] :
				Params.Pigment.Pass == 3 ? (FParse::Param(FCommandLine::Get(), TEXT("CheckEarth")) ? TEXT("EarthCheck") : TEXT("Earth")) :
				Params.Pigment.Pass == 2 ? TEXT("Earth2") : Params.Pigment.Pass == 1 ? TEXT("Earth1") :
				FParse::Param(FCommandLine::Get(), TEXT("CheckBaseline")) ? TEXT("Baseline") : TEXT("Pigment")) :
				Params.Matter.Mode == 6 ? TEXT("Cinematic") :
				Params.Matter.Mode == 5 ? TEXT("Turbulence") : TEXT("Liquid");
			FString Name = bLiquid ? FString(FluidName) + (bClip ? TEXT("Clip") : bProbe ? TEXT("Probe") : TEXT("")) :
				Params.Matter.Mode ? FString::Printf(TEXT("Matter%d"), Params.Matter.Mode) : TEXT("Current");
			FString Tag;
			if (FParse::Value(FCommandLine::Get(), TEXT("CaptureTag="), Tag) && !Tag.IsEmpty())
			{
				Name += TEXT("_") + Tag;
			}
			if (bFocus || bNativeRef)
			{
				Name += FString::Printf(TEXT("_%dx%d"), W, H);
			}
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s_%04d.png"), *Name, Frame), false, false);
		}
		int32 Until = 0;
		FParse::Value(FCommandLine::Get(), TEXT("Until="), Until);
		if (Frame == (Until > 0 ? Until + 10 : bProbe ? 375 : bSpot ? 370 : bClip ? 550 : bCycle ? 16810 : bLong ? 9010 : 1810)) FPlatformMisc::RequestExit(false);
	}
}

// v2. One second of simulation is one second of viewing. The water, the forms, the light and the color all read one clock.
void ACurrentHUD::DrawTidal(int32 W, int32 H)
{
	const uint32 TidalSeed = uint32(CVarCurrentSeed.GetValueOnGameThread());
	const FIntVector TidalMusic(-8, int32(TidalSeed), 0);
	if (Music && MusicFor != TidalMusic) { Music->Stop(); Music->DestroyComponent(); Music = nullptr; MusicFor = FIntVector(0, 0, 0); }
	Keys.Reset();
	auto Heard = [&](const FTidalReading& R)
	{
		FScoreInput S;
		S.bTide = true; S.Seed = TidalSeed; S.Time = R.Clock; S.Speed = 1;
		S.Weight = R.Weight; S.Shear = R.PeakShear; S.Energy = R.MeanKineticEnergy; S.Crest = R.CrestCoverage;
		S.Volume = FMath::Clamp(CVarSound.GetValueOnGameThread(), 0.f, 1.f);
		return S;
	};
	// -TidalScore=file -TidalFrom=log writes the sound for readings recorded earlier with -TidalLog, then closes. -Stems adds each layer alone.
	FString ScoreTo, ScoreFrom;
	if (FParse::Value(FCommandLine::Get(), TEXT("TidalScore="), ScoreTo) && FParse::Value(FCommandLine::Get(), TEXT("TidalFrom="), ScoreFrom))
	{
		TArray<FString> Lines;
		TArray<FTidalReading> Told;
		FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectSavedDir() / ScoreFrom));
		for (int32 I = 1; I < Lines.Num(); ++I)
		{
			TArray<FString> V;
			if (Lines[I].ParseIntoArray(V, TEXT(",")) < 9) continue;
			FTidalReading R;
			R.Clock = FCString::Atod(*V[0]); R.Weight = FCString::Atof(*V[1]); R.MeanKineticEnergy = FCString::Atof(*V[5]); R.PeakShear = FCString::Atof(*V[6]); R.CrestCoverage = FCString::Atof(*V[8]);
			Told.Add(R);
		}
		if (Told.Num())
		{
			const double Began = Told[0].Clock;
			for (int32 Only : { 7, 1, 2, 4 })
			{
				if (Only != 7 && !FParse::Param(FCommandLine::Get(), TEXT("Stems"))) break;
				int32 At = 0;
				const FString Path = FPaths::ProjectSavedDir() / (Only == 7 ? ScoreTo : FPaths::GetPath(ScoreTo) / FString::Printf(TEXT("%s_%d.wav"), *FPaths::GetBaseFilename(ScoreTo), Only));
				const double Length = FMath::FloorToDouble(Told.Last().Clock - Began + .5);
				const bool bWrote = WriteScore(Path, Length, 0, [&](double T)
				{
					while (At + 1 < Told.Num() && Told[At + 1].Clock - Began <= T) ++At;
					FScoreInput S = Heard(Told[At]);
					S.Layers = Only;
					if (T > Length - 5) S.Volume = 0; // the file ends with a fade
					return S;
				});
				UE_LOG(LogTemp, Display, TEXT("Tidal score %s %s"), bWrote ? TEXT("written to") : TEXT("could not be written to"), *Path);
			}
		}
		FPlatformMisc::RequestExit(false);
		return;
	}
	static IConsoleVariable* Epoch = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Oceanic.Epoch"));
	auto Pressed = [&](const FKey& Key) { return !bReview && PlayerOwner && PlayerOwner->WasInputKeyJustPressed(Key); };
	if (Pressed(EKeys::One)) Epoch->Set(1, ECVF_SetByConsole);
	if (Pressed(EKeys::Two)) Epoch->Set(2, ECVF_SetByConsole);
	if (Pressed(EKeys::Three)) Epoch->Set(3, ECVF_SetByConsole);
	if (Pressed(EKeys::G)) {
		static IConsoleVariable* Gray = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Oceanic.Grayscale"));
		Gray->Set(Gray->GetInt() ? 0 : 1, ECVF_SetByConsole);
	}
	if (Pressed(EKeys::SpaceBar)) bPaused = !bPaused;
	if (Pressed(EKeys::R)) PulseAt = TidalClock;
	if (Pressed(EKeys::H)) bOverlay = !bOverlay;
	// Same as typing both in the console: timings on screen, and one GPU breakdown in the log.
	if (Pressed(EKeys::P) && GEngine)
	{
		GEngine->Exec(GetWorld(), TEXT("stat unit"));
		GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
	}
	const bool bSave = Pressed(EKeys::S);

	FTidalFrame F = FTidalFrame::Read();
	int32 Every = 300, Until = 900, Pulse = -1, ReviewFps = 30;
	if (Frame == 0 && (bReview || bProfile)) FParse::Value(FCommandLine::Get(), TEXT("StartAt="), TidalClock);
	if (bReview)
	{
		FParse::Value(FCommandLine::Get(), TEXT("Every="), Every);
		FParse::Value(FCommandLine::Get(), TEXT("Until="), Until);
		FParse::Value(FCommandLine::Get(), TEXT("PulseFrame="), Pulse);
		FParse::Value(FCommandLine::Get(), TEXT("ReviewFps="), ReviewFps);
		if (++Frame == Pulse) PulseAt = TidalClock;
		// -MorphAt=frame -MorphTo=1|2 presses a key during a review.
		int32 MorphAt = -1, MorphTo = 2;
		FParse::Value(FCommandLine::Get(), TEXT("MorphAt="), MorphAt);
		FParse::Value(FCommandLine::Get(), TEXT("MorphTo="), MorphTo);
		if (Frame == MorphAt) { Epoch->Set(MorphTo, ECVF_SetByConsole); F.Epoch = MorphTo; }
	}
	const double Wall = bReview ? 1.0 / FMath::Max(1, ReviewFps) : FMath::Min(.1, double(GetWorld()->GetDeltaSeconds()));
	const double Delta = bPaused ? 0.0 : Wall * F.TimeScale;
	TidalClock += Delta;
	TidalShown += Wall;

	const float Goal = F.WeightOverride >= 0 ? F.WeightOverride : F.Epoch == 1 ? 1.f : F.Epoch == 2 ? 0.f : FOceanicChronometer{ TidalClock }.Epoch();
	// A forced epoch still arrives as a slow change, never a cut.
	MonolithWeight = MonolithWeight < 0 ? Goal : FMath::FInterpConstantTo(MonolithWeight, Goal, float(Delta), 1.f / FTidalFrame::MorphSeconds());
	F.Weight = FMath::SmoothStep(0.f, 1.f, MonolithWeight);
	F.Delta = Delta;
	F.Clock = TidalClock;
	F.CameraDistance = CameraDistance;
	F.FocalRatio = FocalRatio;
	F.Seed = TidalSeed;
	const float Since = float(TidalClock - PulseAt);
	F.Impulse = FMath::SmoothStep(0.f, 7.f, Since) * (1.f - FMath::SmoothStep(16.f, 48.f, Since));
	F.Fade = bReview ? 1.f : FMath::SmoothStep(0.f, 5.f, float(TidalShown));
	// -Burst=n saves that many consecutive frames ending at each capture.
	int32 Burst = 1;
	FParse::Value(FCommandLine::Get(), TEXT("Burst="), Burst);
	const int32 ToGo = bReview ? (Every - Frame % Every) % Every : 0;
	const bool bCapture = bReview && ToGo < Burst && Frame <= Until;
	// The temporal pass needs the frames before a still, as live playback has.
	static const bool bDrawAll = FParse::Param(FCommandLine::Get(), TEXT("DrawAll"));
	F.bSkipImage = bReview && ToGo > Burst + 45 && !bDrawAll;
	// -TidalLog=file writes the readings, one line each -LogEvery=n frames. -Soak checks every grain, cell and pixel as well.
	static FString LogTo;
	static int32 LogEvery = 1;
	if (LogTo.IsEmpty() && Frame <= 1 && FParse::Value(FCommandLine::Get(), TEXT("TidalLog="), LogTo))
	{
		LogTo = FPaths::ProjectSavedDir() / LogTo;
		FParse::Value(FCommandLine::Get(), TEXT("LogEvery="), LogEvery);
		FFileHelper::SaveStringToFile(TEXT("clock,weight,stir,rift,crest,energy,peak_shear,mean_shear,crest_coverage,bad_grains,bad_silt,bad_water,bad_bed,bad_image,outside,grain_reach,silt_reach,framed,carried,bed_peak,bed_mean,luminance,dark,mid,high,clipped,frames_late,lock_ms\n"), *LogTo);
	}
	if (!LogTo.IsEmpty())
	{
		F.Measure = Frame % FMath::Max(1, LogEvery) ? 0 : FParse::Param(FCommandLine::Get(), TEXT("Soak")) ? 2 : 1;
		for (const FTidalReading& R : State->Telemetry.Take())
			TidalLines.Add(FString::Printf(TEXT("%.4f,%.5f,%.4f,%.4f,%.4f,%.8f,%.5f,%.6f,%.6f,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.5f,%.4f,%.5f,%.6f,%.4f,%.5f,%.5f,%.5f,%u,%d,%.4f"), R.Clock, R.Weight, R.Stir, R.Rift, R.Crest,
				R.MeanKineticEnergy, R.PeakShear, R.MeanShear, R.CrestCoverage, R.BadGrains, R.BadSilt, R.BadWater, R.BadBed, R.BadImage, R.Outside, R.GrainReach, R.SiltReach, R.Framed, R.Carried, R.BedPeak, R.BedMean,
				R.Luminance, R.Dark, R.Mid, R.High, R.Clipped, R.FramesLate, R.LockMs));
		if (TidalLines.Num() >= 60 || (bReview && Frame == Until + 9 && TidalLines.Num()))
		{
			FFileHelper::SaveStringToFile(FString::Join(TidalLines, TEXT("\n")) + TEXT("\n"), *LogTo, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
			TidalLines.Reset();
		}
	}

	if (!bReview && !bProfile)
	{
		// The sound hears the water a few frames late. Before the first reading it hears still water.
		FTidalReading Now;
		if (!State->Telemetry.Latest(Now)) Now.Weight = F.Weight;
		if (!Music)
		{
			MusicFor = TidalMusic;
			Music = NewObject<UNocturneComponent>(this);
			Music->RegisterComponent();
			Music->Tell(Heard(Now));
			Music->Start();
		}
		Music->Tell(Heard(Now));
	}

	FTextureRenderTargetResource* Resource = Image->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(DrawTidalFrame)([Keep = State, Resource, F](FRHICommandListImmediate& Cmd)
	{
		if (Keep->Pigment.Velocity) Keep->Pigment = FPigmentState{};
		FRDGBuilder Graph(Cmd);
		auto* Destination = RegisterExternalTexture(Graph, Resource->GetRenderTargetTexture(), TEXT("Tidal.Output"));
		Keep->Tidal.Render(Graph, Destination, F, Keep->Telemetry);
		Graph.SetTextureAccessFinal(Destination, ERHIAccess::SRVMask);
		Graph.Execute();
	});
	DrawTexture(Image, 0, 0, W, H, 0, 0, 1, 1, FLinearColor::White, BLEND_Opaque);

	if (bSave)
	{
		// The overlay is left out of the frame being saved.
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("OceanicCaptures"));
		IFileManager::Get().MakeDirectory(*Folder, true);
		const FString Name = Folder / FString::Printf(TEXT("Tidal_%s_w%03d_%dx%d_t%05d.png"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), FMath::RoundToInt(F.Weight * 100), W, H, int32(TidalClock));
		FScreenshotRequest::RequestScreenshot(Name, false, false);
		UE_LOG(LogTemp, Display, TEXT("Saving %s"), *Name);
	}
	else if (bOverlay)
	{
		const float Fps = 1.f / FMath::Max(1e-4f, FApp::GetDeltaTime());
		const float Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		const FTidalGesture G = FTidalGesture::At(TidalClock, F.Seed, F.Weight < .5f);
		const FString Pace = G.Resting() ? FString::Printf(TEXT("Resting, %.0f of %.0f s"), G.Age - G.Active, G.Rest) : FString::Printf(TEXT("Moving, %.0f of %.0f s"), G.Age, G.Active);
		const FString Text = FString::Printf(TEXT("%.1f fps   GPU %.2f ms   %dx%d\n%s   monolith %.2f   t %.0f s%s\n%s   rift %.2f\ngrain %.2f   bed %.4f   pulse %.2f"), Fps, Gpu, W, H,
			F.WeightOverride >= 0 ? TEXT("Weight override") : F.Epoch == 1 ? TEXT("Abyssal Monolith") : F.Epoch == 2 ? TEXT("Tidal Relief") : TEXT("Breathing cycle"),
			F.Weight, TidalClock, bPaused ? TEXT("   paused") : TEXT(""), *Pace, G.Rift, F.GrainSize, F.BedLuminance, F.Impulse);
		DrawText(Text, FLinearColor(.35f, .38f, .38f), W * .02f, H * .03f, GEngine->GetMediumFont(), H / 1080.f);
	}
	if (bProfile && !bReview && ++Frame == 800) FPlatformMisc::RequestExit(false);
	if (bCapture)
	{
		FString Tag = TEXT("v2");
		FParse::Value(FCommandLine::Get(), TEXT("CaptureTag="), Tag);
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Tidal_%s_%dx%d_%05d.png"), *Tag, W, H, Frame), false, false);
	}
	if (bReview && Frame == Until + 10) FPlatformMisc::RequestExit(false);
}
