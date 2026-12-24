#include "Nocturne.h"
#include "Remembrance.h"
#include "Misc/FileHelper.h"

namespace
{
constexpr double Beat = 60.0 / 54.0;
constexpr int32 BarBeats = 4;
constexpr float Tau = 6.28318531f;

float Hz(float Midi) { return 440.f * FMath::Pow(2.f, (Midi - 69.f) / 12.f); }
float Ramp(double A, double B, double X) { return FMath::SmoothStep(0.f, 1.f, float((X - A) / (B - A))); }
FRandomStream Draws(uint32 Seed, uint32 Key)
{
	uint32 X = Seed * 2654435761u + Key;
	X = (X ^ (X >> 16)) * 0x7feb352du; X = (X ^ (X >> 15)) * 0x846ca68bu;
	return FRandomStream(int32(X ^ (X >> 16)));
}

// Six landscapes, each at most two steps around the circle of fifths from any other.
struct FTonality { int32 Centre; bool bMinor; int32 Scale[7]; float Bright, Glass, Low, Motion; };
const FTonality Keys[6] = {
	{ 5, false, { 0, 2, 4, 5, 7, 9, 11 }, .50f, .45f, .50f, .80f },  // Ocean: F major
	{ 9, true,  { 0, 2, 3, 5, 7, 8, 10 }, .42f, .75f, .35f, .50f },  // Ice: A minor
	{ 7, true,  { 0, 2, 3, 5, 7, 9, 10 }, .46f, .20f, .55f, .42f },  // Desert: G dorian
	{ 2, true,  { 0, 2, 3, 5, 7, 8, 10 }, .34f, .15f, .85f, .55f },  // Volcanic: D minor
	{ 0, false, { 0, 2, 4, 5, 7, 9, 11 }, .52f, .35f, .40f, 1.0f },  // Woods: C major
	{ 10, false,{ 0, 2, 4, 5, 7, 9, 11 }, .55f, .95f, .35f, .65f },  // Aurora: B flat major
};
// Rows 6 and 7 come to rest. Row 8 waits.
const int32 Major[9][4] = { { 0, 5, 3, 4 }, { 0, 2, 3, 0 }, { 3, 0, 1, 5 }, { 0, 4, 5, 3 }, { 5, 3, 0, 4 }, { 3, 4, 2, 5 }, { 3, 1, 4, 0 }, { 5, 3, 4, 0 }, { 0, 0, 0, 0 } };
const int32 Minor[9][4] = { { 0, 5, 2, 6 }, { 0, 3, 5, 0 }, { 5, 6, 0, 0 }, { 0, 2, 3, 5 }, { 3, 0, 5, 6 }, { 0, 6, 5, 3 }, { 3, 3, 4, 0 }, { 0, 3, 4, 0 }, { 0, 0, 0, 0 } };

struct FTone { float Start, Length; int32 Step; };   // beats, beats, scale steps from the chord root
using FPhrase = TArray<FTone>;

// Each kept shape has a phrase of its own.
FPhrase Motif(int32 Number, uint32 Seed)
{
	auto R = Draws(Seed, 40000u + uint32(Number) * 131u);
	static const TArray<float> Rhythms[] = {
		{ 1.5f, .5f, 2, 1, 3 }, { 1, 1, 1.5f, .5f, 1, 3 }, { 2, 1, 1, 1.5f, 2.5f }, { .5f, .5f, 2, 1, 1, 3 }, { 1.5f, 1.5f, 1, 1, 3 }, { 3, .5f, .5f, 1, 3 } };
	const TArray<float>& Lengths = Rhythms[R.RandRange(0, UE_ARRAY_COUNT(Rhythms) - 1)];
	static const int32 Opens[] = { 2, 4, 4, 7, 1 };
	FPhrase P;
	int32 Step = Opens[R.RandRange(0, 4)];
	int32 Way = Step >= 4 ? -1 : 1;
	const int32 Leap = R.RandRange(1, Lengths.Num() - 2);
	float At = 0;
	for (int32 I = 0; I < Lengths.Num(); ++I)
	{
		P.Add({ At, Lengths[I], Step });
		At += Lengths[I];
		// Mostly steps, one leap, and after the leap a turn back toward where it came from.
		if (I == Leap) { Step += Way * R.RandRange(3, 4); Way = -Way; }
		else Step += Way * (R.FRand() < .8f ? 1 : 2);
		if (Step > 9) Way = -1;
		if (Step < 0) Way = 1;
		if (I > Leap && R.FRand() < .25f) Way = -Way;
	}
	// Come to rest on a chord tone.
	static const int32 Rests[] = { -3, 0, 2, 4, 7, 9 };
	int32& End = P.Last().Step;
	int32 Near = Rests[0];
	for (int32 C : Rests) if (FMath::Abs(C - End) < FMath::Abs(Near - End)) Near = C;
	End = Near;
	return P;
}

// Every return leaves one more mark on the phrase. The marks stay.
FPhrase Remembered(int32 Number, int32 Times, uint32 Seed)
{
	FPhrase P = Motif(Number, Seed);
	for (int32 T = 0; T < Times; ++T)
	{
		auto R = Draws(Seed, 50000u + uint32(Number) * 131u + uint32(T));
		const int32 I = R.RandRange(1, P.Num() - 2);
		switch ((R.RandRange(0, 1) + 2 * T + Number) % 4)
		{
		case 0:  // a passing note slips in
			if (P[I].Length >= 1.f)
			{
				const float Half = P[I].Length * .5f;
				const int32 Next = P[I + 1].Step;
				const FTone Slip = { P[I].Start + Half, Half, P[I].Step + (Next >= P[I].Step ? 1 : -1) };
				P[I].Length = Half;
				P.Insert(Slip, I + 1);
				break;
			}
			[[fallthrough]];
		case 1: P[I].Step += R.FRand() < .5f ? 2 : -2; break;               // one note is misremembered
		case 2: for (int32 J = I + 1; J < P.Num() - 1; ++J) P[J].Step = 2 * P[I].Step - P[J].Step; break; // the tail turns over
		default:                                                         // two notes run together
			if (P.Num() > 4) { P[I - 1].Length += P[I].Length; P.RemoveAt(I); }
			break;
		}
		for (FTone& Tone : P) Tone.Step = FMath::Clamp(Tone.Step, -3, 10);
	}
	return P;
}

// ---- 021 ----
// Each bar is a chord and the scale step beneath it. The bass mostly walks down.
struct FStep { int32 Chord, Bass; };
const FStep Walks[2][5][8] = {
	{	// major
		{ { 0, 0 }, { 4, -1 }, { 5, -2 }, { 2, -3 }, { 3, -4 }, { 0, -5 }, { 1, -6 }, { 4, -3 } },
		{ { 5, -2 }, { 3, -4 }, { 0, 0 }, { 4, -1 }, { 5, -2 }, { 3, -4 }, { 0, -5 }, { 4, -3 } },
		{ { 3, -4 }, { 0, -5 }, { 1, -6 }, { 5, -2 }, { 3, -4 }, { 0, -5 }, { 1, -6 }, { 4, -3 } },
		{ { 3, -4 }, { 1, -6 }, { 4, -3 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },          // comes to rest
		{ { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } } },             // waits
	{	// minor, written to suit both the natural and the dorian sixth
		{ { 0, 0 }, { 4, -1 }, { 3, -2 }, { 0, -3 }, { 3, -4 }, { 0, -5 }, { 6, -6 }, { 4, -3 } },
		{ { 0, 0 }, { 2, -5 }, { 6, -1 }, { 3, -4 }, { 0, 0 }, { 2, -5 }, { 3, -4 }, { 4, -3 } },
		{ { 3, -4 }, { 0, -5 }, { 6, -6 }, { 0, 0 }, { 3, -2 }, { 0, -3 }, { 3, -4 }, { 4, -3 } },
		{ { 3, -4 }, { 3, -2 }, { 4, -3 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } },
		{ { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 } } } };

// The theme, in steps of the key: a rise, a long lean, a fall, and a sigh that every version keeps.
constexpr float Third = 1.f / 3.f;
FPhrase Theme()
{
	return { { 0, 4 * Third, 2 }, { 4 * Third, 2 * Third, 4 }, { 2, 2, 7 }, { 4, 3, 6 }, { 7, 1, 4 },
		{ 8, 4 * Third, 5 }, { 28 * Third, 2 * Third, 4 }, { 10, 2, 2 }, { 12, 1, 3 }, { 13, 3, 2 } };
}
// Its second half, played only over open water. It ends without closing.
FPhrase Reply()
{
	return { { 0, 4 * Third, 5 }, { 4 * Third, 2 * Third, 6 }, { 2, 2, 7 }, { 4, 3, 4 }, { 7, 1, 2 },
		{ 8, 4 * Third, 3 }, { 28 * Third, 2 * Third, 2 }, { 10, 2, 1 }, { 12, 1, 2 }, { 13, 3, 1 } };
}
// The first shape is given the theme itself. Every other shape is given a variation.
FPhrase Variation(int32 Number, int32 Times, uint32 Seed)
{
	FPhrase P = Theme();
	if (Number > 0)
	{
		auto R = Draws(Seed, 110000u + uint32(Number) * 131u);
		switch ((R.RandRange(0, 1) + Number) % 3)
		{
		case 0: P[2].Step = 9; P[3].Step = 8; break;                              // reaches higher
		case 1: P[0].Step = 7; P[1].Step = 6; P[2].Step = 4; P[3].Step = 6; break; // begins by falling
		default: P[1].Step = 5; P[2].Length = 1; P.Insert({ 3, 1, 8 }, 3); break;  // turns above the note
		}
		const int32 Last = P.Num();
		if (R.FRand() < .5f) for (int32 I = Last - 5; I < Last - 2; ++I) P[I].Step += 2;
		else { P[Last - 5].Length += P[Last - 4].Length; P.RemoveAt(Last - 4); }
	}
	// Every return leaves one more mark, away from the opening and the sigh.
	for (int32 T = 0; T < Times; ++T)
	{
		auto R = Draws(Seed, 120000u + uint32(Number) * 131u + uint32(T));
		const int32 I = R.RandRange(4, P.Num() - 3);
		if ((T + Number) % 2 && P[I].Length >= 1.f)
		{
			const float Half = P[I].Length * .5f;
			const FTone Slip = { P[I].Start + Half, Half, P[I].Step + (P[I + 1].Step >= P[I].Step ? 1 : -1) };
			P[I].Length = Half;
			P.Insert(Slip, I + 1);
		}
		else P[I].Step = FMath::Clamp(P[I].Step + (R.FRand() < .5f ? 2 : -2), 0, 9);
	}
	return P;
}
// 024: a second tune, for the middle of a passage. Long notes that climb and lean, then the same sigh.
FPhrase Second()
{
	return { { 0, 3, 4 }, { 3, 1, 5 }, { 4, 2, 6 }, { 6, 2, 4 }, { 8, 4 * Third, 7 }, { 28 * Third, 2 * Third, 6 }, { 10, 2, 5 }, { 12, 1, 3 }, { 13, 3, 2 } };
}
struct FSung { FPhrase Notes; int32 From, FirstBeat; float Velocity; int32 Voice, Shift; const TCHAR* Why; };

struct FPartial { float C, S, CR, SR, Decay; };

struct FStruck
{
	// Paired partials beat slowly, as the strings of one note do.
	TArray<FPartial, TInlineAllocator<56>> Parts;
	double Off = 0;           // seconds until the damper falls
	float Damp = 1, DampRate = 1, L = 1, R = 1, Send = .3f;
	float Knock = 0, KnockDecay = 0, KnockLow = 0;
	int32 Age = 0, Rise = 1;
	bool bDone = false;
};

struct FBowed
{
	float Phase[3] = {}, Target = 0, Level = 0, Freq = 220, Goal = 220, Pan = 0, Sway = 0;
	float Low1L = 0, Low2L = 0, Low1R = 0, Low2R = 0;
	int32 Note = -1;
};

struct FPending { double At; int32 Voice; float Note, Velocity, Length, Pan; };

struct FLine
{
	TArray<float> Data; int32 Head = 0;
	void Size(int32 N) { Data.Init(0.f, N); Head = 0; }
	float Read(float Back) const
	{
		const int32 N = Data.Num();
		float P = Head - Back; if (P < 0) P += N;
		const int32 I = int32(P); const float F = P - I;
		return FMath::Lerp(Data[I % N], Data[(I + 1) % N], F);
	}
	void Write(float V) { Data[Head] = V; if (++Head == Data.Num()) Head = 0; }
};
}

struct FNocturne::FImpl
{
	double Rate, Dt;
	double Clock = 0;             // real seconds
	double NextBar = 0;
	int32 Bar = 0;                // since the piece began
	int32 PhraseBar = 0;          // within the current four chords
	int32 PhraseCount = 0;
	int32 Progression = -1, KeyNow = 0;
	int32 Section = -1, SectionBar = 0;
	int32 LastHeard = -1;
	TArray<int32> Voicing;
	int32 LastMelody = 72;
	TArray<FPending> Queue;
	TArray<FStruck> Struck;
	FBowed Strings[8];
	FBowed Low;
	FBowed Voice;
	FBowed Thread;                // 020: the one note held through the quiet
	bool bAsked = false;
	TArray<FSung> Sung;           // 021: phrases under way, given out a bar at a time
	int32 LastBass = 41, CelloNote = 53, Role = 0, LastLead = 1;
	bool bPianoLast = false;
	int32 LastWay = -1, TurnBar = 0, TurnRest = 1, Turns = 0, LastTop = 69;   // 023
	int32 TurnLong = 8, LastInner = 60;              // 024
	double Broad = 1;             // 020: bars lengthen as the music settles
	double VoiceOff = 0;
	float StringsLevel = 0, StringsGoal = 0, Cutoff = 900, CutoffGoal = 900;
	float SubPhase = 0, SubLevel = 0, SubGoal = 0, SubFreq = 43, SubFreqGoal = 43;
	float AirLevel = 0, AirGoal = 0, Air1[2] = {}, Air2[2] = {}, Air3[2] = {};
	float Volume = 0;
	uint32 NoiseState = 22222;
	FLine Pre[2], Diff[2][3], Tank[8];
	float Damp[8] = {}, Lfo = 0, HighL = 0, HighR = 0, WasL = 0, WasR = 0, Limit = 1;
	TArray<FString>* Log = nullptr;
	TArray<FScoreNote>* Notes = nullptr;
	int32 PadNote[4] = { -1, -1, -1, -1 };  // where each held pad note sits in Notes
	int32 ThreadNote = -1;
	bool bMuffled = false;
	float Hiss = 0;

	explicit FImpl(double InRate) : Rate(InRate), Dt(1.0 / InRate)
	{
		static const int32 Lengths[8] = { 2473, 2767, 3217, 3557, 3907, 4127, 4639, 5101 };
		static const int32 Short[2][3] = { { 241, 557, 863 }, { 269, 523, 907 } };
		const double K = Rate / 48000.0;
		for (int32 I = 0; I < 8; ++I) Tank[I].Size(int32(Lengths[I] * K) + 64);
		for (int32 C = 0; C < 2; ++C)
		{
			Pre[C].Size(int32(.031 * Rate));
			for (int32 I = 0; I < 3; ++I) Diff[C][I].Size(int32(Short[C][I] * K));
		}
		for (int32 I = 0; I < 8; ++I) { Strings[I].Pan = -.75f + 1.5f * I / 7.f; Strings[I].Sway = I * 1.7f; for (int32 J = 0; J < 3; ++J) Strings[I].Phase[J] = .13f * I + .31f * J; }
	}

	float Noise() { NoiseState = NoiseState * 1664525u + 1013904223u; return float(int32(NoiseState)) * 4.6566e-10f; }

	void Strike(int32 VoiceKind, float Note, float Velocity, float Length, float Pan)
	{
		FStruck S;
		const float F0 = Hz(Note);
		const float Angle = (.5f + .5f * Pan) * HALF_PI;
		S.L = FMath::Cos(Angle); S.R = FMath::Sin(Angle);
		auto R = Draws(uint32(Note * 100.f), uint32(int64(Clock * 1000)));
		auto Ring = [&](float F, float Amp, float T60)
		{
			if (F > .42f * Rate || FMath::Abs(Amp) < 1e-5f) return;
			const float Phase = Tau * R.FRand(), W = Tau * F * float(Dt);
			S.Parts.Add({ Amp * FMath::Cos(Phase), Amp * FMath::Sin(Phase), FMath::Cos(W), FMath::Sin(W), FMath::Exp(-6.908f * float(Dt) / T60) });
		};
		if (VoiceKind == 0 || VoiceKind == 3 || VoiceKind == 5)
		{
			// 021 sits closer to the instrument: uneven strings, more felt and key, less room.
			const bool bClose = VoiceKind != 0, bSoft = VoiceKind == 5;
			auto Wood = Draws(uint32(Note), 977u);
			// Felt piano. Softer strikes lose their upper partials first.
			const float B = .00022f * FMath::Pow(2.f, (Note - 48.f) / 14.f);
			const float Hard = FMath::Lerp(760.f, bSoft ? 2000.f : 2700.f, Velocity) * FMath::Pow(F0 / 262.f, .33f);
			const float T0 = FMath::Clamp(15.f * FMath::Pow(2.f, -(Note - 45.f) / 15.f), 1.6f, 19.f);
			const float Level = .30f * FMath::Pow(Velocity, 1.35f) * FMath::Pow(262.f / F0, .14f);
			for (int32 N = 1; N <= 22; ++N)
			{
				const float F = N * F0 * FMath::Sqrt((1.f + B * N * N) / (1.f + B));
				if (F > 7500.f) break;
				float Amp = Level * FMath::Exp(-F / Hard) / FMath::Pow(float(N), .55f) * (.25f + .75f * FMath::Abs(FMath::Sin(N * PI / 7.6f)));
				if (N == 1) Amp *= 1.15f * FMath::GetMappedRangeValueClamped(FVector2f(40.f, 110.f), FVector2f(.35f, 1.f), F0);
				if (bClose) Amp *= .72f + .56f * Wood.FRand();
				if (bMuffled) Amp *= 1.12f * FMath::Exp(-F / 2100.f);
				// v2: the upper middle is held back a little further, as thicker felt would.
				if (bSoft) Amp *= 1.f - .38f * FMath::SmoothStep(700.f, 1800.f, F);
				const float T = T0 / (1.f + .16f * (N - 1) + F * F * 6e-8f);
				const float Split = F * (.00016f + .00022f * R.FRand());
				Ring(F - Split, Amp * .62f, T * .42f);
				Ring(F + Split, Amp * .38f, T);
			}
			S.Rise = int32(FMath::Lerp(.0065f, .0025f, Velocity) * Rate);
			S.Knock = .020f * Velocity;
			S.KnockDecay = FMath::Exp(-6.9f * float(Dt) / .07f);
			S.Off = Length;
			S.DampRate = FMath::Exp(-6.9f * float(Dt) / FMath::GetMappedRangeValueClamped(FVector2f(36.f, 84.f), FVector2f(1.5f, .7f), Note));
			S.Send = .34f;
			if (bClose) { S.Send = .22f; S.Knock = .010f + .034f * Velocity; S.KnockDecay = FMath::Exp(-6.9f * float(Dt) / .045f); S.Rise = int32(FMath::Lerp(.009f, .003f, Velocity) * Rate); }
			if (bSoft)
			{
				// The hammer's felt and the wood behind it: a short low thump with two dull modes.
				S.Knock = .030f + .050f * Velocity; S.KnockDecay = FMath::Exp(-6.9f * float(Dt) / .065f); S.Rise = int32(FMath::Lerp(.012f, .006f, Velocity) * Rate);
				Ring(96.f + 18.f * Wood.FRand(), .020f * (.4f + Velocity), .11f); Ring(188.f + 40.f * Wood.FRand(), .011f * (.4f + Velocity), .07f);
			}
		}
		else if (VoiceKind == 4)
		{
			// The pedal: a soft wooden sound with no pitch.
			S.Knock = .06f * Velocity;
			S.KnockDecay = FMath::Exp(-6.9f * float(Dt) / .16f);
			S.Rise = int32(.012f * Rate); S.Off = .3; S.Send = .15f;
		}
		else
		{
			// Glass: a clean tone, its octave and a brief high chime.
			const float Level = .085f * Velocity;
			Ring(F0 * .9994f, Level * .6f, 4.6f);
			Ring(F0 * 1.0006f, Level * .5f, 5.4f);
			Ring(F0 * 2.002f, Level * .22f, 2.4f);
			Ring(F0 * 4.01f, Level * .10f, .9f);
			Ring(F0 * 6.7f, Level * .035f, .22f);
			S.Rise = int32(.004f * Rate);
			S.Off = 30; S.Send = .75f;
		}
		Struck.Add(MoveTemp(S));
		if (Struck.Num() > 56) Struck.RemoveAt(0);
	}

	// ---- The composer ----

	const FTonality& Key() const { return Keys[KeyNow]; }
	int32 Pitch(int32 Degree) const
	{
		const int32 Octave = FMath::FloorToInt(Degree / 7.f);
		return Key().Centre + Key().Scale[Degree - 7 * Octave] + 12 * Octave;
	}
	int32 ChordAt(int32 InPhrase) const { return (Key().bMinor ? Minor : Major)[FMath::Max(0, Progression)][FMath::Clamp(InPhrase / 2, 0, 3)]; }
	// Root, third, fifth, then the seventh, and the ninth where it is a whole step.
	void Tones(int32 Chord, TArray<int32>& Out) const
	{
		Out = { Pitch(Chord) % 12, Pitch(Chord + 2) % 12, Pitch(Chord + 4) % 12 };
		const int32 Ninth = Pitch(Chord + 8) - Pitch(Chord + 7);
		Out.Add(Ninth == 2 ? Pitch(Chord + 8) % 12 : Pitch(Chord + 6) % 12);
	}
	void Voice4(int32 Chord)
	{
		// Of every way to hold this chord, take the one that moves least.
		TArray<int32> Set; Tones(Chord, Set);
		if (Voicing.Num() != 4) Voicing = { 53, 57, 60, 67 };
		TArray<int32> Best; float Cost = 1e9f;
		TArray<int32> Pool;
		for (int32 N = 50; N <= 74; ++N) if (Set.Contains(N % 12)) Pool.Add(N);
		for (int32 A = 0; A < Pool.Num(); ++A) for (int32 B = A + 1; B < Pool.Num(); ++B)
		for (int32 C = B + 1; C < Pool.Num(); ++C) for (int32 D = C + 1; D < Pool.Num(); ++D)
		{
			const int32 V[4] = { Pool[A], Pool[B], Pool[C], Pool[D] };
			int32 Heard = 0; float This = 0;
			for (int32 I = 0; I < 4; ++I) { Heard |= 1 << Set.Find(V[I] % 12); This += FMath::Abs(V[I] - Voicing[I]); }
			This += 6.f * (4 - FMath::CountBits(uint32(Heard)));
			for (int32 I = 0; I < 3; ++I) { const int32 Gap = V[I + 1] - V[I]; This += Gap < 3 ? 7.f : Gap > 9 ? 3.f : 0.f; }
			This += .25f * FMath::Abs(V[0] - 53) + .2f * FMath::Abs(V[3] - 68);
			if (This < Cost) { Cost = This; Best = { V[0], V[1], V[2], V[3] }; }
		}
		if (Best.Num()) Voicing = Best;
	}

	void Play(double At, int32 VoiceKind, float Note, float Velocity, float Length, float Pan, const TCHAR* Why)
	{
		Queue.Add({ At, VoiceKind, Note, FMath::Clamp(Velocity, .02f, 1.f), Length, Pan });
		if (VoiceKind == 4) return;
		if (Notes && VoiceKind != 1) Notes->Add({ At, VoiceKind == 2 ? 1 : 0, int32(Note), Velocity, Length });
		if (Log) Log->Add(FString::Printf(TEXT("%.3f,%s,%d,%.3f,%.2f,%s"), At, VoiceKind == 0 || VoiceKind == 3 || VoiceKind == 5 ? TEXT("piano") : VoiceKind == 1 ? TEXT("glass") : TEXT("low voice"), int32(Note), Velocity, Length, Why));
	}

	// Lay a phrase over the chords beneath it. Long notes and downbeats take chord tones; the rest stay in the key.
	void Sing(const FPhrase& P, double At, float Stretch, float Velocity, int32 VoiceKind, int32 Shift, const TCHAR* Why, FRandomStream& R, int32 First = 0, int32 Count = 99, float Slower = 1.f)
	{
		int32 Was = -1;
		const int32 Base = Pitch(ChordAt(PhraseBar));
		int32 Root = Base; while (Root < 60) Root += 12; while (Root > 69) Root -= 12;
		for (int32 I = First; I < FMath::Min(P.Num(), First + Count); ++I)
		{
			const FTone& T = P[I];
			const float Beats = (T.Start - P[First].Start) * Stretch;
			const int32 Chord = ChordAt(PhraseBar + int32(Beats) / BarBeats);
			// Hold the phrase to its own contour, then settle it on the harmony of the moment.
			const int32 HomeStep = ChordAt(PhraseBar) + T.Step;
			int32 Note = Pitch(HomeStep) - Base + Root + Shift;
			const bool bLeans = T.Length * Stretch >= 1.4f || FMath::Fmod(Beats, 2.f) < .01f || I == P.Num() - 1;
			if (bLeans)
			{
				TArray<int32> Set; Tones(Chord, Set);
				for (int32 D = 0; D < 7; ++D)
				{
					if (Set.Contains((Note - D + 120) % 12)) { Note -= D; break; }
					if (Set.Contains((Note + D) % 12)) { Note += D; break; }
				}
			}
			if (Note == Was && T.Length < 1.f) continue;
			Was = Note;
			// The middle of a phrase is fullest. The last note is set down gently.
			const float Arc = .80f + .28f * FMath::Sin(PI * (I + .6f) / (P.Num() + .4f)) - (I == P.Num() - 1 ? .10f : 0.f);
			const double Late = I == P.Num() - 1 ? .05 : 0.0;
			Play(At + Beats * Beat * Slower + Late + .016 * (R.FRand() - .5), VoiceKind, float(Note), Velocity * Arc * (.94f + .12f * R.FRand()),
				float(T.Length * Stretch * Slower * Beat * 1.15 + .9), FMath::Clamp((Note - 66) * .022f, -.5f, .5f), Why);
		}
	}

	// 020: a low note that belongs to the resting chord of this key and of the key the return will be in.
	int32 CommonTone(int32 NextKey)
	{
		TArray<int32> Here, There;
		Tones(0, Here);
		const int32 Was = KeyNow; KeyNow = NextKey; Tones(0, There); KeyNow = Was;
		for (int32 N : Here) if (There.Contains(N)) return N < 9 ? 48 + N : 36 + N;
		return 48 + Here[0] % 12;
	}
	void HoldThread(double At, int32 Note)
	{
		if (Note > 0) { Thread.Note = Note; Thread.Goal = Hz(float(Note)); if (Thread.Level < .01f) Thread.Freq = Thread.Goal; }
		Thread.Target = Note > 0 ? 1.f : 0.f;
		if (Notes && ThreadNote >= 0) { (*Notes)[ThreadNote].Length = float(At - (*Notes)[ThreadNote].At); ThreadNote = -1; }
		if (Notes && Note > 0) ThreadNote = Notes->Add({ At, 2, Note, .22f, 30.f });
		if (Log) Log->Add(FString::Printf(TEXT("%.3f,strings,%d,%.3f,0,%s"), At, Thread.Note, Thread.Target, Note > 0 ? TEXT("thread begins") : TEXT("thread ends")));
	}

	void GiveOut(double At, double Stretch, int32 Chord, FRandomStream& R)
	{
		// Give out this bar of every phrase under way.
		for (int32 L = Sung.Num() - 1; L >= 0; --L)
		{
			const FSung& G = Sung[L];
			const float First = float((Bar - G.From) * BarBeats + G.FirstBeat);
			for (int32 I = 0; I < G.Notes.Num(); ++I)
			{
				const FTone& N = G.Notes[I];
				if (N.Start < First - .01f || N.Start >= First + BarBeats - .01f) continue;
				const float Arc = .82f + .26f * FMath::Sin(PI * (I + .6f) / (G.Notes.Num() + .4f)) - (I == G.Notes.Num() - 1 ? .12f : 0.f);
				// The sigh always falls by one step, onto whatever the harmony allows.
				const int32 Step = I == G.Notes.Num() - 2 ? Settled(G.Notes.Last(), Chord) + 1 : Settled(N, Chord);
				Play(At + (N.Start - First) * Beat * Stretch + .018 + .014 * R.FRand(), G.Voice, SungPitch(Step) + G.Shift, G.Velocity * Arc * (.95f + .1f * R.FRand()),
					float(N.Length * Beat * Stretch + .55), .06f + .012f * N.Step, G.Why);
			}
			if (First + BarBeats >= 16) Sung.RemoveAt(L);
		}
	}

	// ---- 021: one theme, a left hand that flows with the water, and a slow build ----

	FStep Walk(int32 Row, int32 InBar) const { return Walks[Key().bMinor ? 1 : 0][Row][InBar & 7]; }
	int32 Home() const { int32 N = Pitch(0); while (N < 57) N += 12; while (N > 68) N -= 12; return N; }
	// Held notes belong to the chord. Passing notes only to the key.
	int32 Settled(const FTone& N, int32 Chord) const
	{
		const int32 Off = ((N.Step - Chord) % 7 + 7) % 7;
		return N.Length < 1.3f || Off == 0 || Off == 2 || Off == 4 ? N.Step : Off == 6 ? N.Step + 1 : N.Step - 1;
	}
	float SungPitch(int32 Step) const { return float(Home() + Pitch(Step) - Pitch(0)); }

	void ComposeTheme(const FScoreInput& In)
	{
		const double T = In.Time + .5 * BarBeats * Beat * In.Speed;
		const FRemembrance S(T, In.Period, In.Seed, In.Act);
		const double X = S.X, At = NextBar, BarTime = FMath::Max(.01, BarBeats * Beat * In.Speed);
		auto R = Draws(In.Seed, 130000u + uint32(Bar));

		// 0 open water, 1 the quiet, 2 a return, 3 one shape becoming another, 5 coming to rest.
		const double ToDark = X < -17 ? (-17 - X) / BarTime : 1e6;
		int32 Now = X < -17 ? 0 : X < -7.5 ? 1 : X < 1.5 ? 2 : X < 9 ? 3 : 0;
		if (Section == 5 && SectionBar < 4 && X < -11) Now = 5;
		else if (Section >= 0 && Section != 1 && SectionBar % 2) Now = Section;
		else if (Now == 0 && ToDark <= 4 && ToDark > 1) Now = 5;
		const bool bTurn = Now != Section;
		if (bTurn) { Section = Now; SectionBar = 0; }
		if (bTurn || PhraseBar >= 8)
		{
			PhraseBar = 0;
			++PhraseCount;
			auto Q = Draws(In.Seed, 140000u + uint32(PhraseCount));
			if (Now == 1 || (Now == 2 && bTurn)) KeyNow = FMath::Clamp(In.Returning, 0, 5);
			else if (Now != 5) KeyNow = FMath::Clamp(In.Landscape, 0, 5);
			const int32 Was = Progression;
			Progression = Now == 1 ? 4 : Now == 5 ? 3 : Now == 2 || Bar == 0 ? 0 : Now == 3 ? 1 : Q.RandRange(0, 2);
			if (Now == 0 && Progression == Was) Progression = (Progression + 1) % 3;
		}
		const FStep Here = Walk(Progression, PhraseBar);
		const FTonality& K = Key();

		const float Slow = float(.06478 * T);
		const float Breath = FMath::SmoothStep(-.78f, .78f, .44f * FMath::Sin(.3696f * float(T) + FMath::Sin(Slow)) + .36f * FMath::Cos(.1461f * float(T)) + .2f * FMath::Sin(Slow));
		const float Event = Now == 0 ? S.Strength : 0.f;
		const float Ebb = Now == 0 && X > 9 ? 1.f - Ramp(11, 22, X) : 0.f;

		// Time breathes: a little forward in the middle of four bars, a little held at the end.
		static const double Push[4] = { 1.0, .985, .99, 1.045 };
		Broad = Now == 5 ? 1.0 + .045 * SectionBar : Now == 1 ? 1.0 : Push[PhraseBar & 3];
		const double Long = BarBeats * Beat * Broad * (1.0 + .04 * In.Night), Stretch = Long / (BarBeats * Beat);

		// The left hand.
		int32 Low1 = Pitch(Here.Bass + 7) % 12 + 36;
		if (Now == 1) Low1 = LastBass;
		else { if (Low1 - LastBass > 6 && Low1 - 12 >= 33) Low1 -= 12; LastBass = Low1; }
		int32 Flow;
		switch (Now)
		{
		case 1: Flow = -1; break;
		case 2: Flow = SectionBar < 1 ? 0 : SectionBar < 2 ? 1 : SectionBar < 4 ? 2 : 3; break;
		case 3: Flow = 3; break;
		case 5: Flow = SectionBar < 2 ? 2 : SectionBar < 3 ? 1 : 0; break;
		default: Flow = Bar < 2 ? 1 : Event > .3f ? (S.Event == 4 ? 1 : 3) : Ebb > .5f ? 3 : Breath > .55f ? 3 : Breath > .18f ? 2 : 1; break;
		}
		if (Now == 0 && In.Stillness > .7f && Event < .3f && Flow > 1) --Flow;
		if (Flow >= 0)
		{
			TArray<int32> Rungs = { Low1 };
			const int32 Triad[3] = { Pitch(Here.Chord) % 12, Pitch(Here.Chord + 2) % 12, Pitch(Here.Chord + 4) % 12 };
			for (int32 N = Low1 + 7; N <= 67 && Rungs.Num() < 6; ++N)
				if ((N % 12 == Triad[0] || N % 12 == Triad[1] || N % 12 == Triad[2]) && (N - Rungs.Last() >= 5 || (N >= 50 && N - Rungs.Last() >= 3))) Rungs.Add(N);
			// Now and then the ninth, which leans on the note beneath it.
			const int32 Ninth = Pitch(Here.Chord + 8) - Pitch(Here.Chord + 7);
			if (Ninth == 2 && R.FRand() < .35f)
				for (int32 I = 2; I < Rungs.Num(); ++I) if (Rungs[I] % 12 == Triad[0]) { Rungs[I] += 2; break; }
			static const int32 Shapes[3][12] = { { 0, 1, 2, 3, 2, 1, 2, 1, 2, 3, 2, 1 }, { 0, 1, 2, 3, 4, 3, 2, 1, 2, 3, 2, 1 }, { 0, 2, 1, 3, 2, 4, 3, 2, 1, 2, 3, 2 } };
			static const int32 Masks[4] = { 0x001, 0x249, 0x3CF, 0xFFF };   // the bass alone, four notes, eight, twelve
			const int32* Shape = Shapes[Draws(In.Seed, 150000u + uint32(Bar / 4)).RandRange(0, 2)];
			const float Soft = (Now == 3 ? .25f : Now == 2 ? .185f : Now == 5 ? .20f - .015f * SectionBar : .185f + .035f * Breath + .03f * Event) * (PhraseBar >= 4 ? .93f : 1.f) * (1.f - .10f * In.Night);
			int32 Played = 0;
			if (Now == 5 && SectionBar == 3)
				for (int32 I = 0; I < FMath::Min(4, Rungs.Num()); ++I) Play(At + .11 * I, 3, float(Rungs[I]), Soft * (I ? .8f : 1.1f), 9.f, -.3f + .12f * I, TEXT("rest"));
			else for (int32 I = 0; I < 12; ++I)
			{
				if (!(Masks[Flow] >> I & 1)) continue;
				int32 Rung = FMath::Min(Flow == 1 ? Played : Shape[I], Rungs.Num() - 1);
				if (Flow == 1 && Event > .3f) Rung = Played % 2 ? Rungs.Num() - 1 : FMath::Min(Played, 1);
				++Played;
				const double When = I * Long / 12 + (I ? .013 * R.FRand() : 0.0);
				const float Weight = I == 0 ? 1.18f : I == 6 ? .86f : .62f + .05f * Rung + .08f * R.FRand();
				Play(At + When, 3, float(Rungs[Rung]), Soft * Weight, float(Long - When + (I == 0 ? .5 : .22)), -.38f + .11f * Rung, I == 0 ? TEXT("bass") : TEXT("flow"));
			}
			// Contours and whirlpool put a little light on the top of the figure.
			if ((S.Event == 2 || S.Event == 3) && Event > .4f)
				for (int32 I = 0; I < 3; ++I) Play(At + (4 * I + 2) * Long / 12, 1, float(Rungs[FMath::Max(1, Rungs.Num() - 1 - I)] + 24), .11f * Event, 3.f, .6f * FMath::Sin(Tau * (Bar * 3 + I) / 8.f), TEXT("light"));
		}

		// What is held.
		if (Now != 1)
		{
			Voice4(Here.Chord);
			for (int32 I = 0; I < 4; ++I)
			{
				FBowed& A = Strings[I]; FBowed& B = Strings[I + 4];
				FBowed& Held = A.Target > 0 ? A : B; FBowed& Free = A.Target > 0 ? B : A;
				if (Held.Note == Voicing[I] && Held.Target > 0) continue;
				Held.Target = 0;
				Free.Note = Voicing[I]; Free.Freq = Free.Goal = Hz(float(Voicing[I])); Free.Target = I == 0 ? 1.f : .82f;
			}
			SubFreqGoal = Hz(float(Low1 > 40 ? Low1 - 12 : Low1));
		}
		else for (FBowed& B : Strings) B.Target = 0;
		// Piano alone, then the cello, then everyone, then piano alone again.
		StringsGoal = Now == 1 ? 0.f : Now == 5 ? .20f - .05f * SectionBar : Now == 2 ? .42f * Ramp(-4, 1.5, X) : Now == 3 ? .92f
			: Bar < 6 ? 0.f : FMath::Max(.75f * Ebb, .26f * Breath + (S.Event == 1 ? .5f : .16f) * Event);
		CutoffGoal = FMath::Lerp(560.f, 1800.f, K.Bright * (1.f - .22f * In.Night)) * (.70f + .45f * StringsGoal);
		SubGoal = Now == 1 ? .02f : K.Low * (.10f + (Now == 3 ? .22f : 0.f) + .15f * Event);
		AirGoal = Now == 1 ? .10f : .20f + .25f * Breath + .4f * Event;

		// The right hand.
		auto Times = [&](int32 Number) { return FRemembrance::TimesReturned(Number, S.Cycle, In.Seed); };
		auto Begin = [&](const FPhrase& P, int32 FirstBeat, float Velocity, int32 Kind, int32 Shift, const TCHAR* Why) { Sung.Add({ P, Bar, FirstBeat, Velocity, Kind, Shift, Why }); };
		bool bCello = false;
		if (Now == 0 && Sung.Num() == 0 && (Bar == 2 || (Bar >= 8 && PhraseBar % 4 == 0)) && ToDark > 6)
		{
			const int32 Choosing = S.Choosing(T);
			if (Ebb > .6f) Begin(Variation(S.Into, Times(S.Into) + 1, In.Seed), 0, .30f, 3, 0, TEXT("letting go"));
			else if (Choosing >= 0) { Begin(Variation(Choosing, 0, In.Seed), 0, .36f, 3, 0, LastHeard == Choosing ? TEXT("first heard, again") : TEXT("first heard")); LastHeard = Choosing; }
			else if (R.FRand() < .5f) Begin(Reply(), 0, .31f, 3, 0, TEXT("reply"));
			else if (R.FRand() < .4f) Begin(Theme(), 8, .20f, 3, 12, TEXT("far away"));
		}
		else if (Now == 5)
		{
			static const int32 Falls[2][7] = { { 7, 6, 5, 4, 4, 3, 2 }, { 5, 4, 3, 2, 1, -1, 0 } };
			const int32* Fall = Falls[Draws(In.Seed, 90000u + uint32(S.Cycle)).RandRange(0, 1)];
			for (int32 I = 2 * SectionBar; I < FMath::Min(2 * SectionBar + 2, 7); ++I)
			{
				const double Into = I == 6 ? .42 : (I % 2 ? 8 : 0) * Long / 12;
				Play(At + Into + .02, 3, SungPitch(Fall[I]), .35f - .024f * I, I == 6 ? 9.f : I % 2 ? 2.2f : 3.6f, .12f, TEXT("settling"));
			}
			if (SectionBar == 3) { HoldThread(At, CommonTone(FMath::Clamp(In.Returning, 0, 5))); bAsked = false; }
		}
		else if (Now == 1)
		{
			if (Thread.Target <= 0) { HoldThread(At, CommonTone(KeyNow)); bAsked = false; }
			if (!bAsked && (-7.5 - X) / BarTime <= 3.1)
			{
				// The opening of the phrase, over nothing. It stops on the note that leans.
				bAsked = true;
				const FPhrase P = Variation(S.From, Times(S.From) + 1, In.Seed);
				int32 Count = 0; float Top = 0;
				while (Count < P.Num() && P[Count].Start <= 4.01f) { Top = FMath::Max(Top, SungPitch(Settled(P[Count], Walk(0, int32(P[Count].Start) / 4).Chord))); ++Count; }
				for (int32 I = 0; I < Count; ++I)
					Play(At + P[I].Start * Beat * 1.2 + .015 * R.FRand(), 3, SungPitch(Settled(P[I], Walk(0, int32(P[I].Start) / 4).Chord)) - (Top > 74 ? 12 : 0),
						.23f - .012f * I, float(P[I].Length * Beat * 1.3 + (I == Count - 1 ? 3.0 : .8)), .05f, TEXT("question"));
			}
		}
		else if (Now == 2)
		{
			const FPhrase P = Variation(S.From, Times(S.From) + 1, In.Seed);
			if (SectionBar == 0) Begin(P, 0, .40f, 3, 0, TEXT("returning"));
			if (SectionBar == 4) { Begin(P, 8, .36f, 3, 0, TEXT("returning, again")); HoldThread(At, 0); }
			bCello = SectionBar >= 2;
		}
		else if (Now == 3)
		{
			const FPhrase B = Variation(S.Into, Times(S.Into) + 1, In.Seed);
			if (SectionBar == 0)
			{
				// The first half belongs to the shape that is leaving, the second to the one arriving.
				FPhrase P;
				for (const FTone& N : Variation(S.From, Times(S.From) + 1, In.Seed)) if (N.Start < 8) P.Add(N);
				for (const FTone& N : B) if (N.Start >= 8) P.Add(N);
				Begin(P, 0, .50f, 3, 0, TEXT("one becoming another"));
				Begin(P, 0, .27f, 3, 12, TEXT("one becoming another, above"));
			}
			else if (SectionBar == 4) { Begin(B, 8, .44f, 3, 0, TEXT("arrived")); Begin(B, 8, .22f, 3, 12, TEXT("arrived, above")); }
			bCello = true;
		}
		if (Now != 1 && Now != 2 && Now != 5 && Thread.Target > 0) HoldThread(At, 0);
		if (Ebb > .3f || (S.Event == 1 && Event > .4f)) bCello = true;

		GiveOut(At, Stretch, Here.Chord, R);
		// The cello moves as little as it can, a sixth or so beneath the tune.
		if (bCello)
		{
			int32 Best = 53;
			for (int32 N = 48, Cost = 99; N <= 60; ++N)
			{
				const int32 Off = N % 12;
				if (Off != Pitch(Here.Chord + 2) % 12 && Off != Pitch(Here.Chord + 4) % 12 && Off != Pitch(Here.Chord) % 12) continue;
				const int32 This = FMath::Abs(N - CelloNote) + (N == CelloNote ? 4 : 0) + (Off == Low1 % 12 ? 3 : 0);
				if (This < Cost) { Cost = This; Best = N; }
			}
			CelloNote = Best;
			Play(At + .05, 2, float(Best), Now == 3 ? .34f : .24f, float(Long + .7), 0, TEXT("cello"));
		}
		++Bar; ++PhraseBar; ++SectionBar;
	}

	// ---- 022: a short loop, few notes, and instruments that take turns ----

	void Pad(double At, int32 Chord, bool bOn)
	{
		if (bOn) Voice4(Chord);
		for (int32 I = 0; I < 4; ++I)
		{
			FBowed& A = Strings[I]; FBowed& B = Strings[I + 4];
			FBowed& Held = A.Target > 0 ? A : B; FBowed& Free = A.Target > 0 ? B : A;
			if (bOn && Held.Note == Voicing[I] && Held.Target > 0) continue;
			Held.Target = 0;
			if (Notes && PadNote[I] >= 0) { (*Notes)[PadNote[I]].Length = float(At - (*Notes)[PadNote[I]].At); PadNote[I] = -1; }
			if (!bOn) continue;
			Free.Note = Voicing[I]; Free.Freq = Free.Goal = Hz(float(Voicing[I])); Free.Target = I == 0 ? 1.f : .82f;
			if (Notes) PadNote[I] = Notes->Add({ At, 3, Voicing[I], .22f, 9.f });
		}
	}

	void ComposeSpare(const FScoreInput& In)
	{
		const double T = In.Time + .5 * BarBeats * Beat * In.Speed;
		const FRemembrance S(T, In.Period, In.Seed, In.Act);
		const double X = S.X, At = NextBar, BarTime = FMath::Max(.01, BarBeats * Beat * In.Speed);
		auto R = Draws(In.Seed, 160000u + uint32(Bar));
		bMuffled = true;

		// Sections as in 021. The pulse never changes.
		const double ToDark = X < -17 ? (-17 - X) / BarTime : 1e6;
		int32 Now = X < -17 ? 0 : X < -7.5 ? 1 : X < 1.5 ? 2 : X < 9 ? 3 : 0;
		if (Section == 5 && SectionBar < 4 && X < -11) Now = 5;
		else if (Section >= 0 && Section != 1 && SectionBar % 2) Now = Section;
		else if (Now == 0 && ToDark <= 4 && ToDark > 1) Now = 5;
		if (Now != Section)
		{
			Section = Now; SectionBar = 0;
			// The key changes only in the dark. Four chords go round until the next one.
			if (KeyNow < 0 || Bar == 0) KeyNow = FMath::Clamp(In.Landscape, 0, 5);
			if (Now == 1) KeyNow = FMath::Clamp(In.Returning, 0, 5);
			Progression = Now == 1 ? 4 : Now == 5 ? 3 : Now == 0 && S.Cycle % 2 ? 1 : 0;
		}
		const FStep Here = Walk(Progression, SectionBar & 3);
		Broad = 1;

		// Who plays. 0 piano with the tune, 1 cello, 2 pad and room, 3 piano figure alone.
		static const int32 Orders[3][6] = { { 0, 1, 2, 3, 1, 2 }, { 2, 0, 1, 2, 3, 1 }, { 1, 2, 3, 1, 2, 0 } };
		auto Times = [&](int32 Number) { return FRemembrance::TimesReturned(Number, S.Cycle, In.Seed); };
		auto Begin = [&](const FPhrase& P, int32 FirstBeat, float Velocity, int32 Kind, const TCHAR* Why) { Sung.Add({ P, Bar, FirstBeat, Velocity, Kind, Kind == 2 ? -12 : 0, Why }); };
		if (Now == 0 && SectionBar % 4 == 0)
		{
			const int32 Block = SectionBar / 4;
			// After a return this stretch still belongs to the cycle that is ending.
			Role = Orders[Bar == Block * 4 ? 0 : 1 + (X > 0 ? S.Cycle : S.Cycle - 1) % 2][Block % 6];
			const int32 Choosing = S.Cycle == 0 && X < 0 ? FMath::Min(Block, 1) : S.Choosing(T);
			// A shape's phrase is always heard before the shape can return.
			if (Choosing >= 0 && LastHeard != Choosing && Role > 1) Role = LastLead == 0 ? 1 : 0;
			// The piano never takes two turns running.
			if (bPianoLast && (Role == 0 || Role == 3)) Role = 1;
			bPianoLast = Role == 0 || Role == 3;
			if (Role < 2 && ToDark > 6)
			{
				FPhrase Answer = Reply();
				Answer[5].Step = 2; Answer[6].Step = 3; Answer[7].Step = 5;   // climbs back over the third chord of the loop
				const bool bNew = Choosing >= 0 && LastHeard != Choosing;
				Begin(bNew ? Variation(Choosing, 0, In.Seed) : Answer, 0, Role ? .25f : .29f, Role ? 2 : 3, bNew ? TEXT("first heard") : TEXT("reply"));
				if (bNew) LastHeard = Choosing;
				LastLead = Role;
			}
		}
		int32 Low1 = Pitch(Here.Bass + 7) % 12 + 36;
		if (Low1 - LastBass > 6 && Low1 - 12 >= 33) Low1 -= 12;
		if (Now != 1) LastBass = Low1;

		const FPhrase From = Variation(S.From, Times(S.From) + 1, In.Seed);
		// How much the left hand plays: 0 nothing, 1 the bass, 2 the bass and one answer, 3 the figure.
		int32 Hand = 0;
		bool bPad = false;
		float PadLevel = .24f;
		if (Now == 0) { Hand = Role == 0 ? 2 : Role == 3 ? 3 : 0; bPad = Role != 0; PadLevel = Role == 2 ? .34f : Role == 1 ? .22f : .16f; }
		else if (Now == 5)
		{
			// Coming to rest, one note to a bar.
			static const int32 Falls[2][4] = { { 7, 5, 4, 2 }, { 5, 3, 1, 0 } };
			Hand = SectionBar < 3 ? 2 : 1;
			const int32 Note = Falls[Draws(In.Seed, 90000u + uint32(S.Cycle)).RandRange(0, 1)][FMath::Min(SectionBar, 3)];
			Play(At + (SectionBar == 3 ? .30 : .02), 3, SungPitch(Note), .28f - .025f * SectionBar, SectionBar == 3 ? 9.f : 4.2f, .1f, TEXT("settling"));
			if (SectionBar == 3) { HoldThread(At, CommonTone(FMath::Clamp(In.Returning, 0, 5))); bAsked = false; }
		}
		else if (Now == 1)
		{
			if (Thread.Target <= 0) { HoldThread(At, CommonTone(KeyNow)); bAsked = false; }
			if (!bAsked && (-7.5 - X) / BarTime <= 3.1)
			{
				bAsked = true;
				int32 Count = 0; float Top = 0;
				auto Pitched = [&](const FTone& N) { return SungPitch(Settled(N, Walk(0, int32(N.Start) / 4).Chord)); };
				while (Count < From.Num() && From[Count].Start <= 4.01f) Top = FMath::Max(Top, Pitched(From[Count++]));
				for (int32 I = 0; I < Count; ++I)
					Play(At + From[I].Start * Beat + .015 * R.FRand(), 3, Pitched(From[I]) - (Top > 74 ? 12 : 0), .15f - .008f * I, float(From[I].Length * Beat + (I == Count - 1 ? 3.0 : .8)), .05f, TEXT("question"));
			}
		}
		else if (Now == 2)
		{
			// The piano answers. Then it leaves the end of the phrase to the cello.
			if (SectionBar == 0) Begin(From, 0, .31f, 3, TEXT("returning"));
			if (SectionBar == 4) { Begin(From, 8, .25f, 2, TEXT("returning, again")); HoldThread(At, 0); }
			Hand = SectionBar < 4 ? (SectionBar ? 2 : 1) : 0;
			bPad = SectionBar >= 4;
		}
		else
		{
			// One shape becoming another: the cello carries both halves over the piano's figure. Nothing swells.
			if (SectionBar == 0)
			{
				FPhrase P;
				for (const FTone& N : From) if (N.Start < 8) P.Add(N);
				for (const FTone& N : Variation(S.Into, Times(S.Into) + 1, In.Seed)) if (N.Start >= 8) P.Add(N);
				Begin(P, 0, .27f, 2, TEXT("one becoming another"));
			}
			Hand = 3; bPad = true;
		}
		if ((Now == 0 || Now == 3) && Thread.Target > 0) HoldThread(At, 0);

		if (Hand)
		{
			TArray<int32> Set; Tones(Here.Chord, Set);
			// Bass, a fifth or so above it, the third of the chord, and the note that colours it.
			auto Next = [&](int32 Above, int32 Pc) { int32 N = Above; while (N % 12 != Pc) ++N; return N; };
			const int32 Rung[4] = { Low1, Next(Low1 + 7, Set[Low1 % 12 == Set[2] ? 0 : 2]), Next(52, Set[1]), Next(57, Set[3]) };
			struct FHit { float When; int32 Rung; };
			static const FHit Figures[3][4] = {
				{ { 0, 0 }, { 1, 1 }, { 5 * Third, 2 }, { 3, 3 } },
				{ { 0, 0 }, { 5 * Third, 1 }, { 2, 2 }, { 8 * Third, 3 } },
				{ { 0, 0 }, { 2 * Third, 1 }, { 2, 3 }, { 3, 2 } } };
			// One figure for a whole cycle, so it becomes familiar. The fourth bar leaves its end open.
			const FHit* Figure = Figures[Draws(In.Seed, 170000u + uint32(S.Cycle)).RandRange(0, 2)];
			const float Long = float(BarBeats * Beat);
			Play(At, 3, float(Rung[0]), .20f, Long + .3f, -.3f, TEXT("bass"));
			if (Hand == 2) Play(At + 2 * Beat + .012 * R.FRand(), 3, float(Rung[2]), .13f, 2.f * float(Beat) + .3f, -.1f, TEXT("figure"));
			if (Hand == 3) for (int32 I = 1; I < ((SectionBar & 3) == 3 ? 2 : 4); ++I)
				Play(At + Figure[I].When * Beat + .016 * R.FRand(), 3, float(Rung[Figure[I].Rung]), .135f + .02f * R.FRand(), Long - Figure[I].When * float(Beat) + .3f, -.25f + .12f * Figure[I].Rung, TEXT("figure"));
			// The foot changes the pedal with each chord.
			Play(FMath::Max(0.0, At + .05), 4, 0, .55f + .35f * R.FRand(), .3f, -.1f, TEXT(""));
		}

		Pad(At, Here.Chord, bPad);
		StringsGoal = bPad ? PadLevel : 0.f;
		CutoffGoal = FMath::Lerp(420.f, 760.f, Key().Bright);
		SubGoal = Now == 1 ? .02f : .05f;
		SubFreqGoal = Hz(float(Low1 > 40 ? Low1 - 12 : Low1));
		AirGoal = .16f;
		GiveOut(At, 1.0, Here.Chord, R);
		++Bar; ++SectionBar;
	}

	// ---- 023: one piano ----

	void ComposeSolo(const FScoreInput& In)
	{
		const double T = In.Time + .5 * BarBeats * Beat * In.Speed;
		const FRemembrance S(T, In.Period, In.Seed, In.Act);
		const double X = S.X, At = NextBar, BarTime = FMath::Max(.01, BarBeats * Beat * In.Speed);
		const float Long = float(BarBeats * Beat);
		auto R = Draws(In.Seed, 180000u + uint32(Bar));
		bMuffled = true;
		Broad = 1;

		const double ToDark = X < -17 ? (-17 - X) / BarTime : 1e6;
		int32 Now = X < -17 ? 0 : X < -7.5 ? 1 : X < 1.5 ? 2 : X < 9 ? 3 : 0;
		if (Section == 5 && SectionBar < 4 && X < -11) Now = 5;
		else if (Section >= 0 && Section != 1 && SectionBar % 2) Now = Section;
		else if (Now == 0 && ToDark <= 4 && ToDark > 1) Now = 5;
		auto Mark = [&](const TCHAR* Why) { if (Log) Log->Add(FString::Printf(TEXT("%.3f,mark,0,0,0,%s"), At, Why)); };
		if (Now != Section)
		{
			if (Section == 1) Mark(TEXT("quiet ends"));
			Section = Now; SectionBar = 0; TurnBar = 0;
			if (Bar == 0) KeyNow = FMath::Clamp(In.Landscape, 0, 5);
			if (Now == 1) { KeyNow = FMath::Clamp(In.Returning, 0, 5); bAsked = false; Mark(TEXT("quiet begins")); }
			Progression = Now == 1 ? 4 : Now == 5 ? 3 : Now == 0 && S.Cycle % 2 ? 1 : 0;
		}

		auto Times = [&](int32 Number) { return FRemembrance::TimesReturned(Number, S.Cycle, In.Seed); };
		auto Begin = [&](const FPhrase& P, int32 FirstBeat, float Velocity, int32 Shift, const TCHAR* Why) { Sung.Add({ P, Bar, FirstBeat, Velocity, 3, Shift, Why }); };
		const FPhrase From = Variation(S.From, Times(S.From) + 1, In.Seed);

		// Ways of playing: 0 a song over wide chords, 1 a low tune with faint echoes above, 2 a small turning figure, 3 chords left to ring, -1 a rest.
		int32 Way = -1;
		bool bEcho = false;
		if (Now == 0)
		{
			if (TurnBar >= 4 + TurnRest) TurnBar = 0;
			if (TurnBar == 0)
			{
				static const int32 Order[6] = { 0, 1, 3, 2, 1, 3 };
				Role = Bar == 0 ? 0 : Order[++Turns % 6];
				TurnRest = 1 + (Turns & 1);
				const int32 Choosing = S.Cycle == 0 && X < 0 ? (Bar ? 1 : 0) : S.Choosing(T);
				const bool bNew = Choosing >= 0 && LastHeard != Choosing;
				if (ToDark <= 7) Role = 3;
				else
				{
					// A shape's phrase is always heard before the shape can return.
					if (bNew && Role > 1) Role = LastLead ? 0 : 1;
					if (Role < 2)
					{
						FPhrase Answer = Reply();
						Answer[5].Step = 2; Answer[6].Step = 3; Answer[7].Step = 5;
						Begin(bNew ? Variation(Choosing, 0, In.Seed) : Answer, 0, Role ? .25f : .28f, Role ? -12 : 0, bNew ? TEXT("first heard") : TEXT("reply"));
						if (bNew) LastHeard = Choosing;
						LastLead = Role;
					}
				}
			}
			Way = TurnBar < 4 ? Role : -1;
			bEcho = Role == 1;
		}
		else if (Now == 2)
		{
			if (SectionBar == 0) Begin(From, 0, .30f, 0, TEXT("returning"));
			Way = SectionBar < 4 ? 0 : -1;
		}
		else if (Now == 3)
		{
			if (SectionBar == 0)
			{
				FPhrase P;
				for (const FTone& N : From) if (N.Start < 8) P.Add(N);
				for (const FTone& N : Variation(S.Into, Times(S.Into) + 1, In.Seed)) if (N.Start >= 8) P.Add(N);
				Begin(P, 0, .29f, 0, TEXT("one becoming another"));
			}
			Way = SectionBar < 4 ? 2 : SectionBar == 4 ? 3 : -1;
		}
		else if (Now == 5) Way = 3;

		const int32 LoopBar = Now == 0 ? TurnBar : SectionBar;
		const FStep Here = Walk(Progression, LoopBar & 3);
		int32 Low1 = Pitch(Here.Bass + 7) % 12 + 36;
		if (Low1 - LastBass > 6 && Low1 - 12 >= 33) Low1 -= 12;
		TArray<int32> Set; Tones(Here.Chord, Set);
		auto Next = [&](int32 Above, int32 Pc) { int32 N = Above; while (N % 12 != Pc) ++N; return N; };
		const int32 Fifth = Next(Low1 + 7, Set[Low1 % 12 == Set[2] ? 0 : 2]), Tenth = Next(51, Set[Low1 % 12 == Set[1] ? 0 : 1]);
		// The last bar of a turn is softer and rings on into the rest.
		const bool bLast = (LoopBar & 3) == 3;
		const float Fade = bLast ? .86f : 1.f, Ring = Long + (bLast ? .6f * Long : .3f);
		auto Key1 = [&](double Beats, int32 Note, float Velocity, const TCHAR* Why)
		{
			const double When = Beats * Beat;
			Play(At + When + (Beats > 0 ? .02 * R.FRand() : 0.0) + (bLast && Beats > 0 ? .03 : 0.0), 3, float(Note), Velocity * Fade * (.93f + .14f * R.FRand()), Ring - float(When), FMath::Clamp((Note - 58) * .016f, -.4f, .35f), Why);
		};
		if (Way >= 0) LastBass = Low1;
		if (Way == 0)
		{
			// Bass and a wide tenth, no more, so the tune has the room.
			Key1(0, Low1, .20f, TEXT("bass"));
			Key1(bLast ? 1 : 2, Tenth, .125f, TEXT("chord"));
		}
		else if (Way == 1)
		{
			Key1(0, Low1 >= 45 ? Low1 - 12 : Low1, .17f, TEXT("bass"));
		}
		else if (Way == 2)
		{
			// Six even notes across four beats, turning round the same few keys.
			const int32 Colour = Next(Tenth + 3, Set[3]);
			const int32 Turn[6] = { Low1, Fifth, Tenth, Colour, Tenth, Fifth };
			for (int32 I = 0; I < (bLast ? 4 : 6); ++I) Key1(I * 2 * Third, Turn[I], I ? .115f + (I == 3 ? .02f : 0.f) : .18f, I ? TEXT("figure") : TEXT("bass"));
		}
		else if (Way == 3)
		{
			// A slow chord with one moving voice on top.
			int32 Top = LastTop;
			if (Now == 5)
			{
				static const int32 Falls[2][4] = { { 7, 5, 4, 2 }, { 5, 3, 1, 0 } };
				Top = int32(SungPitch(Falls[Draws(In.Seed, 90000u + uint32(S.Cycle)).RandRange(0, 1)][FMath::Min(SectionBar, 3)]));
			}
			else for (int32 N = 62, Cost = 99; N <= 76; ++N)
			{
				if (!Set.Contains(N % 12)) continue;
				const int32 This = FMath::Abs(N - LastTop + 1) + (N == LastTop ? 3 : 0) + (N < 65 ? 2 : 0);
				if (This < Cost) { Cost = This; Top = N; }
			}
			LastTop = Now == 5 ? 72 : Top;
			const float Soft = Now == 5 ? .22f - .02f * SectionBar : .20f;
			const float Hold = Now == 5 && SectionBar == 3 ? 15.f : Ring;
			const int32 Notes3[3] = { Low1, Fifth, Tenth };
			for (int32 I = 0; I < 3; ++I)
				Play(At + .075 * I + .012 * R.FRand(), 3, float(Notes3[I]), Soft * (I ? .62f : .95f), I && Now == 5 ? FMath::Min(Hold, 9.f) : Hold, -.3f + .14f * I, I ? TEXT("chord") : TEXT("bass"));
			Play(At + .25 + .02 * R.FRand(), 3, float(Top), Soft * 1.25f, FMath::Min(Hold, 9.f), .15f, Now == 5 ? TEXT("settling") : TEXT("top"));
		}
		if (Way >= 0) Play(At + .05, 4, 0, .55f + .35f * R.FRand(), .3f, -.1f, TEXT(""));
		// The foot coming up is the last thing heard before a rest.
		if (Way < 0 && LastWay >= 0) Play(At + .6 * Long, 4, 0, .75f, .3f, -.1f, TEXT(""));
		LastWay = Way;

		if (Now == 1 && !bAsked && (-7.5 - X) / BarTime <= 3.1)
		{
			bAsked = true;
			int32 Count = 0; float Top = 0;
			auto Pitched = [&](const FTone& N) { return SungPitch(Settled(N, Walk(0, int32(N.Start) / 4).Chord)); };
			while (Count < From.Num() && From[Count].Start <= 4.01f) Top = FMath::Max(Top, Pitched(From[Count++]));
			for (int32 I = 0; I < Count; ++I)
				Play(At + From[I].Start * Beat + .015 * R.FRand(), 3, Pitched(From[I]) - (Top > 74 ? 12 : 0), .16f - .008f * I, float(From[I].Length * Beat + (I == Count - 1 ? 3.5 : .8)), .05f, TEXT("question"));
		}

		// Echoes: a long note of the low tune comes back once, two beats later, an octave up and barely there.
		if (bEcho) for (const FSung& G : Sung)
		{
			const float First = float((Bar - G.From) * BarBeats + G.FirstBeat);
			for (const FTone& N : G.Notes)
			{
				if (N.Start < First - .01f || N.Start >= First + 2.1f || N.Length < 1.9f) continue;
				const float Note = SungPitch(Settled(N, Here.Chord));
				Play(At + (N.Start - First + 2) * Beat + .03 * R.FRand(), 3, Note, .085f, 3.f, .45f, TEXT("echo"));
			}
		}
		GiveOut(At, 1.0, Here.Chord, R);
		StringsGoal = 0; SubGoal = 0; AirGoal = .16f;
		++Bar; ++SectionBar; ++TurnBar;
	}

	// ---- 024: longer passages, two tunes, and two or three voices from one piano ----

	void ComposeLonger(const FScoreInput& In)
	{
		const double T = In.Time + .5 * BarBeats * Beat * In.Speed;
		const FRemembrance S(T, In.Period, In.Seed, In.Act);
		const double X = S.X, At = NextBar, BarTime = FMath::Max(.01, BarBeats * Beat * In.Speed);
		const float Long = float(BarBeats * Beat);
		auto R = Draws(In.Seed, 190000u + uint32(Bar));
		bMuffled = true;
		Broad = 1;

		const double ToDark = X < -17 ? (-17 - X) / BarTime : 1e6;
		int32 Now = X < -17 ? 0 : X < -7.5 ? 1 : X < 1.5 ? 2 : X < 9 ? 3 : 0;
		if (Section == 5 && SectionBar < 4 && X < -11) Now = 5;
		else if (Section >= 0 && Section != 1 && SectionBar % 2) Now = Section;
		else if (Now == 0 && ToDark <= 4 && ToDark > 1) Now = 5;
		auto Mark = [&](const TCHAR* Why) { if (Log) Log->Add(FString::Printf(TEXT("%.3f,mark,0,0,0,%s"), At, Why)); };
		if (Now != Section)
		{
			if (Section == 1) Mark(TEXT("quiet ends"));
			Section = Now; SectionBar = 0; TurnBar = 0; TurnLong = 0; TurnRest = Now == 0 && Bar ? 1 : 0;
			if (Bar == 0) KeyNow = FMath::Clamp(In.Landscape, 0, 5);
			if (Now == 1) { KeyNow = FMath::Clamp(In.Returning, 0, 5); bAsked = false; Mark(TEXT("quiet begins")); }
			if (Now == 0) Turns = 0;
			Progression = Now == 1 ? 4 : Now == 5 ? 3 : 0;
		}

		auto Times = [&](int32 Number) { return FRemembrance::TimesReturned(Number, S.Cycle, In.Seed); };
		auto Begin = [&](const FPhrase& P, int32 FirstBeat, float Velocity, int32 Shift, const TCHAR* Why) { Sung.Add({ P, Bar, FirstBeat, Velocity, 3, Shift, Why }); };
		const FPhrase From = Variation(S.From, Times(S.From) + 1, In.Seed), Into = Variation(S.Into, Times(S.Into) + 1, In.Seed);
		FPhrase Answer = Reply();
		if (Progression == 0) { Answer[5].Step = 3; Answer[7].Step = 5; }

		// 0 a song, 1 a duet, 2 a turning figure with a line on top, 3 chords whose inner notes move, -1 a rest.
		int32 Way = -1;
		if (Now == 0)
		{
			if (TurnBar >= TurnLong + TurnRest)
			{
				TurnBar = 0;
				static const int32 Orders[3][4] = { { 1, 3, 2, 0 }, { 3, 0, 1, 2 }, { 1, 2, 3, 0 } };
				Role = Bar == 0 ? 0 : Orders[(S.Cycle + (X > 0 ? 1 : 0)) % 3][Turns % 4];
				TurnLong = ToDark > 11 ? 8 : 4;
				TurnRest = 1 + (Turns & 1);
				// The middle of the stretch moves to other chords, and to the second tune.
				Progression = Turns % 3 == 1 ? 2 : Turns % 3 == 2 ? 1 : 0;
				const bool bNew = X < 0 && LastHeard != S.Into && ToDark < 26;
				if (ToDark <= 7) Role = 3;
				// The phrase of the shape to come is always heard before the dark.
				else if (bNew && Role > 1) Role = LastLead ? 0 : 1;
				if (bNew && ToDark > 7 && Bar) Progression = 0;
				if (Role < 2 && ToDark > 7)
				{
					const FPhrase First = Bar == 0 ? Variation(0, 0, In.Seed) : bNew ? Variation(S.Into, 0, In.Seed) : X > 0 ? Into : Progression == 0 ? Theme() : Second();
					Begin(First, 0, Role ? .25f : .28f, Role ? -12 : 0, Bar == 0 || bNew ? TEXT("first heard") : X > 0 ? TEXT("letting go") : Progression ? TEXT("second tune") : TEXT("theme"));
					if (bNew && Bar) LastHeard = S.Into;
					LastLead = Role;
				}
				++Turns;
			}
			if (TurnBar == 4 && TurnLong == 8 && Role < 2)
			{
				// The second half. At the very start it is the second shape's own phrase.
				const bool bOther = Bar == 4;
				const FPhrase P = bOther ? Variation(S.Into, 0, In.Seed) : Answer;
				if (bOther) LastHeard = S.Into;
				Begin(P, 0, Role ? .23f : .29f, Role ? -12 : 0, bOther ? TEXT("first heard") : TEXT("reply"));
				if (Role == 1)
				{
					// The upper voice follows the lower at two beats, an octave above.
					FPhrase Late;
					for (FTone N : P) if (N.Start < 12) { N.Start += 2; Late.Add(N); }
					Begin(Late, 0, .17f, 0, TEXT("following"));
				}
			}
			Way = TurnBar < TurnLong ? Role : -1;
		}
		else if (Now == 2)
		{
			if (SectionBar == 0) Begin(From, 0, .30f, 0, TEXT("returning"));
			if (SectionBar == 4) Begin(From, 8, .24f, -12, TEXT("returning, again"));
			Way = SectionBar < 4 ? 0 : SectionBar == 4 ? 1 : SectionBar == 5 ? 1 : -1;
		}
		else if (Now == 3)
		{
			if (SectionBar == 0)
			{
				FPhrase P;
				for (const FTone& N : From) if (N.Start < 8) P.Add(N);
				for (const FTone& N : Into) if (N.Start >= 8) P.Add(N);
				Begin(P, 0, .30f, 0, TEXT("one becoming another"));
			}
			Way = SectionBar < 4 ? 2 : SectionBar == 4 ? 3 : -1;
		}
		else if (Now == 5) Way = 3;

		const int32 LoopBar = Now == 0 ? TurnBar : SectionBar;
		const FStep Here = Walk(Progression, LoopBar & 7);
		int32 Low1 = Pitch(Here.Bass + 7) % 12 + 36;
		if (Low1 - LastBass > 6 && Low1 - 12 >= 33) Low1 -= 12;
		TArray<int32> Set; Tones(Here.Chord, Set);
		auto Next = [&](int32 Above, int32 Pc) { int32 N = Above; while (N % 12 != Pc) ++N; return N; };
		const int32 Fifth = Next(Low1 + 7, Set[Low1 % 12 == Set[2] ? 0 : 2]), Tenth = Next(51, Set[Low1 % 12 == Set[1] ? 0 : 1]);
		const bool bLast = Now == 0 ? TurnBar == TurnLong - 1 : (SectionBar & 3) == 3;
		const bool bFuller = (Now == 0 && LoopBar >= 4) || (Now == 2 && SectionBar >= 2) || Now == 3;
		// Each passage grows a little toward its middle and closes softly.
		const float Shape = (bLast ? .86f : 1.f) * (Now == 0 && TurnLong ? .93f + .13f * FMath::Sin(PI * (TurnBar + .5f) / TurnLong) : 1.f);
		const float Ring = Long + (bLast ? .6f * Long : .3f);
		auto Key1 = [&](double Beats, int32 Note, float Velocity, const TCHAR* Why, float Hold = 0.f)
		{
			const double When = Beats * Beat;
			Play(At + When + (Beats > 0 ? .02 * R.FRand() : 0.0) + (bLast && Beats > 0 ? .03 : 0.0), 3, float(Note), Velocity * Shape * (.93f + .14f * R.FRand()), Hold > 0 ? Hold : Ring - float(When), FMath::Clamp((Note - 58) * .016f, -.4f, .35f), Why);
		};
		// The middle voice takes the nearest note of the chord, and prefers to move.
		auto Inner = [&](int32 From1, int32 To1)
		{
			int32 Best = LastInner;
			for (int32 N = From1, Cost = 99; N <= To1; ++N)
			{
				if (!Set.Contains(N % 12) || N == Tenth) continue;
				const int32 This = FMath::Abs(N - LastInner) + (N == LastInner ? 4 : 0);
				if (This < Cost) { Cost = This; Best = N; }
			}
			return LastInner = Best;
		};
		if (Way >= 0) LastBass = Low1;
		if (Way == 0)
		{
			Key1(0, Low1, .20f, TEXT("bass"));
			if (!bFuller) Key1(bLast ? 1 : 2, Tenth, .125f, TEXT("chord"));
			else
			{
				// The accompaniment opens out: fifth, tenth, and a voice moving inside.
				Key1(2 * Third, Fifth, .115f, TEXT("chord"));
				Key1(4 * Third, Tenth, .125f, TEXT("chord"));
				if (!bLast) { Key1(8 * Third, Inner(55, 64), .12f, TEXT("inner")); Key1(10 * Third, Fifth, .10f, TEXT("chord")); }
			}
		}
		else if (Way == 1)
		{
			Key1(0, Low1 >= 45 ? Low1 - 12 : Low1, .18f, TEXT("bass"));
			if (bFuller && !bLast && Now == 0) Key1(8 * Third, Fifth, .10f, TEXT("chord"));
			if (!bFuller) for (const FSung& G : Sung) for (const FTone& N : G.Notes)
			{
				// One faint echo for a long note.
				const float First = float((Bar - G.From) * BarBeats + G.FirstBeat);
				if (N.Start >= First - .01f && N.Start < First + 2.1f && N.Length >= 1.9f && N.Start < 12 && SungPitch(Settled(N, Here.Chord)) < 77.5f) Key1(N.Start - First + 2, int32(SungPitch(Settled(N, Here.Chord))), .085f, TEXT("echo"), 3.f);
			}
		}
		else if (Way == 2)
		{
			// Six even notes over four beats. The turn changes direction in the second half, and its top note walks.
			int32 Top = LastTop;
			for (int32 N = 62, Cost = 99; N <= 74; ++N)
			{
				if (!Set.Contains(N % 12)) continue;
				const int32 This = FMath::Abs(N - LastTop + (LoopBar < 4 ? -1 : 1)) + (N == LastTop ? 3 : 0);
				if (This < Cost) { Cost = This; Top = N; }
			}
			LastTop = Top;
			const int32 Colour = Now == 3 ? Next(Tenth + 3, Set[3]) : Top, Middle = Tenth + 3 < Colour ? Tenth : Fifth;
			const int32 Up[6] = { Low1, Fifth, Middle, Colour, Middle, Fifth }, Over[6] = { Low1, Middle, Fifth, Colour, Fifth, Middle };
			const int32* Turn = LoopBar % 8 < 4 ? Up : Over;
			for (int32 I = 0; I < (bLast ? 4 : 6); ++I) Key1(I * 2 * Third, Turn[I], I == 0 ? .18f : I == 3 ? (Now == 3 ? .13f : .19f) : .11f, I == 0 ? TEXT("bass") : I == 3 && Now == 0 ? TEXT("top") : TEXT("figure"));
			// In the second half the top note answers itself between the beats.
			if (Now == 0 && LoopBar >= 4 && !bLast) Key1(3, Inner(60, 69), .12f, TEXT("inner"));
		}
		else if (Way == 3)
		{
			int32 Top = LastTop;
			if (Now == 5)
			{
				static const int32 Falls[2][4] = { { 7, 5, 4, 2 }, { 5, 3, 1, 0 } };
				Top = int32(SungPitch(Falls[Draws(In.Seed, 90000u + uint32(S.Cycle)).RandRange(0, 1)][FMath::Min(SectionBar, 3)]));
			}
			else for (int32 N = 62, Cost = 99; N <= 76; ++N)
			{
				if (!Set.Contains(N % 12)) continue;
				const int32 This = FMath::Abs(N - LastTop + (LoopBar < 3 ? -2 : 1)) + (N == LastTop ? 3 : 0) + (N < 65 ? 2 : 0);
				if (This < Cost) { Cost = This; Top = N; }
			}
			const int32 Before = LastTop;
			LastTop = Now == 5 ? 72 : Top;
			const float Soft = Now == 5 ? .22f - .02f * SectionBar : .20f;
			const float Hold = Now == 5 && SectionBar == 3 ? 15.f : Ring;
			const int32 Notes3[3] = { Low1, Fifth, Tenth };
			for (int32 I = 0; I < 3; ++I)
				Play(At + .075 * I + .012 * R.FRand(), 3, float(Notes3[I]), Soft * Shape * (I ? .62f : .95f), I && Now == 5 ? FMath::Min(Hold, 9.f) : Hold, -.3f + .14f * I, I ? TEXT("chord") : TEXT("bass"));
			// Every other bar the old top note is held over the new chord and only then gives way.
			const bool bHeldOver = Now == 0 && (LoopBar & 1) && Before != Top && FMath::Abs(Before - Top) < 4 && !Set.Contains(Before % 12);
			if (bHeldOver) Key1(.23, Before, Soft * 1.2f, TEXT("leaning"), 2.f * float(Beat));
			Play(At + (bHeldOver ? 2 * Beat : .25) + .02 * R.FRand(), 3, float(Top), Soft * Shape * (bHeldOver ? 1.0f : 1.25f), FMath::Min(Hold, 9.f), .15f, Now == 5 ? TEXT("settling") : TEXT("top"));
			if (Now == 0 && !bLast && !bHeldOver) Key1(2, Inner(55, FMath::Min(66, Top - 3)), .125f, TEXT("inner"));
			if (Now == 0 && bFuller && !bLast) Key1(3, Inner(55, FMath::Min(66, Top - 3)), .115f, TEXT("inner"));
		}
		if (Way >= 0) Play(At + .05, 4, 0, .55f + .35f * R.FRand(), .3f, -.1f, TEXT(""));
		if (Way < 0 && LastWay >= 0) Play(At + .6 * Long, 4, 0, .75f, .3f, -.1f, TEXT(""));
		LastWay = Way;

		if (Now == 1 && !bAsked && (-7.5 - X) / BarTime <= 3.1)
		{
			bAsked = true;
			int32 Count = 0; float Top = 0;
			auto Pitched = [&](const FTone& N) { return SungPitch(Settled(N, Walk(0, int32(N.Start) / 4).Chord)); };
			while (Count < From.Num() && From[Count].Start <= 4.01f) Top = FMath::Max(Top, Pitched(From[Count++]));
			for (int32 I = 0; I < Count; ++I)
				Play(At + From[I].Start * Beat + .015 * R.FRand(), 3, Pitched(From[I]) - (Top > 74 ? 12 : 0), .16f - .008f * I, float(From[I].Length * Beat + (I == Count - 1 ? 3.5 : .8)), .05f, TEXT("question"));
		}
		GiveOut(At, 1.0, Here.Chord, R);
		StringsGoal = 0; SubGoal = 0; AirGoal = .16f;
		++Bar; ++SectionBar; ++TurnBar;
	}

	void Compose(const FScoreInput& In)
	{
		// Look half a bar ahead, so music and picture meet in the middle.
		const double T = In.Time + .5 * BarBeats * Beat * In.Speed;
		const FRemembrance S(T, In.Period, In.Seed, In.Act);
		const double X = S.X;
		int32 Now = X < -17 ? 0 : X < -7.5 ? 1 : X < 1.5 ? 2 : X < 9 ? 3 : 4;
		const double BarTime = FMath::Max(.01, BarBeats * Beat * In.Speed);
		if (In.bCadence)
		{
			// Hear the quiet coming and close before it. Every other change waits for the chord to end.
			const double ToDark = (-17 - X) / BarTime;
			if (Section == 5 && SectionBar < 4 && X < -11) Now = 5;
			else if (Section >= 0 && Section != 1 && PhraseBar % 2) Now = Section;
			else if (Now == 0 && ToDark <= 4 && ToDark > 1) Now = 5;
		}
		auto R = Draws(In.Seed, 70000u + uint32(Bar));
		const double At = NextBar;

		const bool bTurn = Now != Section;
		if (bTurn) { Section = Now; SectionBar = 0; }
		// A new phrase every four chords, and at the moment a shape returns.
		if (Progression < 0 || PhraseBar >= 8 || (bTurn && (Now == 2 || Now == 3 || (In.bCadence && (Now == 1 || Now == 5)))))
		{
			PhraseBar = 0;
			++PhraseCount;
			const int32 KeyWas = KeyNow;
			KeyNow = FMath::Clamp(In.Landscape, 0, 5);
			auto Q = Draws(In.Seed, 80000u + uint32(PhraseCount));
			const int32 Was = Progression;
			// A return begins at home. The change into the second shape opens outward.
			Progression = Now == 2 ? Q.RandRange(0, 1) : Now == 3 ? 4 : Q.RandRange(0, 5);
			if (Progression == Was) Progression = (Progression + 1) % (Now == 2 ? 2 : 6);
			if (In.bCadence)
			{
				// The close stays in the key it interrupts. The question and its answer share the next one.
				if (Now == 5) { KeyNow = KeyWas; Progression = 6 + Q.RandRange(0, 1); }
				if (Now == 1) Progression = 8;
				if (Now == 1 || (Now == 2 && bTurn)) KeyNow = FMath::Clamp(In.Returning, 0, 5);
			}
		}
		const int32 Chord = ChordAt(PhraseBar);
		const bool bNewChord = PhraseBar % 2 == 0;
		if (bNewChord && Now != 1) Voice4(Chord);
		const FTonality& K = Key();

		const float Slow = float(.06478 * T);
		const float Breath = FMath::SmoothStep(-.78f, .78f, .44f * FMath::Sin(.3696f * float(T) + FMath::Sin(Slow)) + .36f * FMath::Cos(.1461f * float(T)) + .2f * FMath::Sin(Slow));
		const float Calm = 1.f - .55f * In.Stillness;
		const float Event = Now == 0 ? S.Strength : 0.f;
		const int32 Choosing = Now == 0 ? S.Choosing(T) : -1;
		const float Bright = K.Bright * (1.f - .22f * In.Night) * (1.f + .12f * In.Warmth);

		// Levels for everything that is held rather than struck.
		switch (Now)
		{
		case 0: StringsGoal = .30f + .22f * Breath + (S.Event == 1 ? .45f : .10f) * Event + .12f * In.Bloom; break;
		case 1: StringsGoal = 0.f; break;
		case 2: StringsGoal = .10f + .45f * Ramp(-5, 1.5, X); break;
		case 3: StringsGoal = .85f; break;
		case 5: StringsGoal = .46f - .09f * SectionBar; break;
		default: StringsGoal = .62f - .32f * Ramp(10, 20, X); break;
		}
		CutoffGoal = FMath::Lerp(520.f, 1750.f, Bright) * (.72f + .45f * StringsGoal);
		SubGoal = Now == 1 ? .02f : K.Low * (.16f + .22f * (S.Event == 1 ? Event : 0.f) + (Now == 3 ? .16f : 0.f));
		AirGoal = Now == 1 ? .10f : .30f + .45f * Breath + .4f * Event;
		if (Now != 1)
		{
			int32 Deep = Pitch(Chord) % 12 + 24; if (Deep < 28) Deep += 12;
			SubFreqGoal = Hz(float(Deep + 12 > 45 ? Deep : Deep + 12));
			for (int32 I = 0; I < 4; ++I)
			{
				// A tied note keeps sounding. A changed one crosses over on its other desk.
				FBowed& A = Strings[I]; FBowed& B = Strings[I + 4];
				FBowed& Held = A.Target > 0 ? A : B; FBowed& Free = A.Target > 0 ? B : A;
				if (Held.Note == Voicing[I] && Held.Target > 0) continue;
				Held.Target = 0;
				Free.Note = Voicing[I]; Free.Freq = Free.Goal = Hz(float(Voicing[I])); Free.Target = I == 0 ? 1.f : .82f;
			}
		}
		else for (FBowed& B : Strings) B.Target = 0;

		// Left hand: a low note, then open tones above it, never quite the same figure twice.
		int32 Bass = Pitch(Chord) % 12 + 36; if (Bass > 43) Bass -= 12; if (Bass < 33) Bass += 12;
		const float Fifth = float(Bass + Pitch(Chord + 4) - Pitch(Chord));
		const float Hold = float(BarBeats * Beat * (bNewChord && (Now != 5 || SectionBar == 3) ? 2.0 : 1.0) + .35);
		const float Soft = (Now == 0 ? .26f : Now == 2 ? .22f : Now == 3 ? .33f : .24f) * (1.f - .10f * In.Night);
		if (Now != 1)
		{
			if (bNewChord) Play(At, 0, float(Bass), Soft * 1.05f, Hold, -.35f, TEXT("bass"));
			const float Fill = Now == 2 ? .30f * Ramp(-5, 1, X) : (Now == 3 ? .85f : Now == 4 ? .5f - .35f * Ramp(12, 20, X) : Now == 5 ? .55f - .16f * SectionBar : .30f + .50f * Breath) * K.Motion * Calm;
			const float Open[4] = { Fifth, float(Bass + 12 + Pitch(Chord + 2) - Pitch(Chord)), float(Bass + 12 + Pitch(Chord + 4) - Pitch(Chord)), float(Bass + 24) };
			const bool bWave = (S.Event == 2 || S.Event == 3) && Event > .25f;
			if (bWave)
			{
				// Contours and whirlpool: the harmony turns into a running figure.
				TArray<int32> Set; Tones(Chord, Set);
				TArray<float> Rungs;
				for (int32 N = 55; N <= 82; ++N) if (Set.Contains(N % 12)) Rungs.Add(float(N));
				const int32 Span = FMath::Min(S.Event == 3 ? 6 : 8, Rungs.Num());
				for (int32 I = 0; I < 8; ++I)
				{
					const int32 Step = Bar * 8 + I;
					int32 Rung = S.Event == 3 ? (Step * 2) % Span + (Step % 3 == 2) : FMath::Abs((Step % (2 * Span - 2)) - (Span - 1));
					Rung = FMath::Min(Rung, Rungs.Num() - 1);
					const float Pan = S.Event == 3 ? .7f * FMath::Sin(Tau * Step / 12.f) : .5f - 1.f * Rung / Span;
					Play(At + I * .5 * Beat + .012 * R.FRand(), I % 2 ? 1 : 0, Rungs[Rung], (.15f + .10f * Event) * (I % 4 == 0 ? 1.15f : .9f), 2.6f, Pan, TEXT("figure"));
				}
			}
			else if (S.Event == 4 && Event > .25f)
			{
				// Parting: two lines leave each other and nothing sounds between them.
				for (int32 I = 0; I < 4; ++I)
				{
					const int32 Away = (SectionBar % 3) * 2 + I / 2;
					if (I % 2 == 0) Play(At + I * Beat, 0, float(Pitch(Chord + 7 + Away) - Pitch(Chord) + Bass + 24), .22f, 4.f, .55f, TEXT("parting"));
					else Play(At + I * Beat, 0, float(Pitch(Chord + 4 - Away) - Pitch(Chord) + Bass + 12), .20f, 4.f, -.55f, TEXT("parting"));
				}
			}
			else for (int32 I = 1; I < 4; ++I)
			{
				if (R.FRand() > Fill) continue;
				const int32 Pick = (I - 1 + (Bar % 2)) % 4;
				Play(At + (I + (R.FRand() < .22f ? .5 : 0.0)) * Beat + .014 * R.FRand(), 0, Open[Pick], Soft * (.62f + .16f * R.FRand()), Hold - I * float(Beat) + .4f, -.18f + .1f * Pick, TEXT("open"));
			}
		}

		// The phrases.
		auto Times = [&](int32 Number) { return FRemembrance::TimesReturned(Number, S.Cycle, In.Seed); };
		if (Now == 0 && Choosing >= 0 && bNewChord)
		{
			// While the water is choosing a shape, its phrase is heard: whole, then answered higher or in part.
			const FPhrase P = Motif(Choosing, In.Seed);
			const int32 Turn = LastHeard == Choosing ? (PhraseBar / 2) % 4 : 0;
			if (Turn == 0) Sing(P, At, 1, .40f, 0, 0, TEXT("first heard"), R);
			else if (Turn == 2 && Event < .7f) Sing(P, At, 1, .34f, 0, 0, TEXT("first heard, again"), R);
			else if (Turn == 3 && R.FRand() < .6f) Sing(P, At + Beat, 1, .24f, 0, 12, TEXT("echo"), R, P.Num() - 3, 3);
			LastHeard = Choosing;
		}
		else if (Now == 5 && bNewChord)
		{
			// Coming to rest: down by step, a little slower each time, onto the home chord.
			static const int32 Falls[2][7] = { { 7, 6, 5, 4, 4, 3, 2 }, { 5, 4, 3, 2, 1, -1, 0 } };
			auto C = Draws(In.Seed, 90000u + uint32(S.Cycle));
			const int32* Fall = Falls[C.RandRange(0, 1)];
			const double Second = C.FRand() < .5f ? 2 : 3;
			int32 Up = 0; while (Pitch(0) + Up < 60) Up += 12; while (Pitch(0) + Up > 69) Up -= 12;
			for (int32 I = 2 * SectionBar; I < FMath::Min(2 * SectionBar + 2, 7); ++I)
			{
				const double Into = I == 6 ? .12 : I % 2 ? (I == 5 ? 2 : Second) : 0;
				const float Note = float(Pitch(Fall[I]) + Up);
				Play(At + Into * Beat * (1 + .04 * SectionBar) + .012 * R.FRand(), 0, Note, .37f - .024f * I, I == 6 ? 9.f : float(2 * Beat + 1.2), .1f, TEXT("settling"));
			}
			if (SectionBar == 3) { HoldThread(At, CommonTone(FMath::Clamp(In.Returning, 0, 5))); bAsked = false; }
		}
		else if (Now == 1 && In.bCadence)
		{
			// One held breath. Near its end, the opening of the returning phrase, asked quietly.
			if (Thread.Target <= 0) { HoldThread(At, CommonTone(KeyNow)); bAsked = false; }
			if (!bAsked && (-7.5 - X) / BarTime <= 3.1)
			{
				bAsked = true;
				PhraseBar = 0;
				const FPhrase P = Remembered(S.From, Times(S.From) + 1, In.Seed);
				// Stop on a note that wants to go on, never on home.
				int32 Count = FMath::Min(4, P.Num() - 1);
				if ((P[Count - 1].Step + 70) % 7 == 0) Count = P.Num() > 5 ? 5 : 3;
				// Ask from below when the phrase would hang high. The answer comes in its own place.
				int32 Top = -99;
				for (int32 I = 0; I < Count; ++I) Top = FMath::Max(Top, Pitch(P[I].Step) - Pitch(0));
				int32 Home = Pitch(0); while (Home < 60) Home += 12; while (Home > 69) Home -= 12;
				Sing(P, At, 1.5f, .20f, 0, Home + Top > 74 ? -12 : 0, TEXT("question"), R, 0, Count, 1.2f);
			}
		}
		else if (Now == 1)
		{
			// Nearly nothing. One low note as the light goes, then sparks of the phrase to come.
			const FPhrase P = Remembered(S.From, Times(S.From) + 1, In.Seed);
			if (SectionBar == 0) Play(At, 0, float(Bass), .17f, 11.f, -.2f, TEXT("last low note"));
			else if (X < -9.5 && SectionBar % 2 == 0)
			{
				PhraseBar = 0;
				Sing(P, At + Beat, 2.f, .16f + .10f * K.Glass, 1, 12, TEXT("spark"), R, 0, FMath::Min(3, SectionBar / 2 + 1));
			}
		}
		else if (Now == 2)
		{
			// The phrase comes back changed: slower, alone, and only then with others beneath it.
			const FPhrase P = Remembered(S.From, Times(S.From) + 1, In.Seed);
			if (In.bCadence && SectionBar == 4) HoldThread(At, 0);
			if (SectionBar == 0) Sing(P, At + .5 * Beat, 1.5f, .43f, 0, 0, TEXT("returning"), R);
			else if (SectionBar == 4)
			{
				Sing(P, At, 1.f, .46f, 0, 0, TEXT("returning, again"), R);
				Sing(P, At, 1.f, .30f, 2, -12, TEXT("returning, below"), R);
			}
		}
		else if (Now == 3 && bNewChord)
		{
			// Shape becomes shape. The first half of one phrase finds the second half of the other.
			const FPhrase A = Remembered(S.From, Times(S.From) + 1, In.Seed), B = Remembered(S.Into, Times(S.Into) + 1, In.Seed);
			if (SectionBar == 0)
			{
				FPhrase P;
				for (const FTone& N : A) if (N.Start < 4) P.Add(N);
				if (P.Num()) P.Last().Length = FMath::Min(P.Last().Length, 4 - P.Last().Start);
				for (const FTone& N : B) if (N.Start >= 4) P.Add(N);
				Sing(P, At, 1, .50f, 0, 0, TEXT("one becoming another"), R);
				Sing(P, At, 1, .32f, 2, -12, TEXT("one becoming another, below"), R);
			}
			else if (SectionBar < 4)
			{
				Sing(B, At, 1, .52f, 0, 0, TEXT("arrived"), R);
				Sing(B, At, 1, .30f, 0, 12, TEXT("arrived, above"), R);
				Sing(B, At, 1, .34f, 2, -12, TEXT("arrived, below"), R);
			}
			else Sing(B, At + Beat, 1, .32f, 0, 0, TEXT("arrived, fading"), R, B.Num() - 3, 3);
		}
		else if (Now == 4 && bNewChord && X < 17)
		{
			const FPhrase B = Remembered(S.Into, Times(S.Into) + 1, In.Seed);
			if (SectionBar < 2) Sing(B, At, 1, .36f, 0, 0, TEXT("letting go"), R);
			else if (R.FRand() < .7f) Sing(B, At + Beat, 1.5f, .20f, R.FRand() < .5f * K.Glass + .2f ? 1 : 0, 12, TEXT("letting go, in part"), R, B.Num() - 3, 3);
		}
		else if (Now == 0 && bNewChord && Choosing < 0 && R.FRand() < .55f * Calm)
			Play(At + 2 * Beat, 0, float(Voicing[3] + 12), .20f, 5.f, .3f, TEXT("alone"));

		if (In.bCadence && Now != 1 && Now != 2 && Now != 5 && Thread.Target > 0) HoldThread(At, 0);
		Broad = Now == 5 ? 1 + .04 * SectionBar : 1;
		// The close moves one chord to a bar, twice the usual pace.
		++Bar; PhraseBar += Now == 5 ? 2 : 1; ++SectionBar;
	}

	// ---- v2: the tide ----

	struct FBand { float Low[2] = {}, Mid[2] = {}; };
	FBand Hum[6], Sand[2];
	struct FScrape { float Age = 1e9f, Long = 1, Level = 0, Pan = 0; } Scrapes[14];   // single small movements of stone and sand
	float NextScrape = 0, Dark[2] = {};
	float HumGain[6] = {}, Drift = 0, Shear = 0, Stone = -1, Rustle[2] = {}, Rustle2[2] = {};
	uint32 TideNoise = 90210;
	int32 Phrases = 0, Asked = 0;
	int32 Said[2] = { -1, -1 };   // the last two phrases, by their notes
	float Warm[2] = {}, Warm2[2] = {};
	bool bWaiting = false;        // a question has been asked and will be answered

	float Grit() { TideNoise = TideNoise * 1664525u + 1013904223u; return float(int32(TideNoise)) * 4.6566e-10f; }
	// A band around one frequency. Its loudest point passes at full level.
	static float Pass(FBand& B, int32 C, float F, float Damping, float X)
	{
		const float A1 = 1.f / (1.f + F * (F + Damping)), V3 = X - B.Low[C], V1 = A1 * B.Mid[C] + F * A1 * V3, V2 = B.Low[C] + F * V1;
		B.Mid[C] = 2 * V1 - B.Mid[C]; B.Low[C] = 2 * V2 - B.Low[C];
		return Damping * V1;
	}

	// One phrase of two to six notes, then 36 to 88 seconds of nothing. Four questions in ten are never answered.
	void ComposeTide(const FScoreInput& In)
	{
		auto R = Draws(In.Seed, 240000u + uint32(Phrases));
		const double At = NextBar;
		// Stone: D minor, low and slow. Water: G dorian, opened wide and rolled upward. Both keep D and A.
		static const TArray<int32> StoneAsks[] = { { 50, 57, 53 }, { 45, 52, 55, 53 }, { 38, 57, 60 }, { 50, 52, 57 }, { 41, 48, 57, 55 } };
		static const TArray<int32> StoneReplies[] = { { 53, 52, 50 }, { 57, 55, 50, 38 }, { 48, 45, 50 }, { 38, 53, 50 } };
		static const TArray<int32> WaterAsks[] = { { 43, 50, 58, 65, 69, 67 }, { 48, 55, 64, 69, 74 }, { 46, 53, 62, 69 }, { 50, 57, 65, 72, 69 } };
		static const TArray<int32> WaterReplies[] = { { 43, 50, 62, 67 }, { 48, 55, 64, 62, 67 }, { 43, 53, 58, 62 } };
		static const TArray<int32> Between[] = { { 50, 57 }, { 57, 62 }, { 45, 50 } };
		const bool bAnswers = bWaiting, bStone = In.Weight > .7f, bWater = In.Weight < .3f;
		auto Name = [](const TArray<int32>& L) { int32 H = 0; for (int32 V : L) H = H * 31 + V; return H; };
		// Not one of the last two.
		auto Choose = [&](const auto& From) -> const TArray<int32>&
		{
			constexpr int32 Many = int32(UE_ARRAY_COUNT(From));
			int32 I = R.RandRange(0, Many - 1);
			while (Name(From[I]) == Said[0] || Name(From[I]) == Said[1]) I = (I + 1) % Many;
			return From[I];
		};
		const TArray<int32>& Line = bStone ? (bAnswers ? Choose(StoneReplies) : Choose(StoneAsks)) : bWater ? (bAnswers ? Choose(WaterReplies) : Choose(WaterAsks)) : Choose(Between);
		Said[1] = Said[0]; Said[0] = Name(Line);
		const float Soft = (bStone ? .25f : .21f) * (bAnswers ? .86f : 1.f) * (.92f + .16f * R.FRand());
		double When = 0;
		for (int32 I = 0; I < Line.Num(); ++I)
		{
			const bool bEnd = I == Line.Num() - 1;
			const float Arc = .84f + .24f * FMath::Sin(PI * (I + .7f) / (Line.Num() + .4f)) - (bEnd ? .10f : 0.f);
			// Higher keys speak more easily, so they are touched more lightly.
			const float Touch = Soft * Arc * (1.f - .008f * FMath::Max(0, Line[I] - 57));
			Play(At + When, 5, float(Line[I]), Touch, bEnd ? 7.f : bStone ? 5.5f : 6.5f, FMath::Clamp((Line[I] - 57) * .016f, -.35f, .35f), bAnswers ? TEXT("answer") : TEXT("question"));
			if (bEnd) break;
			if (bWater) When += I < Line.Num() - 2 ? .20 + .06 * I + .10 * R.FRand() : 1.1 + .7 * R.FRand();
			else When += (I == Line.Num() - 2 ? 2.5 : 1.7) + 1.0 * R.FRand();
		}
		Play(At + .05, 4, 0, .45f, .3f, -.1f, TEXT(""));
		// Golden steps spread the unanswered ones evenly, without a pattern to learn.
		bWaiting = !bAnswers && FMath::Frac(Asked++ * .618034f + .37f * (In.Seed % 97)) >= .4f;
		// Stone waits longer. An answer comes sooner than a new question.
		const double Rest = bWaiting ? 37 + 14 * R.FRand() + 8 * In.Weight : 50 + 24 * R.FRand() + 13 * In.Weight;
		if (Log) Log->Add(FString::Printf(TEXT("%.3f,rest,%d,%.2f,%.2f,%s"), At + When, Line.Num(), In.Weight, Rest, bWaiting ? TEXT("answer to come") : bAnswers ? TEXT("answered") : TEXT("unanswered")));
		NextBar = At + When + Rest;
		++Phrases;
	}

	// The floor under everything, and the silt.
	void Bed(float* DL, float* DR, float* WL, float* WR, int32 N, const FScoreInput& In)
	{
		if (Stone < 0) Stone = In.Weight;
		const float Step = float(N * Dt);
		Stone += (In.Weight - Stone) * (1.f - FMath::Exp(-Step / 6.f));
		// Heard as soon as the water tears, and let go slowly.
		const float Goal = FMath::Clamp(In.Shear, 0.f, 6.f), Was = Shear;
		Shear += (Goal - Shear) * (1.f - FMath::Exp(-Step / (Goal > Shear ? 1.5f : 4.f)));
		Drift += Step; if (Drift > 10000.f * Tau) Drift -= 10000.f * Tau;

		// Water noise held at the root and fifth: D and A under the stone, G and D under the sea. D never leaves.
		static const float Notes6[6] = { 26, 38, 45, 31, 43, 50 };
		const float Part[6] = { .27f, .80f, .58f * Stone, .55f * (1 - Stone), .62f * (1 - Stone), .24f };
		float FL[256] = {}, FR[256] = {};
		if (In.Layers & 1) for (int32 K = 0; K < 6; ++K)
		{
			const float F = Hz(Notes6[K]), Width = F / 9.f;
			// White noise through a narrow band loses level with the width, so put it back.
			const float Level = FMath::Sqrt(3.f * float(Rate) * .5f / (HALF_PI * Width));
			// Each tone breathes at its own pace, between 15 and 35 s, so the whole never repeats.
			static const float Breath[6] = { 33.f, 23.f, 17.f, 29.f, 21.f, 15.f };
			const float Swell = 1.f + .30f * FMath::Sin(Drift * Tau / Breath[K] + K * 1.9f);
			const float To = .0068f * Part[K] * Swell * Level, From = HumGain[K];
			const float G = FMath::Tan(PI * F * float(Dt));
			for (int32 I = 0; I < N; ++I)
			{
				const float Gain = FMath::Lerp(From, To, float(I) / N), X = Grit(), Y = Grit();
				const float L = Pass(Hum[K], 0, G, 1 / 9.f, X) * Gain, Rt = Pass(Hum[K], 1, G, 1 / 9.f, .8f * X + .6f * Y) * Gain;
				FL[I] += L; FR[I] += Rt;
			}
			HumGain[K] = To;
		}
		// Two gentle steps down keep it warm. They open and close every 27 s, like pressure passing overhead.
		const float Dull = 1.f - FMath::Exp(-Tau * (250.f + 150.f * FMath::Sin(Drift * Tau / 27.f + .8f)) * float(Dt));
		for (int32 I = 0; I < N; ++I) for (int32 C = 0; C < 2; ++C)
		{
			Warm[C] += Dull * ((C ? FR : FL)[I] - Warm[C]); Warm2[C] += Dull * (Warm[C] - Warm2[C]);
			(C ? DR : DL)[I] += Warm2[C]; (C ? WR : WL)[I] += .10f * Warm2[C];
		}

		// Silt: stone and sand shifting under water. A dark murmur, and over it single soft scrapes that each swell and fade.
		if (In.Layers & 2)
		{
			// It levels off early, so hard shear never climbs over the piano.
			auto Loud = [](float S) { const float X = FMath::Max(0.f, (S - .35f) / 1.6f); return X / (.55f + X); };
			const float A = Loud(Was), B = Loud(Shear);
			const float F[2] = { FMath::Tan(PI * FMath::Lerp(260.f, 190.f, Stone) * float(Dt)), FMath::Tan(PI * FMath::Lerp(560.f, 400.f, Stone) * float(Dt)) };
			const float Flutter = 1.f - FMath::Exp(-Tau * 2.5f * float(Dt)), Shade = 1.f - FMath::Exp(-Tau * 800.f * float(Dt));
			for (int32 I = 0; I < N; ++I)
			{
				const float Level = FMath::Lerp(A, B, float(I) / N), Gain = .0187f * Level;
				NextScrape -= float(Dt);
				if (NextScrape <= 0)
				{
					NextScrape = (.05f + .10f * (.5f + .5f * Grit())) / (.25f + Level);
					FScrape* Free = nullptr;
					for (FScrape& G : Scrapes) if (G.Age >= G.Long) { Free = &G; break; }
					if (Free) { Free->Age = 0; Free->Long = .07f + .22f * FMath::Square(.5f + .5f * Grit()); Free->Level = .35f + .65f * (.5f + .5f * Grit()); Free->Pan = .7f * Grit(); }
				}
				float Env[2] = {};
				for (FScrape& G : Scrapes) if (G.Age < G.Long)
				{
					// Quick to start and slower to go, with no edge at either end.
					const float X = G.Age / G.Long, E = 6.75f * X * FMath::Square(1.f - X) * G.Level;
					Env[0] += E * (1.f - G.Pan); Env[1] += E * (1.f + G.Pan);
					G.Age += float(Dt);
				}
				float O[2];
				for (int32 C = 0; C < 2; ++C)
				{
					Rustle[C] += Flutter * (Grit() - Rustle[C]); Rustle2[C] += Flutter * (Rustle[C] - Rustle2[C]);
					const float Open = FMath::Clamp(.55f + 30.f * Rustle2[C], .25f, 1.f), X = Grit();
					const float Sound = Pass(Sand[0], C, F[0], .9f, X) * .55f * Open + Pass(Sand[1], C, F[1], .8f, X) * .62f * Env[C];
					Dark[C] += Shade * (Sound - Dark[C]);
					O[C] = Dark[C] * Gain;
				}
				DL[I] += O[0]; DR[I] += O[1]; WL[I] += .20f * O[0]; WR[I] += .20f * O[1];
			}
		}
	}

	// ---- 023 on another instrument ----

	double KeyOn[128] = {}, KeyOff[128] = {};
	bool bKeyDown[128] = {}, bFootDown = false;
	TArray<TPair<double, uint8>> Foot;

	// Moves time on without making a sound. The notes and the pedal match those of WriteMidi.
	void Advance(double Seconds, const FScoreInput& In, TArray<FPianoKey>& Out)
	{
		if (Clock >= NextBar)
		{
			const double Start = NextBar, Long = BarBeats * Beat;
			if (In.bLonger) ComposeLonger(In); else ComposeSolo(In);
			NextBar += Long;
			double First = 1e9;
			for (const FPending& Q : Queue) if (Q.Voice == 3 && Q.At >= Start - .001 && Q.At < NextBar - .001) First = FMath::Min(First, Q.At);
			const bool bPlays = First < 1e9;
			if (bFootDown) Foot.Add({ Start + (bPlays ? 0.0 : .6 * Long), 0 });
			if (bPlays) Foot.Add({ First + .16, 127 });
			bFootDown = bPlays;
		}
		Queue.StableSort([](const FPending& A, const FPending& B) { return A.At < B.At; });
		for (int32 N = 0; N < 128; ++N) if (bKeyDown[N] && Clock >= KeyOff[N]) { bKeyDown[N] = false; Out.Add({ 0x80, uint8(N), 0 }); }
		while (Foot.Num() && Foot[0].Key <= Clock) { Out.Add({ 0xB0, 64, Foot[0].Value }); Foot.RemoveAt(0); }
		while (Queue.Num() && Queue[0].At <= Clock)
		{
			const FPending Q = Queue[0];
			Queue.RemoveAt(0);
			const int32 N = int32(Q.Note);
			if (Q.Voice != 3 || N < 0 || N > 127) continue;
			if (bKeyDown[N] && Q.At < KeyOn[N] + .2) { KeyOff[N] = FMath::Max(KeyOff[N], Q.At + Q.Length); continue; }
			if (bKeyDown[N]) Out.Add({ 0x80, uint8(N), 0 });
			bKeyDown[N] = true; KeyOn[N] = Q.At; KeyOff[N] = Q.At + Q.Length;
			Out.Add({ 0x90, uint8(N), uint8(FMath::Clamp(FMath::RoundToInt(Q.Velocity * 190.f), 18, 100)) });
		}
		Clock += Seconds;
	}

	// ---- The instruments and the room ----

	void Bow(FBowed& V, float* L, float* R, int32 N, float Gain, float Cut, float AttackRate, float Vibrato)
	{
		if (V.Target <= 0 && V.Level < 1e-5f) return;
		const float A = 1.f - FMath::Exp(-Tau * FMath::Min(Cut, .2f * float(Rate)) * float(Dt));
		const float Angle = (.5f + .5f * V.Pan) * HALF_PI, GL = FMath::Cos(Angle), GR = FMath::Sin(Angle);
		static const float Tune[3] = { -.0021f, .0003f, .0024f };
		for (int32 I = 0; I < N; ++I)
		{
			V.Level += (V.Target - V.Level) * (V.Target > V.Level ? AttackRate : AttackRate * .8f);
			V.Freq += (V.Goal - V.Freq) * .0004f;
			V.Sway += Tau * 4.6f * float(Dt); if (V.Sway > Tau * 64) V.Sway -= Tau * 64;
			const float F = V.Freq * (1.f + Vibrato * (FMath::Sin(V.Sway) + .5f * FMath::Sin(V.Sway * .1875f)));
			float O[3];
			for (int32 J = 0; J < 3; ++J)
			{
				const float D = F * (1.f + Tune[J]) * float(Dt);
				float& P = V.Phase[J]; P += D; if (P >= 1) P -= 1;
				float Saw = 2 * P - 1;
				if (P < D) { const float Q = P / D; Saw -= Q + Q - Q * Q - 1; }
				else if (P > 1 - D) { const float Q = (P - 1) / D; Saw -= Q * Q + Q + Q + 1; }
				O[J] = Saw;
			}
			const float XL = (O[0] + .7f * O[1] + .25f * O[2]) * V.Level * Gain, XR = (.25f * O[0] + .7f * O[1] + O[2]) * V.Level * Gain;
			V.Low1L += A * (XL - V.Low1L); V.Low2L += A * (V.Low1L - V.Low2L);
			V.Low1R += A * (XR - V.Low1R); V.Low2R += A * (V.Low1R - V.Low2R);
			L[I] += V.Low2L * GL; R[I] += V.Low2R * GR;
		}
	}

	void Block(float* Out, int32 N, const FScoreInput& In)
	{
		static constexpr int32 Max = 256;
		float DL[Max] = {}, DR[Max] = {}, WL[Max] = {}, WR[Max] = {}, T[Max];
		if (Clock >= NextBar)
		{
			if (In.bTide)
			{
				bMuffled = true;
				if (Phrases == 0 && NextBar == 0) NextBar = 11;
				else if (In.Layers & 4) ComposeTide(In);
				else NextBar = 1e12;
			}
			else if (In.bSolo) { if (In.bLonger) ComposeLonger(In); else ComposeSolo(In); NextBar += BarBeats * Beat; }
			else if (In.bSpare) { ComposeSpare(In); NextBar += BarBeats * Beat; }
			else if (In.bTheme) { ComposeTheme(In); NextBar += BarBeats * Beat * Broad * (1.0 + .04 * In.Night); }
			else
			{
			Compose(In);
			// Phrases breathe out a little at their ends.
			NextBar += BarBeats * Beat * (PhraseBar == 8 ? 1.05 : 1.0) * Broad * (1.0 + .04 * In.Night);
			}
		}
		for (int32 I = Queue.Num() - 1; I >= 0; --I)
		{
			const FPending Q = Queue[I];
			if (Q.At > Clock) continue;
			if (Q.Voice == 2)
			{
				Voice.Goal = Hz(Q.Note); if (Voice.Level < .02f) Voice.Freq = Voice.Goal;
				Voice.Target = Q.Velocity * 2.f; VoiceOff = Clock + Q.Length - .8;
			}
			else Strike(Q.Voice, Q.Note, Q.Velocity, Q.Length, Q.Pan);
			Queue.RemoveAtSwap(I);
		}
		if (Clock > VoiceOff) Voice.Target = 0;

		for (FStruck& S : Struck)
		{
			FMemory::Memzero(T, sizeof(T));
			float Loudest = 0;
			for (FPartial& P : S.Parts)
			{
				float C = P.C, Sn = P.S;
				const float CR = P.CR * P.Decay, SR = P.SR * P.Decay;
				for (int32 I = 0; I < N; ++I)
				{
					const float C2 = C * CR - Sn * SR; Sn = C * SR + Sn * CR; C = C2;
					T[I] += Sn;
				}
				P.C = C; P.S = Sn;
				Loudest = FMath::Max(Loudest, FMath::Abs(C) + FMath::Abs(Sn));
			}
			S.Parts.RemoveAllSwap([](const FPartial& P) { return P.C * P.C + P.S * P.S < 1e-11f; }, EAllowShrinking::No);
			S.Off -= N * Dt;
			for (int32 I = 0; I < N; ++I)
			{
				if (S.Off < 0) S.Damp *= S.DampRate;
				const float Rise = S.Age < S.Rise ? .5f - .5f * FMath::Cos(PI * S.Age / S.Rise) : 1.f;
				++S.Age;
				if (S.Knock > 1e-6f) { S.KnockLow += .035f * (Noise() - S.KnockLow); T[I] += S.KnockLow * S.Knock * 3.f; S.Knock *= S.KnockDecay; }
				const float V = T[I] * Rise * S.Damp;
				DL[I] += V * S.L; DR[I] += V * S.R;
				WL[I] += V * S.L * S.Send; WR[I] += V * S.R * S.Send;
			}
			S.bDone = S.Damp < 1e-4f || (S.Parts.Num() == 0 && S.Age > Rate * .2);
		}
		Struck.RemoveAll([](const FStruck& S) { return S.bDone; });

		// Strings take seconds to arrive and seconds to go.
		float SL[Max] = {}, SR[Max] = {};
		Cutoff += (CutoffGoal - Cutoff) * float(1.0 - FMath::Exp(-N * Dt / 3.0));
		for (FBowed& B : Strings) Bow(B, SL, SR, N, .034f, Cutoff, float(Dt / 1.5), .0016f);
		const float VoiceWas = StringsLevel;
		StringsLevel += (StringsGoal - StringsLevel) * float(1.0 - FMath::Exp(-N * Dt / (StringsGoal < StringsLevel ? 2.6 : 3.4)));
		for (int32 I = 0; I < N; ++I)
		{
			const float G = FMath::Lerp(VoiceWas, StringsLevel, float(I) / N);
			SL[I] *= G; SR[I] *= G;
			DL[I] += SL[I] * .55f; DR[I] += SR[I] * .55f; WL[I] += SL[I] * .8f; WR[I] += SR[I] * .8f;
		}
		if (In.bTide) Bed(DL, DR, WL, WR, N, In);
		float VL[Max] = {}, VR[Max] = {};
		Voice.Pan = -.15f;
		Bow(Thread, VL, VR, N, In.bSpare ? .010f : .022f, 420.f, float(Dt / 2.2), .0014f);
		Bow(Voice, VL, VR, N, .055f, 640.f + 260.f * Voice.Level, float(Dt / .28), .0032f);

		const float SubWas = SubLevel, AirWas = AirLevel;
		SubLevel += (SubGoal - SubLevel) * float(1.0 - FMath::Exp(-N * Dt / 3.0));
		AirLevel += (AirGoal - AirLevel) * float(1.0 - FMath::Exp(-N * Dt / 4.0));
		SubFreq += (SubFreqGoal - SubFreq) * float(1.0 - FMath::Exp(-N * Dt / .5));
		for (int32 I = 0; I < N; ++I)
		{
			DL[I] += VL[I] * .5f; DR[I] += VR[I] * .5f; WL[I] += VL[I] * .8f; WR[I] += VR[I] * .8f;
			SubPhase += SubFreq * float(Dt); if (SubPhase >= 1) SubPhase -= 1;
			const float Sub = (FMath::Sin(Tau * SubPhase) + .22f * FMath::Sin(2 * Tau * SubPhase)) * .16f * FMath::Lerp(SubWas, SubLevel, float(I) / N);
			DL[I] += Sub; DR[I] += Sub;
			// Air over water, felt more than heard.
			const float Air = .012f * FMath::Lerp(AirWas, AirLevel, float(I) / N);
			for (int32 C = 0; C < 2; ++C)
			{
				Air1[C] += .055f * (Noise() - Air1[C]); Air2[C] += .055f * (Air1[C] - Air2[C]); Air3[C] += .012f * (Air2[C] - Air3[C]);
				(C ? DR : DL)[I] += (Air2[C] - Air3[C]) * Air * 4.f;
			}
			// 022: a little tape.
			if (In.bSpare || In.bSolo) { const float W = Noise(); Hiss += .5f * (W - Hiss); DL[I] += .0004f * Hiss; DR[I] += .0004f * (.6f * Hiss + .4f * W); }
		}

		// One room for everything: eight delay lines feeding each other, about six seconds long.
		Lfo += float(N * Dt * .11); if (Lfo > 1) Lfo -= 1;
		const float Wander = 6.f * FMath::Sin(Tau * Lfo);
		static const float Keep[8] = { .944f, .937f, .928f, .920f, .912f, .908f, .897f, .888f };
		for (int32 I = 0; I < N; ++I)
		{
			float X[2] = { WL[I], WR[I] };
			for (int32 C = 0; C < 2; ++C)
			{
				const float P = Pre[C].Data[Pre[C].Head]; Pre[C].Write(X[C]); X[C] = P;
				for (FLine& D : Diff[C]) { const float B = D.Data[D.Head]; const float V = X[C] - .6f * B; D.Write(V); X[C] = B + .6f * V; }
			}
			float Y[8], Sum = 0;
			for (int32 J = 0; J < 8; ++J)
			{
				const float Back = Tank[J].Data.Num() - 12.f + (J & 1 ? Wander : -Wander);
				Damp[J] += .34f * (Tank[J].Read(Back) - Damp[J]);
				Y[J] = Damp[J] * Keep[J];
				Sum += Y[J];
			}
			for (int32 J = 0; J < 8; ++J) Tank[J].Write(Y[J] - .25f * Sum + (J & 1 ? X[1] : X[0]) * .5f);
			float L = DL[I] + .50f * (Y[0] - Y[2] + Y[4] - Y[6]), R = DR[I] + .50f * (Y[1] - Y[3] + Y[5] - Y[7]);
			// Remove any offset, keep a ceiling, and let it saturate before it could ever clip.
			HighL = L - WasL + .9992f * HighL; WasL = L; HighR = R - WasR + .9992f * HighR; WasR = R;
			Volume += (In.Volume - Volume) * float(Dt / .8);
			const float G = (In.bSolo || In.bTide ? 7.5f : In.bSpare ? 5.4f : 2.9f) * Volume;
			Out[2 * I] = .89f * FMath::Tanh(HighL * G); Out[2 * I + 1] = .89f * FMath::Tanh(HighR * G);
		}
		Clock += N * Dt;
	}
};

FNocturne::FNocturne(double InRate) : Impl(MakeUnique<FImpl>(InRate)) {}
FNocturne::~FNocturne() = default;

void FNocturne::Render(float* Stereo, int32 Frames, const FScoreInput& In)
{
	Impl->Log = bLog ? &Log : nullptr;
	Impl->Notes = bLog ? &Notes : nullptr;
	// Always the same block size, so what is played does not depend on the audio device.
	for (int32 I = 0; I < Frames; I += 128) Impl->Block(Stereo + 2 * I, FMath::Min(128, Frames - I), In);
}

// A plain MIDI file at the piece's own tempo, one track to an instrument.
static bool WriteMidi(const FString& Path, const TArray<FScoreNote>& Notes, double Seconds)
{
	const bool bSolo = !Notes.ContainsByPredicate([](const FScoreNote& N) { return N.Track > 0; });
	constexpr int32 Ppq = 480;
	static const char* Names[4] = { "Piano", "Cello", "Held note", "Pad" };
	TArray<uint8> File;
	auto Big = [](TArray<uint8>& Out, uint32 V, int32 Bytes) { while (Bytes--) Out.Add(uint8(V >> (8 * Bytes))); };
	auto Wait = [](TArray<uint8>& Out, uint32 V) { for (int32 Shift = 21; Shift > 0; Shift -= 7) if (V >> Shift) Out.Add(uint8(0x80 | ((V >> Shift) & 127))); Out.Add(uint8(V & 127)); };
	auto Text = [&](TArray<uint8>& Out, uint8 Kind, const char* S) { Out.Append({ 0, 0xFF, Kind, uint8(FCStringAnsi::Strlen(S)) }); Out.Append(reinterpret_cast<const uint8*>(S), FCStringAnsi::Strlen(S)); };
	auto Chunk = [&](TArray<uint8>& Track) { Track.Append({ 0, 0xFF, 0x2F, 0 }); File.Append({ 'M', 'T', 'r', 'k' }); Big(File, Track.Num(), 4); File.Append(Track); };
	File.Append({ 'M', 'T', 'h', 'd' }); Big(File, 6, 4); Big(File, 1, 2); Big(File, bSolo ? 2 : 5, 2); Big(File, Ppq, 2);
	TArray<uint8> Head;
	Text(Head, 3, "Oceanic Memory");
	Head.Append({ 0, 0xFF, 0x51, 3 }); Big(Head, uint32(FMath::RoundToInt(Beat * 1e6)), 3);
	Head.Append({ 0, 0xFF, 0x58, 4, 4, 2, 24, 8 });
	Chunk(Head);
	for (int32 T = 0; T < (bSolo ? 1 : 4); ++T)
	{
		// Order within one moment: keys up, then controls, then keys down.
		struct FEvent { int32 Tick, Order; uint8 Status, A, B; };
		auto TickOf = [](double Time) { return int32(FMath::RoundToInt(FMath::Max(0.0, Time) / Beat * Ppq)); };
		TArray<FScoreNote> Mine = Notes.FilterByPredicate([&](const FScoreNote& N) { return N.Track == T && N.At < Seconds; });
		Mine.StableSort([](const FScoreNote& A, const FScoreNote& B) { return A.At < B.At; });
		// When a tune and a chord meet on one key, it is one stroke.
		for (int32 I = 0; I < Mine.Num(); ++I) for (int32 J = I + 1; J < Mine.Num() && Mine[J].At < Mine[I].At + .2;)
		{
			if (Mine[J].Note != Mine[I].Note) { ++J; continue; }
			Mine[I].Velocity = FMath::Max(Mine[I].Velocity, Mine[J].Velocity);
			Mine[I].Length = FMath::Max(Mine[I].Length, float(Mine[J].At + Mine[J].Length - Mine[I].At));
			Mine.RemoveAt(J);
		}
		TArray<FEvent> Events;
		for (int32 I = 0; I < Mine.Num(); ++I)
		{
			// A key has to come up before it can be struck again. The cello plays one note at a time.
			double End = FMath::Min(Seconds, Mine[I].At + Mine[I].Length);
			for (int32 J = I + 1; J < Mine.Num() && Mine[J].At < End; ++J) if (Mine[J].Note == Mine[I].Note || T == 1) { End = Mine[J].At + (Mine[J].Note != Mine[I].Note ? .04 : -.02); break; }
			const int32 On = int32(FMath::RoundToInt(FMath::Max(0.0, Mine[I].At) / Beat * Ppq));
			Events.Add({ On, 2, uint8(0x90 | T), uint8(Mine[I].Note), uint8(FMath::Clamp(FMath::RoundToInt(Mine[I].Velocity * 190.f), 18, 100)) });
			const int32 Up = FMath::Max(On + 10, int32(FMath::RoundToInt(End / Beat * Ppq)));
			Events.Add({ Up, 0, uint8(0x80 | T), uint8(Mine[I].Note), 0 });
		}
		auto Control = [&](double Time, int32 Number, int32 Value) { Events.Add({ TickOf(Time), 1, uint8(0xB0 | T), uint8(Number), uint8(Value) }); };
		if (T == 0)
		{
			// The pedal lifts with each chord and goes down just after it. It stays up while the piano rests.
			const double Bar = BarBeats * Beat;
			bool bDown = false;
			for (int32 B = 0, I = 0; B * Bar < Seconds; ++B)
			{
				while (I < Mine.Num() && Mine[I].At < B * Bar - .001) ++I;
				const bool bPlays = I < Mine.Num() && Mine[I].At < (B + 1) * Bar - .001;
				if (bDown) Control(B * Bar + (bPlays ? 0.0 : bSolo ? .6 * Bar : .4), 64, 0);
				if (bPlays && Mine[I].At + .16 < Seconds) Control(Mine[I].At + .16, 64, 127);
				bDown = bPlays;
			}
			if (bDown) Control(Seconds, 64, 0);
		}
		else if (Mine.Num())
		{
			// Bow and breath on the mod wheel: in and out over each turn, with a slow wave between.
			struct FShape { float Low, High, Wave; double Ease; };
			static const FShape Shapes[3] = { { 28, 54, 4, 5.0 }, { 8, 24, 1.5f, 4.0 }, { 14, 40, 3, 4.5 } };
			const FShape& Shape = Shapes[T - 1];
			Control(0, 11, 100);
			int32 Was = -1;
			for (int32 I = 0; I < Mine.Num();)
			{
				const double From = Mine[I].At;
				double To = From;
				for (; I < Mine.Num() && (To == From || Mine[I].At < To + 1.0); ++I) To = FMath::Max(To, FMath::Min(Seconds, Mine[I].At + Mine[I].Length));
				const double Ease = FMath::Min(Shape.Ease, .5 * (To - From));
				for (double Time = From; Time < To; Time += Beat / 8)
				{
					const float Level = Ramp(0, Ease, Time - From) * Ramp(0, Ease, To - Time);
					const int32 Value = FMath::RoundToInt(FMath::Lerp(Shape.Low, Shape.High, Level) + Shape.Wave * Level * FMath::Sin(Tau * float(Time) / 11.f));
					if (Value != Was) Control(Time, 1, Value);
					Was = Value;
				}
			}
		}
		Events.StableSort([](const FEvent& A, const FEvent& B) { return A.Tick != B.Tick ? A.Tick < B.Tick : A.Order < B.Order; });
		TArray<uint8> Track;
		Text(Track, 3, Names[T]);
		int32 Was = 0;
		for (const FEvent& E : Events) { Wait(Track, E.Tick - Was); Was = E.Tick; Track.Append({ E.Status, E.A, E.B }); }
		Chunk(Track);
	}
	return FFileHelper::SaveArrayToFile(File, *Path);
}

void FNocturne::Advance(double Seconds, const FScoreInput& In, TArray<FPianoKey>& Out) { Impl->Advance(Seconds, In, Out); }

bool WriteScore(const FString& Path, double Seconds, double StartTime, TFunctionRef<FScoreInput(double)> At)
{
	constexpr int32 Rate = 48000, Chunk = 1024;
	FNocturne Music(Rate);
	Music.bLog = true;
	const int32 Frames = int32(Seconds * Rate) / Chunk * Chunk;
	TArray<int16> Pcm; Pcm.Reserve(Frames * 2);
	float Buffer[2 * Chunk];
	const double Began = FPlatformTime::Seconds();
	for (int32 I = 0; I < Frames; I += Chunk)
	{
		Music.Render(Buffer, Chunk, At(StartTime + double(I) / Rate));
		for (float V : Buffer) Pcm.Add(int16(FMath::RoundToInt(FMath::Clamp(V, -1.f, 1.f) * 32767.f)));
	}
	UE_LOG(LogTemp, Display, TEXT("Score: %.1f s of music in %.2f s"), Seconds, FPlatformTime::Seconds() - Began);
	if (At(StartTime).bSpare || At(StartTime).bSolo) WriteMidi(FPaths::ChangeExtension(Path, TEXT("mid")), Music.Notes, Seconds);
	TArray<uint8> File;
	auto Put = [&](const void* Data, int32 Size) { File.Append(static_cast<const uint8*>(Data), Size); };
	auto Word = [&](uint32 V) { Put(&V, 4); };
	const uint32 Bytes = uint32(Pcm.Num() * sizeof(int16));
	Put("RIFF", 4); Word(36 + Bytes); Put("WAVEfmt ", 8); Word(16); Word(1 | (2 << 16)); Word(Rate); Word(Rate * 4); Word(4 | (16 << 16));
	Put("data", 4); Word(Bytes); Put(Pcm.GetData(), int32(Bytes));
	return FFileHelper::SaveArrayToFile(File, *Path)
		&& FFileHelper::SaveStringArrayToFile(Music.Log, *FPaths::ChangeExtension(Path, TEXT("csv")));
}

namespace
{
class FNocturneGenerator : public ISoundGenerator
{
public:
	FNocturneGenerator(TSharedPtr<UNocturneComponent::FShared, ESPMode::ThreadSafe> In, int32 InChannels, float Rate)
		: Shared(In), Channels(InChannels), Music(Rate) {}
	virtual int32 OnGenerateAudio(float* Out, int32 Samples) override
	{
		{ FScopeLock Hold(&Shared->Lock); Now = Shared->Now; }
		const int32 Frames = Samples / Channels;
		if (Channels == 2) { Music.Render(Out, Frames, Now); return Samples; }
		Mix.SetNumUninitialized(Frames * 2);
		Music.Render(Mix.GetData(), Frames, Now);
		for (int32 I = 0; I < Frames; ++I) for (int32 C = 0; C < Channels; ++C) Out[I * Channels + C] = C < 2 ? Mix[2 * I + C] : 0.f;
		return Samples;
	}
private:
	TSharedPtr<UNocturneComponent::FShared, ESPMode::ThreadSafe> Shared;
	int32 Channels;
	FNocturne Music;
	FScoreInput Now;
	TArray<float> Mix;
};
}

UNocturneComponent::UNocturneComponent(const FObjectInitializer& Init) : Super(Init), Shared(MakeShared<FShared, ESPMode::ThreadSafe>())
{
	NumChannels = 2;
	bAllowSpatialization = false;
}

void UNocturneComponent::Tell(const FScoreInput& In)
{
	FScopeLock Hold(&Shared->Lock);
	Shared->Now = In;
}

ISoundGeneratorPtr UNocturneComponent::CreateSoundGenerator(const FSoundGeneratorInitParams& Params)
{
	UE_LOG(LogTemp, Display, TEXT("Music: %d channels at %.0f Hz"), Params.NumChannels, Params.SampleRate);
	return MakeShared<FNocturneGenerator, ESPMode::ThreadSafe>(Shared, Params.NumChannels, Params.SampleRate);
}
