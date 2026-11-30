#ifndef GAME_SCISSORS_H
#define GAME_SCISSORS_H

#include <base/math.h>

enum
{
	SCISSORS_SNIP_HOLD_TICKS = 3,
	SCISSORS_THRUST_TICKS = 5,
	SCISSORS_AI_MIN_CHARGE = 35,
};
// Half opening angle of each blade, in radians.
constexpr float SCISSORS_OPEN_IDLE = 0.07f;
constexpr float SCISSORS_OPEN_MIN = 0.22f;
constexpr float SCISSORS_OPEN_MAX = 0.8f;
// Distance from the wielder at which the snip lands (projectile_offset.x in special.lua).
constexpr float SCISSORS_REACH = 44.0f;

// What a killing snip cuts off; also the range of NETEVENT Sever m_Part.
enum ESeverPart
{
	SEVER_HEAD,
	SEVER_HAND,
	SEVER_FOOT,
	SEVER_TOPPER,
	NUM_SEVER_PARTS
};

// Roll is any non-negative random integer; a bare head has no hat to cut.
inline int PickSeverPart(int Roll, bool HasTopper)
{
	return Roll % (HasTopper ? NUM_SEVER_PARTS : SEVER_TOPPER);
}

inline float ScissorsOpenAngle(int Charge)
{
	return Charge > 0 ? mix(SCISSORS_OPEN_MIN, SCISSORS_OPEN_MAX, clamp(Charge, 0, 100) / 100.0f) : SCISSORS_OPEN_IDLE;
}

// Client blade animation. Dt is in server ticks.
struct CScissorsAnim
{
	float m_Open = SCISSORS_OPEN_IDLE;
	float m_SnipAge = -1.0f;

	void Snip(float Age) { m_SnipAge = Age; }

	// 1 right at the snip, fading to 0: how far the blades are pushed forward.
	float Thrust() const
	{
		return m_SnipAge >= 0.0f && m_SnipAge < SCISSORS_THRUST_TICKS ? 1.0f - m_SnipAge / SCISSORS_THRUST_TICKS : 0.0f;
	}

	void Step(int Charge, float Dt)
	{
		if(m_SnipAge >= 0.0f)
		{
			m_SnipAge += Dt;
			if(m_SnipAge < SCISSORS_SNIP_HOLD_TICKS)
			{
				m_Open = 0.0f;
				return;
			}
			if(m_SnipAge >= SCISSORS_THRUST_TICKS)
				m_SnipAge = -1.0f;
		}
		m_Open += (ScissorsOpenAngle(Charge) - m_Open) * min(0.35f * Dt, 1.0f);
	}
};

#endif
