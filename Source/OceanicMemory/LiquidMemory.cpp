#include "LiquidMemory.h"
#include "LivingMatter.h"
#include "GlobalShader.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"

namespace
{
TAutoConsoleVariable<int32> FlowSize(TEXT("om.FlowGrid"), 96, TEXT("Velocity and pressure side, 48-128."));
TAutoConsoleVariable<int32> DyeSize(TEXT("om.DyeGrid"), 192, TEXT("Pigment grid side, 64-224."));
TAutoConsoleVariable<int32> PressureSteps(TEXT("om.PressureSteps"), 14, TEXT("Jacobi iterations per tick, 4-48."));
TAutoConsoleVariable<float> Stir(TEXT("om.Stir"), 1.22f, TEXT("Forcing gain, 0-2."));
TAutoConsoleVariable<float> Spin(TEXT("om.Confinement"), .9f, TEXT("Vorticity confinement, 0-2."));
TAutoConsoleVariable<float> Fade(TEXT("om.Decay"), 1.f, TEXT("Pigment loss, 0.3-3."));
TAutoConsoleVariable<float> Correction(TEXT("om.Correction"), .9f, TEXT("Limited MacCormack correction, 0-1. Lower for more diffusion."));

TAutoConsoleVariable<int32> Diagnostic(TEXT("om.Diagnostic"), 0, TEXT("1 pigment, 2 linear, 3 volume, 5 normals."));
DECLARE_GPU_STAT(OMFlow);
DECLARE_GPU_STAT(OMPressure);
DECLARE_GPU_STAT(OMDye);
DECLARE_GPU_STAT(OMDrift);
DECLARE_GPU_STAT(OMThreads);
DECLARE_GPU_STAT(OMPearl);
DECLARE_GPU_STAT(OMLiquidMarch);

enum EFluidStage { Transport, Rotation, Confine, Divergence, Jacobi, Project, Predict, Correct, Illuminate, Integrate, Drift, Threads, StageCount };

class FLiquidCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FLiquidCS);
	SHADER_USE_PARAMETER_STRUCT(FLiquidCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("FLUID_STAGE", StageCount);
	class FOcean : SHADER_PERMUTATION_BOOL("OCEAN");
	class FInspect : SHADER_PERMUTATION_BOOL("INSPECT");
	using FPermutationDomain = TShaderPermutationDomain<FStage, FOcean, FInspect>;
	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
	{
		FPermutationDomain Perm(Parameters.PermutationId);
		const int32 Stage = Perm.Get<FStage>();
		return (!Perm.Get<FInspect>() || Stage == Integrate) && (Perm.Get<FOcean>() || Stage < Drift);
	}
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER(int32, DiagnosticView)
		SHADER_PARAMETER(float, Filaments)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, Points)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Chain)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<uint>, Marks)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, ThreadsMap)
		SHADER_PARAMETER(int32, N)
		SHADER_PARAMETER(int32, D)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(float, Phase)
		SHADER_PARAMETER(float, Fraction)
		SHADER_PARAMETER(uint32, Initial)
		SHADER_PARAMETER(FVector4f, Dynamics)
		SHADER_PARAMETER(FVector4f, Medium)
		SHADER_PARAMETER(FVector4f, Sun)
		SHADER_PARAMETER(FVector4f, Grade)
		SHADER_PARAMETER(FVector3f, Camera)
		SHADER_PARAMETER(int32, RaySteps)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Flow)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, SpinField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, PressureField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, DivField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Pigments)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Extra)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Estimate)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, ExtraEstimate)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Material)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, Result)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float2>, ExtraResult)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float>, Scalar)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputImage)
	END_SHADER_PARAMETER_STRUCT()
};
IMPLEMENT_GLOBAL_SHADER(FLiquidCS, "/Project/LiquidMemory.usf", "Liquid", SF_Compute);
}

FLiquidControls FLiquidControls::Read()
{
	return { FMath::Clamp(FlowSize.GetValueOnGameThread(), 48, 128),
		FMath::Clamp(DyeSize.GetValueOnGameThread(), 64, 224),
		FMath::Clamp(PressureSteps.GetValueOnGameThread(), 4, 48),
		FVector4f(FMath::Clamp(Stir.GetValueOnGameThread(), 0.f, 2.f),
			FMath::Clamp(Spin.GetValueOnGameThread(), 0.f, 2.f),
			FMath::Clamp(Fade.GetValueOnGameThread(), .3f, 3.f),
			FMath::Clamp(Correction.GetValueOnGameThread(), 0.f, 1.f)), Diagnostic.GetValueOnGameThread() };
}

void FLiquidState::Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FLiquidControls& C,
	const FLivingMatter& M, uint32 RandomSeed, float Delta, FVector3f Camera, FVector4f Grade)
{
	const bool Reset = Ocean != (M.Mode >= 5) || !Velocity || RandomSeed != Seed || Grid != C.Grid || DyeGrid != C.DyeGrid;
	if (Reset)
	{
		*this = FLiquidState{};
		Ocean = M.Mode >= 5;
		Seed = RandomSeed;
		Grid = C.Grid;
		DyeGrid = C.DyeGrid;
	}
	auto Volume = [&](int32 Side, EPixelFormat Format, const TCHAR* Name)
	{
		return Graph.CreateTexture(FRDGTextureDesc::Create3D(FIntVector(Side), Format,
			FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), Name);
	};
	auto Restore = [&](TRefCountPtr<IPooledRenderTarget>& Saved, int32 Side, EPixelFormat Format, const TCHAR* Name)
	{
		if (Saved) return Graph.RegisterExternalTexture(Saved);
		auto* Field = Volume(Side, Format, Name);
		AddClearUAVPass(Graph, Graph.CreateUAV(Field), 0.f);
		return Field;
	};
	auto* V = Restore(Velocity, Grid, PF_FloatRGBA, TEXT("Liquid.Velocity"));
	auto* P = Restore(Pressure, Grid, PF_R32_FLOAT, TEXT("Liquid.Pressure"));
	auto* Ink = Restore(Dye, DyeGrid, PF_FloatRGBA, TEXT("Liquid.Dye"));
	auto* Aux = Restore(CyanMass, DyeGrid, PF_G16R16F, TEXT("Liquid.CyanMass"));
	constexpr int32 Count = 4096 * 32;
	FRDGBufferRef Particles = nullptr;
	if (Ocean)
	{
		Particles = Tracers ? Graph.RegisterExternalBuffer(Tracers) :
			Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), Count), TEXT("Ocean.Chains"));
		if (!Tracers) Tracers = Graph.ConvertToExternalBuffer(Particles);
	}
	Remainder += Delta * 30.0;
	const int32 Steps = FMath::Min(3, int32(Remainder));
	Remainder = FMath::Min(1.0, Remainder - Steps);
	bool Initial = Reset;
	auto Params = [&]()
	{
		auto* A = Graph.AllocParameters<FLiquidCS::FParameters>();
		A->DiagnosticView = C.View;
		A->Filaments = M.Detail.X;
		A->N = Grid;
		A->D = DyeGrid;
		A->Time = float(Clock);
		A->Phase = float(Seed % 65521u) * .137f;
		A->Fraction = float(Remainder);
		A->Initial = Initial;
		A->Dynamics = C.Dynamics;
		A->Medium = M.Medium;
		A->Sun = M.Sun;
		A->Camera = Camera;
		A->Grade = Grade;
		A->RaySteps = M.Mode == 6 ? FMath::Min(256, M.Samples * 3 / 2) : M.Samples;
		A->LinearSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
		A->Flow = V;
		A->PressureField = P;
		A->Pigments = Ink;
		A->Extra = Aux;
		return A;
	};
	auto Run = [&](EFluidStage Stage, FLiquidCS::FParameters* A)
	{
		FLiquidCS::FPermutationDomain Perm;
		Perm.Set<FLiquidCS::FInspect>(Stage == Integrate && C.View != 0 && C.View != 4);
		Perm.Set<FLiquidCS::FOcean>(Ocean);
		Perm.Set<FLiquidCS::FStage>(Stage);
		const FIntVector Groups = Stage >= Drift ? FIntVector(Count / 64, 1, 1) : Stage == Integrate
			? FComputeShaderUtils::GetGroupCount(Target->Desc.Extent, FIntPoint(8, 8))
			: FComputeShaderUtils::GetGroupCount(FIntVector(Stage < Predict ? Grid : DyeGrid), FIntVector(8,8,4));
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Liquid %d", int32(Stage)),
			TShaderMapRef<FLiquidCS>(GetGlobalShaderMap(GMaxRHIFeatureLevel), Perm), A, Groups);
	};
	for (int32 Step = 0; Step < Steps || Initial; ++Step)
	{
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMFlow, "Liquid.Flow");
			auto* Move = Params();
			V = Volume(Grid, PF_FloatRGBA, TEXT("Liquid.Advected"));
			Move->Result = Graph.CreateUAV(V);
			Run(Transport, Move);
			auto* Curl = Params();
			auto* Omega = Volume(Grid, PF_FloatRGBA, TEXT("Liquid.Curl"));
			Curl->Result = Graph.CreateUAV(Omega);
			Run(Rotation, Curl);
			auto* Force = Params();
			Force->SpinField = Omega;
			V = Volume(Grid, PF_FloatRGBA, TEXT("Liquid.Forced"));
			Force->Result = Graph.CreateUAV(V);
			Run(Confine, Force);
		}
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPressure, "Liquid.Projection");
			auto* Div = Volume(Grid, PF_R32_FLOAT, TEXT("Liquid.Divergence"));
			auto* Measure = Params();
			Measure->Scalar = Graph.CreateUAV(Div);
			Run(Divergence, Measure);
			for (int32 Iter = 0; Iter < C.Iterations; ++Iter)
			{
				auto* Solve = Params();
				Solve->DivField = Div;
				P = Volume(Grid, PF_R32_FLOAT, TEXT("Liquid.Pressure"));
				Solve->Scalar = Graph.CreateUAV(P);
				Run(Jacobi, Solve);
			}
			auto* Subtract = Params();
			V = Volume(Grid, PF_FloatRGBA, TEXT("Liquid.Velocity"));
			Subtract->Result = Graph.CreateUAV(V);
			Run(Project, Subtract);
		}
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMDye, "Liquid.Pigment");
			auto* Forward = Params();
			auto* Guess = Volume(DyeGrid, PF_FloatRGBA, TEXT("Liquid.Estimate"));
			auto* Fifth = Volume(DyeGrid, PF_G16R16F, TEXT("Liquid.CyanEstimate"));
			Forward->Result = Graph.CreateUAV(Guess);
			Forward->ExtraResult = Graph.CreateUAV(Fifth);
			Run(Predict, Forward);
			auto* Finish = Params();
			Finish->Estimate = Guess;
			Finish->ExtraEstimate = Fifth;
			Ink = Volume(DyeGrid, PF_FloatRGBA, TEXT("Liquid.Dye"));
			Aux = Volume(DyeGrid, PF_G16R16F, TEXT("Liquid.CyanMass"));
			Finish->Result = Graph.CreateUAV(Ink);
			Finish->ExtraResult = Graph.CreateUAV(Aux);
			Run(Correct, Finish);
		}
		if (Ocean)
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMDrift, "Ocean.Drift");
			auto* Advance = Params();
			Advance->Points = Graph.CreateUAV(Particles);
			Run(Drift, Advance);
		}
		Clock += 1.0 / 30.0;
		Initial = false;
	}
	if (Steps || Reset)
	{
		Graph.QueueTextureExtraction(V, &Velocity);
		Graph.QueueTextureExtraction(P, &Pressure);
		Graph.QueueTextureExtraction(Ink, &Dye);
		Graph.QueueTextureExtraction(Aux, &CyanMass);
	}
	if (C.SkipImage)
	{
		AddClearUAVPass(Graph, Graph.CreateUAV(Target), 0.f);
		return;
	}
	FRDGTextureRef Lines = nullptr;
	if (Ocean)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMThreads, "Ocean.Threads");
		Lines = Graph.CreateTexture(FRDGTextureDesc::Create2D(Target->Desc.Extent, PF_R32_UINT,
			FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), TEXT("Ocean.Threads"));
		auto* Trace = Params();
		Trace->Chain = Graph.CreateSRV(Particles);
		Trace->Marks = Graph.CreateUAV(Lines);
		AddClearUAVPass(Graph, Trace->Marks, 0u);
		Run(Threads, Trace);
	}
	auto* Lit = Volume(DyeGrid, PF_FloatRGBA, TEXT("Liquid.Material"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPearl, "Liquid.Shading");
		auto* Shade = Params();
		Shade->Result = Graph.CreateUAV(Lit);
		Run(Illuminate, Shade);
	}
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMLiquidMarch, "Liquid.March");
		auto* March = Params();
		March->Material = Lit;
		March->ThreadsMap = Lines;
		March->OutputImage = Graph.CreateUAV(Target);
		Run(Integrate, March);
	}
}
