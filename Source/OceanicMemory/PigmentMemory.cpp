#include "PigmentMemory.h"
#include "LiquidMemory.h"
#include "LivingMatter.h"
#include "Remembrance.h"
#include "CommonRenderResources.h"
#include "GlobalShader.h"
#include "PipelineStateCache.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "RHIGPUReadback.h"
#include "ShaderParameterStruct.h"

namespace
{
TAutoConsoleVariable<int32> FocusVar(TEXT("om.Focus"), 0, TEXT("0 off, 1 verify pixels (006A), 2 fine detail (006B), 3 stability (006C), 4 focal ridge (006D), 5 velvet (007), 6 trace (008), 7 recollection (009), 8 rest (010), 9 surge (011), 10 contours (012), 11 apparitions (013), 12 metamorphosis (014), 13 premonition (015), 14 the hour (016), 15 many and one (017), 16 the water's own memory (018), 17 with sound (019), 18 with music that settles and is answered (020), 19 with one theme and a flowing left hand (021), 20 with few notes and instruments that take turns (022), 21 with one piano (023), 22 with longer, fuller piano music (024), 23 one body of water that lives and is remembered (025)."));
TAutoConsoleVariable<float> StainVar(TEXT("om.Stain"), 1.f, TEXT("008 how strongly old pigment tints new currents (0-2). Zero is the memory-off comparison."));
TAutoConsoleVariable<float> RecallVar(TEXT("om.Recall"), 1.f, TEXT("009 how closely an earlier silhouette re-forms (0-2)."));
TAutoConsoleVariable<float> RecallPeriodVar(TEXT("om.RecallPeriod"), 240.f, TEXT("009 simulated seconds between recollections (40-2000)."));
TAutoConsoleVariable<int32> ActVar(TEXT("om.Act"), -1, TEXT("-1 seeded order, 0 none, 1 surge, 2 contours, 3 shell, 4 medusa, 5 bloom, 6 ray, 7 ribs, 8 shoal, 9 branches (8 and 9 need 017). A chosen act repeats every slot. In 018 to 024: 1 surge, 2 contours, 3 whirlpool, 4 parting."));
TAutoConsoleVariable<float> ActPeriodVar(TEXT("om.ActPeriod"), 42.f, TEXT("Simulated seconds between acts (32-400)."));
TAutoConsoleVariable<float> ReturnPeriodVar(TEXT("om.ReturnPeriod"), 66.f, TEXT("018 simulated seconds between returning shapes (62-600). Multiply by 2.9 for real seconds. 024 adds a third."));
TAutoConsoleVariable<int32> LifeVar(TEXT("om.Life"), 0, TEXT("025 palette: 0 seeded order, 1 tide, 2 ember, 3 fern, 4 dusk, 5 mineral, 6 orchid."));
TAutoConsoleVariable<float> HourVar(TEXT("om.Hour"), -1.f, TEXT("016 hour of the day, 0-24. -1 follows this computer's clock."));
TAutoConsoleVariable<float> RestVar(TEXT("om.Rest"), 1.f, TEXT("010 depth of the quiet before a recollection (0-1)."));
TAutoConsoleVariable<float> FocusResolveVar(TEXT("om.FocusResolve"), 0.15f, TEXT("006 spatial resolve smoothing blend (0-1)."));
TAutoConsoleVariable<float> FocusFilmVar(TEXT("om.FocusFilm"), 0.55f, TEXT("006 surface film reconstruction strength (0-1)."));
TAutoConsoleVariable<float> FocusStretchVar(TEXT("om.FocusStretch"), 1.0f, TEXT("006 resolution-proportional velocity stretch multiplier (0-2)."));
TAutoConsoleVariable<float> FocusDustSizeVar(TEXT("om.FocusDustSize"), 0.28f, TEXT("006 dust grain radius scale relative to primary (0.1-1.5)."));
TAutoConsoleVariable<float> FocusHistoryVar(TEXT("om.FocusHistory"), 1.0f, TEXT("006 temporal history weight scale (0 off, 1 default)."));
TAutoConsoleVariable<int32> GeologyVar(TEXT("om.Geology"), 0, TEXT("0 off, 1 material, 2 light, 3 choreography, 4 evolving landscapes."));
TAutoConsoleVariable<int32> EarthVar(TEXT("om.Earth"), 0, TEXT("0 original, 1 cohesion, 2 breathing landscapes, 3 memory and events."));
TAutoConsoleVariable<int32> PigmentCountVar(TEXT("om.PigmentCount"), 1400000, TEXT("Granular particle count for mode 7, 100000-2500000."));
TAutoConsoleVariable<int32> BiomeVar(TEXT("om.Biome"), -1, TEXT("-1 auto metamorphosis cycle, 0 Ocean, 1 Icelandic, 2 Desert, 3 Volcanic, 4 Woodlands, 5 Aurora."));
TAutoConsoleVariable<float> BiomePeriodVar(TEXT("om.BiomePeriod"), 45.f, TEXT("Simulated seconds per landscape in auto cycle, 10-600."));
TAutoConsoleVariable<float> GrainSizeVar(TEXT("om.GrainSize"), 1.f, TEXT("Micro-grain radius multiplier, 0.4-2.5."));
TAutoConsoleVariable<float> ReliefVar(TEXT("om.Relief"), 1.f, TEXT("Relief depth and shadow contrast multiplier, 0.2-2.5."));
TAutoConsoleVariable<float> DoFVar(TEXT("om.DoF"), 1.f, TEXT("Macro depth-of-field strength, 0-2."));

DECLARE_GPU_STAT(OMPigmentFlow);
DECLARE_GPU_STAT(OMPigmentPressure);
DECLARE_GPU_STAT(OMPigmentAdvect);
DECLARE_GPU_STAT(OMPigmentDeposit);
DECLARE_GPU_STAT(OMPigmentFilter);
DECLARE_GPU_STAT(OMPigmentTrace);
DECLARE_GPU_STAT(OMPigmentRaster);
DECLARE_GPU_STAT(OMPigmentShade);
DECLARE_GPU_STAT(OMPigmentResolve);

enum EPigmentStage
{
	PTransport, PRotation, PConfine, PDivergence, PJacobi, PProject,
	PAdvect, PDeposit, PFilterX, PFilterY, PFilterZ, PShade, PResolve,
	PStageCount,
	PTraceDeposit = PStageCount, PTraceBlend,
	PSurvey, PTallyIn, PTallyUp, PTallyAcross, PLay, PGrains,
	PDeepStageCount
};

// Compile the original arithmetic separately to avoid numerical drift in long seeded comparisons.
class FEarthEnabled : SHADER_PERMUTATION_INT("EARTH_ENABLED", 4);

class FPigmentCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FPigmentCS);
	SHADER_USE_PARAMETER_STRUCT(FPigmentCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("PIGMENT_STAGE", PStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage, FEarthEnabled>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER(int32, N)
		SHADER_PARAMETER(int32, D)
		SHADER_PARAMETER(uint32, Population)
		SHADER_PARAMETER(uint32, Initial)
		SHADER_PARAMETER(uint32, RandomSeed)
		SHADER_PARAMETER(int32, BiomeMode)
		SHADER_PARAMETER(float, BiomePeriod)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(float, Phase)
		SHADER_PARAMETER(float, Fraction)
		SHADER_PARAMETER(float, GrainSize)
		SHADER_PARAMETER(float, Relief)
		SHADER_PARAMETER(float, DepthOfField)
		SHADER_PARAMETER(float, HasHistory)
		SHADER_PARAMETER(FVector4f, Dynamics)
		SHADER_PARAMETER(FVector4f, Medium)
		SHADER_PARAMETER(FVector4f, Sun)
		SHADER_PARAMETER(FVector4f, Grade)
		SHADER_PARAMETER(FVector3f, Camera)
		SHADER_PARAMETER(int32, EarthPass)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Flow)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, SpinField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, PressureField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, DivField)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, DensityIn)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, MassIn)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, MassOut)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, ParticlesUAV)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, ParticlesSRV)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, Result)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float>, Scalar)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferA)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferB)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, CurrentLit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PrevLit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, PrevDepthTex)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutputImage)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>, DepthOut)
		SHADER_PARAMETER(FVector4f, Motion)
		SHADER_PARAMETER(FVector4f, Variation)
		SHADER_PARAMETER(FVector4f, Season)
		SHADER_PARAMETER(FVector4f, FocusParams)
		SHADER_PARAMETER(FVector4f, Memory)
		SHADER_PARAMETER(FVector4f, Past)
		SHADER_PARAMETER(FVector4f, Act)
		SHADER_PARAMETER(FVector4f, Stage)
		SHADER_PARAMETER(FVector4f, Turn)
		SHADER_PARAMETER(FVector4f, Omen)
		SHADER_PARAMETER(FVector4f, Daylight)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, TraceIn)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, KeepsakeIn)
		SHADER_PARAMETER(FVector4f, Recall)
		SHADER_PARAMETER(FVector4f, Water)
		SHADER_PARAMETER(FVector4f, Frame)
		SHADER_PARAMETER(FVector4f, Life)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint2>, Kept)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint2>, KeptOut)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, Tally)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, TallyOut)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, MaskIn)
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, Grains)
	END_SHADER_PARAMETER_STRUCT()
};

class FPigmentVS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FPigmentVS);
	SHADER_USE_PARAMETER_STRUCT(FPigmentVS, FGlobalShader);
	using FPermutationDomain = TShaderPermutationDomain<FEarthEnabled>;
	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, ParticlesSRV)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Flow)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, DensityIn)
		SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
		SHADER_PARAMETER(int32, N)
		SHADER_PARAMETER(int32, BiomeMode)
		SHADER_PARAMETER(float, BiomePeriod)
		SHADER_PARAMETER(float, Fraction)
		SHADER_PARAMETER(float, GrainSize)
		SHADER_PARAMETER(float, Time)
		SHADER_PARAMETER(FVector4f, Grade)
		SHADER_PARAMETER(FVector3f, Camera)
		SHADER_PARAMETER(int32, EarthPass)
		SHADER_PARAMETER(uint32, PrimaryCount)
		SHADER_PARAMETER(FVector4f, FocusVertex)
		SHADER_PARAMETER(FVector4f, Turn)
		SHADER_PARAMETER(FVector4f, Act)
		SHADER_PARAMETER(FVector4f, Stage)
		SHADER_PARAMETER(FVector4f, Life)
	END_SHADER_PARAMETER_STRUCT()
};

// 007 onward compiles from its own file. Adding branches to the 006 source shifts its long seeded runs.
// 018 is a separate permutation for the same reason.
// 1 is 018 to 024, and 2 is 025.
class FWaterMemory : SHADER_PERMUTATION_INT("WATER_MEMORY", 3);

class FDeepCS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FDeepCS);
	using FParameters = FPigmentCS::FParameters;
	SHADER_USE_PARAMETER_STRUCT(FDeepCS, FGlobalShader);
	class FStage : SHADER_PERMUTATION_INT("PIGMENT_STAGE", PDeepStageCount);
	using FPermutationDomain = TShaderPermutationDomain<FStage, FWaterMemory>;
	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
	{
		const FPermutationDomain Domain(P.PermutationId);
		return Domain.Get<FStage>() < PSurvey || Domain.Get<FWaterMemory>() > 0;
	}
	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& P, FShaderCompilerEnvironment& Env)
	{
		FGlobalShader::ModifyCompilationEnvironment(P, Env);
		Env.SetDefine(TEXT("EARTH_ENABLED"), 3);
	}
};

class FDeepVS : public FGlobalShader
{
	DECLARE_GLOBAL_SHADER(FDeepVS);
	using FParameters = FPigmentVS::FParameters;
	SHADER_USE_PARAMETER_STRUCT(FDeepVS, FGlobalShader);
	using FPermutationDomain = TShaderPermutationDomain<FWaterMemory>;
	static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& P, FShaderCompilerEnvironment& Env)
	{
		FGlobalShader::ModifyCompilationEnvironment(P, Env);
		Env.SetDefine(TEXT("EARTH_ENABLED"), 3);
	}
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
IMPLEMENT_GLOBAL_SHADER(FDeepCS, "/Project/DeepMemory.usf", "PigmentMain", SF_Compute);
IMPLEMENT_GLOBAL_SHADER(FDeepVS, "/Project/DeepMemory.usf", "PigmentVS", SF_Vertex);
IMPLEMENT_GLOBAL_SHADER(FPigmentPS, "/Project/PigmentMemory.usf", "PigmentPS", SF_Pixel);
}

// A seeded, stateless score. Rest, bloom, convergence and release fade through drift.
static void GeologyScore(FPigmentCS::FParameters& A)
{
	const float T = A.Time;
	// Adjacent seeds have correlated first draws in FRandomStream.
	auto StreamFor = [&](uint32 Key)
	{
		uint32 X = A.RandomSeed + Key;
		X = (X ^ (X >> 16)) * 0x7feb352du;
		X = (X ^ (X >> 15)) * 0x846ca68bu;
		return FRandomStream(int32(X ^ (X >> 16)));
	};
	auto Pose = [&](int32 Index)
	{
		auto Stream = StreamFor(15838u * (2u + uint32(Index)));
		const float R = Stream.FRand();
		return FVector4f(R < .25f, R >= .65f && R < .8f, R >= .8f && R < .9f, R >= .9f);
	};
	const float Beat = T / 33.f + .18f * FMath::Sin(T * .042f);
	const int32 I = FMath::FloorToInt(Beat);
	const float Fade = FMath::SmoothStep(.23f, .94f, Beat - I);
	A.Motion = Pose(I) * (1.f - Fade) + Pose(I + 1) * Fade;
	if (A.EarthPass < 7) return;

	// Warp time monotonically. Visit all six in the first cycle, then choose a
	// seeded starting point and direction each cycle without repeating a boundary.
	const float U = T / A.BiomePeriod;
	const float P = A.Phase;
	const float Score = U + .12f*(FMath::Sin(1.43f*U+P)-FMath::Sin(P)) + .07f*FMath::Sin(2.79f*U);
	const int32 K = FMath::FloorToInt(Score);
	auto Landscape = [&](int32 Step)
	{
		const int32 Cycle = Step / 6;
		if (!Cycle) return Step % 6;
		auto Stream = StreamFor(104729u * uint32(Cycle));
		// Alternate even starts and odd endings. A cycle always visits six distinct biomes.
		const int32 Start = 2 * Stream.RandRange(0, 2);
		const int32 Stride = Stream.FRand() < .5f ? 1 : 5;
		return (Start + Stride * (Step % 6)) % 6;
	};
	if (A.EarthPass >= 30)
	{
		// 025: six chapters in order make a life. The next life takes the next palette.
		const int32 C = FMath::FloorToInt(U);
		const int32 Pinned = LifeVar.GetValueOnAnyThread();
		auto Palette = [&](int32 Life)
		{
			if (Pinned > 0) return float((Pinned - 1) % 6);
			// Every palette once before any repeats, and never the same one twice running.
			auto Deal = [&](int32 Round, int32* Bag)
			{
				auto Stream = StreamFor(7349u * uint32(Round + 1));
				for (int32 J = 0; J < 6; ++J) Bag[J] = J;
				for (int32 J = 5; J > 0; --J) Swap(Bag[J], Bag[Stream.RandRange(0, J)]);
			};
			int32 Bag[6], Last[6];
			Life = FMath::Max(0, Life);
			Deal(Life / 6, Bag);
			if (Life >= 6) { Deal(Life / 6 - 1, Last); if (Last[5] == Bag[0]) Swap(Bag[0], Bag[1]); }
			return float(Bag[Life % 6]);
		};
		A.Season = FVector4f(float(C % 6), float((C + 1) % 6), FMath::SmoothStep(.56f, 1.f, U - C), 0);
		A.Life = FVector4f(Palette(C / 6), Palette(C / 6 - 1), float(C % 6), Palette(C / 6 + 1));
		const float Turned = FMath::SmoothStep(.12f, .98f, U - C);
		auto Drift = [&](int32 Index) { auto S = StreamFor(65537u * uint32(Index)); FVector4f V; for (int32 J = 0; J < 4; ++J) V[J] = 2.f * S.FRand() - 1.f; V.Z *= .2f; return V; };
		A.Variation = Drift(C) * (1.f - Turned) + Drift(C + 1) * Turned;
		return;
	}
	A.Season = FVector4f(float(Landscape(K)), float(Landscape(K+1)), FMath::SmoothStep(.56f, 1.f, Score-K), 0);
	auto Palette = [&](int32 Index)
	{
		auto S = StreamFor(65537u * uint32(Index));
		FVector4f V;
		for (int32 J = 0; J < 4; ++J) V[J] = 2.f*S.FRand()-1.f;
		return V;
	};
	const float Blend = FMath::SmoothStep(.12f, .98f, Score-K);
	A.Variation = Palette(K)*(1.f-Blend) + Palette(K+1)*Blend;
}

void FPigmentControls::Mood(double Time, uint32 Seed, int32& Landscape, FVector4f& Motion, FVector4f& Variation) const
{
	FPigmentCS::FParameters A;
	A.Time = float(Time);
	A.EarthPass = Pass;
	A.RandomSeed = Seed;
	A.BiomePeriod = BiomePeriod;
	A.Phase = float(Seed % 65521u) * .137f;
	GeologyScore(A);
	Landscape = Biome >= 0 ? Biome : int32(A.Season.Z < .5f ? A.Season.X : A.Season.Y);
	Motion = A.Motion;
	Variation = A.Variation;
}

// Rise, hold and fall around a centre, with no corners at either end.
static float Swell(double T, double Centre, double Rise, double Hold, double Fall)
{
	const double X = T - Centre;
	return FMath::SmoothStep(0.f, 1.f, float((X + Rise + .5*Hold) / Rise)) * FMath::SmoothStep(0.f, 1.f, float((Fall + .5*Hold - X) / Fall));
}

// Each period keeps one silhouette and returns to it later, after a quiet.
struct FRecollection
{
	double Centre, Kept;
	FRecollection(int32 K, double Period, uint32 Seed)
	{
		FRandomStream Stream(int32((Seed + uint32(K + 1) * 7919u) * 0x9E3779B1u));
		Centre = Period * (K + .75 + .10 * (Stream.FRand() - .5));
		Kept = Centre - Period * (.50 + .12 * Stream.FRand());
	}
};

// One act per slot. Every act is seen before any repeats, and none follows itself.
struct FAct
{
	int32 Kind = 0;
	float Surge = 0, Contour = 0, Figure = 0;
	FVector4f Stage = FVector4f(0, 0, 1, 0);
	FVector4f Turn = FVector4f(0, 0, 0, 0);
	// Deal every card once before reshuffling, and never the same one twice running.
	static int32 Draw(int32 Turn, int32 Count, uint32 Key)
	{
		auto Deal = [&](int32 Round, int32* Bag)
		{
			FRandomStream Stream(int32((Key + uint32(Round + 1) * 6151u) * 0x9E3779B1u));
			for (int32 I = 0; I < Count; ++I) Bag[I] = I;
			for (int32 I = Count - 1; I > 0; --I) Swap(Bag[I], Bag[Stream.RandRange(0, I)]);
		};
		int32 Bag[8], Last[8];
		Deal(Turn / Count, Bag);
		if (Count > 2 && Turn >= Count)
		{
			// Deal the previous round the same way to learn how it really ended.
			Deal(Turn / Count - 1, Last);
			if (Bag[0] == Last[Count - 1]) Swap(Bag[0], Bag[1]);
		}
		return Bag[Turn % Count];
	}
	static int32 Choose(int32 Slot, int32 Pass, uint32 Seed)
	{
		if (Pass < 17) return 1;
		if (Pass < 18) return 1 + Slot % 2;
		// Forms alternate with water, so each arrival has something to emerge from.
		if (Slot % 2 == 0) return 3 + Draw(Slot / 2, Pass >= 22 ? 7 : 5, Seed);
		return (1 + Draw(Slot / 2, 3, Seed + 977u)) % 3;
	}
	FAct(double T, const FPigmentControls& PC, uint32 Seed)
	{
		if (PC.Pass < 16 || PC.Pass >= 23 || PC.Act == 0) return;
		const int32 Slot = FMath::Max(0, FMath::FloorToInt(T / PC.ActPeriod));
		Kind = PC.Act > 0 ? PC.Act : Choose(Slot, PC.Pass, Seed);
		FRandomStream Stream(int32((Seed + uint32(Slot + 1) * 3571u) * 0x9E3779B1u));
		const bool bFull = PC.Pass >= 19;
		const double Centre = PC.ActPeriod * (Slot + (bFull ? .52 : .56));
		const float Rise = 8.f + 3.f * Stream.FRand();
		const float Env = Swell(T, Centre, Rise, bFull && Kind >= 3 ? 15 : 8, 10);
		if (Kind) (Kind == 1 ? Surge : Kind == 2 ? Contour : Figure) = Env;
		Stage = FVector4f(1.1f * (Stream.FRand() - .5f), .55f * (Stream.FRand() - .5f), .86f + .3f * Stream.FRand(), 100.f * Stream.FRand());
		if (bFull && Kind >= 3)
		{
			// Partway through, one form becomes another. The change itself rises toward the viewer.
			Turn.X = PC.Pass >= 22 ? float((Kind - 3 + Stream.RandRange(1, 6)) % 7) : float((Kind - 3 + Stream.RandRange(1, 4)) % 5);
			Turn.Y = FMath::SmoothStep(0.f, 1.f, float((T - Centre + 5.0) / 12.0));
			Surge = .42f * Swell(T, Centre + 1.0, 7, 3, 8) * Env;
			// It leaves along drawn lines instead of simply coming apart.
			Contour = .55f * Swell(T, Centre + 14.5, 5, 1, 7);
		}
	}
};

FPigmentControls FPigmentControls::Read()
{
	const int32 Focus = FMath::Clamp(FocusVar.GetValueOnGameThread(), 0, 23);
	const int32 Geology = FMath::Clamp(GeologyVar.GetValueOnGameThread(), 0, 4);
	return {
		Focus ? 7 + Focus : (Geology ? 3 + Geology : FMath::Clamp(EarthVar.GetValueOnGameThread(), 0, 3)),
		FMath::Clamp(PigmentCountVar.GetValueOnGameThread(), 100000, 2500000),
		FMath::Clamp(BiomeVar.GetValueOnGameThread(), -1, 5),
		// 025: a life is six chapters of 52.5 simulated seconds, about 15 real minutes.
		FMath::Clamp(BiomePeriodVar.GetValueOnGameThread() * (Focus >= 23 ? 52.5f / 90.f : 1.f), 10.f, 600.f),
		FMath::Clamp(GrainSizeVar.GetValueOnGameThread(), .4f, 2.5f),
		FMath::Clamp(ReliefVar.GetValueOnGameThread(), .2f, 2.5f),
		FMath::Clamp(DoFVar.GetValueOnGameThread(), 0.f, 2.f),
		FMath::Clamp(FocusResolveVar.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Clamp(FocusFilmVar.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Clamp(FocusStretchVar.GetValueOnGameThread(), 0.f, 2.f),
		FMath::Clamp(FocusDustSizeVar.GetValueOnGameThread(), .1f, 1.5f),
		FMath::Clamp(FocusHistoryVar.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Clamp(StainVar.GetValueOnGameThread(), 0.f, 2.f),
		FMath::Clamp(RecallVar.GetValueOnGameThread(), 0.f, 2.f),
		FMath::Clamp(RecallPeriodVar.GetValueOnGameThread(), 40.f, 2000.f),
		FMath::Clamp(RestVar.GetValueOnGameThread(), 0.f, 1.f),
		FMath::Clamp(ActVar.GetValueOnGameThread(), -1, Focus >= 16 ? 4 : Focus == 15 ? 9 : 7),
		FMath::Clamp(ActPeriodVar.GetValueOnGameThread(), 32.f, 400.f),
		// 024 leaves a third more time between returns, so the music between them can be longer.
		FMath::Clamp(ReturnPeriodVar.GetValueOnGameThread() * (Focus >= 22 ? 4.f / 3.f : 1.f), 62.f, 600.f),
		HourVar.GetValueOnGameThread() >= 0 ? FMath::Fmod(HourVar.GetValueOnGameThread(), 24.f) : float(FDateTime::Now().GetTimeOfDay().GetTotalHours())
	};
}

void FPigmentState::Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FLiquidControls& C,
	const FLivingMatter& M, const FPigmentControls& PC, uint32 RandomSeed, float Delta, FVector3f Camera, FVector4f Grade)
{
	constexpr int32 DensityGrid = 128;
	const uint32 Count = uint32(PC.Count) + (PC.Pass >= 4 ? uint32(PC.Count / 8) : 0u);
	const bool Reset = PC.Pass != Pass || !Velocity || !Particles || RandomSeed != Seed || Grid != C.Grid || Population != Count;
	if (Reset)
	{
		*this = FPigmentState{};
		Pass = PC.Pass;
		Seed = RandomSeed;
		Grid = C.Grid;
		Population = Count;
		LastBiome = PC.Biome;
	}
	else
	{
		LastBiome = PC.Biome;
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

	// Older passes bind an empty volume here.
	FRDGTextureRef Empty = nullptr;
	if (Pass >= 9)
	{
		Empty = Graph.CreateTexture(FRDGTextureDesc::Create3D(FIntVector(1), PF_FloatRGBA, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), TEXT("Pigment.Empty"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Empty), 0.f);
	}
	FRDGTextureRef TraceTex = Trace ? Graph.RegisterExternalTexture(Trace) : Empty;
	FRDGTextureRef KeepTex = Keepsake ? Graph.RegisterExternalTexture(Keepsake) : Empty;

	// 018: where every grain belongs in each kept shape.
	const bool bWater = Pass >= 23;
	const int32 Water = Pass >= 30 ? 2 : int32(bWater);
	FRDGBufferRef KeptBuf = nullptr;
	if (bWater && Kept) KeptBuf = Graph.RegisterExternalBuffer(Kept);
	else if (bWater)
	{
		KeptBuf = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FUintVector2), FRemembrance::Slots * PC.Count), TEXT("Pigment.Kept"));
		AddClearUAVPass(Graph, Graph.CreateUAV(KeptBuf), 0x7fff7fffu);
		Kept = Graph.ConvertToExternalBuffer(KeptBuf);
	}
	auto SetMemory = [&](FPigmentCS::FParameters& A)
	{
		const FRecollection R(FMath::FloorToInt(A.Time / PC.RecallPeriod), PC.RecallPeriod, Seed);
		A.Recall = A.Water = A.Frame = FVector4f(0, 0, 0, 0);
		const float Recall = Pass >= 14 && Keepsake ? Swell(A.Time, R.Centre, 13, 9, 15) : 0.f;
		const float Rest = Pass >= 15 ? Swell(A.Time, R.Centre - 27, 11, 8, 13) : 0.f;
		A.Memory = FVector4f(Pass >= 13 ? PC.Stain : 0.f, Pass >= 13 ? 1.f : 0.f, Recall * PC.Recall, Rest * PC.Rest);
		// Acts give way to the quiet and to a returning shape.
		const FAct Now(A.Time, PC, Seed);
		const float Room = (1.f - FMath::Clamp(Rest, 0.f, 1.f)) * (1.f - FMath::Clamp(Recall, 0.f, 1.f));
		A.Act = FVector4f(Now.Surge * Room, Now.Contour * Room, Now.Figure * Room, float(Now.Kind - 3));
		A.Stage = Now.Stage;
		A.Turn = Now.Turn;
		A.Omen = Now.Stage;
		A.Daylight = FVector4f(0, 0, 0, 0);
		if (Pass >= 21)
		{
			const float Angle = (PC.Hour - 6.f) / 24.f * 2.f * PI;
			const float Height = FMath::Sin(Angle);
			// Crossing, height, glow near the horizon, on.
			A.Daylight = FVector4f(FMath::Cos(Angle), Height, FMath::Exp(-12.f * Height * Height), 1);
		}
		if (Pass >= 20)
		{
			// Loose grains find the next form early and hold the last one after it has gone.
			const FAct Before(FMath::Max(0.f, A.Time - 8.f), PC, Seed), After(A.Time + 11.f, PC, Seed);
			const bool bNext = After.Figure >= Before.Figure;
			const FAct& Far = bNext ? After : Before;
			A.Turn.Z = Far.Figure * Room;
			A.Turn.W = bNext || Far.Turn.Y < .5f ? float(Far.Kind - 3) : Far.Turn.X;
			A.Omen = Far.Stage;
		}
		// Remembered time, blend rate of the trace, tick index.
		A.Past = FVector4f(float(R.Kept), float(FMath::Max(1.0 / (30.0 * 110.0), 1.0 / (Clock * 30.0 + 1.0))), float(FMath::RoundToInt(Clock * 30.0) & 3), 0);
		if (!bWater) return;
		const FRemembrance S(A.Time, PC.ReturnPeriod, Seed, PC.Act);
		auto SlotOf = [](int32 Number) { return float(Number % FRemembrance::Slots); };
		A.Memory = FVector4f(PC.Stain, 1.f, 0.f, .85f * S.Rest * PC.Rest);
		// The change of shape rises a little toward the viewer, and it leaves along drawn lines.
		const float Between = 4.f * S.Drift * (1.f - S.Drift);
		A.Act = FVector4f((S.Event == 1 ? S.Strength : 0.f) + .30f * Between * S.Return, (S.Event == 2 ? S.Strength : 0.f) + .40f * S.Leave,
			FMath::Clamp(S.Return * PC.Recall, 0.f, 1.f), 0);
		A.Stage = S.Stage;
		A.Turn = FVector4f(0, S.Drift, .8f * S.Omen, SlotOf(S.OmenOf));
		A.Past.X = float(S.Centre - 29.0);
		A.Recall = FVector4f(SlotOf(S.From), SlotOf(S.Into), 0, float(PC.Count));
		A.Water = FVector4f(S.Event == 3 ? S.Strength : 0.f, S.Event == 4 ? S.Strength : 0.f, .93f * S.Thin, 0);
	};

	// Sample the same score at a given simulation time regardless of presentation rate.
	auto Announce = [&]()
	{
		if (Pass >= 16 && !bWater && LastSlot < 0)
		{
			FString Programme;
			for (int32 I = 0; I < 40; ++I) Programme += FString::Printf(TEXT(" %d"), PC.Act >= 0 ? PC.Act : FAct::Choose(I, Pass, Seed));
			UE_LOG(LogTemp, Display, TEXT("Programme:%s"), *Programme);
		}
		if (bWater)
		{
			const FRemembrance S(Clock, PC.ReturnPeriod, Seed, PC.Act);
			if (S.Cycle == LastSlot) return;
			LastSlot = S.Cycle;
			static const TCHAR* Events[] = { TEXT("open water"), TEXT("surge"), TEXT("contours"), TEXT("whirlpool"), TEXT("parting") };
			UE_LOG(LogTemp, Display, TEXT("Cycle %d: %s at %.1f, then memory %d (returned %d times) becoming %d at %.1f"), S.Cycle, Events[S.Event],
				S.Centre - 29.0, S.From, FRemembrance::TimesReturned(S.From, S.Cycle, Seed), S.Into, S.Centre);
			return;
		}
		const int32 Slot = FMath::FloorToInt(Clock / PC.ActPeriod);
		if (Pass < 16 || Slot == LastSlot) return;
		LastSlot = Slot;
		const FAct Next(Clock, PC, Seed);
		static const TCHAR* Names[] = { TEXT("none"), TEXT("surge"), TEXT("contours"), TEXT("shell"), TEXT("medusa"), TEXT("bloom"), TEXT("ray"), TEXT("ribs"), TEXT("shoal"), TEXT("branches") };
		UE_LOG(LogTemp, Display, TEXT("Act %d at %.1f: %s%s%s"), Slot, Clock, Names[Next.Kind],
			Pass >= 19 && Next.Kind >= 3 ? TEXT(" becoming ") : TEXT(""), Pass >= 19 && Next.Kind >= 3 ? Names[int32(Next.Turn.X) + 3] : TEXT(""));
	};
	Announce();
	auto MakeParams = [&]()
	{
		auto* A = Graph.AllocParameters<FPigmentCS::FParameters>();
		A->N = Grid;
		A->D = DensityGrid;
		A->Population = Count;
		A->Initial = Initial ? 1u : 0u;
		A->RandomSeed = Seed;
		A->EarthPass = (Pass == 8) ? 7 : Pass;
		A->BiomeMode = PC.Biome;
		A->BiomePeriod = PC.BiomePeriod;
		A->Time = float(Clock);
		A->Motion = FVector4f(0, 0, 0, 0);
		A->Variation = FVector4f(0, 0, 0, 0);
		A->Season = FVector4f(0, 0, 0, 0);
		A->Life = FVector4f(0, 0, 0, 0);
		A->FocusParams = FVector4f(PC.FocusResolve, PC.FocusFilm, PC.FocusHistory, PC.FocusStretch);
		A->Phase = float(Seed % 65521u) * .137f;
		if (Pass >= 6) GeologyScore(*A);
		A->Fraction = float(Remainder);
		A->GrainSize = PC.GrainSize;
		A->Relief = PC.Relief;
		A->DepthOfField = PC.DepthOfField;
		A->HasHistory = 0.f;
		A->Dynamics = C.Dynamics;
		A->Medium = M.Medium;
		A->Sun = M.Sun;
		A->Grade = Grade;
		A->Camera = Camera;
		A->LinearSampler = LinearClamp;
		A->Flow = V;
		A->PressureField = P;
		A->TraceIn = TraceTex;
		A->KeepsakeIn = KeepTex;
		if (bWater) A->Kept = Graph.CreateSRV(KeptBuf);
		SetMemory(*A);
		return A;
	};

	auto RunStage = [&](EPigmentStage Stage, FPigmentCS::FParameters* A, FIntVector Groups)
	{
		if (Pass >= 12)
		{
			FDeepCS::FPermutationDomain Deep;
			Deep.Set<FDeepCS::FStage>(Stage);
			Deep.Set<FWaterMemory>(Water);
			FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Deep %d", int32(Stage)), TShaderMapRef<FDeepCS>(Shaders, Deep), A, Groups);
			return;
		}
		FPigmentCS::FPermutationDomain Perm;
		Perm.Set<FPigmentCS::FStage>(Stage);
		Perm.Set<FEarthEnabled>(Pass >= 9 ? 3 : Pass >= 4 ? 2 : int32(Pass != 0));
		FComputeShaderUtils::AddPass(Graph, RDG_EVENT_NAME("Pigment %d", int32(Stage)),
			TShaderMapRef<FPigmentCS>(Shaders, Perm), A, Groups);
	};

	const FIntVector FlowGroups = FComputeShaderUtils::GetGroupCount(FIntVector(Grid), FIntVector(8, 8, 4));
	const FIntVector ParticleGroups = FComputeShaderUtils::GetGroupCount(int32(Count), 128);
	const FIntVector DensityGroups = FComputeShaderUtils::GetGroupCount(FIntVector(DensityGrid), FIntVector(8, 8, 4));
	const FIntVector ScreenGroups = FComputeShaderUtils::GetGroupCount(Size, FIntPoint(8, 8));

	FRDGTextureRef Density = LastDensity ? Graph.RegisterExternalTexture(LastDensity) : nullptr;
	auto BuildDensity = [&](float Ahead)
	{
		// Fast 1-tap 128^3 mass deposit + 3-axis Gaussian filter for 3D self-shadowing, AO, and macro normals.
		auto* MassBuf = Graph.CreateBuffer(
			FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), DensityGrid * DensityGrid * DensityGrid),
			TEXT("Pigment.Mass"));
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentDeposit, "Pigment.Deposit");
			auto* Dep = MakeParams();
			Dep->Fraction = Ahead;
			Dep->ParticlesSRV = Graph.CreateSRV(ParticleBuf);
			Dep->MassOut = Graph.CreateUAV(MassBuf);
			AddClearUAVPass(Graph, Dep->MassOut, 0u);
			RunStage(PDeposit, Dep, ParticleGroups);
		}

		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentFilter, "Pigment.Filter");
			auto* Fx = MakeParams();
			Fx->MassIn = Graph.CreateSRV(MassBuf);
			Density = Volume(DensityGrid, PF_R16F, TEXT("Pigment.DensityX"));
			Fx->Scalar = Graph.CreateUAV(Density);
			RunStage(PFilterX, Fx, DensityGroups);

			auto* Fy = MakeParams();
			Fy->DensityIn = Density;
			Density = Volume(DensityGrid, PF_R16F, TEXT("Pigment.DensityY"));
			Fy->Scalar = Graph.CreateUAV(Density);
			RunStage(PFilterY, Fy, DensityGroups);

			auto* Fz = MakeParams();
			Fz->DensityIn = Density;
			Density = Volume(DensityGrid, PF_R16F, TEXT("Pigment.DensityZ"));
			Fz->Scalar = Graph.CreateUAV(Density);
			RunStage(PFilterZ, Fz, DensityGroups);
		}
	};

	// Write a kept body into its slot as one place per grain.
	auto Lay = [&](const FKeptShape& Shape)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentTrace, "Pigment.Lay");
		constexpr int32 Cells = DensityGrid * DensityGrid * DensityGrid + DensityGrid * DensityGrid + DensityGrid;
		auto* Sums = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), Cells), TEXT("Pigment.Tally"));
		auto* Mask = CreateStructuredBuffer(Graph, TEXT("Pigment.Mask"), sizeof(float), Shape.Body.Mask.Num(), Shape.Body.Mask.GetData(), Shape.Body.Mask.Num() * sizeof(float));
		auto* Real = Graph.RegisterExternalBuffer(Shape.Grains);
		const FIntVector Face(DensityGrid / 8, DensityGrid / 8, 1);
		for (EPigmentStage Stage : { PTallyIn, PTallyUp, PTallyAcross })
		{
			auto* A = MakeParams();
			A->DensityIn = Graph.RegisterExternalTexture(Shape.Volume);
			A->MaskIn = Graph.CreateSRV(Mask);
			A->Grains = Graph.CreateSRV(Real);
			A->TallyOut = Graph.CreateUAV(Sums);
			RunStage(Stage, A, Stage == PTallyIn ? Face : Stage == PTallyUp ? FIntVector(DensityGrid / 8, 1, 1) : FIntVector(1, 1, 1));
		}
		auto* A = MakeParams();
		A->Tally = Graph.CreateSRV(Sums);
		A->Grains = Graph.CreateSRV(Real);
		A->KeptOut = Graph.CreateUAV(KeptBuf);
		// A new shape is brought nearer and toward the middle. A returning one is taken as it stands.
		const float Scale = Shape.bNew ? FMath::Clamp(FMath::Min(.36f / Shape.Body.Extent.Y, .36f / Shape.Body.Extent.X), .85f, 1.75f) : 1.f;
		A->Frame = FVector4f(Shape.Body.Centre.X, Shape.Body.Centre.Y, Scale, Shape.bNew ? 1.f : 0.f);
		A->Water.W = float(Shape.Number % FRemembrance::Slots);
		A->Stage.W = float(Shape.Number) * 1.7f;
		RunStage(PLay, A, FComputeShaderUtils::GetGroupCount(PC.Count, 128));
	};

	// Look at the water once a simulated second while a shape is being chosen. The answer is read
	// twenty ticks later whatever the frame rate, so a seed always keeps the same shapes.
	auto Remember = [&]()
	{
		const int64 Tick = FMath::RoundToInt64(Clock * 30.0);
		const FRemembrance S(Clock, PC.ReturnPeriod, Seed, PC.Act);
		if (Look.Readback && Tick >= Look.Due)
		{
			if (!Look.Readback->IsReady()) FRHICommandListImmediate::Get().SubmitAndBlockUntilGPUIdle();
			constexpr int32 Bytes = FSilhouette::W * FSilhouette::H * sizeof(float);
			TArray<const FSilhouette*> Others;
			for (const FKeptShape& O : Shapes) if (O.Number >= 0 && O.Number != Look.Shape.Number) Others.Add(&O.Body);
			FKeptShape& Own = Shapes[Look.Shape.Number % FRemembrance::Slots];
			const bool bFollow = !Look.Shape.bNew && Own.Number == Look.Shape.Number;
			Look.Shape.Body = FSilhouette::Judge(static_cast<const float*>(Look.Readback->Lock(Bytes)), Others, bFollow ? &Own.Body : nullptr);
			Look.Readback->Unlock();
			Look.Readback.Reset();
			if (!Look.Shape.bNew) Altered.Add(Look.Shape);
			else if (Look.Shape.Number != Chosen.Number || Look.Shape.Body.Score > Chosen.Body.Score) Chosen = Look.Shape;
		}
		if (Chosen.Number >= 0 && Clock > S.ChoiceEnds(Chosen.Number) + .7)
		{
			UE_LOG(LogTemp, Display, TEXT("Kept memory %d from %.1f: score %.3f, clarity %.2f, area %.2f, solidity %.2f, novelty %.2f, at %.2f %.2f, extent %.2f %.2f"),
				Chosen.Number, Chosen.Seen, Chosen.Body.Score, Chosen.Body.Clarity, Chosen.Body.Area, Chosen.Body.Solidity, Chosen.Body.Novelty,
				Chosen.Body.Centre.X, Chosen.Body.Centre.Y, Chosen.Body.Extent.X, Chosen.Body.Extent.Y);
			Lay(Chosen);
			Chosen.Forget();
			Shapes[Chosen.Number % FRemembrance::Slots] = MoveTemp(Chosen);
			Chosen = FKeptShape{};
		}
		// What came back this time is what will be remembered next time.
		for (int32 I = Altered.Num() - 1; I >= 0; --I)
		{
			if (Clock < Altered[I].Seen + (Altered[I].Number == S.Into ? 11.2 : 16.0)) continue;
			UE_LOG(LogTemp, Display, TEXT("Memory %d altered by its return at %.1f, likeness to before %.2f"), Altered[I].Number, Altered[I].Seen, Altered[I].Body.Score);
			Lay(Altered[I]);
			Altered[I].Forget();
			Shapes[Altered[I].Number % FRemembrance::Slots] = Altered[I];
			Altered.RemoveAt(I);
		}
		int32 Number = Tick % 30 == 0 ? S.Choosing(Clock) : -1;
		const bool bNew = Number >= 0;
		auto Passing = [&](double At) { return Clock <= S.Centre + At && S.Centre + At < Clock + 1.0 / 30.0; };
		if (!bNew && Passing(1.2)) Number = S.From;
		if (!bNew && Passing(8.3)) Number = S.Into;
		if (Number < 0 || Look.Readback) return;
		auto* Seen = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), FSilhouette::W * FSilhouette::H), TEXT("Pigment.Seen"));
		auto* A = MakeParams();
		A->DensityIn = Density;
		A->TallyOut = Graph.CreateUAV(Seen);
		RunStage(PSurvey, A, FComputeShaderUtils::GetGroupCount(FIntVector(FSilhouette::W, FSilhouette::H, 1), FIntVector(8, 8, 1)));
		Look.Readback = MakeUnique<FRHIGPUBufferReadback>(TEXT("Pigment.Seen"));
		AddEnqueueCopyPass(Graph, Look.Readback.Get(), Seen, FSilhouette::W * FSilhouette::H * sizeof(float));
		Look.Due = Tick + 20;
		Look.Shape = FKeptShape{};
		Look.Shape.Number = Number;
		Look.Shape.Seen = Clock;
		Look.Shape.bNew = bNew;
		Graph.QueueTextureExtraction(Density, &Look.Shape.Volume);
		auto* Real = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), 4 * DensityGrid * DensityGrid * DensityGrid), TEXT("Pigment.Grains"));
		auto* G = MakeParams();
		G->ParticlesSRV = Graph.CreateSRV(ParticleBuf);
		G->MassOut = Graph.CreateUAV(Real);
		AddClearUAVPass(Graph, G->MassOut, 0xffffffffu);
		RunStage(PGrains, G, ParticleGroups);
		Graph.QueueBufferExtraction(Real, &Look.Shape.Grains);
	};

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
			Adv->DensityIn = Density ? Density : V;
			Adv->ParticlesUAV = Graph.CreateUAV(ParticleBuf);
			RunStage(PAdvect, Adv, ParticleGroups);
		}
		if (Pass) BuildDensity(Pass >= 9 ? 0.f : float(Remainder));
		if (Pass >= 13)
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMPigmentTrace, "Pigment.Trace");
			constexpr int32 TraceGrid = 64;
			const FIntVector TraceGroups = FComputeShaderUtils::GetGroupCount(FIntVector(TraceGrid), FIntVector(8, 8, 4));
			auto* Ink = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), 4 * TraceGrid * TraceGrid * TraceGrid), TEXT("Pigment.Ink"));
			auto* Drop = MakeParams();
			Drop->ParticlesSRV = Graph.CreateSRV(ParticleBuf);
			Drop->MassOut = Graph.CreateUAV(Ink);
			AddClearUAVPass(Graph, Drop->MassOut, 0u);
			RunStage(PTraceDeposit, Drop, ParticleGroups);
			auto* Soak = MakeParams();
			Soak->MassIn = Graph.CreateSRV(Ink);
			TraceTex = Volume(TraceGrid, PF_FloatRGBA, TEXT("Pigment.Trace"));
			Soak->Result = Graph.CreateUAV(TraceTex);
			RunStage(PTraceBlend, Soak, TraceGroups);
		}
		if (bWater) Remember();
		else if (Pass >= 14)
		{
			const FRecollection R(FMath::FloorToInt(Clock / PC.RecallPeriod), PC.RecallPeriod, Seed);
			if (Clock <= R.Kept && R.Kept < Clock + 1.0 / 30.0)
			{
				KeepTex = Density;
				Graph.QueueTextureExtraction(Density, &Keepsake);
				UE_LOG(LogTemp, Display, TEXT("Kept a silhouette at %.2f, returning at %.2f"), Clock, R.Centre);
			}
		}
		Clock += 1.0 / 30.0;
		Initial = false;
	}

	if (Steps || Reset)
	{
		if (Pass) Graph.QueueTextureExtraction(Density, &LastDensity);
		Graph.QueueTextureExtraction(V, &Velocity);
		Graph.QueueTextureExtraction(P, &Pressure);
		if (Pass >= 13) Graph.QueueTextureExtraction(TraceTex, &Trace);
	}

	if (C.SkipImage)
	{
		AddClearUAVPass(Graph, Graph.CreateUAV(Target), 0.f);
		return;
	}

	// Light the grains where they are drawn. The simulation keeps its own tick density.
	if (!Pass || Pass >= 9) BuildDensity(float(Remainder));

	// Shift the sample point a fraction of a pixel each frame. The resolve averages these into soft grain edges.
	FVector2f Jitter(0, 0);
	if (Pass >= 12)
	{
		auto Radical = [](int32 I, int32 Base) { float R = 0, F = 1; for (; I > 0; I /= Base) { F /= Base; R += F * (I % Base); } return R; };
		const int32 J = int32(DrawnFrames++ % 16u) + 1;
		Jitter = FVector2f(Radical(J, 2) - .5f, Radical(J, 3) - .5f);
	}

	// Hardware depth-tested micro-grain G-Buffer rasterization.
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
		Draw->Vertex.DensityIn = Density;
		Draw->Vertex.LinearSampler = LinearClamp;
		Draw->Vertex.N = Grid;
		Draw->Vertex.EarthPass = (Pass == 8) ? 7 : Pass;
		Draw->Vertex.PrimaryCount = PC.Count;
		Draw->Vertex.FocusVertex = FVector4f(PC.FocusStretch, PC.FocusDustSize, Jitter.X, Jitter.Y);
		Draw->Vertex.BiomeMode = PC.Biome;
		Draw->Vertex.BiomePeriod = PC.BiomePeriod;
		Draw->Vertex.Fraction = float(Remainder);
		Draw->Vertex.GrainSize = PC.GrainSize;
		Draw->Vertex.Time = float(Pass >= 9 ? (Clock + Remainder / 30.0) : Clock);
		Draw->Vertex.Grade = Grade;
		Draw->Vertex.Camera = Camera;
		if (Pass) Draw->Vertex.Camera.Z = Delta;
		{
			auto* Score = MakeParams();
			Score->Time = float(Clock + Remainder / 30.0);
			SetMemory(*Score);
			Draw->Vertex.Act = Score->Act;
			Draw->Vertex.Stage = Score->Stage;
			Draw->Vertex.Life = Score->Life;
			Draw->Vertex.Turn = Score->Turn;
			// The surge moves the image itself, so motion vectors need its previous height.
			Score->Time = FMath::Max(0.f, Score->Time - Delta);
			SetMemory(*Score);
			Draw->Vertex.Act.Y = Score->Act.X;
		}
		Draw->RenderTargets[0] = FRenderTargetBinding(GBufferA, ERenderTargetLoadAction::EClear);
		Draw->RenderTargets[1] = FRenderTargetBinding(GBufferB, ERenderTargetLoadAction::EClear);
		Draw->RenderTargets.DepthStencil = FDepthStencilBinding(
			DepthTex, ERenderTargetLoadAction::EClear, ERenderTargetLoadAction::ENoAction, FExclusiveDepthStencil::DepthWrite_StencilNop);

		Graph.AddPass(RDG_EVENT_NAME("Pigment.RasterGrains"), Draw, ERDGPassFlags::Raster,
		[Draw, Size, Shaders, Count, Water](FRHICommandList& RHICmdList)
		{
			FPigmentVS::FPermutationDomain Perm;
			const int32 Variant = Draw->Vertex.EarthPass;
			Perm.Set<FEarthEnabled>(Variant >= 9 ? 3 : Variant >= 4 ? 2 : int32(Variant != 0));
			TShaderMapRef<FPigmentVS> VS(Shaders, Perm);
			FDeepVS::FPermutationDomain Deep;
			Deep.Set<FWaterMemory>(Water);
			TShaderMapRef<FDeepVS> DeepVS(Shaders, Deep);
			const bool bDeep = Variant >= 12;
			TShaderMapRef<FPigmentPS> PS(Shaders);
			FGraphicsPipelineStateInitializer Pipeline;
			RHICmdList.ApplyCachedRenderTargets(Pipeline);
			Pipeline.BlendState = TStaticBlendState<>::GetRHI();
			Pipeline.RasterizerState = TStaticRasterizerState<FM_Solid, CM_None>::GetRHI();
			Pipeline.DepthStencilState = TStaticDepthStencilState<true, CF_LessEqual>::GetRHI();
			Pipeline.PrimitiveType = PT_TriangleList;
			Pipeline.BoundShaderState.VertexDeclarationRHI = GEmptyVertexDeclaration.VertexDeclarationRHI;
			Pipeline.BoundShaderState.VertexShaderRHI = bDeep ? DeepVS.GetVertexShader() : VS.GetVertexShader();
			Pipeline.BoundShaderState.PixelShaderRHI = PS.GetPixelShader();
			RHICmdList.SetViewport(0, 0, 0, Size.X, Size.Y, 1);
			SetGraphicsPipelineState(RHICmdList, Pipeline, 0);
			if (bDeep) SetShaderParameters(RHICmdList, DeepVS, DeepVS.GetVertexShader(), Draw->Vertex);
			else SetShaderParameters(RHICmdList, VS, VS.GetVertexShader(), Draw->Vertex);
			RHICmdList.DrawPrimitive(0, 2, Count);
		});
	}

	// Deferred sculptural relief lighting with biome-aware key light, 3D self-shadowing, and crevice AO.
	auto* LitTex = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.Lit"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentShade, "Pigment.Shade");
		auto* Shade = MakeParams();
		if (Pass >= 9)
		{
			Shade->Time = float(Clock + Remainder / 30.0);
			if (Pass >= 6) GeologyScore(*Shade);
			SetMemory(*Shade);
		}
		Shade->DensityIn = Density;
		Shade->GBufferA = GBufferA;
		Shade->GBufferB = GBufferB;
		Shade->OutputImage = Graph.CreateUAV(LitTex);
		RunStage(PShade, Shade, ScreenGroups);
	}

	// Macro depth-of-field + velocity-reprojected temporal stabilization.
	const bool bHasHistory = !Reset && History && History->GetDesc().Extent == Size;
	const bool bHasPrevDepth = bHasHistory && PrevDepth && PrevDepth->GetDesc().Extent == Size;
	auto* Resolved = Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_FloatRGBA,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.Resolved"));
	auto* CurDepth = (Pass >= 9) ? Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, PF_R16F,
		FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.CurDepth")) : nullptr;
	FRDGTextureRef PrevDepthRDG = nullptr;
	if (Pass >= 9)
	{
		if (bHasPrevDepth)
		{
			PrevDepthRDG = Graph.RegisterExternalTexture(PrevDepth);
		}
		else
		{
			PrevDepthRDG = Graph.CreateTexture(FRDGTextureDesc::Create2D(FIntPoint(1, 1), PF_R16F,
				FClearValueBinding::None, TexCreate_UAV | TexCreate_ShaderResource), TEXT("Pigment.PrevDepthZero"));
			AddClearUAVPass(Graph, Graph.CreateUAV(PrevDepthRDG), 0.f);
		}
	}
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMPigmentResolve, "Pigment.Resolve");
		auto* Res = MakeParams();
		Res->HasHistory = bHasHistory ? 1.f : 0.f;
		Res->GBufferA = GBufferA;
		Res->GBufferB = GBufferB;
		Res->CurrentLit = LitTex;
		Res->PrevLit = bHasHistory ? Graph.RegisterExternalTexture(History) : LitTex;
		Res->PrevDepthTex = PrevDepthRDG;
		Res->OutputImage = Graph.CreateUAV(Resolved);
		if (CurDepth) Res->DepthOut = Graph.CreateUAV(CurDepth);
		RunStage(PResolve, Res, ScreenGroups);
	}
	Graph.QueueTextureExtraction(Resolved, &History);
	if (CurDepth) Graph.QueueTextureExtraction(CurDepth, &PrevDepth);
	AddCopyTexturePass(Graph, Resolved, Target);
}
