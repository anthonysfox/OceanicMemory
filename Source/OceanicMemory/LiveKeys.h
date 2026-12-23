#pragma once

#include "Nocturne.h"
#include "HAL/Runnable.h"

class FSocket;
class FInternetAddr;

// Plays 023 on another computer. It joins a Mac's network MIDI session as Apple's own network driver would,
// and sends each key and pedal as the piece writes it. Nothing is installed on this computer.
class FLiveKeys : public FRunnable
{
public:
	// Host is a name or address, with an optional :port. Audio MIDI Setup uses 5004 unless told otherwise.
	explicit FLiveKeys(const FString& Host);
	virtual ~FLiveKeys() override;
	void Tell(const FScoreInput& In);
	void Restart();
	bool HasConnected() const { return bEver; }
	virtual uint32 Run() override;
	virtual void Stop() override { bRun = false; }
private:
	enum class EState { Finding, Control, Data, Open };
	void Listen(double Now);
	void Invite(bool bData);
	void Sync(uint8 Count, uint64 T1, uint64 T2);
	void Send(TConstArrayView<FPianoKey> Keys);
	void Silence();
	void Put(bool bData, const TArray<uint8>& Bytes);
	uint64 Ticks() const;

	FString Host;
	int32 Port = 5004;
	FSocket* Sockets[2] = {};
	TSharedPtr<FInternetAddr> Peer[2];
	EState State = EState::Finding;
	uint32 Token = 0, Id = 0;
	uint16 Sequence = 0;
	double Began = 0, NextTry = 0, NextSync = 0, LastHeard = 0;
	int32 Syncs = 0, Tries = 0;
	TAtomic<bool> bRun{ true }, bEver{ false }, bRestart{ false };
	FCriticalSection Lock;
	FScoreInput Input;
	bool bTold = false;
	FRunnableThread* Thread = nullptr;
};
