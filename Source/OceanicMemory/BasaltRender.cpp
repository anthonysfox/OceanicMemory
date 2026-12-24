#include "BasaltRender.h"
#include "CommonRenderResources.h"
#include "GlobalShader.h"
#include "PipelineStateCache.h"
#include "PixelShaderUtils.h"
#include "PostProcess/PostProcessInputs.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "SceneRenderTargetParameters.h"
#include "SceneTexturesConfig.h"
#include "SceneView.h"
#include "ScreenPass.h"
#include "FXRenderingUtils.h"
#include "SystemTextures.h"
#include "ShaderParameterStruct.h"

namespace
{
DECLARE_GPU_STAT(OMBasaltMelt);
DECLARE_GPU_STAT(OMBasaltAsh);
DECLARE_GPU_STAT(OMBasaltGrit);
DECLARE_GPU_STAT(OMBasaltFinish);

const FIntPoint MeltSize(1152, 684);
enum EBasaltStage { BVelocity, BDivergence, BPressure, BProject, BState, BTally, BReadImage, BStageCount };

BEGIN_SHADER_PARAMETER_STRUCT(FBasaltCommon, )
	SHADER_PARAMETER(FIntPoint, Size)
	SHADER_PARAMETER(FIntPoint, OutSize)
	SHADER_PARAMETER(float, Time)
	SHADER_PARAMETER(float, Dt)
	SHADER_PARAMETER(float, Weight)
	SHADER_PARAMETER(float, Fade)
	SHADER_PARAMETER(float, Grayscale)
	SHADER_PARAMETER(float, Exposure)
	SHADER_PARAMETER(float, Backdrop)
	SHADER_PARAMETER(uint32, Seed)
	SHADER_PARAMETER(uint32, FrameIndex)
	SHADER_PARAMETER(uint32, Initial)
	SHADER_PARAMETER(uint32, EmitterCount)
	SHADER_PARAMETER(float, Amount)
	SHADER_PARAMETER(FVector4f, Fog)
	SHADER_PARAMETER(FVector4f, Eye)
	SHADER_PARAMETER(FVector4f, Ahead)
	SHADER_PARAMETER(FVector4f, Right)
	SHADER_PARAMETER(FVector4f, Up)
	SHADER_PARAMETER(FVector4f, ToKey)
	SHADER_PARAMETER(FVector4f, Amber)
	SHADER_PARAMETER(FVector4f, Copper)
	SHADER_PARAMETER(FVector4f, Teal)
	SHADER_PARAMETER(FVector4f, Melt)
	SHADER_PARAMETER(FVector4f, MeltB)
	SHADER_PARAMETER(FVector4f, Told)
	SHADER_PARAMETER(FVector4f, Plane)
	SHADER_PARAMETER_ARRAY(FVector4f, Rows, [FBasaltFrame::MaxChunks * 3])
	SHADER_PARAMETER_ARRAY(FVector4f, Side, [FBasaltFrame::MaxChunks])
	SHADER_PARAMETER_ARRAY(FVector4f, Past, [FBasaltFrame::PastSteps / 4])
	SHADER_PARAMETER_SAMPLER(SamplerState, Smooth)
END_SHADER_PARAMETER_STRUCT()

class FBasaltCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FBasaltCS);
	SHADER_USE_PARAMETER_STRUCT(FBasaltCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("BASALT_STAGE", BStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FBasaltCommon, Common)
		SHADER_PARAMETER_TEXTURE(Texture2D, Flow)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Velocity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Pressure)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Divergence)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, State)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Picture)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float2>, Out2)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>, Out1)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Out4)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Tally)
	END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FBasaltCS, "/Project/BasaltSim.usf", "Main", SF_Compute);

BEGIN_SHADER_PARAMETER_STRUCT(FBasaltDraw, )
	SHADER_PARAMETER_STRUCT_INCLUDE(FBasaltCommon, Common)
	SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
	SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Emitters)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneZ)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Picture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Ash)
	SHADER_PARAMETER_TEXTURE(Texture2D, Wisps)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

#define BASALT_SHADER(Name, Entry, Frequency) \
class Name : public FGlobalShader { DECLARE_GLOBAL_SHADER(Name); using FParameters = FBasaltDraw; SHADER_USE_PARAMETER_STRUCT(Name, FGlobalShader); }; \
IMPLEMENT_GLOBAL_SHADER(Name, "/Project/BasaltDraw.usf", Entry, Frequency);
BASALT_SHADER(FBasaltGritVS, "GritVS", SF_Vertex)
BASALT_SHADER(FBasaltGritPS, "GritPS", SF_Pixel)
BASALT_SHADER(FBasaltAshVS, "AshVS", SF_Vertex)
BASALT_SHADER(FBasaltAshPS, "AshPS", SF_Pixel)
BASALT_SHADER(FBasaltWaterPS, "WaterPS", SF_Pixel)
BASALT_SHADER(FBasaltVeilPS, "VeilPS", SF_Pixel)
BASALT_SHADER(FBasaltFinishPS, "FinishPS", SF_Pixel)

void Fill(FBasaltCommon& A, const FBasaltFrame& F, FIntPoint Out)
{
	auto V4 = [](const FVector3f& V, float W = 0.f) { return FVector4f(V.X, V.Y, V.Z, W); };
	A.Size = MeltSize; A.OutSize = Out; A.Time = float(FMath::Fmod(F.Clock, 7200.0)); A.Dt = F.Delta; A.Weight = F.Weight; A.Fade = F.Fade; A.Grayscale = F.Grayscale; A.Exposure = F.Exposure; A.Backdrop = F.Backdrop;
	A.Seed = F.Seed; A.FrameIndex = F.FrameIndex; A.Initial = 0; A.EmitterCount = 0; A.Amount = 0;
	A.Fog = FVector4f(F.Fog, F.FogDepth, F.PlaneReach, 0);
	A.Eye = V4(F.Eye, F.TanHalf); A.Ahead = V4(F.Ahead, F.TanHalf * Out.Y / FMath::Max(1, Out.X)); A.Right = V4(F.Right); A.Up = V4(F.Up); A.ToKey = V4(F.ToKey);
	A.Amber = FVector4f(F.Amber); A.Copper = FVector4f(F.Copper); A.Teal = FVector4f(F.Teal);
	A.Melt = FVector4f(F.Surge, F.Reach, F.Origin, F.Cooling); A.MeltB = FVector4f(F.Stir, F.Swirl, 0, 0);
	A.Plane = F.Plane;
	A.Told = FVector4f(F.Strain, F.Rift, F.Crest, F.Weight);
	for (int32 I = 0; I < FBasaltFrame::MaxChunks * 3; ++I) A.Rows[I] = F.Rows[I];
	for (int32 I = 0; I < FBasaltFrame::MaxChunks; ++I) A.Side[I] = F.Side[I];
	for (int32 I = 0; I < FBasaltFrame::PastSteps; ++I) A.Past[I / 4][I % 4] = F.Past[I];
	A.Smooth = TStaticSamplerState<SF_Trilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
}
}

void FBasaltShared::Simulate(FRDGBuilder& Graph)
{
	Telemetry.Poll();
	const FBasaltFrame& F = Now;
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	auto Make = [&]() { auto* A = Graph.AllocParameters<FBasaltCS::FParameters>(); Fill(A->Common, F, MeltSize); A->Flow = Flow; return A; };
	const FIntVector Groups = FComputeShaderUtils::GetGroupCount(MeltSize, FIntPoint(8, 8));
	auto Run = [&](EBasaltStage Stage, FBasaltCS::FParameters* A, FIntVector G)
	{
		FBasaltCS::FPermutationDomain P; P.Set<FBasaltCS::FStage>(Stage);
		static const TCHAR* Names[] = { TEXT("Velocity"), TEXT("Divergence"), TEXT("Pressure"), TEXT("Project"), TEXT("State"), TEXT("Tally"), TEXT("ReadImage") };
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Basalt.%s", Names[Stage]), TShaderMapRef<FBasaltCS>(Shaders, P), A, G);
	};
	auto Plane = [&](EPixelFormat Format, const TCHAR* Name) { return Graph.CreateTexture(FRDGTextureDesc::Create2D(MeltSize, Format, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), Name); };
	RDG_EVENT_SCOPE_STAT(Graph, OMBasaltMelt, "Basalt.Melt");
	const bool bNew = !State || F.bReset;
	FRDGTextureRef V, S, P;
	if (bNew)
	{
		AddClearUAVPass(Graph, Graph.CreateUAV(V = Plane(PF_G16R16F, TEXT("Basalt.Velocity"))), 0.f);
		AddClearUAVPass(Graph, Graph.CreateUAV(P = Plane(PF_R32_FLOAT, TEXT("Basalt.Pressure"))), 0.f);
		AddClearUAVPass(Graph, Graph.CreateUAV(S = Plane(PF_FloatRGBA, TEXT("Basalt.State"))), FVector4f(0, 0, 0, 0));
	}
	else { V = Graph.RegisterExternalTexture(Velocity); S = Graph.RegisterExternalTexture(State); P = Graph.RegisterExternalTexture(Pressure); }
	if (F.bMelt && F.Delta > 0 && Flow)
	{
		auto* Pushed = Plane(PF_G16R16F, TEXT("Basalt.Velocity"));
		auto* A = Make(); A->Velocity = V; A->State = S; A->Out2 = Graph.CreateUAV(Pushed); Run(BVelocity, A, Groups);
		auto* Div = Plane(PF_R32_FLOAT, TEXT("Basalt.Divergence"));
		A = Make(); A->Velocity = Pushed; A->Out1 = Graph.CreateUAV(Div); Run(BDivergence, A, Groups);
		for (int32 I = 0; I < 16; ++I) { A = Make(); A->Pressure = P; A->Divergence = Div; A->Out1 = Graph.CreateUAV(P = Plane(PF_R32_FLOAT, TEXT("Basalt.Pressure"))); Run(BPressure, A, Groups); }
		A = Make(); A->Velocity = Pushed; A->Pressure = P; A->Out2 = Graph.CreateUAV(V = Plane(PF_G16R16F, TEXT("Basalt.Velocity"))); Run(BProject, A, Groups);
		A = Make(); A->Velocity = V; A->State = S; A->Out4 = Graph.CreateUAV(S = Plane(PF_FloatRGBA, TEXT("Basalt.State"))); Run(BState, A, Groups);
	}
	Graph.QueueTextureExtraction(V, &Velocity); Graph.QueueTextureExtraction(S, &State); Graph.QueueTextureExtraction(P, &Pressure);
	if (StateOut && !F.bSimulateOnly)
	{
		auto* Shown = RegisterExternalTexture(Graph, StateOut, TEXT("Basalt.StateShown"));
		AddCopyTexturePass(Graph, S, Shown);
		Graph.SetTextureAccessFinal(Shown, ERHIAccess::SRVMask);
	}
	// The same thirty-two numbers, in the same places and scales, as v2 hands to the sound.
	if (F.Measure == 1 || (F.Measure > 1 && F.bSimulateOnly))
	{
		auto* Tally = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), FTidalTelemetry::Slots), TEXT("Basalt.Tally"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Tally), 0u);
		auto* A = Make(); A->Velocity = V; A->State = S; A->Tally = Graph.CreateUAV(Tally); Run(BTally, A, FComputeShaderUtils::GetGroupCount(MeltSize, FIntPoint(16, 16)));
		FTidalReading R; R.Clock = F.Clock; R.Weight = F.Weight; R.Stir = F.Stir; R.Rift = F.Rift; R.Crest = F.Crest;
		Telemetry.Ask(Graph, Tally, R, MeltSize, 1);
	}
}

bool FBasaltView::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const { return World.IsValid() && Context.GetWorld() == World.Get(); }

void FBasaltView::SetupViewFamily(FSceneViewFamily& Family)
{
	// Everything here is lit by hand, so the engine's own taste stays out of it.
	FEngineShowFlags& S = Family.EngineShowFlags;
	S.SetBloom(false); S.SetMotionBlur(false); S.SetVignette(false); S.SetGrain(false); S.SetLensFlares(false); S.SetEyeAdaptation(false); S.SetFog(false); S.SetAtmosphere(false);
	S.SetDepthOfField(false); S.SetLocalExposure(false); S.SetSceneColorFringe(false); S.SetAmbientCubemap(false); S.SetReflectionEnvironment(false); S.SetScreenSpaceReflections(false);
	S.SetSkyLighting(false); S.SetVolumetricFog(false); S.SetGlobalIllumination(false); S.SetDecals(false); S.SetTranslucency(false); S.SetSubsurfaceScattering(false); S.SetAmbientOcclusion(false);
}

// Before the temporal filter: the water behind the rock, and the dark between the eye and the bed.
void FBasaltView::PrePostProcessPass_RenderThread(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessingInputs& Inputs)
{
	if (!Inputs.SceneTextures) return;
	const FBasaltFrame& F = Shared->Now;
	auto* Scene = Inputs.SceneTextures->GetContents();
	const FIntRect Rect = UE::FXRenderingUtils::GetRawViewRectUnsafe(View);
	auto* P = Graph.AllocParameters<FBasaltDraw>();
	Fill(P->Common, F, Rect.Size());
	P->View = View.ViewUniformBuffer; P->SceneZ = Scene->SceneDepthTexture;
	P->RenderTargets[0] = FRenderTargetBinding(Scene->SceneColorTexture, ERenderTargetLoadAction::ELoad);
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	FPixelShaderUtils::AddFullscreenPass(Graph, Shaders, RDG_EVENT_NAME("Basalt.Water"), TShaderMapRef<FBasaltWaterPS>(Shaders), P, Rect,
		TStaticBlendState<CW_RGB, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI());
}

void FBasaltView::SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View, FPostProcessingPassDelegateArray& Callbacks, bool bEnabled)
{
	if (Pass == EPostProcessingPass::ReplacingTonemapper)
		Callbacks.Add(FPostProcessingPassDelegate::CreateRaw(this, &FBasaltView::Finish));
}

FScreenPassTexture FBasaltView::Finish(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessMaterialInputs& Inputs)
{
	const FBasaltFrame& F = Shared->Now;
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	const FScreenPassTexture Color = FScreenPassTexture::CopyFromSlice(Graph, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
	const FIntPoint Out = Color.ViewRect.Size();
	auto* Z = Inputs.SceneTextures.SceneTextures->GetContents()->SceneDepthTexture;
	if (!Shared->Emitters) { auto* B = CreateStructuredBuffer(Graph, TEXT("Basalt.Emitters"), sizeof(FVector4f), Shared->EmitterData.Num(), Shared->EmitterData.GetData(), Shared->EmitterData.Num() * sizeof(FVector4f)); Shared->Emitters = Graph.ConvertToExternalBuffer(B); }
	auto* Emitters = Graph.RegisterExternalBuffer(Shared->Emitters);
	auto Common = [&](FIntPoint Size)
	{
		auto* P = Graph.AllocParameters<FBasaltDraw>();
		Fill(P->Common, F, Size);
		P->Common.EmitterCount = Shared->EmitterData.Num() / 2;
		P->View = View.ViewUniformBuffer; P->SceneZ = Z; P->Emitters = Graph.CreateSRV(Emitters); P->Wisps = Shared->Wisps ? Shared->Wisps.GetReference() : GBlackTexture->TextureRHI.GetReference();
		P->Picture = Color.Texture;
		return P;
	};
	auto Sprites = [&](auto VS, auto PS, FBasaltDraw* P, FIntPoint Size, int32 Count, FRDGEventName&& Name)
	{
		Graph.AddPass(MoveTemp(Name), P, ERDGPassFlags::Raster, [P, VS, PS, Size, Count](FRHICommandList& Cmd)
		{
			FGraphicsPipelineStateInitializer Pipeline;
			Cmd.ApplyCachedRenderTargets(Pipeline);
			Pipeline.BlendState = TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceAlpha, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI();
			Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
			Pipeline.DepthStencilState = TStaticDepthStencilState<false, CF_Always>::GetRHI();
			Pipeline.PrimitiveType = PT_TriangleList;
			Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
			Pipeline.BoundShaderState.VertexShaderRHI = VS.GetVertexShader(); Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
			Cmd.SetViewport(0, 0, 0, Size.X, Size.Y, 1);
			SetGraphicsPipelineState(Cmd, Pipeline, 0);
			SetShaderParameters(Cmd, VS, VS.GetVertexShader(), *P); SetShaderParameters(Cmd, PS, PS.GetPixelShader(), *P);
			Cmd.DrawPrimitive(0, 2, Count);
		});
	};
	float Shedding = 0;
	for (float V : F.Past) Shedding = FMath::Max(Shedding, V);
	const FIntPoint Half = FIntPoint::DivideAndRoundUp(Out, 2);
	FRDGTextureRef Ash = GSystemTextures.GetBlackAlphaOneDummy(Graph);
	const bool bAsh = Shedding > .002f && F.Ash > 0 && F.AshCount > 0;
	if (bAsh)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMBasaltAsh, "Basalt.Ash");
		Ash = Graph.CreateTexture(FRDGTextureDesc::Create2D(Half, PF_FloatRGBA, FClearValueBinding::Transparent, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Basalt.Ash"));
		auto* P = Common(Half); P->Common.Amount = F.Ash; P->Ash = nullptr;
		P->RenderTargets[0] = FRenderTargetBinding(Ash, ERenderTargetLoadAction::EClear);
		Sprites(TShaderMapRef<FBasaltAshVS>(Shaders), TShaderMapRef<FBasaltAshPS>(Shaders), P, Half, F.AshCount, RDG_EVENT_NAME("Basalt.Ash"));
	}
	// The scene goes to a copy, because the original is kept as history and must not collect grit.
	auto* Laid = Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_FloatRGBA, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Basalt.Laid"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMBasaltGrit, "Basalt.Grit");
		auto* P = Common(Out); P->Ash = Ash; P->Common.Amount = bAsh ? 1.f : 0.f; P->Common.Size = Color.ViewRect.Min;
		P->RenderTargets[0] = FRenderTargetBinding(Laid, ERenderTargetLoadAction::ENoAction);
		FPixelShaderUtils::AddFullscreenPass(Graph, Shaders, RDG_EVENT_NAME("Basalt.Veil"), TShaderMapRef<FBasaltVeilPS>(Shaders), P, FIntRect(FIntPoint::ZeroValue, Out));
		P = Common(Out); P->Common.Amount = F.Grit; P->Picture = nullptr; P->Ash = nullptr;
		P->RenderTargets[0] = FRenderTargetBinding(Laid, ERenderTargetLoadAction::ELoad);
		Sprites(TShaderMapRef<FBasaltGritVS>(Shaders), TShaderMapRef<FBasaltGritPS>(Shaders), P, Out, F.GritCount, RDG_EVENT_NAME("Basalt.Grit"));
	}
	RDG_EVENT_SCOPE_STAT(Graph, OMBasaltFinish, "Basalt.Finish");
	FScreenPassRenderTarget Target = Inputs.OverrideOutput;
	if (!Target.IsValid())
		Target = FScreenPassRenderTarget(Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_A2B10G10R10, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Basalt.Finished")), ERenderTargetLoadAction::ENoAction);
	auto Finish = [&](const FRenderTargetBinding& Binding, FIntRect Rect)
	{
		auto* P = Common(Out); P->Picture = Laid; P->Ash = nullptr; P->Common.Size = Rect.Min; P->RenderTargets[0] = Binding;
		FPixelShaderUtils::AddFullscreenPass(Graph, Shaders, RDG_EVENT_NAME("Basalt.Finish"), TShaderMapRef<FBasaltFinishPS>(Shaders), P, Rect);
	};
	Finish(Target.GetRenderTargetBinding(), Target.ViewRect);
	if (F.Measure > 1)
	{
		// The soak looks at the finished picture itself.
		auto* Seen = Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_A32B32G32R32F, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Basalt.Seen"));
		Finish(FRenderTargetBinding(Seen, ERenderTargetLoadAction::ENoAction), FIntRect(FIntPoint::ZeroValue, Out));
		auto* Tally = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), FTidalTelemetry::Slots), TEXT("Basalt.Tally"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Tally), 0u);
		for (const EBasaltStage Stage : { BTally, BReadImage })
		{
			auto* A = Graph.AllocParameters<FBasaltCS::FParameters>(); Fill(A->Common, F, Out); A->Flow = Shared->Flow; A->Tally = Graph.CreateUAV(Tally);
			if (Stage == BTally) { A->Velocity = Graph.RegisterExternalTexture(Shared->Velocity); A->State = Graph.RegisterExternalTexture(Shared->State); } else A->Picture = Seen;
			FBasaltCS::FPermutationDomain D; D.Set<FBasaltCS::FStage>(Stage);
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Basalt.Read"), TShaderMapRef<FBasaltCS>(Shaders, D), A, FComputeShaderUtils::GetGroupCount(Stage == BTally ? MeltSize : Out, FIntPoint(16, 16)));
		}
		FTidalReading R; R.Clock = F.Clock; R.Weight = F.Weight; R.Stir = F.Stir; R.Rift = F.Rift; R.Crest = F.Crest; R.bStrict = true;
		Shared->Telemetry.Ask(Graph, Tally, R, Out, 1);
	}
	return MoveTemp(Target);
}
