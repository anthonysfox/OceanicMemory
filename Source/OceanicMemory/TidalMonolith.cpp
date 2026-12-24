#include "TidalMonolith.h"
#include "CommonRenderResources.h"
#include "GlobalShader.h"
#include "PipelineStateCache.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"

namespace
{
TAutoConsoleVariable<int32> EpochVar(TEXT("r.Oceanic.Epoch"), 3, TEXT("1 Abyssal Monolith, 2 Tidal Relief, 3 the breathing cycle."));
TAutoConsoleVariable<float> WeightVar(TEXT("r.Oceanic.MonolithWeightOverride"), -1.f, TEXT("0-1 holds the blend between epochs. -1 leaves it to r.Oceanic.Epoch."));
TAutoConsoleVariable<float> TimeVar(TEXT("r.Oceanic.TimeScale"), 1.f, TEXT("Speed of everything. The simulation step stays 1/30 s."));
TAutoConsoleVariable<int32> GrainsVar(TEXT("r.Oceanic.Grains"), 1400000, TEXT("Body grains, 100000-2000000. Changing it starts again."));
TAutoConsoleVariable<int32> SiltVar(TEXT("r.Oceanic.Silt"), 200000, TEXT("Trailing silt grains, 0-400000. Changing it starts again."));
TAutoConsoleVariable<float> GrainSizeVar(TEXT("r.Oceanic.GrainSize"), 1.f, TEXT("Grain radius multiplier, 0.4-3."));
TAutoConsoleVariable<float> MacroVar(TEXT("r.Oceanic.MacroNormalBlend"), .5f, TEXT("0 lights each grain as its own bead, 1 lights only the form they make together."));
TAutoConsoleVariable<float> ShadowVar(TEXT("r.Oceanic.ShadowDensity"), 1.f, TEXT("How quickly matter blocks the light, 0-4."));
TAutoConsoleVariable<float> ContactVar(TEXT("r.Oceanic.ContactShadow"), .6f, TEXT("Short shadows between neighbouring grains, 0-1. 0 skips the work."));
TAutoConsoleVariable<float> BedVar(TEXT("r.Oceanic.BedLuminance"), .005f, TEXT("Linear brightness of the water behind the center. It falls to a fifth of this at the corners."));
TAutoConsoleVariable<float> ExposureVar(TEXT("r.Oceanic.Exposure"), 1.f, TEXT("Light on the matter. The water behind is not affected."));
TAutoConsoleVariable<float> SheenVar(TEXT("r.Oceanic.Sheen"), .15f, TEXT("Faint grazing sheen, 0-2."));
TAutoConsoleVariable<float> NewFrameVar(TEXT("r.Oceanic.NewFrame"), .12f, TEXT("Share of the new frame in the temporal blend, 0.05-1. 1 turns smoothing off."));
TAutoConsoleVariable<int32> GrayscaleVar(TEXT("r.Oceanic.Grayscale"), 1, TEXT("Locked on until Phase 3. There is no color to show yet."));

DECLARE_GPU_STAT(OMTidalGrains);
DECLARE_GPU_STAT(OMTidalDensity);
DECLARE_GPU_STAT(OMTidalLightVolume);
DECLARE_GPU_STAT(OMTidalRaster);
DECLARE_GPU_STAT(OMTidalShade);
DECLARE_GPU_STAT(OMTidalResolve);
DECLARE_GPU_STAT(OMTidalSilt);

enum ETidalStage { TShape, TPlace, TStep, TDeposit, TFilterX, TFilterY, TFilterZ, THalve, TLight, TShade, TResolve, TFinish, TStageCount };

struct FMonolithGrain { FVector3f Pos; float Mass; FVector3f Vel; float StrataDepth, Strain, PigmentId, Size, Seed; };
struct FGrainHome { FVector3f Mono; uint32 MonoN; FVector3f Relief; uint32 ReliefN; };
static_assert(sizeof(FMonolithGrain) == 48 && sizeof(FGrainHome) == 32, "Must match TidalMonolith.usf");

// Loose parameters shared by every pass.
BEGIN_SHADER_PARAMETER_STRUCT(FTidalCommon, )
	SHADER_PARAMETER(int32, D)
	SHADER_PARAMETER(uint32, Population)
	SHADER_PARAMETER(uint32, Bodies)
	SHADER_PARAMETER(uint32, Silt)
	SHADER_PARAMETER(uint32, Initial)
	SHADER_PARAMETER(uint32, RandomSeed)
	SHADER_PARAMETER(uint32, FrameIndex)
	SHADER_PARAMETER(float, Time)
	SHADER_PARAMETER(float, Dt)
	SHADER_PARAMETER(float, Fraction)
	SHADER_PARAMETER(float, DisplayDelta)
	SHADER_PARAMETER(float, Weight)
	SHADER_PARAMETER(float, Impulse)
	SHADER_PARAMETER(FVector4f, Key)
	SHADER_PARAMETER(FVector4f, View)
	SHADER_PARAMETER(FIntPoint, OutSize)
	SHADER_PARAMETER(float, GrainSize)
	SHADER_PARAMETER(float, MacroNormalBlend)
	SHADER_PARAMETER(float, ShadowDensity)
	SHADER_PARAMETER(float, ContactShadow)
	SHADER_PARAMETER(float, BedLuminance)
	SHADER_PARAMETER(float, Exposure)
	SHADER_PARAMETER(float, Sheen)
	SHADER_PARAMETER(float, NewFrame)
	SHADER_PARAMETER(float, HasHistory)
	SHADER_PARAMETER(float, Fade)
	SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
END_SHADER_PARAMETER_STRUCT()

class FTidalCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FTidalCS);
	SHADER_USE_PARAMETER_STRUCT(FTidalCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("TIDAL_STAGE", TStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_INCLUDE(FTidalCommon, Common)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FMonolithGrain>, Grains)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FMonolithGrain>, GrainsOut)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FGrainHome>, Homes)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FGrainHome>, HomesOut)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, MassIn)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, MassOut)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Shape)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Density)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Density2)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Density4)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, LightVolume)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float2>, Out3)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float>, Scalar)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferA)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferB)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferC)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneZ)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Lit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, History)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Out4)
	END_SHADER_PARAMETER_STRUCT()
};

BEGIN_SHADER_PARAMETER_STRUCT(FTidalDraw, )
	SHADER_PARAMETER_STRUCT_INCLUDE(FTidalCommon, Common)
	SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FMonolithGrain>, Grains)
	SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FGrainHome>, Homes)
	SHADER_PARAMETER_RDG_TEXTURE(Texture3D, LightVolume)
	SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneZ)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

#define TIDAL_DRAW_SHADER(Name) \
class Name : public FGlobalShader \
{ \
	DECLARE_GLOBAL_SHADER(Name); \
	using FParameters = FTidalDraw; \
	SHADER_USE_PARAMETER_STRUCT(Name, FGlobalShader); \
};
TIDAL_DRAW_SHADER(FTidalGrainVS)
TIDAL_DRAW_SHADER(FTidalGrainPS)
TIDAL_DRAW_SHADER(FTidalSiltVS)
TIDAL_DRAW_SHADER(FTidalSiltPS)

IMPLEMENT_GLOBAL_SHADER(FTidalCS, "/Project/TidalMonolith.usf", "Main", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FTidalGrainVS, "/Project/TidalMonolith.usf", "GrainVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FTidalGrainPS, "/Project/TidalMonolith.usf", "GrainPS", SF_Pixel);
IMPLEMENT_GLOBAL_SHADER(FTidalSiltVS, "/Project/TidalMonolith.usf", "SiltVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FTidalSiltPS, "/Project/TidalMonolith.usf", "SiltPS", SF_Pixel);
}

FTidalFrame FTidalFrame::Read()
{
	FTidalFrame F;
	F.Epoch = FMath::Clamp(EpochVar.GetValueOnGameThread(), 1, 3);
	F.WeightOverride = FMath::Min(1.f, WeightVar.GetValueOnGameThread());
	F.TimeScale = FMath::Clamp(TimeVar.GetValueOnGameThread(), 0.f, 60.f);
	F.Count = FMath::Clamp(GrainsVar.GetValueOnGameThread(), 100000, 2000000);
	F.SiltCount = FMath::Clamp(SiltVar.GetValueOnGameThread(), 0, 400000);
	F.GrainSize = FMath::Clamp(GrainSizeVar.GetValueOnGameThread(), .4f, 3.f);
	F.MacroNormalBlend = FMath::Clamp(MacroVar.GetValueOnGameThread(), 0.f, 1.f);
	F.ShadowDensity = FMath::Clamp(ShadowVar.GetValueOnGameThread(), 0.f, 4.f);
	F.ContactShadow = FMath::Clamp(ContactVar.GetValueOnGameThread(), 0.f, 1.f);
	F.BedLuminance = FMath::Clamp(BedVar.GetValueOnGameThread(), 0.f, .1f);
	F.Exposure = FMath::Clamp(ExposureVar.GetValueOnGameThread(), .1f, 4.f);
	F.Sheen = FMath::Clamp(SheenVar.GetValueOnGameThread(), 0.f, 2.f);
	F.NewFrame = FMath::Clamp(NewFrameVar.GetValueOnGameThread(), .05f, 1.f);
	return F;
}

float FTidalFrame::Breath(double Seconds)
{
	// About 25 minutes of stone, 4 of dissolving, 27 of water and 4 of gathering.
	const double T = FMath::Fmod(Seconds, 3613.0);
	return T < 3360.0 ? 1.f - FMath::SmoothStep(0.f, 1.f, float((T - 1500.0) / 240.0)) : FMath::SmoothStep(0.f, 1.f, float((T - 3360.0) / 253.0));
}

void FTidalState::Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FTidalFrame& F)
{
	constexpr double Tick = 1.0 / 30.0;
	constexpr int32 Side = 128;
	const FIntPoint Out = Target->Desc.Extent;
	const bool bReset = !Grains[0] || Seed != F.Seed || Count[0] != F.Count || Count[1] != F.SiltCount;
	if (bReset)
	{
		*this = FTidalState{};
		Seed = F.Seed;
		Count[0] = F.Count;
		Count[1] = F.SiltCount;
		Clock = F.Clock;
	}
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);

	// Shift the sample point within the pixel each frame. The resolve averages these into clean grain edges.
	auto Radical = [](int32 I, int32 Base) { float R = 0, S = 1; for (; I > 0; I /= Base) { S /= Base; R += S * (I % Base); } return R; };
	const int32 J = int32(Drawn % 16u) + 1;
	const FVector2f Jitter(Radical(J, 2) - .5f, Radical(J, 3) - .5f);
	const float Azimuth = float(FMath::Fmod(F.Clock / 1151.0, 1.0) * 2.0 * UE_DOUBLE_PI) + 2.45f;
	const float Elevation = FMath::DegreesToRadians(FMath::Lerp(18.f, 32.f, F.Weight));

	auto Common = [&](FTidalCommon& A, int32 Set)
	{
		A.D = Side; A.Population = Count[Set]; A.Bodies = Count[0]; A.Silt = Set; A.Initial = 0; A.RandomSeed = Seed; A.FrameIndex = Frames;
		A.Time = float(Clock); A.Dt = float(Tick); A.Fraction = float(Remainder * Tick); A.DisplayDelta = float(F.Delta);
		A.Weight = F.Weight; A.Impulse = F.Impulse;
		A.Key = FVector4f(FMath::Cos(Azimuth) * FMath::Cos(Elevation), FMath::Sin(Azimuth) * FMath::Cos(Elevation), -FMath::Sin(Elevation), Azimuth);
		A.View = FVector4f(F.CameraDistance, F.FocalRatio * FMath::Min(float(Out.X), Out.Y * 16.f / 9.f), Jitter.X, Jitter.Y);
		A.OutSize = Out; A.GrainSize = F.GrainSize; A.MacroNormalBlend = F.MacroNormalBlend;
		// Scaled so that 1 blocks nearly all light behind one packed skin.
		A.ShadowDensity = F.ShadowDensity * 26.f;
		A.ContactShadow = F.ContactShadow; A.BedLuminance = F.BedLuminance; A.Exposure = F.Exposure; A.Sheen = F.Sheen;
		A.NewFrame = F.NewFrame; A.HasHistory = 0; A.Fade = F.Fade;
		A.LinearSampler = TStaticSamplerState<SF_Trilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	};
	auto Make = [&](int32 Set = 0)
	{
		auto* A = Graph.AllocParameters<FTidalCS::FParameters>();
		Common(A->Common, Set);
		return A;
	};
	auto Run = [&](ETidalStage Stage, FTidalCS::FParameters* A, FIntVector Groups)
	{
		FTidalCS::FPermutationDomain P;
		P.Set<FTidalCS::FStage>(Stage);
		static const TCHAR* Names[] = { TEXT("Shape"), TEXT("Place"), TEXT("Step"), TEXT("Deposit"), TEXT("FilterX"), TEXT("FilterY"), TEXT("FilterZ"), TEXT("Halve"), TEXT("Light"), TEXT("Shade"), TEXT("Resolve"), TEXT("Finish") };
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Tidal.%s", Names[Stage]), TShaderMapRef<FTidalCS>(Shaders, P), A, Groups);
	};
	auto Cells = [](int32 S) { return FIntVector(S / 4); };
	const FIntVector Screen = FComputeShaderUtils::GetGroupCount(Out, FIntPoint(8, 8));
	auto PerGrain = [&](int32 Set) { return FComputeShaderUtils::GetGroupCount(Count[Set], 64); };
	auto Volume = [&](int32 S, EPixelFormat Format, const TCHAR* Name)
	{
		return Graph.CreateTexture(FRDGTextureDesc::Create3D(FIntVector(S), Format, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), Name);
	};
	auto Picture = [&](EPixelFormat Format, ETextureCreateFlags Extra, const TCHAR* Name)
	{
		return Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, Format, FClearValueBinding::Transparent, TexCreate_ShaderResource | Extra), Name);
	};

	FRDGTextureRef ShapeTex;
	FRDGBufferRef Grain[2] = {}, Home[2] = {};
	const int32 Sets = Count[1] > 0 ? 2 : 1;
	if (bReset)
	{
		ShapeTex = Volume(Side, PF_G32R32F, TEXT("Tidal.Shape"));
		auto* P = Make();
		P->Out3 = Graph.CreateUAV(ShapeTex);
		Run(TShape, P, Cells(Side));
		Graph.QueueTextureExtraction(ShapeTex, &Shape);
	}
	else ShapeTex = Graph.RegisterExternalTexture(Shape);
	for (int32 Set = 0; Set < Sets; ++Set)
	{
		if (!bReset)
		{
			Grain[Set] = Graph.RegisterExternalBuffer(Grains[Set]);
			Home[Set] = Graph.RegisterExternalBuffer(Homes[Set]);
			continue;
		}
		Grain[Set] = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FMonolithGrain), Count[Set]), Set ? TEXT("Tidal.Silt") : TEXT("Tidal.Grains"));
		Home[Set] = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FGrainHome), Count[Set]), TEXT("Tidal.Homes"));
		Grains[Set] = Graph.ConvertToExternalBuffer(Grain[Set]);
		Homes[Set] = Graph.ConvertToExternalBuffer(Home[Set]);
		auto* P = Make(Set);
		P->Shape = ShapeTex; P->GrainsOut = Graph.CreateUAV(Grain[Set]); P->HomesOut = Graph.CreateUAV(Home[Set]);
		Run(TPlace, P, PerGrain(Set));
	}

	Remainder += F.Delta / Tick;
	const int32 Steps = FMath::Min(4, int32(Remainder));
	// Nothing accumulates in Phase 1, so a fast clock may skip ahead.
	if (Remainder - Steps > 1.0) Clock += FMath::FloorToDouble(Remainder - Steps) * Tick;
	Remainder = FMath::Fmod(Remainder - Steps, 1.0);
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalGrains, "Tidal.Grains");
		bool bInitial = bReset;
		for (int32 I = 0; I < Steps || bInitial; ++I)
		{
			Clock += Tick;
			for (int32 Set = 0; Set < Sets; ++Set)
			{
				auto* P = Make(Set);
				P->Common.Initial = bInitial;
				P->Homes = Graph.CreateSRV(Home[Set]); P->GrainsOut = Graph.CreateUAV(Grain[Set]);
				Run(TStep, P, PerGrain(Set));
			}
			bInitial = false;
		}
	}
	++Frames;
	if (F.bSkipImage)
	{
		History.SafeRelease();
		AddClearUAVPass(Graph, Graph.CreateUAV(Target), 0.f);
		return;
	}
	++Drawn;

	// Built for every displayed frame. Light that updates only on ticks pulses.
	FRDGTextureRef Dense = nullptr, Dense2, Dense4;
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalDensity, "Tidal.Density");
		auto* Mass = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), Side * Side * Side), TEXT("Tidal.Mass"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Mass), 0u);
		for (int32 Set = 0; Set < Sets; ++Set)
		{
			auto* P = Make(Set);
			P->Grains = Graph.CreateSRV(Grain[Set]); P->MassOut = Graph.CreateUAV(Mass);
			Run(TDeposit, P, PerGrain(Set));
		}
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			auto* P = Make();
			if (Axis == 0) P->MassIn = Graph.CreateSRV(Mass); else P->Density = Dense;
			if (Axis == 2) P->Shape = ShapeTex;
			Dense = Volume(Side, PF_R16F, TEXT("Tidal.Density"));
			P->Scalar = Graph.CreateUAV(Dense);
			Run(ETidalStage(TFilterX + Axis), P, Cells(Side));
		}
		auto Halve = [&](FRDGTextureRef From, int32 S)
		{
			auto* P = Make();
			auto* To = Volume(S, PF_R16F, TEXT("Tidal.DensitySmall"));
			P->Density = From; P->Scalar = Graph.CreateUAV(To);
			Run(THalve, P, Cells(S));
			return To;
		};
		Dense2 = Halve(Dense, Side / 2);
		Dense4 = Halve(Dense2, Side / 4);
	}
	auto* LightTex = Volume(Side, PF_G16R16F, TEXT("Tidal.LightVolume"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalLightVolume, "Tidal.LightVolume");
		auto* P = Make();
		P->Density = Dense; P->Density2 = Dense2; P->Density4 = Dense4; P->Out3 = Graph.CreateUAV(LightTex);
		Run(TLight, P, Cells(Side));
	}

	auto* A = Picture(PF_FloatRGBA, TexCreate_RenderTargetable, TEXT("Tidal.GBufferA"));
	auto* B = Picture(PF_FloatRGBA, TexCreate_RenderTargetable, TEXT("Tidal.GBufferB"));
	auto* C = Picture(PF_R8G8B8A8, TexCreate_RenderTargetable, TEXT("Tidal.GBufferC"));
	auto* Depth = Graph.CreateTexture(FRDGTextureDesc::Create2D(Out, PF_DepthStencil, FClearValueBinding::DepthOne, TexCreate_DepthStencilTargetable | TexCreate_ShaderResource), TEXT("Tidal.Depth"));
	auto Draw = [&](int32 Set, FTidalDraw* P, FRHIBlendState* Blend, FRHIDepthStencilState* DepthState)
	{
		Common(P->Common, Set);
		P->Grains = Graph.CreateSRV(Grain[Set]);
		Graph.AddPass(RDG_EVENT_NAME("Tidal.Draw%s", Set ? TEXT("Silt") : TEXT("Grains")), P, ERDGPassFlags::Raster,
			[P, Set, Out, Shaders, Blend, DepthState, N = Count[Set]](FRHICommandList& Cmd)
		{
			auto Go = [&](auto VS, auto PS)
			{
				FGraphicsPipelineStateInitializer Pipeline;
				Cmd.ApplyCachedRenderTargets(Pipeline);
				Pipeline.BlendState = Blend;
				Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
				Pipeline.DepthStencilState = DepthState;
				Pipeline.PrimitiveType = PT_TriangleList;
				Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
				Pipeline.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
				Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
				Cmd.SetViewport(0, 0, 0, Out.X, Out.Y, 1);
				SetGraphicsPipelineState(Cmd, Pipeline, 0);
				SetShaderParameters(Cmd, VS, VS.GetVertexShader(), *P);
				SetShaderParameters(Cmd, PS, PS.GetPixelShader(), *P);
				Cmd.DrawPrimitive(0, 2, N);
			};
			if (Set) Go(TShaderMapRef<FTidalSiltVS>(Shaders), TShaderMapRef<FTidalSiltPS>(Shaders));
			else Go(TShaderMapRef<FTidalGrainVS>(Shaders), TShaderMapRef<FTidalGrainPS>(Shaders));
		});
	};
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalRaster, "Tidal.Raster");
		auto* P = Graph.AllocParameters<FTidalDraw>();
		P->Homes = Graph.CreateSRV(Home[0]);
		P->RenderTargets[0] = FRenderTargetBinding(A, ERenderTargetLoadAction::EClear);
		P->RenderTargets[1] = FRenderTargetBinding(B, ERenderTargetLoadAction::EClear);
		P->RenderTargets[2] = FRenderTargetBinding(C, ERenderTargetLoadAction::EClear);
		P->RenderTargets.DepthStencil = FDepthStencilBinding(Depth, ERenderTargetLoadAction::EClear, ERenderTargetLoadAction::ENoAction, FExclusiveDepthStencil::DepthWrite_StencilNop);
		Draw(0, P, TStaticBlendState<>::GetRHI(), TStaticDepthStencilState<true, CF_LessEqual>::GetRHI());
	}
	auto* Lit = Picture(PF_FloatRGBA, TexCreate_UAV, TEXT("Tidal.Lit"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalShade, "Tidal.Shade");
		auto* P = Make();
		P->GBufferA = A; P->GBufferB = B; P->GBufferC = C; P->SceneZ = Depth;
		P->Density = Dense; P->Density4 = Dense4; P->LightVolume = LightTex; P->Out4 = Graph.CreateUAV(Lit);
		Run(TShade, P, Screen);
	}
	auto* Kept = Picture(PF_FloatRGBA, TexCreate_UAV, TEXT("Tidal.History"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalResolve, "Tidal.Resolve");
		const bool bHistory = History && History->GetDesc().Extent == Out;
		auto* P = Make();
		P->Common.HasHistory = bHistory ? 1.f : 0.f;
		P->Lit = Lit; P->History = bHistory ? Graph.RegisterExternalTexture(History) : Lit;
		P->GBufferB = B; P->SceneZ = Depth; P->Out4 = Graph.CreateUAV(Kept);
		Run(TResolve, P, Screen);
		Graph.QueueTextureExtraction(Kept, &History);
	}
	FRDGTextureRef Shown = Kept;
	RDG_EVENT_SCOPE_STAT(Graph, OMTidalSilt, "Tidal.SiltAndFinish");
	if (Sets > 1)
	{
		// Silt goes over the finished frame and never enters the history, so it cannot leave trails.
		Shown = Picture(PF_FloatRGBA, TexCreate_RenderTargetable, TEXT("Tidal.WithSilt"));
		AddCopyTexturePass(Graph, Kept, Shown);
		auto* P = Graph.AllocParameters<FTidalDraw>();
		P->LightVolume = LightTex; P->SceneZ = Depth;
		P->RenderTargets[0] = FRenderTargetBinding(Shown, ERenderTargetLoadAction::ELoad);
		Draw(1, P, TStaticBlendState<CW_RGB, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI(), TStaticDepthStencilState<false, CF_Always>::GetRHI());
	}
	auto* P = Make();
	P->Lit = Shown; P->Out4 = Graph.CreateUAV(Target);
	Run(TFinish, P, Screen);
}
