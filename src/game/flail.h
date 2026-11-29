#ifndef GAME_FLAIL_H
#define GAME_FLAIL_H

#include <cmath>

#include <base/math.h>
#include <base/vmath.h>

// Server strike timing and reach. The client chain replays the same numbers, so the drawn ball
// lands exactly where (and when) the server applies the hit.
enum
{
	FLAIL_STRIKE_TICKS = 5,
	FLAIL_IMPACT_HOLD_TICKS = 2,
	FLAIL_RECOVER_TICKS = 14,
	FLAIL_AI_MIN_CHARGE = 12,
};
constexpr float FLAIL_REACH_MIN = 90.0f;
constexpr float FLAIL_REACH_MAX = 250.0f;
constexpr float FLAIL_CHAIN_LENGTH = 32.0f;
constexpr float FLAIL_GRAVITY = 0.5f;

inline float FlailReach(int Charge)
{
	return mix(FLAIL_REACH_MIN, FLAIL_REACH_MAX, clamp(Charge, 0, 100) / 100.0f);
}

// Ball of one flail in world space. Dt is in server ticks; Origin is the wielder's centre (the
// server measures reach from there), Anchor the chain eyelet on the handle, Aim a unit vector.
struct CFlailSim
{
	vec2 m_Ball = vec2(0, 0);
	vec2 m_Vel = vec2(0, 0);
	vec2 m_StrikeFrom = vec2(0, 0);
	float m_Angle = 0.0f;
	float m_Radius = FLAIL_CHAIN_LENGTH;
	float m_StrikeAge = -1.0f;
	float m_Reach = 0.0f;
	float m_ImpactDist = FLAIL_CHAIN_LENGTH;
	float m_Length = FLAIL_CHAIN_LENGTH;
	bool m_Init = false;
	bool m_Whirling = false;
	bool m_StrikeStarted = false;

	void Strike(int Charge)
	{
		m_StrikeAge = 0.0f;
		m_Reach = FlailReach(Charge);
		m_StrikeStarted = false;
	}

	bool Striking() const { return m_StrikeAge >= 0.0f && m_StrikeAge < FLAIL_STRIKE_TICKS + FLAIL_IMPACT_HOLD_TICKS; }

	// Floor is the lowest y the ball centre may reach.
	void Step(vec2 Origin, vec2 Anchor, vec2 Aim, int Charge, float Dt, float Floor = 1e9f)
	{
		Advance(Origin, Anchor, Aim, Charge, Dt);
		if(m_Ball.y > Floor)
		{
			m_Ball.y = Floor;
			m_Vel.y = min(m_Vel.y, 0.0f);
		}
	}

private:
	void Advance(vec2 Origin, vec2 Anchor, vec2 Aim, int Charge, float Dt)
	{
		if(!m_Init)
		{
			m_Init = true;
			m_Ball = Anchor + vec2(0.0f, FLAIL_CHAIN_LENGTH);
			m_Vel = vec2(0, 0);
		}
		const vec2 Last = m_Ball;
		m_Length = FLAIL_CHAIN_LENGTH;

		if(m_StrikeAge >= 0.0f)
		{
			if(!m_StrikeStarted)
			{
				m_StrikeStarted = true;
				m_StrikeFrom = m_Ball - Anchor;
			}
			m_StrikeAge += Dt;
			m_Whirling = false;
		}

		if(Striking())
		{
			const vec2 Target = Origin + Aim * m_Reach;
			const float U = min(m_StrikeAge / FLAIL_STRIKE_TICKS, 1.0f);
			vec2 Up = vec2(Aim.y, -Aim.x);
			if(Up.y > 0.0f)
				Up = -Up;
			m_Ball = mix(Anchor + m_StrikeFrom, Target, U) + Up * (sinf(pi * U) * m_Reach * 0.35f);
			m_Length = distance(Anchor, m_Ball);
			m_ImpactDist = m_Length;
			m_Vel = U < 1.0f ? (m_Ball - Last) / max(Dt, 0.001f) : vec2(0, 0);
			return;
		}

		if(m_StrikeAge >= 0.0f)
		{
			const float K = (m_StrikeAge - FLAIL_STRIKE_TICKS - FLAIL_IMPACT_HOLD_TICKS) / FLAIL_RECOVER_TICKS;
			if(K >= 1.0f)
				m_StrikeAge = -1.0f;
			else
				m_Length = mix(m_ImpactDist, FLAIL_CHAIN_LENGTH, K);
		}
		else if(Charge > 0)
		{
			const float Ratio = clamp(Charge, 0, 100) / 100.0f;
			if(!m_Whirling)
			{
				m_Whirling = true;
				const vec2 D = m_Ball - Anchor;
				m_Angle = atan2f(D.y, D.x);
				m_Radius = max(length(D), 8.0f);
			}
			m_Radius += (FLAIL_CHAIN_LENGTH * (0.85f + 0.45f * Ratio) - m_Radius) * min(0.2f * Dt, 1.0f);
			// Facing right the ball comes over the top towards the aim, mirrored when facing left.
			m_Angle += (0.22f + 0.3f * Ratio) * Dt * (Aim.x < 0.0f ? -1.0f : 1.0f);
			m_Ball = Anchor + vec2(cosf(m_Angle), sinf(m_Angle)) * m_Radius;
			m_Length = m_Radius;
			m_Vel = (m_Ball - Last) / max(Dt, 0.001f);
			return;
		}
		m_Whirling = false;

		m_Vel.y += FLAIL_GRAVITY * Dt;
		m_Vel *= powf(0.97f, Dt);
		m_Ball += m_Vel * Dt;
		const vec2 D = m_Ball - Anchor;
		const float Dist = length(D);
		if(Dist > m_Length && Dist > 0.0f)
		{
			const vec2 N = D / Dist;
			m_Ball = Anchor + N * m_Length;
			const float Out = dot(m_Vel, N);
			if(Out > 0.0f)
				m_Vel -= N * Out;
		}
	}
};

#endif
