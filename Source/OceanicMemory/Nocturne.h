#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "Nocturne.generated.h"

// 019: what the music knows about the picture. Everything here is computed from time and seed.
struct FScoreInput
{
	double Time = 0;          // simulated seconds
	float Speed = .35f;       // simulated seconds per real second
	double Period = 66;
	uint32 Seed = 71;
	int32 Act = -1;
	int32 Landscape = 0;      // 0-5, the one most of the water belongs to
	float Stillness = 0, Bloom = 0, Warmth = 0;
	float Night = 0;          // 0 day, 1 deep night
	float Volume = 1;
	bool bCadence = false;    // 020: the music settles before each quiet and is answered after it
	bool bTheme = false;      // 021: one theme, a flowing left hand and a slow build
	bool bSpare = false;      // 022: few notes, a level voice, and instruments that take turns
	bool bSolo = false;       // 023: one piano, several ways of playing it, and rests
	bool bLonger = false;     // 024: 023 with longer passages, a second tune and more than one voice
	int32 Returning = 0;      // 020: the landscape at the next return
	// v2: a low floor, the sound of moving silt and a piano that mostly rests. Follows numbers measured from the picture.
	bool bTide = false;
	float Weight = 1;         // 1 stone, 0 water
	float Shear = 0;          // strongest shear in the water, 1/s
	float Energy = 0;         // mean kinetic energy
	float Crest = 0;          // share of the bed under a live crest
	int32 Layers = 7;         // 1 floor, 2 silt, 4 piano. For listening to one alone
};

// One note for a music program to play. Tracks: 0 piano, 1 cello, 2 the held note, 3 pad.
struct FScoreNote { double At; int32 Track, Note; float Velocity, Length; };

// One MIDI message for an instrument that is listening now.
struct FPianoKey { uint8 Status, A, B; };

// Writes one piece of music as it plays it: felt piano, strings, a low voice, glass and air in one room.
class FNocturne
{
public:
	explicit FNocturne(double InRate);
	~FNocturne();
	void Render(float* Stereo, int32 Frames, const FScoreInput& In);
	void Advance(double Seconds, const FScoreInput& In, TArray<FPianoKey>& Out); // 023 without the sound, for another instrument to play
	TArray<FString> Log;      // every note, when bLog is set
	TArray<FScoreNote> Notes; // the same, for a MIDI file
	bool bLog = false;
private:
	struct FImpl;
	TUniquePtr<FImpl> Impl;
};

// Sixteen-bit stereo file of the music alone, for listening and for the checks.
bool WriteScore(const FString& Path, double Seconds, double StartTime, TFunctionRef<FScoreInput(double)> At);

UCLASS()
class UNocturneComponent : public USynthComponent
{
	GENERATED_BODY()
public:
	UNocturneComponent(const FObjectInitializer& Init);
	void Tell(const FScoreInput& In);
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;
	struct FShared { FCriticalSection Lock; FScoreInput Now; };
private:
	TSharedPtr<FShared, ESPMode::ThreadSafe> Shared;
};
