#include <cstdio>
#include <game/scissors.h>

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

int main()
{
	// Every part comes up, and the hat only when there is one.
	int Seen[NUM_SEVER_PARTS] = {};
	for(int Roll = 0; Roll < 100; ++Roll)
	{
		++Seen[PickSeverPart(Roll, true)];
		CHECK(PickSeverPart(Roll, false) != SEVER_TOPPER);
	}
	for(int Part = 0; Part < NUM_SEVER_PARTS; ++Part)
		CHECK(Seen[Part] >= 20);

	CHECK(ScissorsOpenAngle(0) == SCISSORS_OPEN_IDLE);
	CHECK(ScissorsOpenAngle(1) > SCISSORS_OPEN_IDLE && absolute(ScissorsOpenAngle(100) - SCISSORS_OPEN_MAX) < 1e-5f);
	CHECK(ScissorsOpenAngle(400) == ScissorsOpenAngle(100));

	// Charging opens the blades wide, the snip shuts them at once and pushes them forward,
	// then they settle back to the idle gap.
	CScissorsAnim Anim;
	for(int i = 0; i < 60; ++i)
		Anim.Step(100, 1.0f);
	CHECK(absolute(Anim.m_Open - SCISSORS_OPEN_MAX) < 0.01f && Anim.Thrust() == 0.0f);
	Anim.Snip(0.0f);
	Anim.Step(0, 0.5f);
	CHECK(Anim.m_Open == 0.0f && Anim.Thrust() > 0.8f);
	for(int i = 0; i < 4; ++i)
		Anim.Step(0, 0.5f);
	CHECK(Anim.m_Open == 0.0f);
	for(int i = 0; i < 60; ++i)
		Anim.Step(0, i % 2 ? 0.3f : 1.7f);
	CHECK(Anim.m_SnipAge < 0.0f && Anim.Thrust() == 0.0f);
	CHECK(absolute(Anim.m_Open - SCISSORS_OPEN_IDLE) < 0.01f);

	if(Fail)
		return 1;
	printf("scissors: ok\n");
	return 0;
}
