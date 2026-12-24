#include "TidalMonolith.h"
#include "GlobalShader.h"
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
TAutoConsoleVariable<int32> GrainsVar(TEXT("r.Oceanic.Grains"), 1400000, TEXT("Grain count, 100000-2000000. Changing it starts again."));
TAutoConsoleVariable<float> SplatVar(TEXT("r.Oceanic.SplatScale"), .667f, TEXT("Surface resolution as a share of the output: 0.5 or 0.667 at 4K."));
TAutoConsoleVariable<float> BedVar(TEXT("r.Oceanic.BedLuminance"), .012f, TEXT("Linear brightness of the bed under the light. It falls to about a quarter of this near the edges."));
TAutoConsoleVariable<float> ExposureVar(TEXT("r.Oceanic.Exposure"), 1.f, TEXT("Light on the matter. The bed is not affected."));
TAutoConsoleVariable<float> GrainVar(TEXT("r.Oceanic.Grain"), 1.f, TEXT("How coarse the surface feels, 0-3."));
TAutoConsoleVariable<float> SheenVar(TEXT("r.Oceanic.Sheen"), .25f, TEXT("Damp highlight along crests, 0-3."));
TAutoConsoleVariable<float> NewFrameVar(TEXT("r.Oceanic.NewFrame"), .14f, TEXT("Share of the new frame in the temporal blend, 0.05-1. 1 turns smoothing off."));
TAutoConsoleVariable<int32> GrayscaleVar(TEXT("r.Oceanic.Grayscale"), 1, TEXT("Locked on until Phase 3. There is no color to show yet."));

DECLARE_GPU_STAT(OMTidalField);
DECLARE_GPU_STAT(OMTidalGrains);
DECLARE_GPU_STAT(OMTidalSplat);
DECLARE_GPU_STAT(OMTidalSurface);
DECLARE_GPU_STAT(OMTidalShadow);
DECLARE_GPU_STAT(OMTidalComposite);
DECLARE_GPU_STAT(OMTidalStabilize);

enum ETidalStage { TField, TCoarse, TCoarseBlur, TStep, TSplat, TNormalize, TBlurX, TBlurY, TLow, TGeometry, TComposite, TStabilize, TCoarseWide, TStageCount };

struct FTidalGrain { FVector2f Pos, Vel; float HeightZ, VelZ, Mass, StrataDepth, Strain, PigmentId, Size, Age; };
static_assert(sizeof(FTidalGrain) == 48, "Must match FGrainParticle in TidalMonolith.usf");

class FTidalCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FTidalCS);
	SHADER_USE_PARAMETER_STRUCT(FTidalCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("TIDAL_STAGE", TStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER(FIntPoint, FieldSize)
		SHADER_PARAMETER(FIntPoint, CoarseSize)
		SHADER_PARAMETER(FIntPoint, SplatSize)
		SHADER_PARAMETER(FIntPoint, LowSize)
		SHADER_PARAMETER(FIntPoint, OutSize)
		SHADER_PARAMETER(uint32, Population)
		SHADER_PARAMETER(uint32, RandomSeed)
		SHADER_PARAMETER(uint32, Initial)
		SHADER_PARAMETER(uint32, FrameIndex)
		SHADER_PARAMETER(float, Aspect)
		SHADER_PARAMETER(float, Dt)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(float, Fraction)
		SHADER_PARAMETER(float, Weight)
		SHADER_PARAMETER(float, Impulse)
		SHADER_PARAMETER(FVector4f, Key)
		SHADER_PARAMETER(float, BedLuminance)
		SHADER_PARAMETER(float, Exposure)
		SHADER_PARAMETER(float, NewFrame)
		SHADER_PARAMETER(float, HasHistory)
		SHADER_PARAMETER(float, DisplayDelta)
		SHADER_PARAMETER(float, Fade)
		SHADER_PARAMETER(float, Grain)
		SHADER_PARAMETER(float, Sheen)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FieldA)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, FieldB)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CoarseTex)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CoarseWide)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Surface)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, RawSurface)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, LowHeight)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Geometry)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Lit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, History)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<uint>, SumWeight)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<uint>, SumHeight)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D<uint>, SumStrain)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<FGrainParticle>, Grains)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<FGrainParticle>, GrainsOut)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<int>, CoarseIn)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<int>, CoarseSum)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<uint>, WeightOut)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<uint>, HeightOut)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<uint>, StrainOut)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Out4)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Out4B)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>, Out1)
	END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FTidalCS, "/Project/TidalMonolith.usf", "Main", SF_Compute);
}

FTidalFrame FTidalFrame::Read()
{
	FTidalFrame F;
	F.Epoch = FMath::Clamp(EpochVar.GetValueOnGameThread(), 1, 3);
	F.WeightOverride = FMath::Min(1.f, WeightVar.GetValueOnGameThread());
	F.TimeScale = FMath::Clamp(TimeVar.GetValueOnGameThread(), 0.f, 60.f);
	F.Count = FMath::Clamp(GrainsVar.GetValueOnGameThread(), 100000, 2000000);
	F.SplatScale = FMath::Clamp(SplatVar.GetValueOnGameThread(), .25f, 1.f);
	F.BedLuminance = FMath::Clamp(BedVar.GetValueOnGameThread(), 0.f, .1f);
	F.Exposure = FMath::Clamp(ExposureVar.GetValueOnGameThread(), .1f, 4.f);
	F.Grain = FMath::Clamp(GrainVar.GetValueOnGameThread(), 0.f, 3.f);
	F.Sheen = FMath::Clamp(SheenVar.GetValueOnGameThread(), 0.f, 3.f);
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
	const FIntPoint Out = Target->Desc.Extent;
	const FIntPoint Field(960, 540), Coarse2(320, 180);
	const FIntPoint Splat(FMath::Max(64, FMath::RoundToInt(Out.X * F.SplatScale)), FMath::Max(36, FMath::RoundToInt(Out.Y * F.SplatScale)));
	const FIntPoint Low(FMath::DivideAndRoundUp(Splat.X, 4), FMath::DivideAndRoundUp(Splat.Y, 4));
	const bool bReset = !Grains || Seed != F.Seed || Count != F.Count;
	if (bReset)
	{
		*this = FTidalState{};
		Seed = F.Seed;
		Count = F.Count;
		Clock = F.Clock;
	}
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	auto* Linear = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();

	auto Texture = [&](FIntPoint Size, EPixelFormat Format, const TCHAR* Name)
	{
		return Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, Format, FClearValueBinding::Black, TexCreate_ShaderResource | TexCreate_UAV), Name);
	};
	FRDGBufferRef GrainBuf = Grains ? Graph.RegisterExternalBuffer(Grains)
		: Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FTidalGrain), Count), TEXT("Tidal.Grains"));
	if (!Grains) Grains = Graph.ConvertToExternalBuffer(GrainBuf);
	FRDGTextureRef CoarseTex;
	if (Coarse) CoarseTex = Graph.RegisterExternalTexture(Coarse);
	else
	{
		CoarseTex = Texture(Coarse2, PF_FloatRGBA, TEXT("Tidal.Coarse"));
		AddClearUAVPass(Graph, Graph.CreateUAV(CoarseTex), 0.f);
	}

	const float Azimuth = float(FMath::Fmod(F.Clock / 1151.0, 1.0) * 2.0 * UE_DOUBLE_PI) + 2.45f;
	const float Elevation = FMath::DegreesToRadians(FMath::Lerp(17.f, 30.f, F.Weight));
	auto Make = [&]()
	{
		auto* A = Graph.AllocParameters<FTidalCS::FParameters>();
		A->FieldSize = Field; A->CoarseSize = Coarse2; A->SplatSize = Splat; A->LowSize = Low; A->OutSize = Out;
		A->Population = Count; A->RandomSeed = Seed; A->Initial = 0; A->FrameIndex = Frames;
		A->Aspect = float(Out.X) / Out.Y; A->Dt = float(Tick); A->Time = float(Clock); A->Fraction = 0;
		A->Weight = F.Weight; A->Impulse = F.Impulse;
		A->Key = FVector4f(FMath::Cos(Azimuth), FMath::Sin(Azimuth), FMath::Tan(Elevation), Azimuth);
		A->BedLuminance = F.BedLuminance; A->Exposure = F.Exposure; A->NewFrame = F.NewFrame; A->HasHistory = 0;
		A->DisplayDelta = float(F.Delta); A->Fade = F.Fade; A->Grain = F.Grain; A->Sheen = F.Sheen;
		A->LinearSampler = Linear;
		return A;
	};
	auto Run = [&](ETidalStage Stage, FTidalCS::FParameters* A, FIntVector Groups)
	{
		FTidalCS::FPermutationDomain P;
		P.Set<FTidalCS::FStage>(Stage);
		static const TCHAR* Names[] = { TEXT("Field"), TEXT("Coarse"), TEXT("CoarseBlur"), TEXT("Step"), TEXT("Splat"), TEXT("Normalize"), TEXT("BlurX"), TEXT("BlurY"), TEXT("Low"), TEXT("ShadowAO"), TEXT("Composite"), TEXT("Stabilize"), TEXT("CoarseWide") };
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Tidal.%s", Names[Stage]), TShaderMapRef<FTidalCS>(Shaders, P), A, Groups);
	};
	auto Over = [](FIntPoint Size) { return FComputeShaderUtils::GetGroupCount(Size, FIntPoint(8, 8)); };
	const FIntVector PerGrain = FComputeShaderUtils::GetGroupCount(Count, 64);

	Remainder += F.Delta / Tick;
	const int32 Steps = FMath::Min(F.TimeScale > 1.5f ? 40 : 4, int32(Remainder));
	Remainder = FMath::Min(1.0, Remainder - Steps);
	bool bInitial = bReset;
	FRDGTextureRef Form = FieldKept ? Graph.RegisterExternalTexture(FieldKept) : nullptr;
	for (int32 I = 0; I < Steps || bInitial; ++I)
	{
		auto* A = Texture(Field, PF_A32B32G32R32F, TEXT("Tidal.Field"));
		auto* B = Texture(Field, PF_R16F, TEXT("Tidal.Fractures"));
		Form = A;
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMTidalField, "Tidal.Field");
			auto* P = Make();
			P->Out4 = Graph.CreateUAV(A); P->Out1 = Graph.CreateUAV(B);
			Run(TField, P, Over(Field));
		}
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalGrains, "Tidal.Grains");
		FRDGTextureRef Wide = CoarseTex;
		if (!bInitial)
		{
			auto* Sum = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(int32), 3 * Coarse2.X * Coarse2.Y), TEXT("Tidal.CoarseSum"));
			auto* P = Make();
			P->Grains = Graph.CreateSRV(GrainBuf); P->CoarseSum = Graph.CreateUAV(Sum);
			AddClearUAVPass(Graph, P->CoarseSum, 0u);
			Run(TCoarse, P, PerGrain);
			auto* Q = Make();
			CoarseTex = Texture(Coarse2, PF_FloatRGBA, TEXT("Tidal.Coarse"));
			Q->FieldA = A; Q->CoarseIn = Graph.CreateSRV(Sum); Q->Out4 = Graph.CreateUAV(CoarseTex);
			Run(TCoarseBlur, Q, Over(Coarse2));
			auto* R = Make();
			Wide = Texture(Coarse2, PF_FloatRGBA, TEXT("Tidal.CoarseWide"));
			R->CoarseTex = CoarseTex; R->Out4 = Graph.CreateUAV(Wide);
			Run(TCoarseWide, R, Over(Coarse2));
		}
		auto* P = Make();
		P->Initial = bInitial;
		P->FieldA = A; P->FieldB = B; P->CoarseTex = CoarseTex; P->CoarseWide = Wide; P->GrainsOut = Graph.CreateUAV(GrainBuf);
		Run(TStep, P, PerGrain);
		Clock += Tick;
		bInitial = false;
	}
	Graph.QueueTextureExtraction(CoarseTex, &Coarse);
	Graph.QueueTextureExtraction(Form, &FieldKept);
	++Frames;
	if (F.bSkipImage)
	{
		History.SafeRelease();
		AddClearUAVPass(Graph, Graph.CreateUAV(Target), 0.f);
		return;
	}

	FRDGTextureRef Sums[3];
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalSplat, "Tidal.Splat");
		static const TCHAR* Names[] = { TEXT("Tidal.SplatWeight"), TEXT("Tidal.SplatHeight"), TEXT("Tidal.SplatStrain") };
		for (int32 I = 0; I < 3; ++I)
		{
			Sums[I] = Graph.CreateTexture(FRDGTextureDesc::Create2D(Splat, PF_R32_UINT, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV | TexCreate_AtomicCompatible), Names[I]);
			AddClearUAVPass(Graph, Graph.CreateUAV(Sums[I]), 0u);
		}
		auto* P = Make();
		P->Fraction = float(Remainder * Tick);
		P->Grains = Graph.CreateSRV(GrainBuf);
		P->WeightOut = Graph.CreateUAV(Sums[0]); P->HeightOut = Graph.CreateUAV(Sums[1]); P->StrainOut = Graph.CreateUAV(Sums[2]);
		Run(TSplat, P, PerGrain);
	}
	auto* Raw = Texture(Splat, PF_A32B32G32R32F, TEXT("Tidal.Raw"));
	auto* Surface = Texture(Splat, PF_A32B32G32R32F, TEXT("Tidal.Surface"));
	auto* LowTex = Texture(Low, PF_R32_FLOAT, TEXT("Tidal.LowHeight"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalSurface, "Tidal.Surface");
		auto* P = Make();
		P->SumWeight = Sums[0]; P->SumHeight = Sums[1]; P->SumStrain = Sums[2]; P->Out4 = Graph.CreateUAV(Raw);
		Run(TNormalize, P, Over(Splat));
		auto* Half = Texture(Splat, PF_A32B32G32R32F, TEXT("Tidal.BlurX"));
		auto* X = Make();
		X->Surface = Raw; X->Out4 = Graph.CreateUAV(Half);
		Run(TBlurX, X, Over(Splat));
		auto* Y = Make();
		Y->Surface = Half; Y->RawSurface = Raw; Y->FieldA = Form; Y->CoarseTex = CoarseTex; Y->Out4 = Graph.CreateUAV(Surface);
		Run(TBlurY, Y, Over(Splat));
		auto* L = Make();
		L->Surface = Surface; L->Out1 = Graph.CreateUAV(LowTex);
		Run(TLow, L, Over(Low));
	}
	auto* Geometry = Texture(Splat, PF_FloatRGBA, TEXT("Tidal.Geometry"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalShadow, "Tidal.ShadowAO");
		auto* P = Make();
		P->Surface = Surface; P->LowHeight = LowTex; P->FieldA = Form; P->Out4 = Graph.CreateUAV(Geometry);
		Run(TGeometry, P, Over(Splat));
	}
	auto* Lit = Texture(Out, PF_FloatRGBA, TEXT("Tidal.Lit"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalComposite, "Tidal.Composite");
		auto* P = Make();
		P->Surface = Surface; P->Geometry = Geometry; P->FieldA = Form; P->Out4 = Graph.CreateUAV(Lit);
		Run(TComposite, P, Over(Out));
	}
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalStabilize, "Tidal.Stabilize");
		const bool bHistory = History && History->GetDesc().Extent == Out;
		auto* Kept = Texture(Out, PF_FloatRGBA, TEXT("Tidal.History"));
		auto* P = Make();
		P->HasHistory = bHistory ? 1.f : 0.f;
		P->Lit = Lit; P->History = bHistory ? Graph.RegisterExternalTexture(History) : Lit; P->CoarseTex = CoarseTex;
		P->Out4 = Graph.CreateUAV(Kept); P->Out4B = Graph.CreateUAV(Target);
		Run(TStabilize, P, Over(Out));
		Graph.QueueTextureExtraction(Kept, &History);
	}
}
