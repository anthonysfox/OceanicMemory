#include "Basalt.h"
#include "BasaltRender.h"
#include "Nocturne.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderGraphBuilder.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsApplication.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
TAutoConsoleVariable<float> KeyVar(TEXT("r.Basalt.Key"), 11.f, TEXT("v3: strength of the raking light."));
TAutoConsoleVariable<float> FillVar(TEXT("r.Basalt.Fill"), 1.3f, TEXT("v3: light of the surrounding water, 0-4."));
TAutoConsoleVariable<float> RimVar(TEXT("r.Basalt.Rim"), 1.f, TEXT("v3: cold light from behind, 0-4."));
TAutoConsoleVariable<float> RichVar(TEXT("r.Basalt.Strata"), 1.25f, TEXT("v3: richness of the mineral beds, 0-3."));
TAutoConsoleVariable<float> StoneVar(TEXT("r.Basalt.Stone"), .036f, TEXT("v3: albedo of the crust."));
TAutoConsoleVariable<float> ReliefVar(TEXT("r.Basalt.Relief"), 2.1f, TEXT("v3: strength of the fine surface normals."));
TAutoConsoleVariable<float> GritVar(TEXT("r.Basalt.Grit"), 1.f, TEXT("v3: mineral flecks, 0-1."));
TAutoConsoleVariable<float> AshVar(TEXT("r.Basalt.Ash"), 1.f, TEXT("v3: ash, 0-1."));
TAutoConsoleVariable<int32> ShardVar(TEXT("r.Basalt.Shards"), 480, TEXT("v3: tumbling rock fragments, 0-800. Read at the start."));
TAutoConsoleVariable<float> SwirlVar(TEXT("r.Basalt.Swirl"), 1.f, TEXT("v3: strength of the eddies in the melt, 0-3."));

constexpr double PaletteSeconds = 13007;
const FRotator Gaze(-33.f, 0, 0);
constexpr float MonoAway = 1660, SlabAt = 1800, SlabAway = 2790;

float Dice(uint32 Seed, int32 A, int32 B) { return FRandomStream(int32(HashCombineFast(HashCombineFast(GetTypeHash(Seed), GetTypeHash(A)), GetTypeHash(B)))).GetFraction(); }
FVector Dice3(uint32 Seed, int32 A, int32 B) { return FVector(Dice(Seed, A, B), Dice(Seed, A, B + 1), Dice(Seed, A, B + 2)); }
float Ease(float A, float B, float X) { return FMath::SmoothStep(A, B, X); }

FVector3f Lab(uint32 Hex)
{
	const FLinearColor C(FColor((Hex >> 16) & 255, (Hex >> 8) & 255, Hex & 255));
	const float L = FMath::Pow(.4122214708f * C.R + .5363325363f * C.G + .0514459929f * C.B, 1 / 3.f), M = FMath::Pow(.2119034982f * C.R + .6806995451f * C.G + .1073969566f * C.B, 1 / 3.f), S = FMath::Pow(.0883024619f * C.R + .2817188376f * C.G + .6299787005f * C.B, 1 / 3.f);
	return FVector3f(.2104542553f * L + .7936177850f * M - .0040720468f * S, 1.9779984951f * L - 2.4285922050f * M + .4505937099f * S, .0259040371f * L + .7827717662f * M - .8086757660f * S);
}
FLinearColor Unlab(FVector3f C)
{
	const float L = FMath::Cube(C.X + .3963377774f * C.Y + .2158037573f * C.Z), M = FMath::Cube(C.X - .1055613458f * C.Y - .0638541728f * C.Z), S = FMath::Cube(C.X - .0894841775f * C.Y - 1.2914855480f * C.Z);
	return FLinearColor(FMath::Max(0.f, 4.0767416621f * L - 3.3077115913f * M + .2309699292f * S), FMath::Max(0.f, -1.2684380046f * L + 2.6097574011f * M - .3413193965f * S), FMath::Max(0.f, -.0041960863f * L - .7034186147f * M + 1.7076147010f * S));
}
// Amber, copper, teal. Hot springs leave each of these pairs. The first is where every viewing begins.
constexpr uint32 Minerals[4][3] = { { 0xE88C1A, 0x9A3E16, 0x107A76 }, { 0xD08A6C, 0xA04A3E, 0x3C5C96 }, { 0xD9B84A, 0x94702A, 0x3FA37C }, { 0xD4743E, 0x8F4826, 0x1D7A98 } };
FLinearColor Mineral(double T, int32 Which)
{
	// The opening pair holds for about twenty minutes before the first change begins.
	const double At = FMath::Fmod(T / PaletteSeconds, 1.0) * 4.0;
	const int32 A = int32(At) % 4, B = (A + 1) % 4;
	return Unlab(FMath::Lerp(Lab(Minerals[A][Which]), Lab(Minerals[B][Which]), Ease(.38f, 1.f, float(FMath::Frac(At)))));
}
}

// Names the window message a long frame was stuck on. In v2.1 a few frames took 40-209 ms inside the Windows message pump
// while the graphics card was idle. That time belongs to whoever sent the message, so the log has to say which one it was.
class FBasaltPumpWatch
#if PLATFORM_WINDOWS
	: public IWindowsMessageHandler
#endif
{
public:
	double Last = 0, Longest = 0; uint32 After = 0, Seen = 0; int32 Count = 0;
#if PLATFORM_WINDOWS
	static FWindowsApplication* App() { return FSlateApplication::IsInitialized() ? static_cast<FWindowsApplication*>(FSlateApplication::Get().GetPlatformApplication().Get()) : nullptr; }
	FBasaltPumpWatch() { if (auto* A = App()) A->AddMessageHandler(*this); }
	virtual ~FBasaltPumpWatch() { if (auto* A = App()) A->RemoveMessageHandler(*this); }
	virtual bool ProcessMessage(HWND, uint32 Message, WPARAM, LPARAM, int32&) override
	{
		if (!IsInGameThread()) return false;
		const double Now = FPlatformTime::Seconds();
		if (Last > 0 && Now - Last > Longest) { Longest = Now - Last; After = Seen; }
		Last = Now; Seen = Message; ++Count;
		return false;
	}
#endif
	void Frame(double Took)
	{
		if (Took > .030 && Took < 2) UE_LOG(LogTemp, Display, TEXT("v3: a frame took %.1f ms. %d window messages, the longest wait %.1f ms after message 0x%04X, the last one 0x%04X"), Took * 1000, Count, Longest * 1000, After, Seen);
		Last = Longest = 0; After = Seen = 0; Count = 0;
	}
};

ABasaltStage::ABasaltStage()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMeshComponent* ABasaltStage::Piece(const TCHAR* Name, USceneComponent* Parent)
{
	auto* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/OceanicV3/%s.%s"), Name, Name));
	if (!Mesh) return nullptr;
	auto* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetupAttachment(Parent);
	C->RegisterComponent();
	return C;
}

bool ABasaltStage::Load()
{
	const FString Folder = FPaths::ProjectContentDir() / TEXT("OceanicV3");
	FString Text;
	TArray<TSharedPtr<FJsonValue>> Pieces;
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToString(Text, *(Folder / TEXT("Chunks.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Pieces) || !FFileHelper::LoadFileToArray(Bytes, *(Folder / TEXT("Emitters.bin")))) return false;
	for (const auto& P : Pieces)
	{
		auto Read = [&](const TCHAR* Name) { const auto& A = P->AsObject()->GetArrayField(Name); return FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber()); };
		Layout.Add({ Read(TEXT("centre")), Read(TEXT("site")) });
	}
	State->EmitterData.SetNumUninitialized(Bytes.Num() / sizeof(FVector4f));
	FMemory::Memcpy(State->EmitterData.GetData(), Bytes.GetData(), State->EmitterData.Num() * sizeof(FVector4f));
	Walls.SetNum(Layout.Num());
	for (int32 I = 0; I + 1 < State->EmitterData.Num(); I += 2) Walls[FMath::Clamp(int32(State->EmitterData[I + 1].W + .5f), 0, Layout.Num() - 1)].Append({ State->EmitterData[I], State->EmitterData[I + 1] });
	for (int32 I = 0; I < Layout.Num(); ++I) { auto* C = Piece(*FString::Printf(TEXT("Chunk%02d"), I), RootComponent); if (!C) return false; Rock.Add(C); }
	Bed = NewObject<USceneComponent>(this); Bed->SetMobility(EComponentMobility::Movable); Bed->SetupAttachment(RootComponent); Bed->RegisterComponent();
	for (int32 A = 0; A < 4; ++A) for (int32 B = 0; B < 3; ++B) { auto* C = Piece(*FString::Printf(TEXT("Slab%d%d"), A, B), Bed); if (!C) return false; Slab.Add(C); }
	if (!(Melt = Piece(TEXT("Melt"), Bed))) return false;
	Melt->SetCastShadow(false);
	Shared = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/OceanicV3/MPC_Basalt.MPC_Basalt"));
	auto* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OceanicV3/M_ReliefMagma.M_ReliefMagma"));
	FlowImage = LoadObject<UTexture2D>(nullptr, TEXT("/Game/OceanicV3/T_Flow.T_Flow"));
	WispImage = LoadObject<UTexture2D>(nullptr, TEXT("/Game/OceanicV3/T_Wisps.T_Wisps"));
	if (!Shared || !Surface || !FlowImage || !WispImage) return false;
	StateImage = NewObject<UTextureRenderTarget2D>(this);
	StateImage->bCanCreateUAV = true; StateImage->AddressX = TA_Clamp; StateImage->AddressY = TA_Clamp; StateImage->Filter = TF_Bilinear; StateImage->ClearColor = FLinearColor::Transparent;
	StateImage->InitCustomFormat(1152, 684, PF_FloatRGBA, true);
	StateImage->UpdateResourceImmediate(true);
	auto* Live = UMaterialInstanceDynamic::Create(Surface, this);
	Live->SetTextureParameterValue(TEXT("State"), StateImage);
	Melt->SetMaterial(0, Live);
	const int32 Each = FMath::Clamp(ShardVar.GetValueOnGameThread(), 0, 800) / 8;
	for (int32 K = 0; K < 8 && Each > 0; ++K)
	{
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/OceanicV3/Shard%02d.Shard%02d"), K, K));
		if (!Mesh) return false;
		auto* C = NewObject<UInstancedStaticMeshComponent>(this);
		C->SetMobility(EComponentMobility::Movable); C->SetStaticMesh(Mesh); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetupAttachment(RootComponent); C->RegisterComponent();
		TArray<FTransform> Start; Start.Init(FTransform(FQuat::Identity, FVector(0, 0, -100000), FVector(.001)), Each);
		C->AddInstances(Start, false, true);
		Shards.Add(C);
	}
	return true;
}

void ABasaltStage::BeginPlay()
{
	Super::BeginPlay();
	State = MakeShared<FBasaltShared, ESPMode::ThreadSafe>();
	bReview = FParse::Param(FCommandLine::Get(), TEXT("CurrentReview"));
	bProfile = FParse::Param(FCommandLine::Get(), TEXT("CurrentProfile"));
	auto Sun = [&](bool bShadow)
	{
		auto* L = NewObject<UDirectionalLightComponent>(this);
		L->SetMobility(EComponentMobility::Movable); L->SetupAttachment(RootComponent);
		L->CastShadows = bShadow; L->bAtmosphereSunLight = false; L->bUseTemperature = false; L->SpecularScale = bShadow ? 1.f : .5f;
		L->DynamicShadowDistanceMovableLight = 9000; L->DynamicShadowCascades = 4; L->LightSourceAngle = bShadow ? .6f : 4.f; L->ContactShadowLength = 0; L->ForwardShadingPriority = bShadow ? 1 : 0;
		L->RegisterComponent();
		return L;
	};
	Key = Sun(true); Rim = Sun(false); Wash = Sun(false);
	bReady = Load();
	if (!bReady)
	{
		UE_LOG(LogTemp, Error, TEXT("v3: the rock has not been carved yet. Run  LivingCurrent.cmd v3assets  once."));
		return;
	}
	if (!bReview) Pump = MakeShared<FBasaltPumpWatch>();
	View = FSceneViewExtensions::NewExtension<FBasaltView>(State.ToSharedRef(), GetWorld());
}

void ABasaltStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Music) Music->Stop();
	FlushRenderingCommands();
	Pump.Reset();
	View.Reset();
	ENQUEUE_RENDER_COMMAND(ReleaseBasalt)([Keep = MoveTemp(State)](FRHICommandListImmediate&) mutable { Keep.Reset(); });
	Super::EndPlay(Reason);
}

FBasaltPose ABasaltStage::Pose(double T, float W) const
{
	FBasaltPose P;
	const uint32 Seed = 71;
	const FTidalGesture G = FTidalGesture::At(T, Seed);
	const int32 N = Layout.Num();
	// The body turns, leans and settles over 1877 s and 3613 s. The two never line up the same way twice within a lifetime.
	auto Turned = [](double At)
	{
		const double A = (At - 60) / FOceanicChronometer::RegimeSeconds * UE_DOUBLE_TWO_PI, B = (At - 60) / FOceanicChronometer::EpochSeconds * UE_DOUBLE_TWO_PI;
		return FRotator(5.0 * FMath::Sin(B + A) - 1.0, -52 * FMath::Sin(A) + 74 * (FMath::Cos(A) - 1) + 12 * FMath::Sin(B) + 1, 7.0 * FMath::Sin(A - .4 * B) + 2.0);
	};
	P.Cluster = Turned(T).Quaternion();
	P.Gesture = G.Index;
	// The canyon runs away from the viewer and to the right, whichever way the body is turned by then. Its walls are the seams nearest that line.
	double Start = T - G.Age;
	const double Facing = FMath::DegreesToRadians(Turned(Start + 80).Yaw);
	const bool bFirst = G.Index <= 0;
	const double Angle = bFirst ? 2.0944 : 2.06 - Facing + FMath::DegreesToRadians(FMath::Lerp(-15.f, 15.f, Dice(Seed, G.Index, 41)));
	const FVector Across(FMath::Cos(Angle), FMath::Sin(Angle), 0), Along(-Across.Y, Across.X, 0);
	TArray<TPair<double, int32>> Order;
	for (int32 K = 0; K < N; ++K) Order.Add({ Layout[K].Site | Across, K });
	Order.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	int32 Cut = N / 2; double Best = -1;
	for (int32 I = N / 2 - 2; I <= N / 2 + 2; ++I) { const double Gap = (Order[I].Key - Order[I - 1].Key) * (1 - .12 * FMath::Abs(I - N / 2)); if (Gap > Best) { Best = Gap; Cut = I; } }
	const double Plane = (Order[Cut].Key + Order[Cut - 1].Key) * .5;
	FVector Half[2] = { FVector::ZeroVector, FVector::ZeroVector }; int32 Many[2] = { 0, 0 };
	for (const FChunk& C : Layout) { const int32 S = (C.Site | Across) > Plane; Half[S] += C.Centre; ++Many[S]; }
	for (int32 S = 0; S < 2; ++S) Half[S] /= FMath::Max(1, Many[S]);

	P.PlaneN = P.Cluster.RotateVector(Across); P.PlaneD = Plane;
	P.Rift = G.Rift * Ease(.55f, .95f, W); P.RiftSpeed = G.RiftSpeed * W;
	// First it only strains: seams everywhere open a finger's width. Then one of them gives way.
	const float Strain = Ease(0, .22f, P.Rift), Open = P.Rift * P.Rift * (3 - 2 * P.Rift);
	P.Spread = 1 - W;
	const float Apart = P.Spread;
	for (int32 K = 0; K < N; ++K)
	{
		const FChunk& C = Layout[K];
		const int32 S = (C.Site | Across) > Plane; const double Sign = S ? 1 : -1;
		const FVector Out = (C.Centre * FVector(1, 1, .5)).GetSafeNormal();
		// Halves draw apart, lean back from each other, and open a little wider at the near end.
		FVector At = C.Centre;
		const FQuat Lean = FQuat(Along, -Sign * FMath::DegreesToRadians(8.5 * Open)) * FQuat(FVector::UpVector, Sign * FMath::DegreesToRadians(-4.5 * Open));
		const FVector Hinge = Half[S] * FVector(1, 1, 0) + FVector(0, 0, -210);
		At = Hinge + Lean.RotateVector(At - Hinge) + Across * Sign * (128 * Open + 3 * Strain);
		At += (C.Centre - Half[S]) * (.003 * Strain + .004 * Open);
		// Each block also has its own slow way of sitting, so the outline is never the same from hour to hour.
		const double Slow = T / FOceanicChronometer::RegimeSeconds * UE_DOUBLE_TWO_PI * (1 + .13 * (K % 5)) + K * 2.1, Slower = T / FOceanicChronometer::EpochSeconds * UE_DOUBLE_TWO_PI + K * 1.3;
		const double Loose = FMath::Pow(.5 + .5 * FMath::Sin(Slower - K * 1.3 + 2.4 * (K % 7) - 1.6), 6.0);
		At += Out * (.2 + 1.2 * FMath::Max(0.0, FMath::Sin(Slow)) + 18 * Loose) + FVector(0, 0, 9 * Loose * FMath::Sin(Slow));
		FQuat Own = Lean * FQuat((Dice3(Seed, K, 60) * 2 - FVector(1)).GetSafeNormal(), FMath::DegreesToRadians(1.6 * Open * (Dice(Seed, K, 63) - .3) + 2.6 * Loose));
		// Coming apart: every seam gives, and each block drifts clear of the line of sight, turning as it goes.
		if (Apart > 0)
		{
			const FVector WorldOut = P.Cluster.RotateVector(C.Centre);
			const FVector Ahead = Gaze.Vector(), Side = (WorldOut - Ahead * (WorldOut | Ahead));
			const float Late = Ease(0, 1, FMath::Clamp((Apart - .10f * Dice(Seed, K, 70)) / .90f, 0.f, 1.f));
			const float First = Ease(0, .30f, Apart);
			const FVector Drift = Side * (.34 * First + 1.9 * Late * Late) + Side.GetSafeNormal() * (60 * First + 1500 * FMath::Pow(Late, 2.2f)) - Ahead * (260 * Late * (Dice(Seed, K, 71) - .2));
			At += P.Cluster.UnrotateVector(Drift);
			Own = FQuat((Dice3(Seed, K, 72) * 2 - FVector(1)).GetSafeNormal(), (.35 * First + 2.1 * Late) * (.5 + Dice(Seed, K, 75))) * Own;
		}
		P.Chunks.Add(FTransform(P.Cluster * Own, P.Cluster.RotateVector(At) + FVector(0, 0, 5 * FMath::Sin(T / 47.0))));
		const FVector Push = Own.UnrotateVector(Across * Sign);
		P.Sides.Add(FVector4f(FVector3f(Push), float(FMath::Abs((C.Centre | Across) - Plane))));
	}
	return P;
}

// How freely the rift sheds at a moment. Hardest while it tears, a trickle while it stands open, nothing once it is closing.
float ABasaltStage::Shedding(double T, float W) const
{
	const FTidalGesture G = FTidalGesture::At(T, 71);
	const float Rift = G.Rift * Ease(.55f, .95f, W);
	const float Tear = Ease(.03f, .30f, Rift) * (.30f + .70f * FMath::Clamp(G.RiftSpeed * 1.4f, 0.f, 1.f)) * (1 - G.Heal);
	const float Break = Ease(0.f, .10f, 1 - W) * (1 - Ease(.42f, .72f, 1 - W)) * .55f;
	return FMath::Clamp(FMath::Max(Tear, Break), 0.f, 1.f);
}

void ABasaltStage::Tumble(const FBasaltPose& Now)
{
	const uint32 Seed = 71;
	const float W = 1 - Now.Spread;
	for (int32 K = 0; K < Shards.Num(); ++K)
	{
		const int32 Count = Shards[K]->GetInstanceCount();
		Placed.SetNum(Count, EAllowShrinking::No);
		for (int32 I = 0; I < Count; ++I)
		{
			const int32 Id = K * 1000 + I;
			FTransform& X = Placed[I];
			X = FTransform(FQuat::Identity, FVector(0, 0, -100000), FVector(.001));
			// The larger pieces hang in the rift for minutes. The small ones come and go.
			const float Rank = Dice(Seed, Id, 1), Life = FMath::Lerp(24.f, 70.f, Rank);
			const double Turn = Clock / Life + Dice(Seed, Id, 2);
			const int32 Round = FMath::FloorToInt32(Turn);
			const float Age = float(Turn - Round) * Life, Rest = Life - Age;
			const int32 Draw = Id * 911 + Round * 13;
			if (Dice(Seed, Draw, 3) > .45f + 1.1f * Shedding(Clock - Age, W)) continue;
			const float Alive = Ease(.06f, .30f, FMath::Max(Now.Rift, Ease(0.f, .1f, Now.Spread) * (1 - Ease(.45f, .7f, Now.Spread))));
			if (Alive <= 0) continue;
			for (int32 Try = 0; Try < 7; ++Try)
			{
				const int32 C = FMath::Min(Walls.Num() - 1, int32(Dice(Seed, Draw, 10 + Try) * Walls.Num()));
				const int32 E = FMath::Min(Walls[C].Num() / 2 - 1, int32(Dice(Seed, Draw, 20 + Try) * Walls[C].Num() / 2)) * 2;
				const FVector4f A = Walls[C][E], B = Walls[C][E + 1];
				if (-(B.X * Now.Sides[C].X + B.Y * Now.Sides[C].Y + B.Z * Now.Sides[C].Z) < .45f) continue;
				const FVector From = Now.Chunks[C].TransformPosition(FVector(A.X, A.Y, A.Z));
				if (Now.Spread < .02f && FMath::Abs((From | Now.PlaneN) - Now.PlaneD) > 95 + 135 * Now.Rift) continue;
				const FVector Normal = Now.Chunks[C].TransformVectorNoScale(FVector(B.X, B.Y, B.Z));
				const float Size = FMath::Lerp(.035f, .36f, FMath::Pow(Dice(Seed, Draw, 30), 3.2f));
				const float Slow = FMath::Lerp(1.f, .35f, FMath::Clamp(Size * 5, 0.f, 1.f));
				const FVector Wander = (Dice3(Seed, Draw, 31) * 2 - FVector(1)) * 1.3 * Slow;
				const FVector At = From + Normal * (Size * 70 + FMath::Lerp(12.f, 60.f, Dice(Seed, Draw, 35)) * (1 - FMath::Exp(-Age * .16f))) + Wander * Age - FVector(0, 0, 1) * (.9 * Slow * Age + .02 * Age * Age);
				const FQuat Spin = FQuat((Dice3(Seed, Draw, 36) * 2 - FVector(1)).GetSafeNormal(), 6.28 * Dice(Seed, Draw, 39) + Age * FMath::Lerp(.08f, .5f, Dice(Seed, Draw, 40)) * Slow) * FQuat((Dice3(Seed, Draw, 41) * 2 - FVector(1)).GetSafeNormal(), 6.28 * Dice(Seed, Draw, 44));
				X = FTransform(Spin, At, FVector(Size * Ease(0, 2.5f, Age) * Ease(0, 4, Rest) * Alive + .0005));
				break;
			}
		}
		Shards[K]->BatchUpdateInstancesTransforms(0, Placed, true, true, false);
	}
}

void ABasaltStage::Light(double T, float W, FBasaltFrame& F)
{
	const FVector Ahead = Gaze.Vector(), Right = FVector::RightVector, Up = Ahead ^ Right;
	// The light circles slowly and returns: it leans to either side of where it shows the canyon and the ledges best.
	const float Sway = FMath::Sin(float(FOceanicChronometer{ T }.Key()));
	const FVector Stone = (Right * (.66 + .10 * Sway) + FVector::UpVector * .52 + FVector::ForwardVector * (.02 + .14 * Sway)).GetSafeNormal();
	const FVector Sea = (Right * (-.46 + .30 * Sway) + Up * .76 - Ahead * .40).GetSafeNormal();
	const FVector ToKey = FMath::Lerp(Sea, Stone, W).GetSafeNormal();
	Key->SetWorldRotation((-ToKey).Rotation());
	Key->SetIntensity(KeyVar.GetValueOnGameThread() * FMath::Lerp(1.05f, 1.f, W)); Key->SetLightColor(FLinearColor(1.f, .975f, .94f), false);
	const float Wide = W < .5f ? 1.8f : .6f;
	if (Key->LightSourceAngle != Wide) { Key->LightSourceAngle = Wide; Key->MarkRenderStateDirty(); }
	const FVector ToRim = (-Right * .75 + FVector::UpVector * .25 + Ahead * .62).GetSafeNormal();
	Rim->SetWorldRotation((-ToRim).Rotation()); Rim->SetIntensity(1.5f * RimVar.GetValueOnGameThread() * W); Rim->SetLightColor(FLinearColor(.45f, .72f, 1.f), false);
	const FVector ToWash = (-Ahead * .8 + Up * .5 - Right * .5).GetSafeNormal();
	Wash->SetWorldRotation((-ToWash).Rotation()); Wash->SetIntensity(.55f * FillVar.GetValueOnGameThread() * FMath::Lerp(1.1f, 1.f, W)); Wash->SetLightColor(FLinearColor(.62f, .80f, 1.f), false);
	F.ToKey = FVector3f(ToKey);
	F.Amber = Mineral(T, 0); F.Copper = Mineral(T, 1); F.Teal = Mineral(T, 2);
	if (auto* M = GetWorld()->GetParameterCollectionInstance(Shared))
	{
		M->SetVectorParameterValue(TEXT("Amber"), F.Amber); M->SetVectorParameterValue(TEXT("Copper"), F.Copper); M->SetVectorParameterValue(TEXT("Teal"), F.Teal);
		const float Fill = .11f * FillVar.GetValueOnGameThread();
		M->SetVectorParameterValue(TEXT("Fill"), FLinearColor(.72f * Fill, .92f * Fill, 1.12f * Fill, .8f));
		M->SetVectorParameterValue(TEXT("Rock"), FLinearColor(StoneVar.GetValueOnGameThread(), ReliefVar.GetValueOnGameThread(), RichVar.GetValueOnGameThread() * FMath::Lerp(.72f, 1.f, Ease(.6f, 1.f, W)), W));
		M->SetVectorParameterValue(TEXT("Melt"), FLinearColor(F.Surge, F.Cooling, float(FMath::Fmod(T, 3600.0)), W));
		const FTransform ToBed = Bed->GetComponentTransform();
		const FVector K = ToBed.InverseTransformVectorNoScale(ToKey);
		M->SetVectorParameterValue(TEXT("KeyDir"), FLinearColor(K.X, K.Y, K.Z, 0));
	}
}

bool ABasaltStage::Score()
{
	// -TidalScore=file -TidalFrom=log writes the sound for readings recorded earlier with -TidalLog, then closes. -Stems adds each layer alone.
	FString To, From;
	if (!FParse::Value(FCommandLine::Get(), TEXT("TidalScore="), To) || !FParse::Value(FCommandLine::Get(), TEXT("TidalFrom="), From)) return false;
	TArray<FString> Rows; TArray<FScoreInput> Told;
	FFileHelper::LoadFileToStringArray(Rows, *(FPaths::ProjectSavedDir() / From));
	for (int32 I = 1; I < Rows.Num(); ++I)
	{
		TArray<FString> V;
		if (Rows[I].ParseIntoArray(V, TEXT(",")) < 9) continue;
		FScoreInput S; S.bTide = true; S.Seed = 71; S.Speed = 1; S.Volume = .8f;
		S.Time = FCString::Atod(*V[0]); S.Weight = FCString::Atof(*V[1]); S.Energy = FCString::Atof(*V[5]); S.Shear = FCString::Atof(*V[6]); S.Crest = FCString::Atof(*V[8]);
		Told.Add(S);
	}
	for (int32 Only : { 7, 1, 2, 4 })
	{
		if (!Told.Num() || (Only != 7 && !FParse::Param(FCommandLine::Get(), TEXT("Stems")))) break;
		int32 At = 0;
		const FString Path = FPaths::ProjectSavedDir() / (Only == 7 ? To : FPaths::GetPath(To) / FString::Printf(TEXT("%s_%d.wav"), *FPaths::GetBaseFilename(To), Only));
		const double Began = Told[0].Time, Length = FMath::FloorToDouble(Told.Last().Time - Began + .5);
		const bool bWrote = WriteScore(Path, Length, 0, [&](double T) { while (At + 1 < Told.Num() && Told[At + 1].Time - Began <= T) ++At; FScoreInput S = Told[At]; S.Layers = Only; if (T > Length - 5) S.Volume = 0; return S; });
		UE_LOG(LogTemp, Display, TEXT("Tidal score %s %s"), bWrote ? TEXT("written to") : TEXT("could not be written to"), *Path);
	}
	FPlatformMisc::RequestExit(false);
	return true;
}

void ABasaltStage::Tick(float WorldDelta)
{
	Super::Tick(WorldDelta);
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!bReady) { if (++Frame == 5 && (bReview || bProfile)) FPlatformMisc::RequestExitWithStatus(false, 3); return; }
	if (Frame == 0 && Score()) return;
	if (Pump && Frame > 60) Pump->Frame(FApp::GetDeltaTime());
	static IConsoleVariable* Epoch = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Oceanic.Epoch"));
	auto Pressed = [&](const FKey& K) { return !bReview && Player && Player->WasInputKeyJustPressed(K); };
	if (Pressed(EKeys::One)) Epoch->Set(1, ECVF_SetByConsole);
	if (Pressed(EKeys::Two)) Epoch->Set(2, ECVF_SetByConsole);
	if (Pressed(EKeys::Three)) Epoch->Set(3, ECVF_SetByConsole);
	if (Pressed(EKeys::G)) { static IConsoleVariable* Gray = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Oceanic.Grayscale")); Gray->Set(Gray->GetInt() ? 0 : 1, ECVF_SetByConsole); }
	if (Pressed(EKeys::SpaceBar)) bPaused = !bPaused;
	if (Pressed(EKeys::R)) PulseAt = Clock;
	if (Pressed(EKeys::H)) bOverlay = !bOverlay;
	if (Pressed(EKeys::P) && GEngine) { GEngine->Exec(GetWorld(), TEXT("stat unit")); GEngine->Exec(GetWorld(), TEXT("ProfileGPU")); }

	FTidalFrame Set = FTidalFrame::Read();
	int32 Every = 300, Until = 900, ReviewFps = 30, Burst = 1;
	if (Frame == 0) FParse::Value(FCommandLine::Get(), TEXT("StartAt="), Clock);
	if (bReview)
	{
		FParse::Value(FCommandLine::Get(), TEXT("Every="), Every); FParse::Value(FCommandLine::Get(), TEXT("Until="), Until);
		FParse::Value(FCommandLine::Get(), TEXT("ReviewFps="), ReviewFps); FParse::Value(FCommandLine::Get(), TEXT("Burst="), Burst);
		int32 MorphAt = -1, MorphTo = 2;
		FParse::Value(FCommandLine::Get(), TEXT("MorphAt="), MorphAt); FParse::Value(FCommandLine::Get(), TEXT("MorphTo="), MorphTo);
		if (Frame + 1 == MorphAt) { Epoch->Set(MorphTo, ECVF_SetByConsole); Set.Epoch = MorphTo; }
	}
	++Frame;
	const double Wall = bReview ? 1.0 / FMath::Max(1, ReviewFps) : FMath::Min(.1, double(FApp::GetDeltaTime()));
	const double Delta = bPaused ? 0 : Wall * Set.TimeScale;
	Clock += Delta; Shown += Wall;
	const float Goal = Set.WeightOverride >= 0 ? Set.WeightOverride : Set.Epoch == 1 ? 1.f : Set.Epoch == 2 ? 0.f : FOceanicChronometer{ Clock }.Epoch();
	// A form asked for still arrives as a slow change, never a cut.
	Monolith = Monolith < 0 ? Goal : FMath::FInterpConstantTo(Monolith, Goal, float(Delta), 1.f / FTidalFrame::MorphSeconds());
	const float W = Monolith;

	const FBasaltPose Now = Pose(Clock, W);
	const bool bStone = W > .015f, bSea = W < .985f;
	for (int32 K = 0; K < Rock.Num(); ++K) { Rock[K]->SetVisibility(bStone); if (!bStone) continue; Rock[K]->SetWorldTransform(Now.Chunks[K]);
		// Only a wall that looks into the open rift shows its color. The narrow seams stay dark, until the whole body parts.
		Rock[K]->SetCustomPrimitiveDataVector4(0, FVector4(Now.Sides[K].X, Now.Sides[K].Y, Now.Sides[K].Z, (200 + Now.Sides[K].W) * (1 - Ease(.04f, .3f, Now.Spread)))); }
	for (auto& C : Shards) C->SetVisibility(bStone);
	if (bStone) Tumble(Now);
	for (auto& C : Slab) C->SetVisibility(bSea);
	Melt->SetVisibility(bSea);

	FBasaltFrame F;
	F.Clock = Clock; F.Delta = float(Delta); F.Weight = W; F.Grayscale = Set.Grayscale; F.Exposure = Set.Exposure; F.FrameIndex = Frame; F.Backdrop = 1;
	F.Fade = bReview ? 1.f : Ease(0, 5, float(Shown));
	// The camera moves only while the forms change: forward and down through the parting rock, and back.
	const FVector Ahead = Gaze.Vector(), Right = FVector::RightVector, Up = Ahead ^ Right;
	const float Go = Ease(0, 1, 1 - W);
	const FVector Eye = Ahead * FMath::Lerp(-MonoAway, SlabAt - SlabAway, Go) + Up * (-18 * W) + Right * (6 * FMath::Sin(Clock / 71.0)) + Up * (5 * FMath::Sin(Clock / 53.0));
	Camera->SetActorLocationAndRotation(Eye, Gaze);
	Bed->SetWorldLocationAndRotation(Ahead * SlabAt, FRotationMatrix::MakeFromXY(Right, -Up).ToQuat());
	// The tide has its own clock. A surge wells up in the middle of the picture and runs both ways along the channel.
	const FTidalGesture Sea = FTidalGesture::At(Clock, 71, true);
	const float A = Sea.Age / Sea.Active;
	F.Surge = Ease(0, 9, Sea.Age) * (1 - Ease(Sea.Active - 31, Sea.Active - 9, Sea.Age));
	F.Origin = FMath::Lerp(.40f, .56f, Dice(71, Sea.Index, 51));
	F.Reach = 1.05f * FMath::Pow(Ease(0, 1, FMath::Min(1.f, Sea.Age / 52.f)), .8f) + .02f;
	F.Cooling = Ease(Sea.Active - 33, Sea.Active - 13, Sea.Age) + (1 - Ease(0, 8, Sea.Age));
	F.Cooling = FMath::Clamp(F.Cooling, 0.f, 1.f);
	F.Stir = FMath::Lerp(Sea.Stir, FTidalGesture::At(Clock, 71).Stir, W); F.Swirl = SwirlVar.GetValueOnGameThread() * FMath::Lerp(.8f, 1.25f, FOceanicChronometer{ Clock }.Regime());
	F.Crest = Sea.Crest * (1 - W); F.bMelt = bSea;
	Light(Clock, W, F);
	const float Pulse = Ease(0, 4, float(Clock - PulseAt)) * (1 - Ease(9, 26, float(Clock - PulseAt)));
	F.Swirl *= 1 + Pulse;
	// The bed comes out of the dark as the rock parts.
	F.Fog = Ease(.45f, .97f, W); F.FogDepth = FMath::Lerp(8000.f, 1750.f, Ease(.0f, .5f, W));
	F.Eye = FVector3f(Eye); F.Ahead = FVector3f(Ahead); F.Right = FVector3f(Right); F.Up = FVector3f(Up);
	F.TanHalf = FMath::Tan(FMath::DegreesToRadians(.5f * Camera->GetCameraComponent()->FieldOfView));
	F.Chunks = Rock.Num(); F.Plane = FVector4f(FVector3f(Now.PlaneN), float(Now.PlaneD)); F.PlaneReach = Now.Spread > .02f ? 1e6f : 95 + 135 * Now.Rift;
	for (int32 K = 0; K < Rock.Num(); ++K)
	{
		const FMatrix M = Now.Chunks[K].ToMatrixNoScale();
		for (int32 R = 0; R < 3; ++R) F.Rows[K * 3 + R] = FVector4f(M.M[0][R], M.M[1][R], M.M[2][R], M.M[3][R]);
		F.Side[K] = Now.Sides[K];
	}
	for (int32 I = 0; I < FBasaltFrame::PastSteps; ++I) F.Past[I] = Shedding(Clock - I * .5, W);
	F.Grit = GritVar.GetValueOnGameThread(); F.Ash = AshVar.GetValueOnGameThread();
	// What the sound hears of the stone: the tear itself, the closing, and the whole body coming apart.
	F.Rift = Now.Rift;
	F.Strain = .25f + 2.1f * FMath::Clamp(FMath::Abs(Now.RiftSpeed), 0.f, 1.2f) + .5f * Now.Rift + 1.4f * Ease(0, .2f, 1 - W) * (1 - Ease(.5f, .9f, 1 - W)) + 1.2f * Pulse;

	const int32 ToGo = bReview ? (Every - Frame % Every) % Every : 0;
	const bool bCapture = bReview && ToGo < Burst && Frame <= Until;
	static const bool bDrawAll = FParse::Param(FCommandLine::Get(), TEXT("DrawAll"));
	F.bSimulateOnly = bReview && ToGo > Burst + 40 && !bDrawAll;
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->bDisableWorldRendering = F.bSimulateOnly;

	// -TidalLog=file writes the readings, one line each -LogEvery=n frames. -Soak also looks at every pixel.
	static int32 LogEvery = 1;
	if (Frame == 1 && FParse::Value(FCommandLine::Get(), TEXT("TidalLog="), LogTo))
	{
		LogTo = FPaths::ProjectSavedDir() / LogTo; FParse::Value(FCommandLine::Get(), TEXT("LogEvery="), LogEvery);
		FFileHelper::SaveStringToFile(TEXT("clock,weight,stir,rift,crest,energy,peak_shear,mean_shear,crest_coverage,bad_melt,bad_image,luminance,dark,mid,high,clipped,frames_late,lock_ms\n"), *LogTo);
	}
	if (!LogTo.IsEmpty())
	{
		F.Measure = Frame % FMath::Max(1, LogEvery) ? 0 : FParse::Param(FCommandLine::Get(), TEXT("Soak")) ? 2 : 1;
		for (const FTidalReading& R : State->Telemetry.Take())
			Lines.Add(FString::Printf(TEXT("%.4f,%.5f,%.4f,%.4f,%.4f,%.8f,%.5f,%.6f,%.6f,%u,%u,%.4f,%.5f,%.5f,%.5f,%u,%d,%.4f"), R.Clock, R.Weight, R.Stir, R.Rift, R.Crest, R.MeanKineticEnergy, R.PeakShear, R.MeanShear, R.CrestCoverage, R.BadWater, R.BadImage, R.Luminance, R.Dark, R.Mid, R.High, R.Clipped, R.FramesLate, R.LockMs));
		if (Lines.Num() >= 60 || (bReview && Frame == Until + 9 && Lines.Num()))
		{
			FFileHelper::SaveStringToFile(FString::Join(Lines, TEXT("\n")) + TEXT("\n"), *LogTo, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
			Lines.Reset();
		}
	}
	if (!bReview && !bProfile)
	{
		// The sound hears the picture a few frames late. Before the first reading it hears still water.
		FTidalReading R;
		if (!State->Telemetry.Latest(R)) R.Weight = W;
		FScoreInput S; S.bTide = true; S.Seed = 71; S.Time = R.Clock; S.Speed = 1; S.Weight = R.Weight; S.Shear = R.PeakShear; S.Energy = R.MeanKineticEnergy; S.Crest = R.CrestCoverage;
		static IConsoleVariable* Loud = IConsoleManager::Get().FindConsoleVariable(TEXT("om.Sound"));
		S.Volume = FMath::Clamp(Loud->GetFloat(), 0.f, 1.f);
		if (!Music) { Music = NewObject<UNocturneComponent>(this); Music->RegisterComponent(); Music->Tell(S); Music->Start(); }
		Music->Tell(S);
	}
	F.bReset = bRestart; bRestart = false;
	FTextureResource* Flow = FlowImage->GetResource(); FTextureResource* Wisp = WispImage->GetResource(); FTextureRenderTargetResource* Out = StateImage->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(BasaltFrame)([Keep = State, F, Flow, Wisp, Out](FRHICommandListImmediate& Cmd)
	{
		Keep->Now = F;
		Keep->Flow = Flow ? Flow->TextureRHI : nullptr; Keep->Wisps = Wisp ? Wisp->TextureRHI : nullptr; Keep->StateOut = Out ? Out->GetRenderTargetTexture() : nullptr;
		FRDGBuilder Graph(Cmd);
		Keep->Simulate(Graph);
		Graph.Execute();
	});

	if (Pressed(EKeys::S))
	{
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("OceanicCaptures"));
		IFileManager::Get().MakeDirectory(*Folder, true);
		FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("Basalt_%s_w%03d_t%05d.png"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), FMath::RoundToInt(W * 100), int32(Clock)), false, false);
	}
	if (bCapture)
	{
		FString Tag = TEXT("v3"); FParse::Value(FCommandLine::Get(), TEXT("CaptureTag="), Tag);
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Basalt_%s_%05d.png"), *Tag, Frame), false, false);
	}
	int32 ProfileFrames = 800;
	FParse::Value(FCommandLine::Get(), TEXT("ProfileFrames="), ProfileFrames);
	if ((bReview && Frame == Until + 10) || (bProfile && Frame == ProfileFrames)) FPlatformMisc::RequestExit(false);
}

void ABasaltStage::DrawOverlay(UCanvas* Canvas)
{
	const float Scale = Canvas->SizeY / 1080.f;
	if (!bReady) { Canvas->SetDrawColor(130, 140, 140); Canvas->DrawText(GEngine->GetMediumFont(), TEXT("The rock has not been carved yet. Close this and run:  LivingCurrent.cmd v3assets"), Canvas->SizeX * .03f, Canvas->SizeY * .95f, Scale, Scale); return; }
	if (!bOverlay) return;
	const FTidalGesture G = FTidalGesture::At(Clock, 71, Monolith < .5f);
	Canvas->SetDrawColor(110, 120, 120);
	Canvas->DrawText(GEngine->GetMediumFont(), FString::Printf(TEXT("%.1f fps   GPU %.2f ms   %dx%d\nmonolith %.2f   t %.0f s%s\n%s %.0f s   rift %.2f"), 1.f / FMath::Max(1e-4f, FApp::GetDeltaTime()), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
		int32(Canvas->SizeX), int32(Canvas->SizeY), Monolith, Clock, bPaused ? TEXT("   paused") : TEXT(""), G.Resting() ? TEXT("Resting") : TEXT("Moving"), G.Age, G.Rift), Canvas->SizeX * .02f, Canvas->SizeY * .03f, Scale, Scale);
}
