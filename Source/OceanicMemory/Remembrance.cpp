#include "Remembrance.h"

static float Ramp(double A, double B, double X) { return FMath::SmoothStep(0.f, 1.f, float((X - A) / (B - A))); }
static FRandomStream Draws(uint32 Seed, uint32 Key) { return FRandomStream(int32((Seed + Key) * 0x9E3779B1u)); }

double FRemembrance::CentreOf(int32 K, double Period, uint32 Seed)
{
	return First + Period * K + (K ? 6.0 * (Draws(Seed, uint32(K + 1) * 7919u).FRand() - .5) : 0.0);
}

int32 FRemembrance::FromOf(int32 K, uint32 Seed)
{
	// One of the last four shapes, but not the one that led the previous return.
	int32 Last = 0;
	for (int32 I = 1; I <= K; ++I)
	{
		const int32 Low = FMath::Max(0, I - 3);
		int32 N = Low + Draws(Seed, uint32(I) * 5501u).RandRange(0, I - Low);
		if (N == Last) N = N < I ? N + 1 : Low;
		Last = N;
	}
	return Last;
}

int32 FRemembrance::EventOf(int32 K, uint32 Seed)
{
	auto Deal = [&](int32 Round, int32* Bag)
	{
		auto Stream = Draws(Seed, uint32(Round + 1) * 6151u);
		for (int32 I = 0; I < 5; ++I) Bag[I] = I;
		for (int32 I = 4; I > 0; --I) Swap(Bag[I], Bag[Stream.RandRange(0, I)]);
	};
	int32 Bag[5], Last[5];
	Deal(K / 5, Bag);
	if (K >= 5)
	{
		Deal(K / 5 - 1, Last);
		if (Bag[0] == Last[4]) Swap(Bag[0], Bag[1]);
	}
	return Bag[K % 5];
}

int32 FRemembrance::TimesReturned(int32 Number, int32 K, uint32 Seed)
{
	int32 Count = 0;
	for (int32 I = FMath::Max(0, Number - 1); I < K; ++I) Count += (I + 1 == Number) || FromOf(I, Seed) == Number;
	return Count;
}

FRemembrance::FRemembrance(double T, double Period, uint32 Seed, int32 Act)
{
	Cycle = FMath::Max(0, FMath::FloorToInt32((T - First - 23.0) / Period) + 1);
	Centre = CentreOf(Cycle, Period, Seed);
	X = T - Centre;
	From = FromOf(Cycle, Seed);
	Into = Cycle + 1;
	Event = Act >= 0 ? Act : EventOf(Cycle, Seed);

	auto Stream = Draws(Seed, uint32(Cycle + 1) * 3571u);
	const FVector4f Place(.9f * (Stream.FRand() - .5f), .5f * (Stream.FRand() - .5f), .9f + .25f * Stream.FRand(), 100.f * Stream.FRand());
	const double E = X + 29.0;
	Strength = Event ? Ramp(-10, -3, E) * (1.f - Ramp(3, 11, E)) : 0.f;

	Thin = Ramp(-17, -9, X) * (1.f - Ramp(7, 18, X));
	Rest = Ramp(-17, -10, X) * (1.f - Ramp(-7, 1, X));
	Return = Ramp(-8, 1, X) * (1.f - Ramp(9, 16, X));
	Drift = Ramp(1.5, 8.5, X);
	Leave = Ramp(8, 13, X) * (1.f - Ramp(14, 19.5, X));
	const bool bBefore = X < 3;
	Omen = bBefore ? Ramp(-20, -11, X) * (1.f - Ramp(-1, 3, X)) : .8f * Ramp(5, 9, X) * (1.f - Ramp(13, 19, X));
	OmenOf = bBefore ? From : Into;
	Stage = X < -17.5 ? Place : FVector4f(0, 0, 1, Place.W);
}

int32 FRemembrance::Choosing(double T) const
{
	if (Cycle == 0 && T >= 3 && T <= 9.01) return 0;
	return T >= (Cycle == 0 ? 11.0 : Centre - 38.0) && T <= ChoiceEnds(Cycle + 1) + .01 ? Cycle + 1 : -1;
}

double FRemembrance::ChoiceEnds(int32 Number) const { return Number == 0 ? 9.0 : FMath::FloorToDouble(Centre - 21.0); }

float FSilhouette::Likeness(const FSilhouette& Other) const
{
	int32 Both = 0, Either = 0;
	if (Outline.Num() != Other.Outline.Num()) return 0;
	for (int32 I = 0; I < Outline.Num(); ++I) { Both += Outline[I] && Other.Outline[I]; Either += Outline[I] || Other.Outline[I]; }
	return Either ? float(Both) / Either : 0.f;
}

static float HullArea(TArray<FIntPoint>& P)
{
	P.Sort([](FIntPoint A, FIntPoint B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	TArray<FIntPoint> Hull;
	auto Cross = [](FIntPoint O, FIntPoint A, FIntPoint B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const int32 Base = Hull.Num();
		for (int32 J = 0; J < P.Num(); ++J)
		{
			const FIntPoint Q = P[Side ? P.Num() - 1 - J : J];
			while (Hull.Num() >= Base + 2 && Cross(Hull[Hull.Num() - 2], Hull.Last(), Q) <= 0) Hull.Pop();
			Hull.Add(Q);
		}
		Hull.Pop();
	}
	float Twice = 0;
	for (int32 I = 0; I < Hull.Num(); ++I) { const FIntPoint A = Hull[I], B = Hull[(I + 1) % Hull.Num()]; Twice += A.X * B.Y - B.X * A.Y; }
	return .5f * FMath::Abs(Twice);
}

FSilhouette FSilhouette::Judge(const float* Column, TConstArrayView<const FSilhouette*> Others, const FSilhouette* Follow)
{
	TArray<float> Sorted(Column, W * H);
	Sorted.Sort();
	const float Full = FMath::Max(1e-4f, Sorted[int32(.95f * W * H)]);
	FSilhouette Best;
	Best.Score = -1;
	TArray<int32> Label, Stack;
	for (float Level : { .18f, .26f, .36f, .48f, .62f })
	{
		Label.Init(0, W * H);
		int32 Count = 0;
		for (int32 Start = 0; Start < W * H; ++Start)
		{
			if (Label[Start] || Column[Start] < Level * Full) continue;
			++Count;
			TArray<int32> Cells;
			Stack.Reset(); Stack.Push(Start); Label[Start] = Count;
			while (Stack.Num())
			{
				const int32 C = Stack.Pop(), CX = C % W, CY = C / W;
				Cells.Add(C);
				auto Visit = [&](int32 I) { if (!Label[I] && Column[I] >= Level * Full) { Label[I] = Count; Stack.Push(I); } };
				if (CX > 0) Visit(C - 1);
				if (CX < W - 1) Visit(C + 1);
				if (CY > 0) Visit(C - W);
				if (CY < H - 1) Visit(C + W);
			}
			FSilhouette S;
			S.Area = float(Cells.Num()) / (W * H);
			if (S.Area < .035f || S.Area > .45f) continue;

			TArray<uint8> In; In.Init(0, W * H);
			for (int32 C : Cells) In[C] = 1;
			float Inside = 0, Outside = 0; int32 Ring = 0, Edge = 0;
			FVector2f Mean(0, 0); FIntPoint Lo(W, H), Hi(0, 0);
			TArray<FIntPoint> Corners;
			for (int32 C : Cells)
			{
				const int32 CX = C % W, CY = C / W;
				Inside += FMath::Min(Column[C], Full);
				Mean += FVector2f(CX + .5f, CY + .5f);
				Lo = Lo.ComponentMin(FIntPoint(CX, CY)); Hi = Hi.ComponentMax(FIntPoint(CX + 1, CY + 1));
				Edge += CX < 2 || CY < 2 || CX >= W - 2 || CY >= H - 2;
				Corners.Append({ FIntPoint(CX, CY), FIntPoint(CX + 1, CY), FIntPoint(CX, CY + 1), FIntPoint(CX + 1, CY + 1) });
			}
			TArray<uint8> Near = In;
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				const TArray<uint8> Was = Near;
				for (int32 I = 0; I < W * H; ++I)
				{
					if (Was[I]) continue;
					const int32 CX = I % W, CY = I / W;
					if ((CX > 0 && Was[I - 1]) || (CX < W - 1 && Was[I + 1]) || (CY > 0 && Was[I - W]) || (CY < H - 1 && Was[I + W]))
					{
						Near[I] = 1; ++Ring; Outside += FMath::Min(Column[I], Full);
					}
				}
			}
			Inside /= Cells.Num(); Outside /= FMath::Max(1, Ring);
			Mean /= float(Cells.Num());
			S.Clarity = FMath::Clamp((Inside - Outside) / (Inside + Outside + 1e-5f) * 1.6f, 0.f, 1.f);
			S.Solidity = FMath::Clamp(Cells.Num() / FMath::Max(1.f, HullArea(Corners)), 0.f, 1.f);
			S.Centre = FVector2f(Mean.X / W, Mean.Y / H);
			S.Extent = FVector2f(.5f * (Hi.X - Lo.X) / W, .5f * (Hi.Y - Lo.Y) / H);

			// Compare outlines with position and size removed.
			S.Outline.Init(0, 24 * 24);
			const FVector2f Mid(.5f * (Lo.X + Hi.X), .5f * (Lo.Y + Hi.Y));
			const float Span = float(FMath::Max(Hi.X - Lo.X, Hi.Y - Lo.Y));
			for (int32 I = 0; I < 24 * 24; ++I)
			{
				const int32 PX = FMath::FloorToInt(Mid.X + ((I % 24 + .5f) / 24 - .5f) * Span), PY = FMath::FloorToInt(Mid.Y + ((I / 24 + .5f) / 24 - .5f) * Span);
				S.Outline[I] = PX >= 0 && PY >= 0 && PX < W && PY < H && In[PY * W + PX];
			}
			float Like = 0;
			for (const FSilhouette* O : Others) if (O) Like = FMath::Max(Like, S.Likeness(*O));
			S.Novelty = 1.f - FMath::SmoothStep(.35f, .85f, Like);

			// Large enough to read, small enough to have an outline. Hooks and hollows beat ovals.
			const float Size = FMath::SmoothStep(.035f, .12f, S.Area) * (1.f - FMath::SmoothStep(.26f, .45f, S.Area));
			const float Open = 1.f - FMath::Min(1.f, 3.f * float(Edge) / Cells.Num());
			S.Score = Follow ? 0.f : S.Clarity * Size * (.45f + 1.3f * FMath::Min(.5f, 1.f - S.Solidity)) * (.25f + .75f * Open) * (.3f + .7f * S.Novelty);
			if (Follow && Follow->Mask.Num())
			{
				float Both = 0, Either = 0;
				for (int32 I = 0; I < W * H; ++I) { Both += In[I] * Follow->Mask[I]; Either += FMath::Max(float(In[I]), Follow->Mask[I]); }
				S.Score = Both / FMath::Max(1.f, Either);
			}
			if (S.Score <= Best.Score) continue;

			// Follow the body out along its own thin edges, but not into its neighbors.
			for (int32 Pass = 0; Pass < 4; ++Pass)
			{
				const TArray<uint8> Was = In;
				for (int32 I = 0; I < W * H; ++I)
				{
					const int32 CX = I % W, CY = I / W;
					if (Was[I] || Column[I] < .07f * Full || (Label[I] && Label[I] != Count)) continue;
					In[I] = (CX > 0 && Was[I - 1]) || (CX < W - 1 && Was[I + 1]) || (CY > 0 && Was[I - W]) || (CY < H - 1 && Was[I + W]);
				}
			}
			// Feather so the cut never shows as an edge.
			S.Mask.SetNumUninitialized(W * H);
			TArray<float> Soft; Soft.SetNumUninitialized(W * H);
			for (int32 I = 0; I < W * H; ++I)
			{
				float Sum = 0;
				for (int32 J = -1; J <= 1; ++J) for (int32 K = -1; K <= 1; ++K)
					Sum += In[FMath::Clamp(I / W + J, 0, H - 1) * W + FMath::Clamp(I % W + K, 0, W - 1)];
				Soft[I] = FMath::Min(1.f, Sum / 5.f);
			}
			S.Mask = MoveTemp(Soft);
			Best = MoveTemp(S);
		}
	}
	if (Best.Mask.Num() == 0)
	{
		// Nothing stood apart. Keep the middle of the picture.
		Best.Score = 0;
		Best.Mask.SetNumUninitialized(W * H);
		for (int32 I = 0; I < W * H; ++I)
		{
			const float DX = (I % W + .5f) / W - .5f, DY = (I / W + .5f) / H - .5f;
			Best.Mask[I] = 1.f - FMath::SmoothStep(.5f, 1.f, 9.f * (DX * DX + DY * DY));
		}
	}
	return Best;
}
