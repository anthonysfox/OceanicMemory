#include "LivingCurrent.h"
#include "LivingMatter.h"
#include "LiquidMemory.h"
#include "PigmentMemory.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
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

	void Render(FRHICommandListImmediate& Cmd, FRHITexture* Target, const FCurrentFrame& Frame)
	{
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
	auto* Camera = GetWorld()->SpawnActor<ACameraActor>(FVector(-420,0,0), FRotator::ZeroRotator);
	Camera->GetCameraComponent()->SetFieldOfView(46.f);
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	FocalRatio = .5f / FMath::Tan(FMath::DegreesToRadians(.5f * Camera->GetCameraComponent()->FieldOfView));
	CameraDistance = -Camera->GetActorLocation().X / 100.f;
	PlayerOwner->bAutoManageActiveCameraTarget = false;
	PlayerOwner->SetViewTarget(Camera);
	PlayerOwner->bShowMouseCursor = false;
}

void ACurrentHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	ENQUEUE_RENDER_COMMAND(ReleaseCurrent)([Keep = MoveTemp(State)](FRHICommandListImmediate&) mutable { Keep.Reset(); });
	Super::EndPlay(Reason);
}

void ACurrentHUD::DrawHUD()
{
	if (!Canvas || !State || Canvas->SizeX < 1 || Canvas->SizeY < 1) return;
	const int32 W = Canvas->SizeX, H = Canvas->SizeY;
	if (!Image || Image->SizeX != W || Image->SizeY != H)
	{
		Image = NewObject<UTextureRenderTarget2D>(this);
		Image->bCanCreateUAV = true;
		Image->InitCustomFormat(W, H, PF_FloatRGBA, true);
		Image->UpdateResourceImmediate(true);
	}
	// Fixed steps make seed comparisons independent of presentation rate.
	const double Delta = bReview ? 2.0 / 60.0 : FMath::Min(0.1f, GetWorld()->GetDeltaSeconds()) * FMath::Clamp(CVarCurrentSpeed.GetValueOnGameThread(), 0.f, 3.f);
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
		FLivingMatter::ReadControls(), FLiquidControls::Read(), FPigmentControls::Read(), float(Delta)
	};
	const bool bLiquid = Params.Matter.Mode >= 4;
	const bool bClip = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("LiquidClip"));
	const bool bLong = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("LiquidLong"));
	const bool bProbe = bReview && bLiquid && FParse::Param(FCommandLine::Get(), TEXT("LiquidProbe"));
	const bool bCycle = bLong && Params.Matter.Mode == 7 && Params.Pigment.Pass >= 3;
	if (bProfile && Frame == 120)
	{
		UE_LOG(LogTemp, Display, TEXT("Artwork target %dx%d, pass %d, grains %d"), W, H, Params.Pigment.Pass, Params.Pigment.Count);
	}
	bool bCapture = false;
	if (bReview)
	{
		++Frame;
		bCapture = bProbe ? Frame >= 360 && Frame <= 365 :
			bClip ? Frame >= 240 && Frame < 540 :
			Frame == 90 || Frame == 360 || Frame == 361 || Frame == 900 || Frame == 1800 ||
			(bLiquid && Frame == 450) || (bLong && (Frame == 3600 || Frame == 5400 || Frame == 9000));
		if (bCycle && (Frame == 6300 || Frame == 11700 || Frame == 14400 || Frame == 16800)) bCapture = true;
		if (bProbe && Frame > 360)
		{
			Params.Delta = 0;
			Params.Liquid.View = Frame - 360;
			if (Frame == 364) Params.Matter.Samples = 256;
		}
		Params.Liquid.SkipImage = !bCapture;
	}
	Elapsed += Steps / 60.0;
	FTextureRenderTargetResource* Resource = Image->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(DrawCurrent)([Keep = State, Resource, Params](FRHICommandListImmediate& Cmd)
	{
		Keep->Render(Cmd, Resource->GetRenderTargetTexture(), Params);
	});
	DrawTexture(Image, 0, 0, W, H, 0, 0, 1, 1, FLinearColor::White, BLEND_Opaque);
	if (bProfile && !bReview && ++Frame == 800) FPlatformMisc::RequestExit(false);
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
			const TCHAR* FluidName = Params.Matter.Mode == 7 ? (Params.Pigment.Pass >= 4 ? GeologyNames[Params.Pigment.Pass - 4] :
				Params.Pigment.Pass == 3 ? (FParse::Param(FCommandLine::Get(), TEXT("CheckEarth")) ? TEXT("EarthCheck") : TEXT("Earth")) :
				Params.Pigment.Pass == 2 ? TEXT("Earth2") : Params.Pigment.Pass == 1 ? TEXT("Earth1") :
				FParse::Param(FCommandLine::Get(), TEXT("CheckBaseline")) ? TEXT("Baseline") : TEXT("Pigment")) :
				Params.Matter.Mode == 6 ? TEXT("Cinematic") :
				Params.Matter.Mode == 5 ? TEXT("Turbulence") : TEXT("Liquid");
			const FString Name = bLiquid ? FString(FluidName) + (bClip ? TEXT("Clip") : bProbe ? TEXT("Probe") : TEXT("")) :
				Params.Matter.Mode ? FString::Printf(TEXT("Matter%d"), Params.Matter.Mode) : TEXT("Current");
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("%s_%04d.png"), *Name, Frame), false, false);
		}
		if (Frame == (bProbe ? 375 : bClip ? 550 : bCycle ? 16810 : bLong ? 9010 : 1810)) FPlatformMisc::RequestExit(false);
	}
}
