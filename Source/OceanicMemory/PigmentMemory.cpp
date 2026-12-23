#include "PigmentMemory.h"
#include "LiquidMemory.h"
#include "LivingMatter.h"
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
TAutoConsoleVariable<int32> PigmentCountVar(TEXT("om.PigmentCount"), 5000000, TEXT("Granular particle count for mode 7, 100000-8000000."));
TAutoConsoleVariable<int32> BiomeVar(TEXT("om.Biome"), -1, TEXT("-1 auto cycle across 10 curated palettes, or lock 0-9."));
TAutoConsoleVariable<float> BiomePeriodVar(TEXT("om.BiomePeriod"), 45.f, TEXT("Simulated seconds per landscape in auto cycle, 10-600."));
TAutoConsoleVariable<float> GrainSizeVar(TEXT("om.GrainSize"), 1.f, TEXT("Micro-grain radius multiplier, 0.4-2.5."));
TAutoConsoleVariable<float> ReliefVar(TEXT("om.Relief"), 1.f, TEXT("Relief depth and shadow contrast multiplier, 0.2-2.5."));
TAutoConsoleVariable<float> DoFVar(TEXT("om.DoF"), 0.f, TEXT("Macro depth-of-field strength, 0-2 (0 = deep sharp focus)."));
TAutoConsoleVariable<float> CohesionVar(TEXT("om.Cohesion"), 1.f, TEXT("Particle clumping and surface-tension strength, 0-2.5."));
TAutoConsoleVariable<float> BoxVar(TEXT("om.Box"), 1.f, TEXT("Recessed 3D gallery box visibility, 0-2 (0 = pure black void)."));
TAutoConsoleVariable<float> BoxToneVar(TEXT("om.BoxTone"), .65f, TEXT("Gallery box wall tone: 0 dark charcoal, 0.65 matte off-white, 1 bright plaster."));
TAutoConsoleVariable<float> GlassVar(TEXT("om.Glass"), .35f, TEXT("Subtle museum vitrine front glass reflection, 0-1.5."));
TAutoConsoleVariable<float> BloomVar(TEXT("om.Bloom"), 1.f, TEXT("Physical HDR bloom strength, 0-2.5."));
TAutoConsoleVariable<int32> HDRVar(TEXT("om.HDR"), 0, TEXT("0 SDR ACES tone map, 1 wide-dynamic-range HDR10 output shoulder."));

DECLARE_GPU_STAT(OMPigmentFlow);
DECLARE_GPU_STAT(OMPigmentPressure);
DECLARE_GPU_STAT(OMPigmentAdvect);
DECLARE_GPU_STAT(OMPigmentDeposit);
DECLARE_GPU_STAT(OMPigmentFilter);
DECLARE_GPU_STAT(OMPigmentRaster);
DECLARE_GPU_STAT(OMPigmentShade);
DECLARE_GPU_STAT(OMPigmentBloom);
DECLARE_GPU_STAT(OMPigmentResolve);

enum EPigmentStage
{
	PTransport, PRotation, PConfine, PDivergence, PJacobi, PProject,
	PAdvect, PDeposit, PFilterX, PFilterY, PFilterZ, PShade, PResolve,
	PBloomDown, PBloomBlurH, PBloomBlurV,
	PStageCount
};

class FPigmentCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FPigmentCS);
	SHADER_USE_PARAMETER_STRUCT(FPigmentCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("PIGMENT_STAGE", PStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER(int32, N)
		SHADER_PARAMETER(int32, D)
		SHADER_PARAMETER(uint32, Population)
		SHADER_PARAMETER(uint32, Initial)
		SHADER_PARAMETER(uint32, RandomSeed)
		SHADER_PARAMETER(int32, BiomeMode)
		SHADER_PARAMETER(int32, HDRMode)
		SHADER_PARAMETER(float, BiomePeriod)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(float, Phase)
		SHADER_PARAMETER(float, Fraction)
		SHADER_PARAMETER(float, GrainSize)
		SHADER_PARAMETER(float, Relief)
		SHADER_PARAMETER(float, DepthOfField)
		SHADER_PARAMETER(float, Cohesion)
		SHADER_PARAMETER(float, BoxStrength)
		SHADER_PARAMETER(float, BoxTone)
		SHADER_PARAMETER(float, GlassStrength)
		SHADER_PARAMETER(float, BloomStrength)
		SHADER_PARAMETER(float, HasHistory)
		SHADER_PARAMETER(FIntPoint, BloomSize)
		SHADER_PARAMETER(FVector4f, Dynamics)
		SHADER_PARAMETER(FVector4f, Medium)
		SHADER_PARAMETER(FVector4f, Sun)
		SHADER_PARAMETER(FVector4f, Grade)
		SHADER_PARAMETER(FVector3f, Camera)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Flow)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, SpinField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, PressureField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, DivField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, DensityIn)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint4>, MassIn)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint4>, MassOut)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, ParticlesUAV)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, ParticlesSRV)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, Result)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float>, Scalar)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferA)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferB)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CurrentLit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PrevLit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, BloomIn)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputImage)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, FinalOutput)
	END_SHADER_PARAMETER_STRUCT()
};

class FPigmentVS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FPigmentVS);
	SHADER_USE_PARAMETER_STRUCT(FPigmentVS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, ParticlesSRV)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Flow)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER(int32, N)
		SHADER_PARAMETER(int32, BiomeMode)
		SHADER_PARAMETER(float, BiomePeriod)
		SHADER_PARAMETER(float, Fraction)
		SHADER_PARAMETER(float, FrameDelta)
		SHADER_PARAMETER(float, GrainSize)
		SHADER_PARAMETER(float, BoxStrength)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(float, Phase)
		SHADER_PARAMETER(FVector4f, Grade)
		SHADER_PARAMETER(FVector3f, Camera)
	END_SHADER_PARAMETER_STRUCT()
};

class FPigmentPS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FPigmentPS);
	SHADER_USE_PARAMETER_STRUCT(FPigmentPS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
	END_SHADER_PARAMETER_STRUCT()
};

BEGIN_SHADER_PARAMETER_STRUCT(FPigmentDrawParams, )
	SHADER_PARAMETER_STRUCT_INCLUDE(FPigmentVS::FParameters, Vertex)
	RENDER_TARGET_BINDING_SLOTS()
END_SHADER_PARAMETER_STRUCT()

IMPLEMENT_GLOBAL_SHADER(FPigmentCS, "/Project/PigmentMemory.usf", "PigmentMain", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FPigmentVS, "/Project/PigmentMemory.usf", "PigmentVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FPigmentPS, "/Project/PigmentMemory.usf", "PigmentPS", SF_Pixel);
}

FPigmentControls FPigmentControls::Read()
{
	return {
		FMath::Clamp(PigmentCountVar.GetValueOnGameThread(), 100000, 8000000),
		FMath::Clamp(BiomeVar.GetValueOnGameThread(), -1, 9),
		FMath::Clamp(BiomePeriodVar.GetValueOnGameThread(), 10.f, 600.f),
		FMath::Clamp(GrainSizeVar.GetValueOnGameThread(), .4f, 2.5f),
		FMath::Clamp(ReliefVar.GetValueOnGameThread(), .2f, 2.5f),
		FMath::Clamp(DoFVar.GetValueOnGameThread(), 0.f, 2.f),
		FMath::Clamp(CohesionVar.GetValueOnGameThread(), 0.f, 2.5f),
		FMath::Clamp(BoxVar.GetValueOnGameThread(), 0.f, 2.f),
		FMath::Clamp(BoxToneVar.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Clamp(GlassVar.GetValueOnGameThread(), 0.f, 1.5f),
		FMath::Clamp(BloomVar.GetValueOnGameThread(), 0.f, 2.5f),
		FMath::Clamp(HDRVar.GetValueOnGameThread(), 0, 1)
	};
}

void FPigmentState::Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FLiquidControls& C,
	const FLivingMatter& M, const FPigmentControls& PC, uint32 RandomSeed, float Delta, FVector3f Camera, FVector4f Grade)
{
	constexpr int32 DensityGrid = 64;
	const uint32 Count = uint32(PC.Count);
	const bool Reset = !Velocity || !Particles || !Density || RandomSeed != Seed || Grid != C.Grid || Population != Count;
	if (Reset)
	{
		*this = FPigmentState{};
		Seed = RandomSeed;
		Grid = C.Grid;
		Population = Count;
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

	auto* V = Restore(Velocity, Grid, PF_FloatRGBA, TEXT("Pigment.Velocity"));
	auto* P = Restore(Pressure, Grid, PF_R32_FLOAT, TEXT("Pigment.Pressure"));
	auto* Dens = Restore(Density, DensityGrid, PF_FloatRGBA, TEXT("Pigment.VoxelGI"));
	FRDGBufferRef ParticleBuf = Particles
		? Graph.RegisterExternalBuffer(Particles)
		: Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), Count * 2), TEXT("Pigment.Particles"));
	if (!Particles)
	{
		Particles = Graph.ConvertToExternalBuffer(ParticleBuf);
	}

	Remainder += Delta * 30.0;
	const int32 Steps = FMath::Min(3, int32(Remainder));
	Remainder = FMath::Min(1.0, Remainder - Steps);
	bool Initial = Reset;
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	auto* LinearClamp = TStaticSamplerState<SF_Trilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	const FIntPoint Size = Target->Desc.Extent;
	const FIntPoint BloomExtent(FMath::Max(1, Size.X / 4), FMath::Max(1, Size.Y / 4));

	auto MakeParams = [&]()
	{
		auto* A = Graph.AllocParameters<FPigmentCS::FParameters>();
		A->N = Grid;
		A->D = DensityGrid;
		A->Population = Count;
		A->Initial = Initial ? 1u : 0u;
		A->RandomSeed = Seed;
		A->BiomeMode = PC.Biome;
		A->HDRMode = PC.HDR;
		A->BiomePeriod = PC.BiomePeriod;
		A->Time = float(Clock);
		A->Phase = float(Seed % 65521u) * .137f;
		A->Fraction = float(Remainder);
		A->GrainSize = PC.GrainSize;
		A->Relief = PC.Relief;
		A->DepthOfField = PC.DepthOfField;
		A->Cohesion = PC.Cohesion;
		A->BoxStrength = PC.BoxStrength;
		A->BoxTone = PC.BoxTone;
		A->GlassStrength = PC.Glass;
		A->BloomStrength = PC.Bloom;
		A->HasHistory = 0.f;
		A->BloomSize = BloomExtent;
		A->Dynamics = C.Dynamics;
		A->Medium = M.Medium;
		A->Sun = M.Sun;
		A->Grade = Grade;
		A->Camera = Camera;
		A->LinearSampler = LinearClamp;
		A->Flow = V;
		A->PressureField = P;
		A->DensityIn = Dens;
		return A;
	};

	auto RunStage = [&](EPigmentStage Stage, FPigmentCS::FParameters* A, FIntVector Groups)
	{
		FPigmentCS::FPermutationDomain Perm;
		Perm.Set<FPigmentCS::FStage>(Stage);
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Pigment %d", int32(Stage)),
			TShaderMapRef<FPigmentCS>(Shaders, Perm), A, Groups);
	};

	const FIntVector FlowGroups = FComputeShaderUtils::GetGroupCount(FIntVector(Grid), FIntVector(8, 8, 4));
	const FIntVector ParticleGroups = FComputeShaderUtils::GetGroupCount(int32(Count), 128);
	const FIntVector DensityGroups = FComputeShaderUtils::GetGroupCount(FIntVector(DensityGrid), FIntVector(8, 8, 4));
	const FIntVector ScreenGroups = FComputeShaderUtils::GetGroupCount(Size, FIntPoint(8, 8));
	const FIntVector BloomGroups = FComputeShaderUtils::GetGroupCount(BloomExtent, FIntPoint(8, 8));

	for (int32 Step = 0; Step < Steps || Initial; ++Step)
	{
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentFlow, "Pigment.Flow");
			auto* Move = MakeParams();
			V = Volume(Grid, PF_FloatRGBA, TEXT("Pigment.Advected"));
			Move->Result = Graph.CreateUAV(V);
			RunStage(PTransport, Move, FlowGroups);

			auto* Curl = MakeParams();
			auto* Omega = Volume(Grid, PF_FloatRGBA, TEXT("Pigment.Curl"));
			Curl->Result = Graph.CreateUAV(Omega);
			RunStage(PRotation, Curl, FlowGroups);

			auto* Force = MakeParams();
			Force->SpinField = Omega;
			V = Volume(Grid, PF_FloatRGBA, TEXT("Pigment.Forced"));
			Force->Result = Graph.CreateUAV(V);
			RunStage(PConfine, Force, FlowGroups);
		}
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentPressure, "Pigment.Projection");
			auto* Div = Volume(Grid, PF_R32_FLOAT, TEXT("Pigment.Divergence"));
			auto* Measure = MakeParams();
			Measure->Scalar = Graph.CreateUAV(Div);
			RunStage(PDivergence, Measure, FlowGroups);

			for (int32 Iter = 0; Iter < C.Iterations; ++Iter)
			{
				auto* Solve = MakeParams();
				Solve->DivField = Div;
				P = Volume(Grid, PF_R32_FLOAT, TEXT("Pigment.Pressure"));
				Solve->Scalar = Graph.CreateUAV(P);
				RunStage(PJacobi, Solve, FlowGroups);
			}

			auto* Subtract = MakeParams();
			V = Volume(Grid, PF_FloatRGBA, TEXT("Pigment.Velocity"));
			Subtract->Result = Graph.CreateUAV(V);
			RunStage(PProject, Subtract, FlowGroups);
		}
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentAdvect, "Pigment.Advect");
			auto* Adv = MakeParams();
			Adv->ParticlesUAV = Graph.CreateUAV(ParticleBuf);
			RunStage(PAdvect, Adv, ParticleGroups);
		}
		auto* MassBuf = Graph.CreateBuffer(
			FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32) * 4, DensityGrid * DensityGrid * DensityGrid),
			TEXT("Pigment.VoxelColorMass"));
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentDeposit, "Pigment.Deposit");
			auto* Dep = MakeParams();
			Dep->ParticlesSRV = Graph.CreateSRV(ParticleBuf);
			Dep->MassOut = Graph.CreateUAV(MassBuf);
			AddClearUAVPass(Graph, Dep->MassOut, 0u);
			RunStage(PDeposit, Dep, ParticleGroups);
		}
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentFilter, "Pigment.Filter");
			auto* Fx = MakeParams();
			Fx->MassIn = Graph.CreateSRV(MassBuf);
			Dens = Volume(DensityGrid, PF_FloatRGBA, TEXT("Pigment.VoxelGIX"));
			Fx->Result = Graph.CreateUAV(Dens);
			RunStage(PFilterX, Fx, DensityGroups);

			auto* Fy = MakeParams();
			Fy->DensityIn = Dens;
			Dens = Volume(DensityGrid, PF_FloatRGBA, TEXT("Pigment.VoxelGIY"));
			Fy->Result = Graph.CreateUAV(Dens);
			RunStage(PFilterY, Fy, DensityGroups);

			auto* Fz = MakeParams();
			Fz->DensityIn = Dens;
			Dens = Volume(DensityGrid, PF_FloatRGBA, TEXT("Pigment.VoxelGIZ"));
			Fz->Result = Graph.CreateUAV(Dens);
			RunStage(PFilterZ, Fz, DensityGroups);
		}
		Clock += 1.0 / 30.0;
		Initial = false;
	}

	if (Steps || Reset)
	{
		Graph.QueueTextureExtraction(V, &Velocity);
		Graph.QueueTextureExtraction(P, &Pressure);
		Graph.QueueTextureExtraction(Dens, &Density);
	}

	if (C.SkipImage)
	{
		AddClearUAVPass(Graph, Graph.CreateUAV(Target), 0.f);
		return;
	}

	// Hardware depth-tested micro-grain G-Buffer rasterization (scales cleanly to 4K 3840x2160).
	auto* GBufferA = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
		FClearValueBinding::Transparent, TexCreate_RenderTargetable | TexCreate_ShaderResource), TEXT("Pigment.GBufferA"));
	auto* GBufferB = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
		FClearValueBinding::Transparent, TexCreate_RenderTargetable | TexCreate_ShaderResource), TEXT("Pigment.GBufferB"));
	auto* DepthTex = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_DepthStencil,
		FClearValueBinding::DepthOne, TexCreate_DepthStencilTargetable), TEXT("Pigment.Depth"));

	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentRaster, "Pigment.Raster");
		auto* Draw = Graph.AllocParameters<FPigmentDrawParams>();
		Draw->Vertex.ParticlesSRV = Graph.CreateSRV(ParticleBuf);
		Draw->Vertex.Flow = V;
		Draw->Vertex.LinearSampler = LinearClamp;
		Draw->Vertex.N = Grid;
		Draw->Vertex.BiomeMode = PC.Biome;
		Draw->Vertex.BiomePeriod = PC.BiomePeriod;
		Draw->Vertex.Fraction = float(Remainder);
		Draw->Vertex.FrameDelta = FMath::Clamp(Delta, 0.f, 0.05f);
		Draw->Vertex.GrainSize = PC.GrainSize;
		Draw->Vertex.BoxStrength = PC.BoxStrength;
		Draw->Vertex.Time = float(Clock);
		Draw->Vertex.Phase = float(Seed % 65521u) * .137f;
		Draw->Vertex.Grade = Grade;
		Draw->Vertex.Camera = Camera;
		Draw->RenderTargets[0] = FRenderTargetBinding(GBufferA, ERenderTargetLoadAction::EClear);
		Draw->RenderTargets[1] = FRenderTargetBinding(GBufferB, ERenderTargetLoadAction::EClear);
		Draw->RenderTargets.DepthStencil = FDepthStencilBinding(
			DepthTex, ERenderTargetLoadAction::EClear, ERenderTargetLoadAction::ENoAction, FExclusiveDepthStencil::DepthWrite_StencilNop);

		Graph.AddPass(RDG_EVENT_NAME("Pigment.RasterGrains"), Draw, ERDGPassFlags::Raster,
		[Draw, Size, Shaders, Count](FRHICommandList& RHICmdList)
		{
			TShaderMapRef<FPigmentVS> VS(Shaders);
			TShaderMapRef<FPigmentPS> PS(Shaders);
			FGraphicsPipelineStateInitializer Pipeline;
			RHICmdList.ApplyCachedRenderTargets(Pipeline);
			Pipeline.BlendState = TStaticBlendState<>::GetRHI();
			Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
			Pipeline.DepthStencilState = TStaticDepthStencilState<true, CF_LessEqual>::GetRHI();
			Pipeline.PrimitiveType = PT_TriangleList;
			Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
			Pipeline.BoundShaderState.VertexShaderRHI = VS.GetVertexShader();
			Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
			RHICmdList.SetViewport(0, 0, 0, Size.X, Size.Y, 1);
			SetGraphicsPipelineState(RHICmdList, Pipeline, 0);
			SetShaderParameters(RHICmdList, VS, VS.GetVertexShader(), Draw->Vertex);
			RHICmdList.DrawPrimitive(0, 2, Count);
		});
	}

	// Deferred linear HDR sculptural lighting + recessed 3D architectural gallery box.
	auto* LitTex = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.LitHDR"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentShade, "Pigment.Shade");
		auto* Shade = MakeParams();
		Shade->DensityIn = Dens;
		Shade->GBufferA = GBufferA;
		Shade->GBufferB = GBufferB;
		Shade->OutputImage = Graph.CreateUAV(LitTex);
		RunStage(PShade, Shade, ScreenGroups);
	}

	// Quarter-res pre-tonemap physical HDR bloom.
	auto* BloomA = Graph.CreateTexture(FRDGTextureDesc::Create2D(BloomExtent, PF_FloatRGBA,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.BloomA"));
	auto* BloomB = Graph.CreateTexture(FRDGTextureDesc::Create2D(BloomExtent, PF_FloatRGBA,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.BloomB"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentBloom, "Pigment.Bloom");
		auto* Down = MakeParams();
		Down->CurrentLit = LitTex;
		Down->OutputImage = Graph.CreateUAV(BloomA);
		RunStage(PBloomDown, Down, BloomGroups);

		auto* BlurH = MakeParams();
		BlurH->BloomIn = BloomA;
		BlurH->OutputImage = Graph.CreateUAV(BloomB);
		RunStage(PBloomBlurH, BlurH, BloomGroups);

		auto* BlurV = MakeParams();
		BlurV->BloomIn = BloomB;
		BlurV->OutputImage = Graph.CreateUAV(BloomA);
		RunStage(PBloomBlurV, BlurV, BloomGroups);
	}

	// Macro DoF + temporal stabilization (linear HDR -> History) + Bloom + ACES/HDR10 tonemap -> Target.
	const bool bHasHistory = !Reset && History && History->GetDesc().Extent == Size;
	auto* ResolvedHDR = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.ResolvedHDR"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentResolve, "Pigment.Resolve");
		auto* Res = MakeParams();
		Res->HasHistory = bHasHistory ? 1.f : 0.f;
		Res->GBufferA = GBufferA;
		Res->GBufferB = GBufferB;
		Res->CurrentLit = LitTex;
		Res->PrevLit = bHasHistory ? Graph.RegisterExternalTexture(History) : LitTex;
		Res->BloomIn = BloomA;
		Res->OutputImage = Graph.CreateUAV(ResolvedHDR);
		Res->FinalOutput = Graph.CreateUAV(Target);
		RunStage(PResolve, Res, ScreenGroups);
	}
	Graph.QueueTextureExtraction(ResolvedHDR, &History);
}
