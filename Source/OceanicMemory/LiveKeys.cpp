#include "LiveKeys.h"
#include "HAL/RunnableThread.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"

namespace
{
void Big(TArray<uint8>& Out, uint64 V, int32 Bytes) { while (Bytes--) Out.Add(uint8(V >> (8 * Bytes))); }
uint64 Read(const uint8* P, int32 Bytes) { uint64 V = 0; while (Bytes--) V = V << 8 | *P++; return V; }
}

FLiveKeys::FLiveKeys(const FString& InHost) : Host(InHost)
{
	FString Left, Right;
	if (Host.Split(TEXT(":"), &Left, &Right) && Right.IsNumeric()) { Host = Left; Port = FCString::Atoi(*Right); }
	Began = FPlatformTime::Seconds();
	Id = GetTypeHash(FGuid::NewGuid()) | 1;
	ISocketSubsystem* Net = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	for (int32 I = 0; I < 2; ++I)
	{
		Sockets[I] = Net->CreateSocket(NAME_DGram, TEXT("Oceanic Memory keys"), FNetworkProtocolTypes::IPv4);
		if (!Sockets[I]) continue;
		TSharedRef<FInternetAddr> Any = Net->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
		Any->SetAnyAddress(); Any->SetPort(0);
		Sockets[I]->SetNonBlocking(true);
		Sockets[I]->Bind(*Any);
	}
	Thread = FRunnableThread::Create(this, TEXT("LiveKeys"), 0, TPri_TimeCritical);
}

FLiveKeys::~FLiveKeys()
{
	bRun = false;
	if (Thread) { Thread->WaitForCompletion(); delete Thread; }
	for (FSocket* S : Sockets) if (S) { S->Close(); ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(S); }
}

void FLiveKeys::Tell(const FScoreInput& In) { FScopeLock Hold(&Lock); Input = In; bTold = true; }
void FLiveKeys::Restart() { bRestart = true; }

// The session counts in tenths of a millisecond.
uint64 FLiveKeys::Ticks() const { return uint64((FPlatformTime::Seconds() - Began) * 10000.0); }

void FLiveKeys::Put(bool bData, const TArray<uint8>& Bytes)
{
	int32 Sent = 0;
	if (Sockets[bData] && Peer[bData]) Sockets[bData]->SendTo(Bytes.GetData(), Bytes.Num(), Sent, *Peer[bData]);
}

void FLiveKeys::Invite(bool bData)
{
	TArray<uint8> B = { 0xFF, 0xFF, 'I', 'N' };
	Big(B, 2, 4); Big(B, Token, 4); Big(B, Id, 4);
	for (const char* C = "Oceanic Memory"; *C; ++C) B.Add(uint8(*C));
	B.Add(0);
	Put(bData, B);
}

void FLiveKeys::Sync(uint8 Count, uint64 T1, uint64 T2)
{
	TArray<uint8> B = { 0xFF, 0xFF, 'C', 'K' };
	Big(B, Id, 4); B.Append({ Count, 0, 0, 0 });
	Big(B, Count == 0 ? Ticks() : T1, 8); Big(B, Count == 1 ? Ticks() : T2, 8); Big(B, Count == 2 ? Ticks() : 0, 8);
	Put(true, B);
}

void FLiveKeys::Send(TConstArrayView<FPianoKey> Keys)
{
	if (State != EState::Open) return;
	for (int32 I = 0; I < Keys.Num(); I += 16)
	{
		TArray<uint8> List;
		for (int32 J = I; J < FMath::Min(I + 16, Keys.Num()); ++J)
		{
			if (J > I) List.Add(0);   // no time between this and the one before
			List.Append({ Keys[J].Status, Keys[J].A, Keys[J].B });
		}
		TArray<uint8> B = { 0x80, 0x61 };
		Big(B, ++Sequence, 2); Big(B, Ticks() & 0xFFFFFFFF, 4); Big(B, Id, 4);
		if (List.Num() < 16) B.Add(uint8(List.Num())); else Big(B, 0x8000 | List.Num(), 2);
		B.Append(List);
		Put(true, B);
	}
}

void FLiveKeys::Silence() { const FPianoKey Quiet[2] = { { 0xB0, 64, 0 }, { 0xB0, 123, 0 } }; Send(Quiet); }

void FLiveKeys::Listen(double Now)
{
	uint8 B[1500];
	TSharedRef<FInternetAddr> From = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	for (int32 I = 0; I < 2; ++I)
	{
		int32 Size = 0;
		for (int32 Guard = 0; Guard < 32 && Sockets[I] && Sockets[I]->RecvFrom(B, sizeof(B), Size, *From) && Size >= 4; ++Guard)
		{
			if (!Peer[I] || !From->CompareEndpoints(*Peer[I]) || B[0] != 0xFF || B[1] != 0xFF) continue;
			const uint32 Word = uint32(B[2]) << 8 | B[3];
			LastHeard = Now;
			if (Word == ('O' << 8 | 'K') && Size >= 16 && uint32(Read(B + 8, 4)) == Token)
			{
				if (I == 0 && State == EState::Control) { State = EState::Data; NextTry = Now; Tries = 0; }
				else if (I == 1 && State == EState::Data)
				{
					State = EState::Open; NextSync = Now; Syncs = 0;
					UE_LOG(LogTemp, Display, TEXT("Live keys: connected to %s"), Size > 17 ? UTF8_TO_TCHAR(reinterpret_cast<const char*>(TArray<uint8>(B + 16, Size - 16).GetData())) : *Host);
					Silence();
					bEver = true;
				}
			}
			else if (Word == ('N' << 8 | 'O')) { UE_LOG(LogTemp, Warning, TEXT("Live keys: %s declined. Set \"Who may connect to me\" to Anyone."), *Host); State = EState::Finding; NextTry = Now + 5; }
			else if (Word == ('B' << 8 | 'Y')) { UE_LOG(LogTemp, Display, TEXT("Live keys: %s ended the session"), *Host); State = EState::Finding; NextTry = Now + 2; }
			else if (Word == ('C' << 8 | 'K') && Size >= 36)
			{
				if (B[8] == 0) Sync(1, Read(B + 12, 8), 0);
				else if (B[8] == 1) Sync(2, Read(B + 12, 8), Read(B + 20, 8));
			}
		}
	}
}

uint32 FLiveKeys::Run()
{
	TUniquePtr<FNocturne> Music = MakeUnique<FNocturne>(48000.0);
	TArray<FPianoKey> Keys;
	// A lost packet could leave a key down, so every release is sent twice.
	struct FAgain { double At; FPianoKey Key; };
	TArray<FAgain> Again;
	double Was = FPlatformTime::Seconds();
	while (bRun)
	{
		FPlatformProcess::SleepNoStats(.0015f);
		const double Now = FPlatformTime::Seconds();
		Listen(Now);
		if (State == EState::Open)
		{
			if (Now >= NextSync) { Sync(0, 0, 0); NextSync = Now + (++Syncs < 6 ? 1.5 : 10.0); }
			if (Now - LastHeard > 35) { UE_LOG(LogTemp, Warning, TEXT("Live keys: lost %s, looking again"), *Host); State = EState::Finding; NextTry = Now; }
		}
		else if (Now >= NextTry)
		{
			if (State == EState::Finding || Tries > 5)
			{
				// Names are looked up again each time, in case the Mac has just woken or moved.
				TSharedPtr<FInternetAddr> Found;
				const FAddressInfoResult Result = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetAddressInfo(*Host, nullptr, EAddressInfoFlags::Default, FNetworkProtocolTypes::IPv4, SOCKTYPE_Datagram);
				if (Result.ReturnCode == SE_NO_ERROR && Result.Results.Num()) Found = Result.Results[0].Address;
				Tries = 0;
				if (Found)
				{
					for (int32 I = 0; I < 2; ++I) { Peer[I] = Found->Clone(); Peer[I]->SetPort(Port + I); }
					Token = GetTypeHash(FGuid::NewGuid());
					State = EState::Control;
				}
				else UE_LOG(LogTemp, Warning, TEXT("Live keys: cannot find %s"), *Host);
			}
			if (State == EState::Control || State == EState::Data) { Invite(State == EState::Data); ++Tries; }
			NextTry = FPlatformTime::Seconds() + 1.5;
		}

		FScoreInput In;
		bool bPlay;
		{ FScopeLock Hold(&Lock); In = Input; bPlay = bTold; }
		if (bRestart.Exchange(false)) { Silence(); Again.Reset(); Music = MakeUnique<FNocturne>(48000.0); }
		// Looking up a name can take a moment. Never play a rush of notes afterwards.
		const double Step = FMath::Min(Now - Was, .25);
		Was = Now;
		// The piece begins when someone is listening. After that it goes on, whatever the network does.
		if (!bPlay || !bEver) continue;
		Keys.Reset();
		Music->Advance(Step, In, Keys);
		for (const FPianoKey& K : Keys)
		{
			Again.RemoveAll([&](const FAgain& A) { return A.Key.A == K.A && (A.Key.Status == 0xB0) == (K.Status == 0xB0); });
			if (K.Status == 0x80 || (K.Status == 0xB0 && K.B == 0)) Again.Add({ Now + .1, K });
		}
		for (int32 I = Again.Num() - 1; I >= 0; --I) if (Now >= Again[I].At) { Keys.Add(Again[I].Key); Again.RemoveAt(I); }
		if (Keys.Num()) Send(Keys);
	}
	if (State == EState::Open)
	{
		Silence();
		FPlatformProcess::Sleep(.03f);
		Silence();
		TArray<uint8> B = { 0xFF, 0xFF, 'B', 'Y' };
		Big(B, 2, 4); Big(B, Token, 4); Big(B, Id, 4);
		Put(false, B);
	}
	return 0;
}
