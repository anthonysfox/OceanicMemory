#include "LivingMatter.h"
#include "GlobalShader.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"

namespace
{
TAutoConsoleVariable<int32> ModeVar(TEXT("om.Mode"), 0, TEXT("0 Current, 1 Living Matter, 2 Indigo, 3 Nacre, 4 Liquid Memory, 5 Turbulence, 6 Cinematic, 7 Granular Pigment, 8 Abyssal Monolith and Tidal Relief as grains (v2.1), 9 the same in solid rock (v3)."));
TAutoConsoleVariable<int32> GridVar(TEXT("om.VolumeResolution"), 192, TEXT("Voxels per axis, 64-192."));
TAutoConsoleVariable<int32> SamplesVar(TEXT("om.RaySteps"), 156, TEXT("Samples through the depth of the field, 32-256."));
TAutoConsoleVariable<float> DensityVar(TEXT("om.Density"), 1.f, TEXT("Mass per tracer."));
TAutoConsoleVariable<float> RadiusVar(TEXT("om.SplatRadius"), .78f, TEXT("Gaussian standard deviation in cells."));
TAutoConsoleVariable<float> SmoothVar(TEXT("om.Smoothing"), .35f, TEXT("Mix in a second soft density filter, 0-1."));
TAutoConsoleVariable<float> AbsorbVar(TEXT("om.Absorption"), 1.f, TEXT("Absorption multiplier."));
TAutoConsoleVariable<float> ScatterVar(TEXT("om.Scattering"), 1.f, TEXT("Scattering multiplier."));
TAutoConsoleVariable<float> LightX(TEXT("om.LightX"), -.55f, TEXT("Light direction, right."));
TAutoConsoleVariable<float> LightY(TEXT("om.LightY"), .8f, TEXT("Light direction, up."));
TAutoConsoleVariable<float> LightZ(TEXT("om.LightZ"), -.24f, TEXT("Light direction, away from viewer."));
TAutoConsoleVariable<float> ShadowVar(TEXT("om.Shadow"), 1.f, TEXT("Shadow optical depth multiplier."));
TAutoConsoleVariable<float> PigmentVar(TEXT("om.Pigment"), 1.f, TEXT("Concentration of dye."));
TAutoConsoleVariable<float> FilamentVar(TEXT("om.Filaments"), 1.f, TEXT("Filament contrast."));
TAutoConsoleVariable<float> BioVar(TEXT("om.Bioluminescence"), 1.f, TEXT("Local emission multiplier."));

DECLARE_GPU_STAT(OMDeposit);
DECLARE_GPU_STAT(OMFilter);
DECLARE_GPU_STAT(OMShade);
DECLARE_GPU_STAT(OMMarch);

class FDepositCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FDepositCS);
	SHADER_USE_PARAMETER_STRUCT(FDepositCS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Tracers)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint2>, Deposits)
		SHADER_PARAMETER(uint32, Population)
		SHADER_PARAMETER(int32, Grid)
		SHADER_PARAMETER(float, OffsetTime)
	END_SHADER_PARAMETER_STRUCT()
};

class FFilterMatterCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FFilterMatterCS);
	SHADER_USE_PARAMETER_STRUCT(FFilterMatterCS, FGlobalShader);
	class FAxis : SHADER_PERMUTATION_INT("AXIS", 3);
	using FPermutationDomain = TShaderPermutationDomain<FAxis>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint2>, Mass)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Field)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float2>, Filtered)
		SHADER_PARAMETER(FVector3f, Kernel)
		SHADER_PARAMETER(int32, Grid)
	END_SHADER_PARAMETER_STRUCT()
};

class FShadeMatterCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FShadeMatterCS);
	SHADER_USE_PARAMETER_STRUCT(FShadeMatterCS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Field)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, Lit)
		SHADER_PARAMETER(int32, Grid)
		SHADER_PARAMETER(float, Smoothing)
		SHADER_PARAMETER(FVector4f, Medium)
		SHADER_PARAMETER(FVector4f, Sun)
		SHADER_PARAMETER(FVector2f, Detail)
	END_SHADER_PARAMETER_STRUCT()
};

class FMarchMatterCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FMarchMatterCS);
	SHADER_USE_PARAMETER_STRUCT(FMarchMatterCS, FGlobalShader);
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Volume)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Film)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputImage)
		SHADER_PARAMETER(FVector3f, Camera)
		SHADER_PARAMETER(FVector4f, Grade)
		SHADER_PARAMETER(FVector4f, Sun)
		SHADER_PARAMETER(FVector2f, Detail)
		SHADER_PARAMETER(int32, RaySteps)
	END_SHADER_PARAMETER_STRUCT()
};

IMPLEMENT_GLOBAL_SHADER(FDepositCS, "/Project/LivingMatter.usf", "Deposit", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FFilterMatterCS, "/Project/LivingMatter.usf", "FilterMatter", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FShadeMatterCS, "/Project/LivingMatter.usf", "ShadeMatter", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FMarchMatterCS, "/Project/LivingMatter.usf", "MarchMatter", SF_Compute);
}

FLivingMatter FLivingMatter::ReadControls()
{
	FLivingMatter M;
	M.Mode = FMath::Clamp(ModeVar.GetValueOnGameThread(), 0, 9);
	M.Resolution = FMath::Clamp(GridVar.GetValueOnGameThread(), 64, 192);
	M.Samples = FMath::Clamp(SamplesVar.GetValueOnGameThread(), 32, 256);
	M.Radius = FMath::Clamp(RadiusVar.GetValueOnGameThread(), .25f, 1.6f);
	M.Smoothing = FMath::Clamp(SmoothVar.GetValueOnGameThread(), 0.f, 1.f);
	auto Gain = [](const TAutoConsoleVariable<float>& Var) { return FMath::Clamp(Var.GetValueOnGameThread(), 0.f, 8.f); };
	M.Medium = FVector4f(Gain(DensityVar), Gain(AbsorbVar), Gain(ScatterVar), Gain(PigmentVar));
	M.Detail = FVector2f(Gain(FilamentVar), Gain(BioVar));
	const FVector3f Dir(LightX.GetValueOnGameThread(), LightY.GetValueOnGameThread(), LightZ.GetValueOnGameThread());
	M.Sun = FVector4f(Dir.GetSafeNormal(UE_SMALL_NUMBER, FVector3f::YAxisVector), Gain(ShadowVar));
	if (M.Mode == 2)
	{
		M.Medium *= FVector4f(1.45f, 1.4f, .9f, 1.5f);
		M.Detail *= FVector2f(.45f, .2f);
	}
	else if (M.Mode == 3)
	{
		M.Medium *= FVector4f(.63f, .5f, 1.25f, .58f);
		M.Detail *= FVector2f(1.45f, 1.8f);
	}
	return M;
}

void FLivingMatter::Render(FRDGBuilder& Graph, FRDGBufferRef Data, uint32 Count, FRDGTextureRef Film,
	FRDGTextureRef Target, FVector3f Camera, FVector4f Grade) const
{
	const auto* Shaders = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	const FIntVector Size(Resolution, Resolution, Resolution);
	const FIntVector Groups = FComputeShaderUtils::GetGroupCount(Size, FIntVector(8, 8, 4));
	auto* Linear = TStaticSamplerState<SF_Trilinear, AM_Border, AM_Border, AM_Border>::GetRHI();
	auto* Mass = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(8, Resolution*Resolution*Resolution), TEXT("Matter.Mass"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMDeposit, "Matter.Deposit");
		auto* P = Graph.AllocParameters<FDepositCS::FParameters>();
		P->Tracers = Graph.CreateSRV(Data);
		P->Deposits = Graph.CreateUAV(Mass);
		AddClearUAVPass(Graph, P->Deposits, 0u);
		P->Population = Count;
		P->Grid = Resolution;
		P->OffsetTime = Camera.Z;
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Splat"), TShaderMapRef<FDepositCS>(Shaders), P,
			FComputeShaderUtils::GetGroupCount(int32(Count), 128));
	}
	const auto Flags = TexCreate_ShaderResource | TexCreate_UAV;
	FRDGTextureRef Field = nullptr;
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMFilter, "Matter.Filter");
		const float W = FMath::Exp(-.5f / (Radius * Radius));
		const float W2 = W*W*W*W;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			auto* P = Graph.AllocParameters<FFilterMatterCS::FParameters>();
			P->Mass = Axis == 0 ? Graph.CreateSRV(Mass) : nullptr;
			P->Field = Field;
			P->Grid = Resolution;
			P->Kernel = FVector3f(1, W, W2) / (1 + 2*W + 2*W2);
			Field = Graph.CreateTexture(FRDGTextureDesc::Create3D(Size, PF_G16R16F, FClearValueBinding::None, Flags), TEXT("Matter.Field"));
			P->Filtered = Graph.CreateUAV(Field);
			FFilterMatterCS::FPermutationDomain Permutation;
			Permutation.Set<FFilterMatterCS::FAxis>(Axis);
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Filter %d", Axis),
				TShaderMapRef<FFilterMatterCS>(Shaders, Permutation), P, Groups);
		}
	}
	auto* Lit = Graph.CreateTexture(FRDGTextureDesc::Create3D(Size, PF_FloatRGBA, FClearValueBinding::None, Flags), TEXT("Matter.Lit"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMShade, "Matter.Shade");
		auto* P = Graph.AllocParameters<FShadeMatterCS::FParameters>();
		P->Field = Field;
		P->LinearSampler = Linear;
		P->Lit = Graph.CreateUAV(Lit);
		P->Grid = Resolution;
		P->Smoothing = Smoothing;
		P->Medium = Medium;
		P->Sun = Sun;
		P->Detail = Detail;
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Illuminate"), TShaderMapRef<FShadeMatterCS>(Shaders), P, Groups);
	}
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMMarch, "Matter.March");
		auto* P = Graph.AllocParameters<FMarchMatterCS::FParameters>();
		P->Volume = Lit;
		P->Film = Film;
		P->LinearSampler = Linear;
		P->OutputImage = Graph.CreateUAV(Target);
		P->Camera = Camera;
		P->Grade = Grade;
		P->Sun = Sun;
		P->Detail = Detail;
		P->RaySteps = Samples;
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Integrate"), TShaderMapRef<FMarchMatterCS>(Shaders), P,
			FComputeShaderUtils::GetGroupCount(Target->Desc.Extent, FIntPoint(8, 8)));
	}
}
