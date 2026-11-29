#include <cmath>
#include <cstdio>
#include <game/client/droid_visual.h>
#include <game/mech_worm.h>

static int Fail;
#define CHECK(x) \
	do \
	{ \
		if(!(x)) \
		{ \
			fprintf(stderr, "line %d: %s\n", __LINE__, #x); \
			++Fail; \
		} \
	} while(0)

// Flat ground at y = 0 (solid below), prey standing on it. Runs the server's head loop and checks
// the body never tears or folds, and that the worm keeps bursting out and reaching the prey.
static void Hunt(int Type)
{
	const CMechWormKind &K = MechWormKind(Type);
	const float Size = MechWormSize(K);
	const int NumPieces = K.m_NumBody + 1;
	const vec2 Prey(0.0f, -1.0f);
	vec2 Pos(-900.0f * Size, 300.0f * Size), Vel(K.m_Speed, 0.0f);
	CMechWormTrail Trail;
	Trail.Reset(Pos, vec2(-1.0f, 0.0f), MechWormPieceDist(K, K.m_NumBody) + 32.0f);
	CMechWormBrain Brain;
	Brain.m_Side = -1;
	float aDist[MECHWORM_MAX_PIECES];
	for(int i = 0; i < NumPieces; i++)
		aDist[i] = MechWormPieceDist(K, i);

	int Surfaced = 0, Reached = 0, AirTicks = 0, MaxAir = 0, BadGaps = 0;
	bool WasUnder = true;
	for(int Tick = 0; Tick < 50 * 20; Tick++)
	{
		const bool Under = Pos.y > 0.0f;
		vec2 Target;
		float Speed;
		Brain.Think(Pos, Prey, Under, Size, K.m_Speed, &Target, &Speed);
		Vel = MechWormSteer(Vel, Pos, Target, Speed, Under);
		Pos += Vel;
		Trail.Push(Pos);

		vec2 aPiece[MECHWORM_MAX_PIECES + 1];
		aPiece[0] = Pos;
		Trail.Sample(aDist, NumPieces, aPiece + 1);
		for(int k = 0; k < NumPieces; k++)
		{
			const float Want = aDist[k] - (k ? aDist[k - 1] : 0.0f);
			const float Gap = distance(aPiece[k], aPiece[k + 1]);
			BadGaps += Gap < Want * 0.6f || Gap > Want * 1.01f + 0.5f;
		}

		if(WasUnder && !Under)
			Surfaced++;
		WasUnder = Under;
		AirTicks = Under ? 0 : AirTicks + 1;
		MaxAir = AirTicks > MaxAir ? AirTicks : MaxAir;
		const vec2 Mouth = Pos + normalize(Vel) * MechWormMouthDist(K);
		Reached += distance(Mouth, Prey) < MECHWORM_BITE_RANGE * Size;
	}
	printf("type %d: surfaced %d, ticks in bite range %d, longest flight %d ticks\n", Type, Surfaced, Reached, MaxAir);
	CHECK(BadGaps == 0);
	CHECK(Surfaced >= 3);
	CHECK(Reached > 0);
	CHECK(MaxAir < 50 * 3);
}

int main()
{
	CHECK(DROIDTYPE_MECHWORM == 23 && DROIDTYPE_BOSSWORM == 24);
	CHECK(DroidVisual(DROIDTYPE_MECHWORM).m_Draw == DROID_DRAW_WORM && DroidVisual(DROIDTYPE_BOSSWORM).m_Draw == DROID_DRAW_WORM);
	CHECK(MechWormKind(DROIDTYPE_BOSSWORM).m_NumBody + 1 <= MECHWORM_MAX_PIECES);
	// The ring buffer must hold the whole boss.
	CHECK(MechWormPieceDist(MechWormKind(DROIDTYPE_BOSSWORM), MechWormKind(DROIDTYPE_BOSSWORM).m_NumBody) / CMechWormTrail::SPACING + 2 <
		  CMechWormTrail::MAX_POINTS);

	// Sampling a straight trail lands every piece exactly on its arc length.
	CMechWormTrail Trail;
	Trail.Reset(vec2(0, 0), vec2(1, 0), 200.0f);
	const float aDist[3] = {0.0f, 10.0f, 150.5f};
	vec2 aOut[3];
	Trail.Sample(aDist, 3, aOut);
	for(int i = 0; i < 3; i++)
		CHECK(fabsf(aOut[i].x - aDist[i]) < 0.01f && fabsf(aOut[i].y) < 0.01f);

	Hunt(DROIDTYPE_MECHWORM);
	Hunt(DROIDTYPE_BOSSWORM);

	if(Fail)
		fprintf(stderr, "%d mech worm checks failed\n", Fail);
	else
		printf("mech worm: all checks passed\n");
	return Fail ? 1 : 0;
}
