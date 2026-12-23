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
		if (VoiceKind == 0)
		{
			// Felt piano. Softer strikes lose their upper partials first.
			const float B = .00022f * FMath::Pow(2.f, (Note - 48.f) / 14.f);
			const float Hard = FMath::Lerp(760.f, 2700.f, Velocity) * FMath::Pow(F0 / 262.f, .33f);
			const float T0 = FMath::Clamp(15.f * FMath::Pow(2.f, -(Note - 45.f) / 15.f), 1.6f, 19.f);
			const float Level = .30f * FMath::Pow(Velocity, 1.35f) * FMath::Pow(262.f / F0, .14f);
			for (int32 N = 1; N <= 22; ++N)
			{
				const float F = N * F0 * FMath::Sqrt((1.f + B * N * N) / (1.f + B));
				if (F > 7500.f) break;
				float Amp = Level * FMath::Exp(-F / Hard) / FMath::Pow(float(N), .55f) * (.25f + .75f * FMath::Abs(FMath::Sin(N * PI / 7.6f)));
				if (N == 1) Amp *= 1.15f * FMath::GetMappedRangeValueClamped(FVector2f(40.f, 110.f), FVector2f(.35f, 1.f), F0);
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
		if (Log) Log->Add(FString::Printf(TEXT("%.3f,%s,%d,%.3f,%.2f,%s"), At, VoiceKind == 0 ? TEXT("piano") : VoiceKind == 1 ? TEXT("glass") : TEXT("low voice"), int32(Note), Velocity, Length, Why));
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
		if (Log) Log->Add(FString::Printf(TEXT("%.3f,strings,%d,%.3f,0,%s"), At, Thread.Note, Thread.Target, Note > 0 ? TEXT("thread begins") : TEXT("thread ends")));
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
			Compose(In);
			// Phrases breathe out a little at their ends.
			NextBar += BarBeats * Beat * (PhraseBar == 8 ? 1.05 : 1.0) * Broad * (1.0 + .04 * In.Night);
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
		float VL[Max] = {}, VR[Max] = {};
		Voice.Pan = -.15f;
		Bow(Thread, VL, VR, N, .022f, 420.f, float(Dt / 2.2), .0014f);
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
			const float G = 2.9f * Volume;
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
	// Always the same block size, so what is played does not depend on the audio device.
	for (int32 I = 0; I < Frames; I += 128) Impl->Block(Stereo + 2 * I, FMath::Min(128, Frames - I), In);
}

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
