#include "SandstoneRender.h"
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
DECLARE_GPU_STAT(OMSandSea);
DECLARE_GPU_STAT(OMSandGrains);
DECLARE_GPU_STAT(OMSandSmoke);
DECLARE_GPU_STAT(OMSandDraw);
DECLARE_GPU_STAT(OMSandFinish);

const FIntPoint SeaSize(1536, 912);
constexpr uint32 GrainCount = 166000, SmokeCount = 6000, MoteCount = 240;
enum ESandStage { SPath, SVelocity, SDivergence, SPressure, SProject, SState, SPress, SOpen, SGrains, STally, SReadImage, SStageCount };

BEGIN_SHADER_PARAMETER_STRUCT(FSandCommon, )
	SHADER_PARAMETER(FIntPoint, Size)
	SHADER_PARAMETER(FIntPoint, OutSize)
	SHADER_PARAMETER(float, Time)
	SHADER_PARAMETER(float, Dt)
	SHADER_PARAMETER(float, Weight)
	SHADER_PARAMETER(float, Fade)
	SHADER_PARAMETER(float, Grayscale)
	SHADER_PARAMETER(float, Exposure)
	SHADER_PARAMETER(float, Backdrop)
	SHADER_PARAMETER(float, Amount)
	SHADER_PARAMETER(uint32, Seed)
	SHADER_PARAMETER(uint32, FrameIndex)
	SHADER_PARAMETER(FVector4f, Fog)
	SHADER_PARAMETER(FVector4f, Eye)
	SHADER_PARAMETER(FVector4f, Ahead)
	SHADER_PARAMETER(FVector4f, Right)
	SHADER_PARAMETER(FVector4f, Up)
	SHADER_PARAMETER(FVector4f, ToKey)
	SHADER_PARAMETER(FVector4f, Amber)
	SHADER_PARAMETER(FVector4f, Copper)
	SHADER_PARAMETER(FVector4f, Teal)
	SHADER_PARAMETER(FVector4f, Told)
	SHADER_PARAMETER(FVector4f, Front)
	SHADER_PARAMETER(FVector4f, Shed)
	SHADER_PARAMETER(FVector4f, Drift)
	SHADER_PARAMETER(FUintVector4, InnerRange)
	SHADER_PARAMETER(FVector4f, Wave)
	SHADER_PARAMETER(FVector4f, WaveB)
	SHADER_PARAMETER(FVector4f, BedAt)
	SHADER_PARAMETER(FVector4f, KeyOnBed)
	SHADER_PARAMETER_ARRAY(FVector4f, Rows, [3])
	SHADER_PARAMETER_ARRAY(FVector4f, Source, [FSandFrame::Ribbons])
	SHADER_PARAMETER_ARRAY(FVector4f, SourceN, [FSandFrame::Ribbons])
	SHADER_PARAMETER_ARRAY(FVector4f, Path, [FSandCourse::Points])
	SHADER_PARAMETER_SAMPLER(SamplerState, Smooth)
	SHADER_PARAMETER_SAMPLER(SamplerState, Tiled)
END_SHADER_PARAMETER_STRUCT()

class FSandCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FSandCS);
	SHADER_USE_PARAMETER_STRUCT(FSandCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("SAND_STAGE", SStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FSandCommon, Common)
		SHADER_PARAMETER_TEXTURE(Texture3D, Body)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>, Course)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Velocity)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Pressure)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Divergence)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, State)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Topo)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Picture)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Emitters)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float2>, Out2)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>, Out1)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Out4)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Tally)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, Grains)
	END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FSandCS, "/Project/SandSim.usf", "Main", SF_Compute);

BEGIN_SHADER_PARAMETER_STRUCT(FSandDraw, )
	SHADER_PARAMETER_STRUCT_INCLUDE(FSandCommon, Common)
	SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
	SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Grains)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneZ)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Picture)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Smoke)
	SHADER_PARAMETER_TEXTURE(Texture2D, Wisps)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

#define SAND_SHADER(Name, Entry, Frequency) \
class Name : public FGlobalShader { DECLARE_GLOBAL_SHADER(Name); using FParameters = FSandDraw; SHADER_USE_PARAMETER_STRUCT(Name, FGlobalShader); }; \
IMPLEMENT_GLOBAL_SHADER(Name, "/Project/SandDraw.usf", Entry, Frequency);
SAND_SHADER(FSandGrainVS, "GrainVS", SF_Vertex)
SAND_SHADER(FSandGrainPS, "GrainPS", SF_Pixel)
SAND_SHADER(FSandSmokeVS, "SmokeVS", SF_Vertex)
SAND_SHADER(FSandSmokePS, "SmokePS", SF_Pixel)
SAND_SHADER(FSandWaterPS, "WaterPS", SF_Pixel)
SAND_SHADER(FSandVeilPS, "VeilPS", SF_Pixel)
SAND_SHADER(FSandFinishPS, "FinishPS", SF_Pixel)

void Lay(FSandCommon& A, const FSandCourse& C) { for (int32 I = 0; I < FSandCourse::Points; ++I) A.Path[I] = C.P[I]; A.Wave.Z = C.Wide; A.WaveB.Z = C.Number; }
void Fill(FSandCommon& A, const FSandFrame& F, FIntPoint Out)
{
	auto V4 = [](const FVector3f& V, float W = 0.f) { return FVector4f(V.X, V.Y, V.Z, W); };
	A.Size = SeaSize; A.OutSize = Out; A.Time = float(FMath::Fmod(F.Clock, 7200.0)); A.Dt = F.Delta; A.Weight = F.Weight; A.Fade = F.Fade; A.Grayscale = F.Grayscale; A.Exposure = F.Exposure; A.Backdrop = F.Backdrop;
	A.Amount = 0; A.Seed = F.Seed; A.FrameIndex = F.FrameIndex;
	A.Fog = FVector4f(F.Fog, F.FogDepth, 0, 0);
	A.Eye = V4(F.Eye, F.TanHalf); A.Ahead = V4(F.Ahead, F.TanHalf * Out.Y / FMath::Max(1, Out.X)); A.Right = V4(F.Right); A.Up = V4(F.Up); A.ToKey = V4(F.ToKey); A.BedAt = V4(F.BedAt); A.KeyOnBed = V4(F.KeyOnBed);
	A.Amber = FVector4f(F.Amber); A.Copper = FVector4f(F.Copper); A.Teal = FVector4f(F.Teal);
	A.Told = FVector4f(F.Strain, F.Rift, F.Crest, F.Weight);
	A.Front = F.Front; A.Shed = F.Shed; A.Drift = F.Drift; A.InnerRange = F.Inner;
	for (int32 I = 0; I < 3; ++I) A.Rows[I] = F.Rows[I];
	for (int32 I = 0; I < FSandFrame::Ribbons; ++I) { A.Source[I] = F.Source[I]; A.SourceN[I] = F.SourceN[I]; }
	A.Wave = FVector4f(F.Head, F.Tail, 0, F.Surge); A.WaveB = FVector4f(F.Eddies, F.Drain, 0, F.Press);
	Lay(A, F.Course);
	A.Smooth = TStaticSamplerState<SF_Trilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	A.Tiled = TStaticSamplerState<SF_Trilinear, AM_Wrap, AM_Wrap, AM_Wrap>::GetRHI();
}
}

void FSandShared::Simulate(FRDGBuilder& Graph)
{
	Telemetry.Poll();
	const FSandFrame& F = Now;
	if (!Body) return;
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	auto Make = [&](float Amount = 0) { auto* A = Graph.AllocParameters<FSandCS::FParameters>(); Fill(A->Common, F, SeaSize); A->Common.Amount = Amount; A->Body = Body; return A; };
	const FIntVector Groups = FComputeShaderUtils::GetGroupCount(SeaSize, FIntPoint(8, 8));
	auto Run = [&](ESandStage Stage, FSandCS::FParameters* A, FIntVector G)
	{
		FSandCS::FPermutationDomain P; P.Set<FSandCS::FStage>(Stage);
		static const TCHAR* Names[] = { TEXT("Path"), TEXT("Velocity"), TEXT("Divergence"), TEXT("Pressure"), TEXT("Project"), TEXT("State"), TEXT("Press"), TEXT("Open"), TEXT("Grains"), TEXT("Tally"), TEXT("ReadImage") };
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Sand.%s", Names[Stage]), TShaderMapRef<FSandCS>(Shaders, P), A, G);
	};
	auto Plane = [&](EPixelFormat Format, const TCHAR* Name) { return Graph.CreateTexture(FRDGTextureDesc::Create2D(SeaSize, Format, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), Name); };
	FRDGTextureRef V = nullptr, S = nullptr, P = nullptr, C = nullptr, H = nullptr;
	const bool bNew = !State || F.bReset;
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMSandSea, "Sand.Sea");
		auto Open = [&](float First = 0) { auto* A = Make(First); A->Topo = H; A->Out4 = Graph.CreateUAV(H = Plane(PF_A32B32G32R32F, TEXT("Sand.Topo"))); Run(SOpen, A, Groups); };
		if (bNew)
		{
			AddClearUAVPass(Graph, Graph.CreateUAV(V = Plane(PF_G16R16F, TEXT("Sand.Velocity"))), 0.f);
			AddClearUAVPass(Graph, Graph.CreateUAV(P = Plane(PF_R32_FLOAT, TEXT("Sand.Pressure"))), 0.f);
			// The bed opens with the marks of the waves that would have come before.
			auto* Blank = Plane(PF_A32B32G32R32F, TEXT("Sand.Topo")); AddClearUAVPass(Graph, Graph.CreateUAV(Blank), FVector4f(0, 0, 0, 0));
			auto* Still = Plane(PF_A32B32G32R32F, TEXT("Sand.State")); AddClearUAVPass(Graph, Graph.CreateUAV(Still), FVector4f(0, 0, 0, 0));
			auto* Flat = Plane(PF_A32B32G32R32F, TEXT("Sand.Course")); AddClearUAVPass(Graph, Graph.CreateUAV(Flat), FVector4f(0, 0, 1, 0));
			auto* A = Make(1); A->Course = Flat; A->Velocity = V; A->State = Still; A->Topo = Blank; A->Out4 = Graph.CreateUAV(H = Plane(PF_A32B32G32R32F, TEXT("Sand.Topo"))); Run(SPress, A, Groups);
			for (const FSandCourse& Old : F.Earlier)
			{
				A = Make(); Lay(A->Common, Old); A->Out4 = Graph.CreateUAV(C = Plane(PF_A32B32G32R32F, TEXT("Sand.Course"))); Run(SPath, A, Groups);
				A = Make(2); Lay(A->Common, Old); A->Course = C; A->Velocity = V; A->State = Still; A->Topo = H; A->Out4 = Graph.CreateUAV(H = Plane(PF_A32B32G32R32F, TEXT("Sand.Topo"))); Run(SPress, A, Groups);
			}
			Open(1);
		}
		else { V = Graph.RegisterExternalTexture(Velocity); S = Graph.RegisterExternalTexture(State); P = Graph.RegisterExternalTexture(Pressure); H = Graph.RegisterExternalTexture(Topo); C = Graph.RegisterExternalTexture(Course); }
		if (bNew || Number != F.Course.Number)
		{
			// A new wave: another course. Nothing is fluid now, so nothing is seen to jump.
			Number = F.Course.Number;
			auto* A = Make(); A->Out4 = Graph.CreateUAV(C = Plane(PF_A32B32G32R32F, TEXT("Sand.Course"))); Run(SPath, A, Groups);
			A = Make(1); A->Course = C; A->Velocity = V; A->State = V; A->Out4 = Graph.CreateUAV(S = Plane(PF_A32B32G32R32F, TEXT("Sand.State"))); Run(SState, A, Groups);
		}
		else if (F.bSea && F.Delta > 0)
		{
			auto* Pushed = Plane(PF_G16R16F, TEXT("Sand.Velocity"));
			auto* A = Make(); A->Course = C; A->Velocity = V; A->Out2 = Graph.CreateUAV(Pushed); Run(SVelocity, A, Groups);
			auto* Div = Plane(PF_R32_FLOAT, TEXT("Sand.Divergence"));
			A = Make(); A->Velocity = Pushed; A->Out1 = Graph.CreateUAV(Div); Run(SDivergence, A, Groups);
			for (int32 I = 0; I < (F.Weight > .02f ? 8 : 14); ++I) { A = Make(); A->Pressure = P; A->Divergence = Div; A->Out1 = Graph.CreateUAV(P = Plane(PF_R32_FLOAT, TEXT("Sand.Pressure"))); Run(SPressure, A, Groups); }
			A = Make(); A->Velocity = Pushed; A->Pressure = P; A->Out2 = Graph.CreateUAV(V = Plane(PF_G16R16F, TEXT("Sand.Velocity"))); Run(SProject, A, Groups);
			A = Make(); A->Course = C; A->Velocity = V; A->State = S; A->Out4 = Graph.CreateUAV(S = Plane(PF_A32B32G32R32F, TEXT("Sand.State"))); Run(SState, A, Groups);
			A = Make(); A->Course = C; A->Velocity = V; A->State = S; A->Topo = H; A->Out4 = Graph.CreateUAV(H = Plane(PF_A32B32G32R32F, TEXT("Sand.Topo"))); Run(SPress, A, Groups);
			Open();
		}
	}
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMSandGrains, "Sand.Grains");
		if (!Emitters) { auto* B = CreateStructuredBuffer(Graph, TEXT("Sand.Emitters"), sizeof(FVector4f), EmitterData.Num(), EmitterData.GetData(), EmitterData.Num() * sizeof(FVector4f)); Emitters = Graph.ConvertToExternalBuffer(B); }
		const bool bFirst = !Grains;
		auto* G = bFirst ? Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), GrainCount * 3), TEXT("Sand.Grains")) : Graph.RegisterExternalBuffer(Grains);
		if (bFirst || F.Delta > 0)
		{
			auto* A = Make(bFirst ? 1.f : 0.f); A->State = S; A->Topo = H; A->Emitters = Graph.CreateSRV(Graph.RegisterExternalBuffer(Emitters)); A->Grains = Graph.CreateUAV(G);
			Run(SGrains, A, FIntVector(FMath::DivideAndRoundUp(GrainCount, 256u), 1, 1));
		}
		if (bFirst) Grains = Graph.ConvertToExternalBuffer(G);
	}
	Graph.QueueTextureExtraction(V, &Velocity); Graph.QueueTextureExtraction(S, &State); Graph.QueueTextureExtraction(P, &Pressure); Graph.QueueTextureExtraction(H, &Topo); Graph.QueueTextureExtraction(C, &Course);
	if (!F.bSimulateOnly && F.bSea) for (auto& [From, To] : { TPair<FRDGTextureRef, FTextureRHIRef>(S, StateOut), TPair<FRDGTextureRef, FTextureRHIRef>(H, TopoOut) })
	{
		if (!To) continue;
		auto* Shown = RegisterExternalTexture(Graph, To, TEXT("Sand.Shown"));
		AddCopyTexturePass(Graph, From, Shown);
		Graph.SetTextureAccessFinal(Shown, ERHIAccess::SRVMask);
	}
	// The same thirty-two numbers, in the same places and scales, as v2 hands to the sound.
	if (F.Measure == 1 || (F.Measure > 1 && F.bSimulateOnly))
	{
		auto* Tally = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), FTidalTelemetry::Slots), TEXT("Sand.Tally"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Tally), 0u);
		auto* A = Make(); A->Velocity = V; A->State = S; A->Topo = H; A->Tally = Graph.CreateUAV(Tally); Run(STally, A, FComputeShaderUtils::GetGroupCount(SeaSize, FIntPoint(16, 16)));
		FTidalReading R; R.Clock = F.Clock; R.Weight = F.Weight; R.Stir = F.Stir; R.Rift = F.Rift; R.Crest = F.Crest;
		Telemetry.Ask(Graph, Tally, R, SeaSize, 1);
	}
}

bool FSandView::IsActiveThisFrame_Internal(const FSceneViewExtensionContext& Context) const { return World.IsValid() && Context.GetWorld() == World.Get(); }

void FSandView::SetupViewFamily(FSceneViewFamily& Family)
{
	// Everything here is lit by hand, so the engine's own taste stays out of it.
	FEngineShowFlags& S = Family.EngineShowFlags;
	S.SetBloom(false); S.SetMotionBlur(false); S.SetVignette(false); S.SetGrain(false); S.SetLensFlares(false); S.SetEyeAdaptation(false); S.SetFog(false); S.SetAtmosphere(false);
	S.SetDepthOfField(false); S.SetLocalExposure(false); S.SetSceneColorFringe(false); S.SetAmbientCubemap(false); S.SetReflectionEnvironment(false); S.SetScreenSpaceReflections(false);
	S.SetSkyLighting(false); S.SetVolumetricFog(false); S.SetGlobalIllumination(false); S.SetDecals(false); S.SetTranslucency(false); S.SetSubsurfaceScattering(false); S.SetAmbientOcclusion(false);
}

// Before the temporal filter: the water behind the rock, and the dark between the eye and the bed.
void FSandView::PrePostProcessPass_RenderThread(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessingInputs& Inputs)
{
	if (!Inputs.SceneTextures) return;
	const FSandFrame& F = Shared->Now;
	auto* Scene = Inputs.SceneTextures->GetContents();
	const FIntRect Rect = UE::FXRenderingUtils::GetRawViewRectUnsafe(View);
	auto* P = Graph.AllocParameters<FSandDraw>();
	Fill(P->Common, F, Rect.Size());
	P->View = View.ViewUniformBuffer; P->SceneZ = Scene->SceneDepthTexture;
	P->RenderTargets[0] = FRenderTargetBinding(Scene->SceneColorTexture, ERenderTargetLoadAction::ELoad);
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	FPixelShaderUtils::AddFullscreenPass(Graph, Shaders, RDG_EVENT_NAME("Sand.Water"), TShaderMapRef<FSandWaterPS>(Shaders), P, Rect,
		TStaticBlendState<CW_RGB, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI());
}

void FSandView::SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View, FPostProcessingPassDelegateArray& Callbacks, bool bEnabled)
{
	if (Pass == EPostProcessingPass::ReplacingTonemapper)
		Callbacks.Add(FPostProcessingPassDelegate::CreateRaw(this, &FSandView::Finish));
}

FScreenPassTexture FSandView::Finish(FRDGBuilder& Graph, const FSceneView& View, const FPostProcessMaterialInputs& Inputs)
{
	const FSandFrame& F = Shared->Now;
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	const FScreenPassTexture Color = FScreenPassTexture::CopyFromSlice(Graph, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
	const FIntPoint Out = Color.ViewRect.Size();
	auto* Z = Inputs.SceneTextures.SceneTextures->GetContents()->SceneDepthTexture;
	if (!Shared->Grains) return Color;
	auto* Grains = Graph.RegisterExternalBuffer(Shared->Grains);
	auto Common = [&](FIntPoint Size)
	{
		auto* P = Graph.AllocParameters<FSandDraw>();
		Fill(P->Common, F, Size);
		P->View = View.ViewUniformBuffer; P->SceneZ = Z; P->Grains = Graph.CreateSRV(Grains); P->Wisps = Shared->Wisps ? Shared->Wisps.GetReference() : GBlackTexture->TextureRHI.GetReference();
		P->Picture = Color.Texture;
		return P;
	};
	auto Sprites = [&](auto VS, auto PS, FSandDraw* P, FIntPoint Size, int32 Count, FRDGEventName&& Name)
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
	const FIntPoint Half = FIntPoint::DivideAndRoundUp(Out, 2);
	FRDGTextureRef Smoke = GSystemTextures.GetBlackAlphaOneDummy(Graph);
	const bool bSmoke = F.Smoke > 0;
	if (bSmoke)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMSandSmoke, "Sand.Smoke");
		Smoke = Graph.CreateTexture(FRDGTextureDesc::Create2D(Half, PF_FloatRGBA, FClearValueBinding::Transparent, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Sand.Smoke"));
		auto* P = Common(Half); P->Common.Amount = F.Smoke; P->Smoke = nullptr;
		P->RenderTargets[0] = FRenderTargetBinding(Smoke, ERenderTargetLoadAction::EClear);
		Sprites(TShaderMapRef<FSandSmokeVS>(Shaders), TShaderMapRef<FSandSmokePS>(Shaders), P, Half, SmokeCount, RDG_EVENT_NAME("Sand.Smoke"));
	}
	// The scene goes to a copy, because the original is kept as history and must not collect grit.
	auto* Laid = Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_FloatRGBA, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Sand.Laid"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMSandDraw, "Sand.Draw");
		auto* P = Common(Out); P->Smoke = Smoke; P->Common.Amount = bSmoke ? 1.f : 0.f; P->Common.Size = Color.ViewRect.Min;
		P->RenderTargets[0] = FRenderTargetBinding(Laid, ERenderTargetLoadAction::ENoAction);
		FPixelShaderUtils::AddFullscreenPass(Graph, Shaders, RDG_EVENT_NAME("Sand.Veil"), TShaderMapRef<FSandVeilPS>(Shaders), P, FIntRect(FIntPoint::ZeroValue, Out));
		P = Common(Out); P->Common.Amount = F.Grit; P->Picture = nullptr; P->Smoke = nullptr;
		P->RenderTargets[0] = FRenderTargetBinding(Laid, ERenderTargetLoadAction::ELoad);
		Sprites(TShaderMapRef<FSandGrainVS>(Shaders), TShaderMapRef<FSandGrainPS>(Shaders), P, Out, GrainCount - SmokeCount + MoteCount, RDG_EVENT_NAME("Sand.Draw"));
	}
	RDG_EVENT_SCOPE_STAT(Graph, OMSandFinish, "Sand.Finish");
	FScreenPassRenderTarget Target = Inputs.OverrideOutput;
	if (!Target.IsValid())
		Target = FScreenPassRenderTarget(Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_A2B10G10R10, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Sand.Finished")), ERenderTargetLoadAction::ENoAction);
	auto Finish = [&](const FRenderTargetBinding& Binding, FIntRect Rect)
	{
		auto* P = Common(Out); P->Picture = Laid; P->Smoke = nullptr; P->Common.Size = Rect.Min; P->RenderTargets[0] = Binding;
		FPixelShaderUtils::AddFullscreenPass(Graph, Shaders, RDG_EVENT_NAME("Sand.Finish"), TShaderMapRef<FSandFinishPS>(Shaders), P, Rect);
	};
	Finish(Target.GetRenderTargetBinding(), Target.ViewRect);
	if (F.Measure > 1)
	{
		// The soak looks at the finished picture itself.
		auto* Seen = Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_A32B32G32R32F, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Sand.Seen"));
		Finish(FRenderTargetBinding(Seen, ERenderTargetLoadAction::ENoAction), FIntRect(FIntPoint::ZeroValue, Out));
		auto* Tally = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), FTidalTelemetry::Slots), TEXT("Sand.Tally"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Tally), 0u);
		for (const ESandStage Stage : { STally, SReadImage })
		{
			auto* A = Graph.AllocParameters<FSandCS::FParameters>(); Fill(A->Common, F, Out); A->Body = Shared->Body; A->Tally = Graph.CreateUAV(Tally);
			if (Stage == STally) { A->Velocity = Graph.RegisterExternalTexture(Shared->Velocity); A->State = Graph.RegisterExternalTexture(Shared->State); A->Topo = Graph.RegisterExternalTexture(Shared->Topo); } else A->Picture = Seen;
			FSandCS::FPermutationDomain D; D.Set<FSandCS::FStage>(Stage);
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Sand.Read"), TShaderMapRef<FSandCS>(Shaders, D), A, FComputeShaderUtils::GetGroupCount(Stage == STally ? SeaSize : Out, FIntPoint(16, 16)));
		}
		FTidalReading R; R.Clock = F.Clock; R.Weight = F.Weight; R.Stir = F.Stir; R.Rift = F.Rift; R.Crest = F.Crest; R.bStrict = true;
		Shared->Telemetry.Ask(Graph, Tally, R, Out, 1);
	}
	return MoveTemp(Target);
}
