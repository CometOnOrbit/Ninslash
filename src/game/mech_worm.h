#ifndef GAME_MECH_WORM_H
#define GAME_MECH_WORM_H

// Mech Worm (DROIDTYPE_MECHWORM, boss DROIDTYPE_BOSSWORM): a Terraria-style digger.
// Shared by the server entity, the client renderer and tests/mech_worm.cpp.
// The server moves only the head (m_Pos = neck joint). Every other piece sits at a fixed arc length
// behind it on the head's own path, so server hit circles and the client rig agree without the body
// ever being sent. Units: world px, y down, 50 ticks per second. Both kinds share the art and differ
// only in segment count and scale.

#include <math.h>
#include <base/vmath.h>
#include <generated/protocol.h>
#include "mech_worm_layout.h"

struct CMechWormKind
{
	int m_NumBody;
	float m_Scale; // texture px -> world px
	int m_Health;
	float m_Speed; // px/tick while stalking underground
	int m_BiteDamage;
	int m_BodyDamage;
};

inline const CMechWormKind &MechWormKind(int Type)
{
	static const CMechWormKind s_Worm = {12, 0.22f, 900, 6.0f, 22, 10};
	static const CMechWormKind s_Boss = {22, 0.36f, 9000, 7.5f, 34, 16};
	return Type == DROIDTYPE_BOSSWORM ? s_Boss : s_Worm;
}

inline bool IsMechWorm(int Type) { return Type == DROIDTYPE_MECHWORM || Type == DROIDTYPE_BOSSWORM; }

static const int MECHWORM_MAX_PIECES = 24; // body segments + tail of the largest kind
static const float MECHWORM_TURN = 0.056f; // rad/tick while digging
static const float MECHWORM_GRAVITY = 0.36f; // px/tick^2 in the open
static const float MECHWORM_MAX_FALL = 16.0f;
static const float MECHWORM_LAUNCH = 1.85f; // burst-out speed / stalk speed
static const float MECHWORM_BITE_TIME = 0.6f; // the "bite" clip
static const float MECHWORM_BITE_RANGE = 150.0f; // starts the bite clip, scaled by size
static const int MECHWORM_HURT_COOLDOWN = 25; // ticks between contact hits on one player

inline int MechWormTicks(float Seconds) { return (int)(Seconds * 50.0f + 0.5f); }

// Distances in the AI were tuned on the small worm; the boss scales them with its body.
inline float MechWormSize(const CMechWormKind &K) { return K.m_Scale / 0.22f; }

// Arc length behind the neck of piece i: 0..NumBody-1 are body segments, NumBody is the tail.
inline float MechWormPieceDist(const CMechWormKind &K, int i)
{
	const int b = i < K.m_NumBody ? i : K.m_NumBody - 1;
	float d = MECHWORM_NECK_TO_BODY + b * MECHWORM_BODY_STEP;
	if(i >= K.m_NumBody)
		d += MECHWORM_BODY_TO_TAIL;
	return d * K.m_Scale;
}

inline float MechWormRadius(const CMechWormKind &K) { return MECHWORM_BODY_RADIUS * 0.85f * K.m_Scale; }
inline float MechWormMouthDist(const CMechWormKind &K) { return (s_aMechWormMouth[0] - s_MechWormHead.m_aPivot[0]) * K.m_Scale; }

// The head's path, oldest first. Stored points are at least SPACING apart; the live head is separate.
class CMechWormTrail
{
  public:
	enum
	{
		MAX_POINTS = 512,
	};
	static constexpr float SPACING = 4.0f;

	// Straight trail of Length px behind Head along the unit vector Back.
	void Reset(vec2 Head, vec2 Back, float Length)
	{
		m_Start = m_Num = 0;
		for(int i = minimum((int)(Length / SPACING) + 2, (int)MAX_POINTS); i > 0; i--)
			Add(Head + Back * (SPACING * i));
		m_Head = Head;
	}

	void Push(vec2 Head)
	{
		m_Head = Head;
		if(!m_Num || distance(Head, Point(m_Num - 1)) >= SPACING)
			Add(Head);
	}

	vec2 Head() const { return m_Head; }

	// Points at the given arc lengths behind the head (ascending). Past the oldest point they stack on it.
	void Sample(const float *pDist, int Num, vec2 *pOut) const
	{
		int i = m_Num - 1;
		float Acc = 0.0f;
		vec2 From = m_Head;
		for(int k = 0; k < Num;)
		{
			if(i < 0)
			{
				pOut[k++] = From;
				continue;
			}
			const vec2 To = Point(i);
			const float Seg = distance(From, To);
			if(Acc + Seg >= pDist[k])
			{
				pOut[k] = Seg > 0.0f ? From + (To - From) * ((pDist[k] - Acc) / Seg) : From;
				k++;
				continue;
			}
			Acc += Seg;
			From = To;
			i--;
		}
	}

  private:
	static int minimum(int a, int b) { return a < b ? a : b; }
	vec2 Point(int i) const { return m_aPoint[(m_Start + i) % MAX_POINTS]; }
	void Add(vec2 p)
	{
		if(m_Num == MAX_POINTS)
		{
			m_Start = (m_Start + 1) % MAX_POINTS;
			m_Num--;
		}
		m_aPoint[(m_Start + m_Num++) % MAX_POINTS] = p;
	}

	vec2 m_aPoint[MAX_POINTS];
	int m_Start = 0;
	int m_Num = 0;
	vec2 m_Head;
};

// One tick of head motion: dig toward Target (turn-rate limited, easing to Speed) or fall in the open.
inline vec2 MechWormSteer(vec2 Vel, vec2 Pos, vec2 Target, float Speed, bool Underground)
{
	if(!Underground)
	{
		Vel.y = fminf(Vel.y + MECHWORM_GRAVITY, MECHWORM_MAX_FALL);
		return Vel;
	}
	float Cur = atan2f(Vel.y, Vel.x);
	float d = atan2f(Target.y - Pos.y, Target.x - Pos.x) - Cur;
	d = atan2f(sinf(d), cosf(d));
	Cur += fmaxf(-MECHWORM_TURN, fminf(MECHWORM_TURN, d));
	float Sp = length(Vel);
	Sp += (Speed - Sp) * 0.06f;
	return vec2(cosf(Cur), sinf(Cur)) * Sp;
}

enum
{
	MECHWORM_STALK = 0, // dig to a point under the prey
	MECHWORM_RISE, // burst out at an angle past it (a vertical launch falls back down its own path and folds the body)
	MECHWORM_AIR, // ballistic until it hits ground again
	MECHWORM_DIVE, // dig away to the far side, then turn around and stalk again
};

struct CMechWormBrain
{
	int m_Phase = MECHWORM_STALK;
	int m_Side = 1; // side of the prey the next attack starts from
	int m_Ticks = 0;

	void Set(int Phase)
	{
		m_Phase = Phase;
		m_Ticks = 0;
	}

	// Target and speed for this tick. Size = MechWormSize(), Speed = the kind's stalk speed.
	void Think(vec2 Head, vec2 Prey, bool Underground, float Size, float Speed, vec2 *pTarget, float *pSpeed)
	{
		m_Ticks++;
		if(m_Phase == MECHWORM_STALK)
		{
			*pTarget = Prey + vec2(m_Side * 40.0f, 170.0f) * Size;
			*pSpeed = Speed;
			if(Underground && ((fabsf(Head.x - pTarget->x) < 60.0f * Size && Head.y > Prey.y + 120.0f * Size) || m_Ticks > 300))
				Set(MECHWORM_RISE);
		}
		if(m_Phase == MECHWORM_RISE)
		{
			*pTarget = Prey + vec2(-m_Side * 170.0f, -260.0f) * Size;
			*pSpeed = Speed * MECHWORM_LAUNCH;
			if(!Underground)
				Set(MECHWORM_AIR);
			else if(m_Ticks > 150)
				Set(MECHWORM_DIVE);
		}
		if(m_Phase == MECHWORM_AIR)
		{
			*pTarget = Head;
			*pSpeed = Speed;
			if(Underground)
				Set(MECHWORM_DIVE);
		}
		if(m_Phase == MECHWORM_DIVE)
		{
			*pTarget = Prey + vec2(-m_Side * 380.0f, 230.0f) * Size;
			*pSpeed = Speed * 1.07f;
			if(fabsf(Head.x - pTarget->x) < 90.0f * Size || m_Ticks > 150)
			{
				Set(MECHWORM_STALK);
				m_Side = -m_Side;
			}
		}
	}
};

#endif
