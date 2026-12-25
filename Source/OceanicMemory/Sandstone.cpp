#include "Sandstone.h"
#include "SandstoneRender.h"
#include "Nocturne.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/VolumeTexture.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderGraphBuilder.h"
#include "TextureResource.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "ShaderCompiler.h"
#endif
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsApplication.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
TAutoConsoleVariable<float> KeyVar(TEXT("r.Sandstone.Key"), 10.f, TEXT("v3: strength of the raking light."));
TAutoConsoleVariable<float> FillVar(TEXT("r.Sandstone.Fill"), 1.f, TEXT("v3: light of the surrounding water, 0-4."));
TAutoConsoleVariable<float> RimVar(TEXT("r.Sandstone.Rim"), 1.f, TEXT("v3: cold light from behind, 0-4."));
TAutoConsoleVariable<float> RichVar(TEXT("r.Sandstone.Minerals"), 1.f, TEXT("v3: richness of the mineral beds and of the current, 0-3."));
TAutoConsoleVariable<float> StoneVar(TEXT("r.Sandstone.Stone"), .024f, TEXT("v3: albedo of the sand."));
TAutoConsoleVariable<float> ReliefVar(TEXT("r.Sandstone.Relief"), 1.5f, TEXT("v3: strength of the fine surface normals."));
TAutoConsoleVariable<float> GritVar(TEXT("r.Sandstone.Grit"), 1.f, TEXT("v3: shed sand and mineral flecks, 0-1."));
TAutoConsoleVariable<float> SmokeVar(TEXT("r.Sandstone.Smoke"), 1.f, TEXT("v3: smoke, 0-1."));
TAutoConsoleVariable<float> EddyVar(TEXT("r.Sandstone.Eddies"), 1.f, TEXT("v3: strength of the eddies in the sea, 0-3."));
TAutoConsoleVariable<float> OpenVar(TEXT("r.Sandstone.Travel"), -1.f, TEXT("v3: for tests, holds the first front at this many cm. -1 leaves it to the clock."));

constexpr double PaletteSeconds = 13007;
constexpr int32 ListSize = 65536;                 // emitters in each of the four lists
const FRotator Gaze(-33.f, 0, 0);
constexpr float MonoAway = 1840, SlabAt = 1800, SlabAway = 2790;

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
constexpr uint32 Minerals[4][3] = { { 0xEC9A28, 0xA8481A, 0x12827E }, { 0xD08A6C, 0xA04A3E, 0x3C5C96 }, { 0xD9B84A, 0x94702A, 0x3FA37C }, { 0xD4743E, 0x8F4826, 0x1D7A98 } };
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
class FSandPumpWatch
#if PLATFORM_WINDOWS
	: public IWindowsMessageHandler
#endif
{
public:
	double Last = 0, Longest = 0; uint32 After = 0, Seen = 0; int32 Count = 0;
#if PLATFORM_WINDOWS
	// Without a screen Unreal uses a stand-in that has no messages.
	static FWindowsApplication* App() { return FSlateApplication::IsInitialized() && !FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen")) ? static_cast<FWindowsApplication*>(FSlateApplication::Get().GetPlatformApplication().Get()) : nullptr; }
	FSandPumpWatch() { if (auto* A = App()) A->AddMessageHandler(*this); }
	virtual ~FSandPumpWatch() { if (auto* A = App()) A->RemoveMessageHandler(*this); }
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

ASandstoneStage::ASandstoneStage()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMeshComponent* ASandstoneStage::Piece(const TCHAR* Name, USceneComponent* Parent)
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

bool ASandstoneStage::Load()
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *(FPaths::ProjectContentDir() / TEXT("OceanicV3/Emitters.bin"))) || Bytes.Num() != ListSize * 4 * 2 * sizeof(FVector4f)) return false;
	State->EmitterData.SetNumUninitialized(Bytes.Num() / sizeof(FVector4f));
	FMemory::Memcpy(State->EmitterData.GetData(), Bytes.GetData(), Bytes.Num());
	if (!(Body = Piece(TEXT("Monolith"), RootComponent)) || !(Sea = Piece(TEXT("Sea"), RootComponent))) return false;
	Sea->SetBoundsScale(1.2f); Sea->SetCastShadow(false);
	Shared = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/OceanicV3/MPC_Sandstone.MPC_Sandstone"));
	auto* Surface = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/OceanicV3/M_ReliefSandOcean.M_ReliefSandOcean"));
	BodyImage = LoadObject<UVolumeTexture>(nullptr, TEXT("/Game/OceanicV3/T_Body.T_Body"));
	WispImage = LoadObject<UTexture2D>(nullptr, TEXT("/Game/OceanicV3/T_Wisps.T_Wisps"));
	if (!Shared || !Surface || !BodyImage || !WispImage) return false;
	auto Live = [this](EPixelFormat Format)
	{
		auto* T = NewObject<UTextureRenderTarget2D>(this);
		T->bCanCreateUAV = true; T->AddressX = TA_Clamp; T->AddressY = TA_Clamp; T->Filter = TF_Bilinear; T->ClearColor = FLinearColor::Transparent;
		T->InitCustomFormat(1536, 912, Format, true);
		T->UpdateResourceImmediate(true);
		return T;
	};
	StateImage = Live(PF_A32B32G32R32F); TopoImage = Live(PF_A32B32G32R32F);
	auto* Wet = UMaterialInstanceDynamic::Create(Surface, this);
	Wet->SetTextureParameterValue(TEXT("State"), StateImage); Wet->SetTextureParameterValue(TEXT("Topo"), TopoImage);
	Sea->SetMaterial(0, Wet);
	return true;
}

void ASandstoneStage::BeginPlay()
{
	Super::BeginPlay();
	State = MakeShared<FSandShared, ESPMode::ThreadSafe>();
	bReview = FParse::Param(FCommandLine::Get(), TEXT("CurrentReview"));
	bProfile = FParse::Param(FCommandLine::Get(), TEXT("CurrentProfile"));
#if PLATFORM_WINDOWS
	// Windows 11 may drop to its 15.6 ms timer for a window it thinks is hidden or silent, and then every third frame comes 12 ms late. Ask it not to.
	PROCESS_POWER_THROTTLING_STATE Timer = { PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION, 0 };
	const bool bFine = ::SetProcessInformation(::GetCurrentProcess(), ProcessPowerThrottling, &Timer, sizeof(Timer)) != 0;
	UE_LOG(LogTemp, Display, TEXT("Sandstone: fine timer %s"), bFine ? TEXT("kept") : TEXT("not available"));
#endif
	// The rock's pixels each look a different way into the cavity. The hardware rasterizer takes that far better than Nanite's own: 1 ms, not 8.
	// The bed rises too slowly for the temporal filter to need its speed.
	for (const TCHAR* Off : { TEXT("r.Nanite.ComputeRasterization"), TEXT("r.Velocity.EnableVertexDeformation") })
		if (auto* V = IConsoleManager::Get().FindConsoleVariable(Off)) V->Set(0, ECVF_SetByCode);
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
		UE_LOG(LogTemp, Error, TEXT("v3: the body has not been carved yet. Run  LivingCurrent.cmd v3assets  once."));
		return;
	}
	if (!bReview) Pump = MakeShared<FSandPumpWatch>();
	View = FSceneViewExtensions::NewExtension<FSandView>(State.ToSharedRef(), GetWorld());
}

void ASandstoneStage::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Music) Music->Stop();
	FlushRenderingCommands();
	Pump.Reset();
	View.Reset();
	ENQUEUE_RENDER_COMMAND(ReleaseSand)([Keep = MoveTemp(State)](FRHICommandListImmediate&) mutable { Keep.Reset(); });
	Super::EndPlay(Reason);
}

// The body turns, leans and settles over 1877 s and 3613 s. Four hours hold almost exactly four of the longer one, which would
// bring the opening pose back, so a third, unrelated period of 4451 s turns it away again.
FTransform ASandstoneStage::Place(double T)
{
	const double A = (T - 60) / FOceanicChronometer::RegimeSeconds * UE_DOUBLE_TWO_PI, B = (T - 60) / FOceanicChronometer::EpochSeconds * UE_DOUBLE_TWO_PI;
	const double C = FMath::Sin((T - 60) / 4451.0 * UE_DOUBLE_TWO_PI);
	const FRotator Turn(3.0 * FMath::Sin(B + A), 13 * FMath::Sin(A) + 19 * FMath::Sin(2 * A) + 7 * FMath::Sin(B) + 16 * C, 4.0 + 5.0 * FMath::Sin(A - .4 * B) + 6 * C);
	return FTransform(Turn, FVector(0, 0, -6 + 5 * FMath::Sin(T / 47.0)));
}

FSandErosion ASandstoneStage::Erosion(double T, float W)
{
	FSandErosion E;
	const uint32 Seed = 71;
	const FTidalGesture G = FTidalGesture::At(T, Seed);
	E.Index = G.Index;
	// The front bites in, then goes on wearing the wall back for as long as the movement lasts. In the rest the sand settles home.
	const float A = G.Age / G.Active, Back = Ease(.04f, .90f, (G.Age - G.Active) / G.Rest);
	E.Open = (.74f * Ease(.01f, .36f, A) + .26f * Ease(.22f, 1.f, A)) * (1 - Back);
	const bool bFirst = G.Index == 0 || Dice(Seed, G.Index, 41) < .58f;
	const float Deep = G.Index == 0 ? 1.f : FMath::Lerp(.80f, 1.28f, Dice(Seed, G.Index, 42)), Minor = G.Index == 0 ? 0.f : FMath::Lerp(.0f, .55f, Dice(Seed, G.Index, 43));
	// Old wounds: over hours one shoulder or the other stays worn down. They are weathered dark.
	const float Old[2] = { 44.f * FMath::Square(float(FMath::Sin((T - 60) / 2903.0 * UE_DOUBLE_PI))), 78.f * FMath::Square(float(FMath::Sin((T - 60) / 5101.0 * UE_DOUBLE_PI))) };
	for (int32 K = 0; K < 2; ++K)
	{
		const float Mine = 124 * Deep * E.Open * ((K == 0) == bFirst ? 1.f : Minor);
		E.Travel[K] = Old[K] + Mine * (1 - .35f * Old[K] / 78);
		E.Fresh[K] = Ease(6, 40, Mine);
	}
	// Changing form: both fronts run through the whole body.
	const float U = 1 - W, Run = FMath::Pow(Ease(0.f, .78f, U), 2.8f);
	E.Travel[0] += 400 * Run; E.Travel[1] += 500 * Run;
	for (float& X : E.Fresh) X = FMath::Max(X, Ease(0, .12f, U));
	if (OpenVar.GetValueOnGameThread() >= 0) { E.Travel[0] = OpenVar.GetValueOnGameThread(); E.Travel[1] = 0; E.Fresh[0] = 1; }
	return E;
}

// Sixteen places along the edge where the front is eating into the crust. Each one lets go a ribbon of sand, and moves with the edge.
void ASandstoneStage::Ribbons(const FSandErosion& Now, const FTransform& At, float Going, float Home, float Delta, FSandFrame& F)
{
	const uint32 Seed = 71;
	const FVector4f* Data = State->EmitterData.GetData();
	auto Reach = [&](int32 List, float From, float To)
	{
		// The lists are in the order of arrival, so what the front touches now is one stretch of each.
		auto Find = [&](float X) { int32 A = 0, B = ListSize; while (A < B) { const int32 M = (A + B) / 2; if (Data[(List * ListSize + M) * 2].W < X) A = M + 1; else B = M; } return A; };
		return FIntPoint(Find(From), Find(To));
	};
	const FIntPoint In[2] = { Reach(1, Now.Travel[0] - 3, Now.Travel[0] + 9), Reach(3, Now.Travel[1] - 3, Now.Travel[1] + 9) };
	F.Inner = FUintVector4(ListSize + In[0].X, Now.Travel[0] > 4 && Now.Fresh[0] > .1f ? In[0].Y - In[0].X : 0, 3 * ListSize + In[1].X, Now.Travel[1] > 4 && Now.Fresh[1] > .1f ? In[1].Y - In[1].X : 0);
	const FIntPoint Edge[2] = { Reach(0, Now.Travel[0] - 9, Now.Travel[0] + 2), Reach(2, Now.Travel[1] - 9, Now.Travel[1] + 2) };
	const bool bSnap = RibbonsOf != Now.Index; RibbonsOf = Now.Index;
	const FVector Towards = -Gaze.Vector();
	for (int32 K = 0; K < FSandFrame::Ribbons; ++K)
	{
		const FVector Anchor = (Dice3(Seed, Now.Index, 100 + K * 3) - FVector(.5)) * FVector(300, 460, 600) + FVector(-40, 20, 40);
		float Best = 1e12f; int32 Pick = -1;
		for (int32 H = 0; H < 2; ++H)
		{
			if (Now.Travel[H] < 4 || Now.Fresh[H] < .2f) continue;
			const int32 Step = FMath::Max(1, (Edge[H].Y - Edge[H].X) / 700);
			for (int32 I = Edge[H].X; I < Edge[H].Y; I += Step)
			{
				const int32 E = (H * 2 * ListSize + I) * 2;
				if (Data[E + 1].W < Now.Travel[1 - H]) continue;
				const FVector P(Data[E].X, Data[E].Y, Data[E].Z), N(Data[E + 1].X, Data[E + 1].Y, Data[E + 1].Z);
				const float Facing = float(At.TransformVectorNoScale(N) | Towards);
				// Not from the narrow foot of the crack, where a thread of sand would look like lightning.
				if (P.Z < -130) continue;
				const float D = float(FVector::DistSquared(P, Anchor)) + 40000 * FMath::Square(1 - FMath::Max(Facing, -.2f));
				if (D < Best) { Best = D; Pick = E; }
			}
		}
		// They come and go, so that only some of them run at any time.
		float Force = Pick < 0 ? 0.f : FMath::Clamp(.52f + 1.15f * float(FMath::Sin(Clock / (9.0 + 1.3 * (K % 5)) + K * 2.4)), 0.f, 1.f);
		if (Pick >= 0)
		{
			const FVector4f P(Data[Pick].X, Data[Pick].Y, Data[Pick].Z, 1), N(Data[Pick + 1].X, Data[Pick + 1].Y, Data[Pick + 1].Z, 0);
			const float Mix = bSnap || Ribbon[K].W <= 0 ? 1.f : 1 - FMath::Exp(-Delta * 1.1f);
			Ribbon[K] = FMath::Lerp(Ribbon[K], P, Mix); Ribbon[K].W = 1; RibbonN[K] = FMath::Lerp(RibbonN[K], N, Mix);
		}
		else Ribbon[K].W = 0;
		if (Home > 0) Force = FMath::Max(Force, Home);
		const FVector P = At.TransformPosition(FVector(Ribbon[K].X, Ribbon[K].Y, Ribbon[K].Z)), N = At.TransformVectorNoScale(FVector(RibbonN[K].X, RibbonN[K].Y, RibbonN[K].Z)).GetSafeNormal();
		F.Source[K] = FVector4f(FVector3f(P), Force); F.SourceN[K] = FVector4f(FVector3f(N), 0);
	}
	const FMatrix M = At.ToMatrixNoScale();
	for (int32 R = 0; R < 3; ++R) F.Rows[R] = FVector4f(M.M[0][R], M.M[1][R], M.M[2][R], M.M[3][R]);
}

// One slow sweep right across the picture, never the same way twice.
static FSandCourse Course(int32 Index)
{
	const uint32 Seed = 71;
	FSandCourse C; C.Number = float(((Index % 97) + 97) % 97);
	TArray<FVector2D> P;
	if (Index == 0) P = { { -.40, -.72 }, { -.355, -.50 }, { -.285, -.29 }, { -.345, -.06 }, { -.245, .12 }, { -.115, .145 }, { .03, -.02 }, { .16, -.115 }, { .275, .02 }, { .385, .115 }, { .52, .03 }, { .66, .0 } };
	else
	{
		const double Turn = Index * 2.399 + .7 + .5 * Dice(Seed, Index, 81), Bend = FMath::Lerp(.9, 1.7, Dice(Seed, Index, 82)), Swing = FMath::Lerp(150.0, 270.0, Dice(Seed, Index, 83)), Phase = 6.283 * Dice(Seed, Index, 84);
		FVector2D D(FMath::Cos(Turn), .72 * FMath::Sin(Turn)); D.Normalize();
		const FVector2D Side(-D.Y, D.X), Mid((Dice(Seed, Index, 85) - .5) * 420, (Dice(Seed, Index, 86) - .5) * 200);
		// Far enough that both ends lie outside the picture.
		const double Half = FMath::Min(1200 / FMath::Max(.05, FMath::Abs(D.X)), 675 / FMath::Max(.05, FMath::Abs(D.Y))) + 420;
		for (int32 K = 0; K <= 10; ++K)
		{
			const double U = K / 5.0 - 1, Calm = 1 - .5 * U * U;
			const FVector2D At = Mid + D * (Half * U) + Side * (Swing * Calm * FMath::Sin(Phase + U * UE_DOUBLE_PI * Bend) + 80 * (Dice(Seed, Index, 90 + K) - .5));
			P.Add(FVector2D(At.X / 2400, At.Y / 1350));
		}
	}
	const int32 N = P.Num();
	float Along = 0; FVector2D Last = FVector2D::ZeroVector;
	for (int32 I = 0; I < FSandCourse::Points; ++I)
	{
		const double U = double(I) / (FSandCourse::Points - 1) * (N - 1); const int32 K = FMath::Min(N - 2, int32(U)); const double F = U - K;
		auto Q = [&](int32 J) { return P[FMath::Clamp(J, 0, N - 1)] * FVector2D(2400, 1350); };
		const FVector2D At = .5 * ((2.0 * Q(K)) + (Q(K + 1) - Q(K - 1)) * F + (2.0 * Q(K - 1) - 5.0 * Q(K) + 4.0 * Q(K + 1) - Q(K + 2)) * F * F + (3.0 * Q(K) - Q(K - 1) - 3.0 * Q(K + 1) + Q(K + 2)) * F * F * F);
		if (I) Along += float((At - Last).Size());
		C.P[I] = FVector4f(float(At.X), float(At.Y), 0, Along); Last = At;
	}
	C.Length = Along; C.Wide = Index == 0 ? 122.f : FMath::Lerp(100.f, 150.f, Dice(Seed, Index, 87));
	return C;
}

void ASandstoneStage::Light(double T, float W, const FSandErosion& Now, const FTransform& At, FSandFrame& F)
{
	const FVector Ahead = Gaze.Vector(), Right = FVector::RightVector, Up = Ahead ^ Right;
	// The light circles slowly and returns: it leans to either side of where it shows the edges best. From the upper left, low enough to rake.
	const float Sway = FMath::Sin(float(FOceanicChronometer{ T }.Key()));
	const FVector Stone = (Right * (-.55 + .12 * Sway) + FVector::UpVector * .86 + FVector::ForwardVector * (.10 - .08 * Sway)).GetSafeNormal();
	const FVector Bed = (Right * (-.62 + .22 * Sway) + Up * (.62 + .10 * Sway) - Ahead * .29).GetSafeNormal();
	const FVector ToKey = FMath::Lerp(Bed, Stone, W).GetSafeNormal();
	Key->SetWorldRotation((-ToKey).Rotation());
	Key->SetIntensity(KeyVar.GetValueOnGameThread() * FMath::Lerp(1.f, 1.f, W)); Key->SetLightColor(FLinearColor(1.f, .965f, .92f), false);
	const float Wide = W < .5f ? 1.8f : .6f;
	if (Key->LightSourceAngle != Wide) { Key->LightSourceAngle = Wide; Key->MarkRenderStateDirty(); }
	const FVector ToRim = (Right * .80 + FVector::UpVector * .18 + Ahead * .55).GetSafeNormal();
	Rim->SetWorldRotation((-ToRim).Rotation()); Rim->SetIntensity(1.0f * RimVar.GetValueOnGameThread() * W); Rim->SetLightColor(FLinearColor(.40f, .70f, 1.f), false);
	const FVector ToWash = (-Ahead * .8 + Up * .5 + Right * .5).GetSafeNormal();
	Wash->SetWorldRotation((-ToWash).Rotation()); Wash->SetIntensity(.50f * FillVar.GetValueOnGameThread()); Wash->SetLightColor(FLinearColor(.62f, .80f, 1.f), false);
	F.ToKey = FVector3f(ToKey);
	F.Amber = Mineral(T, 0); F.Copper = Mineral(T, 1); F.Teal = Mineral(T, 2);
	if (auto* M = GetWorld()->GetParameterCollectionInstance(Shared))
	{
		M->SetVectorParameterValue(TEXT("Amber"), F.Amber); M->SetVectorParameterValue(TEXT("Copper"), F.Copper); M->SetVectorParameterValue(TEXT("Teal"), F.Teal);
		const float Fill = .11f * FillVar.GetValueOnGameThread();
		M->SetVectorParameterValue(TEXT("Fill"), FLinearColor(1.02f * Fill, 1.16f * Fill, 1.32f * Fill, 1.1f));
		M->SetVectorParameterValue(TEXT("Rock"), FLinearColor(StoneVar.GetValueOnGameThread(), ReliefVar.GetValueOnGameThread(), RichVar.GetValueOnGameThread(), W));
		M->SetVectorParameterValue(TEXT("Front"), FLinearColor(Now.Travel[0], Now.Travel[1], Now.Fresh[0], Now.Fresh[1]));
		FVector2D Screen(3840, 2160); if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Screen);
		const float Pixel = 2 * F.TanHalf / FMath::Max(640.f, float(Screen.X));
		const FVector K = At.InverseTransformVectorNoScale(ToKey);
		M->SetVectorParameterValue(TEXT("KeyBody"), FLinearColor(K.X, K.Y, K.Z, Pixel * MonoAway));
		const FVector B = Sea->GetComponentTransform().InverseTransformVectorNoScale(ToKey);
		M->SetVectorParameterValue(TEXT("KeySea"), FLinearColor(B.X, B.Y, B.Z, Pixel * SlabAway));
		F.KeyOnBed = FVector3f(B);
		M->SetVectorParameterValue(TEXT("Sea"), FLinearColor(1 - W, F.Surge, 0, 0));
	}
}

bool ASandstoneStage::Score()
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

void ASandstoneStage::Tick(float WorldDelta)
{
	Super::Tick(WorldDelta);
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!bReady) { if (++Frame == 5 && (bReview || bProfile)) FPlatformMisc::RequestExitWithStatus(false, 3); return; }
	if (Frame == 0 && Score()) return;
#if WITH_EDITOR
	// Until a material is compiled the engine shows a stand-in, and it asks for most shaders only once it draws. So wait during the first frames.
	if (Drawn < 24) { FAssetCompilingManager::Get().FinishAllCompilation(); if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation(); }
#endif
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
	if (bProfile && Frame == 70)
	{
		FVector2D Real(0, 0); if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Real);
		UE_LOG(LogTemp, Display, TEXT("v3: timing at %d x %d"), int32(Real.X), int32(Real.Y));
	}
	const double Wall = bReview ? 1.0 / FMath::Max(1, ReviewFps) : FMath::Min(.1, double(FApp::GetDeltaTime()));
	const double Delta = bPaused ? 0 : Wall * Set.TimeScale;
	Clock += Delta; Shown += Wall;
	const float Goal = Set.WeightOverride >= 0 ? Set.WeightOverride : Set.Epoch == 1 ? 1.f : Set.Epoch == 2 ? 0.f : FOceanicChronometer{ Clock }.Epoch();
	// A form asked for still arrives as a slow change, never a cut.
	Monolith = Monolith < 0 ? Goal : FMath::FInterpConstantTo(Monolith, Goal, float(Delta), 1.f / FTidalFrame::MorphSeconds());
	const float W = Monolith;

	const FSandErosion Now = Erosion(Clock, W);
	const bool bStone = W > .20f, bSea = W < .985f;
	const FTransform At = Place(Clock);
	Body->SetVisibility(bStone); if (bStone) Body->SetWorldTransform(At);
	Sea->SetVisibility(bSea);
	Key->SetCastShadows(bStone);      // the bed has its own

	FSandFrame F;
	F.Clock = Clock; F.Delta = float(Delta); F.Weight = W; F.Grayscale = Set.Grayscale; F.Exposure = Set.Exposure; F.FrameIndex = Frame; F.Backdrop = 1;
	F.Fade = bReview ? 1.f : Ease(0, 5, float(Shown));
	// The camera moves only while the forms change: forward and down through what is left of the body, and back.
	const FVector Ahead = Gaze.Vector(), Right = FVector::RightVector, Up = Ahead ^ Right;
	const float Go = Ease(0, 1, 1 - W);
	const FVector Eye = Ahead * FMath::Lerp(-MonoAway, SlabAt - SlabAway, Go) + Up * (-10 * W) + Right * (6 * FMath::Sin(Clock / 71.0)) + Up * (5 * FMath::Sin(Clock / 53.0));
	Camera->SetActorLocationAndRotation(Eye, Gaze);
	Sea->SetWorldLocationAndRotation(Ahead * SlabAt, FRotationMatrix::MakeFromXY(Right, -Up).ToQuat());
	F.BedAt = FVector3f(Ahead * SlabAt);
	F.Eye = FVector3f(Eye); F.Ahead = FVector3f(Ahead); F.Right = FVector3f(Right); F.Up = FVector3f(Up);
	F.TanHalf = FMath::Tan(FMath::DegreesToRadians(.5f * Camera->GetCameraComponent()->FieldOfView));

	// The sea has its own clock. A current enters at one edge, crosses the middle, leaves at another, and the color drains after it.
	const FTidalGesture Tide = FTidalGesture::At(Clock, 71, true);
	F.Course = Course(Tide.Index);
	F.bReset = bRestart; bRestart = false;
	if (F.bReset) for (int32 I = FSandFrame::Before; I > 0; --I) F.Earlier.Add(Course(Tide.Index - I));
	F.Head = F.Course.Length * 1.12f * FMath::Min(1.f, Tide.Age / 43.f);
	F.Tail = F.Course.Length * 1.25f * FMath::Clamp((Tide.Age - (Tide.Active - 50)) / 32.f, 0.f, 1.2f) - 300;
	F.Drain = Ease(Tide.Active - 28, Tide.Active - 8, Tide.Age);
	F.Surge = Ease(0, 7, Tide.Age) * (1 - .75f * Ease(Tide.Active - 34, Tide.Active - 4, Tide.Age));
	F.Stir = FMath::Lerp(Tide.Stir, FTidalGesture::At(Clock, 71).Stir, W); F.Eddies = EddyVar.GetValueOnGameThread() * FMath::Lerp(.8f, 1.2f, FOceanicChronometer{ Clock }.Regime());
	F.Crest = Tide.Crest * (1 - W); F.bSea = bSea;

	// What is shed follows the speed of the front: hard while it bites, a trickle while it wears on, nothing once the sand settles home.
	const FSandErosion Soon = Erosion(Clock + .5, W);
	const float Speed = FMath::Max(0.f, FMath::Max((Soon.Travel[0] - Now.Travel[0]) * Now.Fresh[0], (Soon.Travel[1] - Now.Travel[1]) * Now.Fresh[1])) * 2;
	const float U = 1 - W, Gone = Ease(.66f, .80f, U), Break = Ease(0.f, .06f, U) * (1 - Gone);
	const bool bBack = Goal > W + 1e-4f;
	Homing = FMath::FInterpConstantTo(Homing, bBack && U > .02f ? 1.f : 0.f, float(Delta), .5f);
	const float Going = FMath::Clamp(FMath::Max(FMath::Pow(FMath::Clamp(Speed / 1.4f, 0.f, 1.f), .40f) * Ease(4, 30, FMath::Max(Now.Travel[0] * Now.Fresh[0], Now.Travel[1] * Now.Fresh[1])) * (1 - Gone), Break), 0.f, 1.f);
	Ribbons(Now, At, Going, Homing * Ease(.10f, .30f, U) * (1 - Ease(.80f, .97f, U)), float(Delta), F);
	const float Pulse = Ease(0, 4, float(Clock - PulseAt)) * (1 - Ease(9, 26, float(Clock - PulseAt)));
	F.Eddies *= 1 + Pulse;
	const float Return = Homing * Ease(.03f, .2f, U) * (1 - Ease(.80f, .97f, U));
	const float Shed = Homing > 0 ? Return : Going;
	F.Shed = FVector4f(Shed * (1 + .6f * Break), Shed * .27f, Homing > 0 ? 0.f : Shed, U * U * Ease(4, 16, Tide.Age) * (1 - F.Drain) * .5f);
	F.Front = FVector4f(Now.Travel[0], Now.Travel[1], Homing, U);
	const FVector Away = Right * (28 + 5 * FMath::Sin(Clock / 37.0)) + Up * (22 + 5 * FMath::Sin(Clock / 29.0)) - Ahead * 3, Down = Ahead * 95 + Right * 26 - Up * 6;
	F.Drift = FVector4f(FVector3f(FMath::Lerp(Away, Down, Ease(.05f, .45f, U))), 1 + 1.2f * Break);
	Light(Clock, W, Now, At, F);
	// The bed comes out of the dark as the body gives way.
	F.Fog = Ease(.45f, .97f, W); F.FogDepth = FMath::Lerp(8000.f, 1950.f, Ease(.0f, .5f, W));
	F.Grit = GritVar.GetValueOnGameThread(); F.Smoke = SmokeVar.GetValueOnGameThread();
	// What the sound hears of the stone: the front as it moves, either way, and the whole body coming apart.
	F.Rift = Now.Open * Ease(.55f, .95f, W);
	F.Strain = .25f + 1.9f * FMath::Clamp(FMath::Abs(Soon.Open - Now.Open) * 2 * 45, 0.f, 1.2f) + .5f * F.Rift + 1.4f * Break + 1.2f * Pulse;

	const int32 ToGo = bReview ? (Every - Frame % Every) % Every : 0;
	const bool bCapture = bReview && ToGo < Burst && Frame <= Until;
	static const bool bDrawAll = FParse::Param(FCommandLine::Get(), TEXT("DrawAll"));
	F.bSimulateOnly = bReview && ToGo > Burst + 40 && !bDrawAll;
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->bDisableWorldRendering = F.bSimulateOnly;
	if (!F.bSimulateOnly) ++Drawn;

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
	FTextureResource* Solid = BodyImage->GetResource(); FTextureResource* Wisp = WispImage->GetResource(); FTextureRenderTargetResource* Out = StateImage->GameThread_GetRenderTargetResource(); FTextureRenderTargetResource* Lift = TopoImage->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(SandFrame)([Keep = State, F, Solid, Wisp, Out, Lift](FRHICommandListImmediate& Cmd)
	{
		Keep->Now = F;
		Keep->Body = Solid ? Solid->TextureRHI : nullptr; Keep->Wisps = Wisp ? Wisp->TextureRHI : nullptr; Keep->StateOut = Out ? Out->GetRenderTargetTexture() : nullptr; Keep->TopoOut = Lift ? Lift->GetRenderTargetTexture() : nullptr;
		FRDGBuilder Graph(Cmd);
		Keep->Simulate(Graph);
		Graph.Execute();
	});

	if (Pressed(EKeys::S))
	{
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("OceanicCaptures"));
		IFileManager::Get().MakeDirectory(*Folder, true);
		FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("Sandstone_%s_w%03d_t%05d.png"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")), FMath::RoundToInt(W * 100), int32(Clock)), false, false);
	}
	if (bCapture)
	{
		FString Tag = TEXT("v3"); FParse::Value(FCommandLine::Get(), TEXT("CaptureTag="), Tag);
		FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Sandstone_%s_%05d.png"), *Tag, Frame), false, false);
	}
	int32 ProfileFrames = 800;
	FParse::Value(FCommandLine::Get(), TEXT("ProfileFrames="), ProfileFrames);
	if ((bReview && Frame == Until + 10) || (bProfile && Frame == ProfileFrames)) FPlatformMisc::RequestExit(false);
}

void ASandstoneStage::DrawOverlay(UCanvas* Canvas)
{
	const float Scale = Canvas->SizeY / 1080.f;
	if (!bReady) { Canvas->SetDrawColor(130, 140, 140); Canvas->DrawText(GEngine->GetMediumFont(), TEXT("The body has not been carved yet. Close this and run:  LivingCurrent.cmd v3assets"), Canvas->SizeX * .03f, Canvas->SizeY * .95f, Scale, Scale); return; }
	if (!bOverlay) return;
	const FTidalGesture G = FTidalGesture::At(Clock, 71, Monolith < .5f);
	Canvas->SetDrawColor(110, 120, 120);
	Canvas->DrawText(GEngine->GetMediumFont(), FString::Printf(TEXT("%.1f fps   GPU %.2f ms   %dx%d\nmonolith %.2f   t %.0f s%s\n%s %.0f s   front %.2f"), 1.f / FMath::Max(1e-4f, FApp::GetDeltaTime()), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
		int32(Canvas->SizeX), int32(Canvas->SizeY), Monolith, Clock, bPaused ? TEXT("   paused") : TEXT(""), G.Resting() ? TEXT("Resting") : TEXT("Moving"), G.Age, Erosion(Clock, Monolith).Open), Canvas->SizeX * .02f, Canvas->SizeY * .03f, Scale, Scale);
}
