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
TAutoConsoleVariable<float> WeightVar(TEXT("r.Oceanic.MonolithWeightOverride"), -1.f, TEXT("0-1 moves to that blend between the epochs and holds it. -1 leaves it to r.Oceanic.Epoch."));
TAutoConsoleVariable<float> MorphVar(TEXT("r.Oceanic.MorphSeconds"), 90.f, TEXT("Seconds a full change between the epochs takes when asked for by key or setting, 10-600."));
TAutoConsoleVariable<float> HalfVar(TEXT("r.Oceanic.HalfLifeSeconds"), 1200.f, TEXT("Seconds for a buried ridge to lose half its height, 30-7200."));
TAutoConsoleVariable<float> TimeVar(TEXT("r.Oceanic.TimeScale"), 1.f, TEXT("Speed of everything, 0-8. The simulation step stays 1/30 s."));
TAutoConsoleVariable<int32> GrainsVar(TEXT("r.Oceanic.Grains"), 1400000, TEXT("Body grains, 100000-2000000. Changing it starts again."));
TAutoConsoleVariable<int32> SiltVar(TEXT("r.Oceanic.Silt"), 300000, TEXT("Trailing silt grains, 0-400000. Changing it starts again."));
TAutoConsoleVariable<float> GrainSizeVar(TEXT("r.Oceanic.GrainSize"), 1.f, TEXT("Grain radius multiplier, 0.4-3."));
TAutoConsoleVariable<float> MacroVar(TEXT("r.Oceanic.MacroNormalBlend"), .5f, TEXT("0 lights each grain as its own bead, 1 lights only the form they make together."));
TAutoConsoleVariable<float> ShadowVar(TEXT("r.Oceanic.ShadowDensity"), 1.f, TEXT("How quickly matter blocks the light, 0-4."));
TAutoConsoleVariable<float> ContactVar(TEXT("r.Oceanic.ContactShadow"), .6f, TEXT("Short shadows between neighbouring grains, 0-1. 0 skips the work."));
TAutoConsoleVariable<float> BedVar(TEXT("r.Oceanic.BedLuminance"), .008f, TEXT("Linear brightness of the water behind the center. It falls to a fifth of this at the corners."));
TAutoConsoleVariable<float> ExposureVar(TEXT("r.Oceanic.Exposure"), 1.f, TEXT("Light on the matter. The water behind is not affected."));
TAutoConsoleVariable<float> SheenVar(TEXT("r.Oceanic.Sheen"), .15f, TEXT("Satin on moving water-laid silt, 0-2. Settled matter keeps about a quarter of it."));
TAutoConsoleVariable<float> NewFrameVar(TEXT("r.Oceanic.NewFrame"), .12f, TEXT("Share of the new frame in the temporal blend, 0.05-1. 1 turns smoothing off."));
TAutoConsoleVariable<int32> GrayscaleVar(TEXT("r.Oceanic.Grayscale"), 0, TEXT("1 shows brightness only, for judging form."));
TAutoConsoleVariable<float> PaletteVar(TEXT("r.Oceanic.Palette"), -1.f, TEXT("0-4 holds one mineral palette, or a blend between neighbours. -1 lets them drift over 47 minutes."));

DECLARE_GPU_STAT(OMTidalGrains);
DECLARE_GPU_STAT(OMTidalDensity);
DECLARE_GPU_STAT(OMTidalLightVolume);
DECLARE_GPU_STAT(OMTidalRaster);
DECLARE_GPU_STAT(OMTidalShade);
DECLARE_GPU_STAT(OMTidalResolve);
DECLARE_GPU_STAT(OMTidalSilt);

DECLARE_GPU_STAT(OMTidalWater);
DECLARE_GPU_STAT(OMTidalForms);
DECLARE_GPU_STAT(OMTidalSkin);
DECLARE_GPU_STAT(OMTidalTelemetry);

enum ETidalStage { TWater, TDivergence, TPressure, TProject, TCarry, TBathymetry, TSeabed, TForm, TPlace, TStep, TSilt, TDeposit, TFilterX, TFilterY, TFilterZ, THalve, TLight, TSkin, TSmooth, TShade, TResolve, TFinish, TReadWater, TReadBed, TReadGrains, TReadImage, TVeil, TStageCount };

struct FMonolithGrain { FVector3f Pos; float Mass; FVector3f Vel; float StrataDepth, Strain, PigmentId, Size, Seed; };
struct FGrainHome { FVector3f Mono; uint32 MonoN; FVector2f Cell; float Share, Back; };
static_assert(sizeof(FMonolithGrain) == 48 && sizeof(FGrainHome) == 32, "Must match TidalMonolith.usf");

// Loose parameters shared by every pass.
BEGIN_SHADER_PARAMETER_STRUCT(FTidalCommon, )
	SHADER_PARAMETER(int32, D)
	SHADER_PARAMETER(int32, N)
	SHADER_PARAMETER(int32, Stride)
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
	SHADER_PARAMETER(float, Stir)
	SHADER_PARAMETER(float, Regime)
	SHADER_PARAMETER(float, HalfLife)
	SHADER_PARAMETER(FVector4f, Rift)
	SHADER_PARAMETER(FVector4f, RiftB)
	SHADER_PARAMETER(FVector4f, Wave)
	SHADER_PARAMETER(FVector4f, WaveB)
	SHADER_PARAMETER(FVector4f, Shape)
	SHADER_PARAMETER(FVector4f, Tide)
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
	SHADER_PARAMETER(float, Grayscale)
	SHADER_PARAMETER(FVector3f, Stone)
	SHADER_PARAMETER(FVector3f, Warm)
	SHADER_PARAMETER(FVector3f, Cool)
	SHADER_PARAMETER(FVector3f, Deep)
	SHADER_PARAMETER_SAMPLER(SamplerState, LinearSampler)
	SHADER_PARAMETER_SAMPLER(SamplerState, WaterSampler)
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
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Water)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Pressure)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Divergence)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Carried)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Form)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Bathymetry)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Seabed)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Density)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Density2)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, Density4)
		SHADER_PARAMETER_RDG_TEXTURE(Texture3D, LightVolume)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float4>, Out3x4)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float2>, Out3)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float2>, Out2)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>, Out1)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture3D<float>, Scalar)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferA)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferB)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, GBufferC)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneZ)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SkinZ)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, Lit)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, History)
		SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, Out4)
		SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Tally)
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
	F.TimeScale = FMath::Clamp(TimeVar.GetValueOnGameThread(), 0.f, 8.f);
	F.Count = FMath::Clamp(GrainsVar.GetValueOnGameThread(), 100000, 2000000);
	F.SiltCount = FMath::Clamp(SiltVar.GetValueOnGameThread(), 0, 400000);
	F.GrainSize = FMath::Clamp(GrainSizeVar.GetValueOnGameThread(), .4f, 3.f);
	F.MacroNormalBlend = FMath::Clamp(MacroVar.GetValueOnGameThread(), 0.f, 1.f);
	F.ShadowDensity = FMath::Clamp(ShadowVar.GetValueOnGameThread(), 0.f, 4.f);
	F.ContactShadow = FMath::Clamp(ContactVar.GetValueOnGameThread(), 0.f, 1.f);
	F.BedLuminance = FMath::Clamp(BedVar.GetValueOnGameThread(), 0.f, .1f);
	F.Exposure = FMath::Clamp(ExposureVar.GetValueOnGameThread(), .1f, 4.f);
	F.Sheen = FMath::Clamp(SheenVar.GetValueOnGameThread(), 0.f, 2.f);
	F.HalfLife = FMath::Clamp(HalfVar.GetValueOnGameThread(), 30.f, 7200.f);
	F.Grayscale = GrayscaleVar.GetValueOnGameThread() ? 1.f : 0.f;
	F.Palette = FMath::Min(4.f, PaletteVar.GetValueOnGameThread());
	F.NewFrame = FMath::Clamp(NewFrameVar.GetValueOnGameThread(), .05f, 1.f);
	return F;
}

float FTidalFrame::MorphSeconds() { return FMath::Clamp(MorphVar.GetValueOnGameThread(), 10.f, 600.f); }

namespace
{
// A steady number in 0-1 for one gesture.
float Dice(uint32 Seed, int32 Index, int32 Which)
{
	return FRandomStream(int32(HashCombineFast(HashCombineFast(GetTypeHash(Seed), GetTypeHash(Index)), GetTypeHash(Which)))).GetFraction();
}
}

// Mineral palettes, taken from the two target pictures. Blended in Oklab, so the way between two hues never turns muddy or bright.
namespace
{
FVector3f ToOklab(FVector3f C)
{
	const float L = FMath::Pow(.4122214708f * C.X + .5363325363f * C.Y + .0514459929f * C.Z, 1 / 3.f);
	const float M = FMath::Pow(.2119034982f * C.X + .6806995451f * C.Y + .1073969566f * C.Z, 1 / 3.f);
	const float S = FMath::Pow(.0883024619f * C.X + .2817188376f * C.Y + .6299787005f * C.Z, 1 / 3.f);
	return FVector3f(.2104542553f * L + .7936177850f * M - .0040720468f * S, 1.9779984951f * L - 2.4285922050f * M + .4505937099f * S, .0259040371f * L + .7827717662f * M - .8086757660f * S);
}
FVector3f FromOklab(FVector3f C)
{
	const float L = FMath::Cube(C.X + .3963377774f * C.Y + .2158037573f * C.Z), M = FMath::Cube(C.X - .1055613458f * C.Y - .0638541728f * C.Z), S = FMath::Cube(C.X - .0894841775f * C.Y - 1.2914855480f * C.Z);
	return FVector3f(FMath::Max(0.f, 4.0767416621f * L - 3.3077115913f * M + .2309699292f * S), FMath::Max(0.f, -1.2684380046f * L + 2.6097574011f * M - .3413193965f * S), FMath::Max(0.f, -.0041960863f * L - .7034186147f * M + 1.7076147010f * S));
}
// Stone, warm, cool, water. sRGB.
constexpr uint32 Minerals[4][4] = {
	{ 0x5D5E62, 0xB98654, 0x356C70, 0x1C3642 },   // basalt, amber, deep teal
	{ 0x5D5E5F, 0xB2905C, 0x44706A, 0x1B3539 },   // slate, ochre, verdigris
	{ 0x5F5E61, 0xA2785C, 0x45656F, 0x1C3044 },   // ash, rust, slate blue
	{ 0x5D5F60, 0xB69A76, 0x4D7876, 0x1D3538 },   // silt, pale sand, sea green
};
FVector3f Mineral(float At, int32 Which)
{
	const int32 A = FMath::FloorToInt32(At) % 4, B = (A + 1) % 4;
	auto Lab = [&](int32 I) { const uint32 H = Minerals[I][Which]; return ToOklab(FVector3f(FLinearColor(FColor((H >> 16) & 255, (H >> 8) & 255, H & 255)))); };
	const FVector3f C = FromOklab(FMath::Lerp(Lab(A), Lab(B), FMath::SmoothStep(.15f, .85f, FMath::Frac(At))));
	// As tints: hue from the palette, brightness from here.
	constexpr float Light[4] = { 1.f, 1.9f, 1.2f, 1.f };
	return C * (Light[Which] / FMath::Max(1e-4f, C.X * .2126f + C.Y * .7152f + C.Z * .0722f));
}
}

FTidalGesture FTidalGesture::At(double Seconds, uint32 Seed, bool bTide)
{
	FTidalGesture G;
	// Stone and water each keep their own time. The water's waves come about 1.4 times as often and rest 20 to 35 s.
	// The piece opens a little way into its first gesture.
	const double T = FMath::Max(0.0, Seconds) + 16.0;
	// Each gesture is 211 s, give or take a quarter. The starts have a closed form, so a week in costs no more than a minute in.
	const double Whole = bTide ? FOceanicChronometer::TideSeconds : FOceanicChronometer::GestureSeconds;
	constexpr double Step = 2.399;
	const double Phase = Seed * .37;
	auto Start = [&](int32 I) { return Whole * (I + .25 * FMath::Sin(.5 * I * Step) / FMath::Sin(.5 * Step) * FMath::Sin(Phase + .5 * (I - 1) * Step)); };
	G.Index = FMath::Max(0, int32(T / Whole) - 1);
	while (Start(G.Index + 1) <= T) ++G.Index;
	const double From = Start(G.Index);
	G.Rest = bTide ? 20.f + 15.f * Dice(Seed, G.Index, 1) : 60.f + 30.f * Dice(Seed, G.Index, 1);
	G.Active = float(Start(G.Index + 1) - From) - G.Rest;
	G.Age = float(T - From);
	auto Ease = [](float A, float B, float X) { return FMath::SmoothStep(A, B, X); };
	auto Open = [&](float Age) { return Ease(.02f, .42f, Age / G.Active) * (1.f - Ease(.12f, .82f, (Age - G.Active) / G.Rest)); };
	const float R = (G.Age - G.Active) / G.Rest;
	G.Stir = .2f + .8f * Ease(0, 14, G.Age) * (1.f - Ease(G.Active - 20.f, G.Active, G.Age));
	G.Rift = Open(G.Age);
	G.RiftSpeed = (Open(G.Age + .5f) - Open(G.Age - .5f)) * G.Active * .25f;
	G.Heal = Ease(-8.f, 6.f, G.Age - G.Active);
	// Fronts come from very different sides from one gesture to the next.
	G.Heading = float(FMath::Fmod(-.75 + G.Index * 2.399 + .5 * Dice(Seed, G.Index, 7), 2.0 * UE_DOUBLE_PI));
	// A front starts right at the edge of the picture, crosses into the middle and stops there before the rest begins.
	const float A = FMath::Min(1.f, G.Age / G.Active), Across = FMath::Abs(FMath::Cos(G.Heading)), Up = FMath::Abs(FMath::Sin(G.Heading));
	G.Front = FMath::Lerp(-1.80f * Across - 1.02f * Up, .42f + .22f * Dice(Seed, G.Index, 2) + .15f * Across, 1.f - FMath::Pow(1.f - A, 1.55f));
	G.Crest = Ease(0, 14, G.Age) * (1.f - Ease(.25f, 1.f, R));
	G.Flow = Ease(0, 10, G.Age) * (1.f - Ease(.72f, 1.f, A));
	G.Imprint = .004f + .07f * Ease(.62f, 1.f, A);
	return G;
}

FVector4f FOceanicChronometer::Shape(uint32 Seed) const
{
	// Two unequal cycles and their sum. An hour and four hours in fall close together on the longer one alone, but not on the sum.
	const double A = Turn(RegimeSeconds) * 2.0 * UE_DOUBLE_PI + Seed * .7, B = Turn(EpochSeconds) * 2.0 * UE_DOUBLE_PI + Seed * 1.3;
	return FVector4f(float(.16 + .15 * FMath::Sin(A) + .08 * FMath::Sin(B + A * 2.0)), float(.30 * FMath::Sin(B - A) + .14 * FMath::Cos(A * 2.0)), float(A), float(B));
}

float FOceanicChronometer::Epoch() const
{
	// About 25 minutes of stone, 4 of dissolving, 27 of water and 4 of gathering.
	const double T = FMath::Fmod(Seconds, EpochSeconds);
	return T < 3360.0 ? 1.f - FMath::SmoothStep(0.f, 1.f, float((T - 1500.0) / 240.0)) : FMath::SmoothStep(0.f, 1.f, float((T - 3360.0) / 253.0));
}

void FTidalTelemetry::Poll()
{
	++Frame;
	for (FCopy& C : Ring)
	{
		if (!C.bBusy || !C.Data->IsReady()) continue;
		const uint64 Began = FPlatformTime::Cycles64();
		uint32 V[Slots];
		FMemory::Memcpy(V, C.Data->Lock(sizeof(V)), sizeof(V));
		C.Data->Unlock();
		C.bBusy = false;
		FTidalReading R = C.Asked;
		R.LockMs = float(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began));
		R.FramesLate = int32(Frame - C.Frame);
		auto Real = [&](int32 I) { return FMath::AsFloat(V[I]); };
		// Scales match TidalMonolith.usf.
		constexpr float Water = 96.f * 96.f * 96.f, Bed = 2048.f * 1152.f;
		R.MeanKineticEnergy = .5f * V[0] / (262144.f * Water); R.PeakShear = Real(1); R.MeanShear = V[2] / (512.f * Water); R.Carried = Real(3);
		R.CrestCoverage = V[4] / (1024.f * Bed); R.BedPeak = Real(5); R.BedMean = V[6] / (4096.f * Bed);
		R.BadWater = V[7]; R.BadBed = V[8]; R.BadGrains = V[9]; R.BadSilt = V[10]; R.Outside = V[11] + V[12];
		R.GrainReach = Real(13); R.SiltReach = Real(14); R.Framed = float(V[15]) / C.Grains;
		const float Pixels = float(C.Pixels);
		R.Luminance = V[16] / Pixels; R.Dark = V[17] / Pixels; R.High = V[18] / Pixels; R.Mid = 1.f - R.Dark - R.High; R.Clipped = V[19]; R.BadImage = V[20];
		FScopeLock Hold(&Lock);
		if (!bAny || R.Clock >= Last.Clock) Last = R;
		bAny = true;
		// The live piece looks only at the last one. Keep a bounded number for whoever records them.
		if (Fresh.Num() < 64) Fresh.Add(R);
	}
}

void FTidalTelemetry::Ask(FRDGBuilder& Graph, FRDGBufferRef Tally, const FTidalReading& Now, FIntPoint Out, uint32 Grains)
{
	for (FCopy& C : Ring)
	{
		if (C.bBusy) continue;
		if (!C.Data) C.Data = MakeUnique<FRHIGPUBufferReadback>(TEXT("Tidal.Telemetry"));
		C.Asked = Now; C.Frame = Frame; C.Grains = FMath::Max(1u, Grains); C.Pixels = uint32(Out.X) * Out.Y; C.bBusy = true;
		AddEnqueueCopyPass(Graph, C.Data.Get(), Tally, Slots * sizeof(uint32));
		return;
	}
}

bool FTidalTelemetry::Latest(FTidalReading& Out) { FScopeLock Hold(&Lock); Out = Last; return bAny; }
TArray<FTidalReading> FTidalTelemetry::Take() { FScopeLock Hold(&Lock); return MoveTemp(Fresh); }

void FTidalState::Render(FRDGBuilder& Graph, FRDGTextureRef Target, const FTidalFrame& F, FTidalTelemetry& Telemetry)
{
	Telemetry.Poll();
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
	const float Azimuth = float(FOceanicChronometer{ F.Clock }.Key()) + 2.45f;
	const float Elevation = FMath::DegreesToRadians(FMath::Lerp(18.f, 32.f, F.Weight));

	constexpr int32 Cube = 96;
	const FIntPoint BedSize(2048, 1152);
	const FIntVector FormSize(288, 192, 160);
	FTidalGesture G, Sea;
	float Open = 0;
	auto Tell = [&]()
	{
		G = FOceanicChronometer{ Clock }.Gesture(Seed);
		Sea = FOceanicChronometer{ Clock }.Tide(Seed);
		G.Stir = FMath::Lerp(Sea.Stir, G.Stir, F.Weight);
		// The canyon closes before the body comes apart. Left open in a half-dissolved body, it looks like an eye or a mouth.
		Open = G.Rift * FMath::SmoothStep(.62f, .96f, F.Weight);
		if (Canyon < 0 || Open < .01f) Canyon = G.Index;
	};
	Tell();

	auto Common = [&](FTidalCommon& A, int32 Set)
	{
		A.N = Cube; A.Stride = 1; A.Stir = G.Stir; A.Regime = FOceanicChronometer{ Clock }.Regime(); A.HalfLife = F.HalfLife;
		// Each canyon runs down across the face from one shoulder, never level.
		const float From = Dice(Seed, Canyon, 11) < .62f ? -1.f : 1.f, Fall = FMath::DegreesToRadians(FMath::Lerp(20.f, 40.f, Dice(Seed, Canyon, 4)));
		A.Rift = FVector4f(From * FMath::Lerp(.82f, 1.02f, Dice(Seed, Canyon, 3)), From < 0 ? .34f : .20f, From < 0 ? -Fall : UE_PI + Fall * .8f, Open);
		A.RiftB = FVector4f(10.f * Dice(Seed, Canyon, 5), G.RiftSpeed, G.RiftSpeed, FMath::Lerp(-.55f, .55f, Dice(Seed, Canyon, 6)));
		A.Wave = FVector4f(Sea.Front, Sea.Crest, Sea.Heading, 3.f + 37.f * Dice(Seed, Sea.Index, 8));
		// Upright fronts are as tall as the picture. Level ones reach farther, so they leave through its sides.
		A.WaveB = FVector4f(FMath::Lerp(-.30f, .30f, Dice(Seed, Sea.Index, 9)), FMath::Lerp(1.05f, 1.35f, Dice(Seed, Sea.Index, 10)) + .35f * FMath::Abs(FMath::Sin(Sea.Heading)), Sea.Imprint, .006f * Sea.Stir);
		A.Shape = FOceanicChronometer{ Clock }.Shape(Seed);
		A.Tide = FVector4f(Sea.Flow, G.Heal, 0, 0);
		A.D = Side; A.Population = Count[Set]; A.Bodies = Count[0]; A.Silt = Set; A.Initial = 0; A.RandomSeed = Seed; A.FrameIndex = Frames;
		A.Time = float(Clock); A.Dt = float(Tick); A.Fraction = float(Remainder * Tick); A.DisplayDelta = float(F.Delta);
		A.Weight = F.Weight; A.Impulse = F.Impulse;
		A.Key = FVector4f(FMath::Cos(Azimuth) * FMath::Cos(Elevation), FMath::Sin(Azimuth) * FMath::Cos(Elevation), -FMath::Sin(Elevation), Azimuth);
		A.View = FVector4f(F.CameraDistance, F.FocalRatio * FMath::Min(float(Out.X), Out.Y * 16.f / 9.f), Jitter.X, Jitter.Y);
		A.OutSize = Out; A.GrainSize = F.GrainSize; A.MacroNormalBlend = F.MacroNormalBlend;
		// Scaled so that 1 blocks nearly all light behind one packed skin.
		A.ShadowDensity = F.ShadowDensity * 26.f;
		A.ContactShadow = F.ContactShadow; A.BedLuminance = F.BedLuminance; A.Exposure = F.Exposure; A.Sheen = F.Sheen;
		A.NewFrame = F.NewFrame; A.HasHistory = 0; A.Fade = F.Fade; A.Grayscale = F.Grayscale;
		const float Hue = F.Palette >= 0 ? F.Palette : FOceanicChronometer{ F.Clock }.Palette();
		A.Stone = Mineral(Hue, 0); A.Warm = Mineral(Hue, 1); A.Cool = Mineral(Hue, 2); A.Deep = Mineral(Hue, 3);
		A.LinearSampler = TStaticSamplerState<SF_Trilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
		A.WaterSampler = TStaticSamplerState<SF_Trilinear, AM_Wrap, AM_Wrap, AM_Clamp>::GetRHI();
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
		static const TCHAR* Names[] = { TEXT("Water"), TEXT("Divergence"), TEXT("Pressure"), TEXT("Project"), TEXT("Carry"), TEXT("Bathymetry"), TEXT("Seabed"), TEXT("Form"), TEXT("Place"), TEXT("Step"), TEXT("Silt"), TEXT("Deposit"), TEXT("FilterX"), TEXT("FilterY"), TEXT("FilterZ"), TEXT("Halve"), TEXT("Light"), TEXT("Skin"), TEXT("Smooth"), TEXT("Shade"), TEXT("Resolve"), TEXT("Finish"), TEXT("ReadWater"), TEXT("ReadBed"), TEXT("ReadGrains"), TEXT("ReadImage"), TEXT("Veil") };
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

	auto Plane = [&](FIntPoint Size, EPixelFormat Format, const TCHAR* Name)
	{
		return Graph.CreateTexture(FRDGTextureDesc::Create2D(Size, Format, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), Name);
	};
	auto Solid = [&](const TCHAR* Name)
	{
		return Graph.CreateTexture(FRDGTextureDesc::Create3D(FormSize, PF_FloatRGBA, FClearValueBinding::None, TexCreate_ShaderResource | TexCreate_UAV), Name);
	};
	const FIntVector FormGroups = FormSize / 4;
	const FIntVector BedGroups = FComputeShaderUtils::GetGroupCount(BedSize, FIntPoint(8, 8));

	FRDGTextureRef WaterTex, PressTex, CarryTex, FormTex, BathyTex, BedTex;
	FRDGBufferRef Grain[2] = {}, Home[2] = {};
	const int32 Sets = Count[1] > 0 ? 2 : 1;
	// The seabed also steers the water, so it is kept up to date in both epochs.
	auto MakeBed = [&]()
	{
		auto* P = Make();
		P->Bathymetry = BathyTex; P->Carried = CarryTex; P->Water = WaterTex; P->Out4 = Graph.CreateUAV(BedTex = Plane(BedSize, PF_A32B32G32R32F, TEXT("Tidal.Seabed")));
		Run(TSeabed, P, BedGroups);
	};
	// The stone moves far less than a cell in a tick, and a full pass over it is the longest of all. So it is refreshed in four slabs,
	// one owed for each tick and paid on the next displayed frame that has no tick of its own.
	constexpr int32 Slabs = 4;
	auto MakeForm = [&](bool bWhole)
	{
		if (bWhole) FormTex = Solid(TEXT("Tidal.Form"));
		const int32 Deep = FormGroups.Z / Slabs;
		auto* P = Make();
		P->Common.Stride = bWhole ? 0 : int32(Slab++ % Slabs) * Deep * 4; // the first layer of the slab
		P->Carried = CarryTex; P->Out3x4 = Graph.CreateUAV(FormTex);
		Run(TForm, P, bWhole ? FormGroups : FIntVector(FormGroups.X, FormGroups.Y, Deep));
		bSlabOwed = false;
	};
	if (bReset)
	{
		AddClearUAVPass(Graph, Graph.CreateUAV(WaterTex = Volume(Cube, PF_FloatRGBA, TEXT("Tidal.Water"))), FVector4f(0, 0, 0, 0));
		AddClearUAVPass(Graph, Graph.CreateUAV(PressTex = Volume(Cube, PF_R32_FLOAT, TEXT("Tidal.Pressure"))), 0.f);
		AddClearUAVPass(Graph, Graph.CreateUAV(CarryTex = Volume(Cube, PF_FloatRGBA, TEXT("Tidal.Carried"))), FVector4f(0, 0, 0, 0));
		auto* Blank = Plane(BedSize, PF_G32R32F, TEXT("Tidal.Bathymetry"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Blank), 0.f);
		auto* P = Make();
		P->Common.Initial = 1; P->Bathymetry = Blank; P->Carried = CarryTex;
		P->Out2 = Graph.CreateUAV(BathyTex = Plane(BedSize, PF_G32R32F, TEXT("Tidal.Bathymetry")));
		Run(TBathymetry, P, BedGroups);
		MakeBed();
		MakeForm(true);
	}
	else
	{
		WaterTex = Graph.RegisterExternalTexture(Water); PressTex = Graph.RegisterExternalTexture(Pressure); CarryTex = Graph.RegisterExternalTexture(Carried);
		FormTex = Graph.RegisterExternalTexture(Form); BathyTex = Graph.RegisterExternalTexture(Bathymetry); BedTex = Graph.RegisterExternalTexture(Seabed);
	}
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
		P->Form = FormTex; P->GrainsOut = Graph.CreateUAV(Grain[Set]); P->HomesOut = Graph.CreateUAV(Home[Set]);
		Run(TPlace, P, PerGrain(Set));
	}
	auto MoveGrains = [&](bool bInitial)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalGrains, "Tidal.Grains");
		for (int32 Set = 0; Set < Sets; ++Set)
		{
			auto* P = Make(Set);
			P->Common.Initial = bInitial;
			P->Water = WaterTex; P->Carried = CarryTex; P->Form = FormTex; P->Seabed = BedTex;
			P->GrainsOut = Graph.CreateUAV(Grain[Set]);
			if (!Set) P->HomesOut = Graph.CreateUAV(Home[Set]);
			// While the forms change, smoke rises from the grains that are on their way.
			else { P->Grains = Graph.CreateSRV(Grain[0]); P->Homes = Graph.CreateSRV(Home[0]); }
			Run(Set ? TSilt : TStep, P, PerGrain(Set));
		}
	};
	if (bReset) MoveGrains(true);

	Remainder += F.Delta / Tick;
	const int32 Steps = FMath::Min(4, int32(Remainder));
	// A stall is dropped, not caught up: the water has to live through every step.
	Remainder = FMath::Fmod(Remainder - Steps, 1.0);
	for (int32 I = 0; I < Steps; ++I)
	{
		Clock += Tick;
		Tell();
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMTidalWater, "Tidal.Water");
			auto* P = Make();
			auto* Pushed = Volume(Cube, PF_FloatRGBA, TEXT("Tidal.Water"));
			P->Water = WaterTex; P->Bathymetry = BathyTex; P->Out3x4 = Graph.CreateUAV(Pushed);
			Run(TWater, P, Cells(Cube));
			auto* Div = Volume(Cube, PF_R32_FLOAT, TEXT("Tidal.Divergence"));
			P = Make(); P->Water = Pushed; P->Scalar = Graph.CreateUAV(Div);
			Run(TDivergence, P, Cells(Cube));
			for (int32 K = 0; K < 14; ++K)
			{
				P = Make(); P->Pressure = PressTex; P->Divergence = Div;
				P->Scalar = Graph.CreateUAV(PressTex = Volume(Cube, PF_R32_FLOAT, TEXT("Tidal.Pressure")));
				Run(TPressure, P, Cells(Cube));
			}
			P = Make(); P->Water = Pushed; P->Pressure = PressTex;
			P->Out3x4 = Graph.CreateUAV(WaterTex = Volume(Cube, PF_FloatRGBA, TEXT("Tidal.Water")));
			Run(TProject, P, Cells(Cube));
			P = Make(); P->Water = WaterTex; P->Carried = CarryTex;
			P->Out3x4 = Graph.CreateUAV(CarryTex = Volume(Cube, PF_FloatRGBA, TEXT("Tidal.Carried")));
			Run(TCarry, P, Cells(Cube));
		}
		{
			RDG_EVENT_SCOPE_STAT(Graph, OMTidalForms, "Tidal.Forms");
			auto* P = Make();
			P->Bathymetry = BathyTex; P->Carried = CarryTex;
			P->Out2 = Graph.CreateUAV(BathyTex = Plane(BedSize, PF_G32R32F, TEXT("Tidal.Bathymetry")));
			Run(TBathymetry, P, BedGroups);
			MakeBed();
			if (bSlabOwed) MakeForm(false);
			bSlabOwed = true;
		}
		MoveGrains(false);
		++Frames;
	}
	if (!Steps && bSlabOwed)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalForms, "Tidal.Forms");
		MakeForm(false);
	}
	Graph.QueueTextureExtraction(WaterTex, &Water); Graph.QueueTextureExtraction(PressTex, &Pressure); Graph.QueueTextureExtraction(CarryTex, &Carried);
	Graph.QueueTextureExtraction(FormTex, &Form); Graph.QueueTextureExtraction(BathyTex, &Bathymetry); Graph.QueueTextureExtraction(BedTex, &Seabed);
	// Counted on the card and copied back without waiting. The ear and the soak test read these.
	FRDGBufferRef Tally = nullptr;
	const bool bRead = F.Measure > 1 || (F.Measure == 1 && Steps > 0);
	auto Read = [&](ETidalStage Stage, FTidalCS::FParameters* P, FIntVector Groups) { P->Tally = Graph.CreateUAV(Tally); Run(Stage, P, Groups); };
	if (bRead)
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalTelemetry, "Tidal.Telemetry");
		Tally = Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), FTidalTelemetry::Slots), TEXT("Tidal.Tally"));
		AddClearUAVPass(Graph, Graph.CreateUAV(Tally), 0u);
		auto* P = Make(); P->Water = WaterTex; P->Pressure = PressTex; P->Carried = CarryTex;
		Read(TReadWater, P, FIntVector(Cube / 16));
		P = Make(); P->Bathymetry = BathyTex; P->Seabed = BedTex;
		Read(TReadBed, P, FIntVector(BedSize.X / 32, BedSize.Y / 32, 1));
		for (int32 Set = 0; F.Measure > 1 && Set < Sets; ++Set)
		{
			P = Make(Set); P->Grains = Graph.CreateSRV(Grain[Set]);
			Read(TReadGrains, P, FComputeShaderUtils::GetGroupCount(Count[Set], 1024));
		}
	}
	auto Send = [&]()
	{
		if (!bRead) return;
		FTidalReading Now;
		Now.Clock = Clock; Now.Weight = F.Weight; Now.Stir = G.Stir; Now.Rift = Open; Now.Crest = Sea.Crest * (1.f - F.Weight); Now.bStrict = F.Measure > 1;
		Telemetry.Ask(Graph, Tally, Now, Out, Count[0]);
	};
	if (F.bSkipImage)
	{
		Send();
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
			if (Axis == 2) { P->Form = FormTex; P->Seabed = BedTex; }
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
	// Silt is drawn twice: Shrink 1 draws the grit at full size, and 3 the smoke at a third of it.
	auto Draw = [&](int32 Set, FTidalDraw* P, FRHIBlendState* Blend, FRHIDepthStencilState* DepthState, int32 Shrink = 1)
	{
		Common(P->Common, Set);
		P->Common.Stride = Shrink;
		P->Common.OutSize = FIntPoint::DivideAndRoundUp(Out, Shrink);
		P->Common.View.Y /= Shrink;
		P->Grains = Graph.CreateSRV(Grain[Set]);
		Graph.AddPass(RDG_EVENT_NAME("Tidal.Draw%s", Shrink > 1 ? TEXT("Smoke") : Set ? TEXT("Silt") : TEXT("Grains")), P, ERDGPassFlags::Raster,
			[P, Set, Size = P->Common.OutSize, Shaders, Blend, DepthState, N = Count[Set]](FRHICommandList& Cmd)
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
				Cmd.SetViewport(0, 0, 0, Size.X, Size.Y, 1);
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
	FRDGTextureRef Skin;
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalSkin, "Tidal.Skin");
		const FIntPoint Half = FIntPoint::DivideAndRoundUp(Out, 2);
		const FIntVector HalfGroups = FComputeShaderUtils::GetGroupCount(Half, FIntPoint(8, 8));
		auto* P = Make();
		P->SceneZ = Depth; P->Out1 = Graph.CreateUAV(Skin = Plane(Half, PF_R32_FLOAT, TEXT("Tidal.Skin")));
		Run(TSkin, P, HalfGroups);
		for (int32 Stride : { 1, 2, 3 })
		{
			P = Make(); P->Common.Stride = Stride; P->SkinZ = Skin;
			P->Out1 = Graph.CreateUAV(Skin = Plane(Half, PF_R32_FLOAT, TEXT("Tidal.Skin")));
			Run(TSmooth, P, HalfGroups);
		}
	}
	auto* Lit = Picture(PF_FloatRGBA, TexCreate_UAV, TEXT("Tidal.Lit"));
	{
		RDG_EVENT_SCOPE_STAT(Graph, OMTidalShade, "Tidal.Shade");
		auto* P = Make();
		P->GBufferA = A; P->GBufferB = B; P->GBufferC = C; P->SceneZ = Depth; P->SkinZ = Skin;
		P->Density = Dense; P->Density4 = Dense4; P->LightVolume = LightTex; P->Form = FormTex; P->Seabed = BedTex; P->Out4 = Graph.CreateUAV(Lit);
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
		auto* Smoke = Graph.CreateTexture(FRDGTextureDesc::Create2D(FIntPoint::DivideAndRoundUp(Out, 3), PF_FloatRGBA, FClearValueBinding::Transparent, TexCreate_ShaderResource | TexCreate_RenderTargetable), TEXT("Tidal.Smoke"));
		auto* P = Graph.AllocParameters<FTidalDraw>();
		P->LightVolume = LightTex; P->SceneZ = Depth;
		P->RenderTargets[0] = FRenderTargetBinding(Smoke, ERenderTargetLoadAction::EClear);
		Draw(1, P, TStaticBlendState<CW_RGBA, BO_Add, BF_One, BF_InverseSourceAlpha, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI(), TStaticDepthStencilState<false, CF_Always>::GetRHI(), 3);
		Shown = Picture(PF_FloatRGBA, TexCreate_RenderTargetable | TexCreate_UAV, TEXT("Tidal.WithSilt"));
		auto* V = Make();
		V->Lit = Kept; V->History = Smoke; V->SceneZ = Depth; V->Out4 = Graph.CreateUAV(Shown);
		Run(TVeil, V, Screen);
		P = Graph.AllocParameters<FTidalDraw>();
		P->LightVolume = LightTex; P->SceneZ = Depth;
		P->RenderTargets[0] = FRenderTargetBinding(Shown, ERenderTargetLoadAction::ELoad);
		Draw(1, P, TStaticBlendState<CW_RGB, BO_Add, BF_One, BF_InverseSourceAlpha>::GetRHI(), TStaticDepthStencilState<false, CF_Always>::GetRHI());
	}
	auto* P = Make();
	P->Lit = Shown; P->Out4 = Graph.CreateUAV(Target);
	Run(TFinish, P, Screen);
	if (F.Measure > 1)
	{
		P = Make(); P->Lit = Target;
		Read(TReadImage, P, FComputeShaderUtils::GetGroupCount(Out, FIntPoint(32, 32)));
	}
	Send();
}
