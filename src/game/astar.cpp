#include <base/system.h>
#include <base/math.h>
#include <base/vmath.h>

#include <math.h>
#include <engine/map.h>
#include <engine/kernel.h>

#include <game/mapitems.h>
#include <game/layers.h>
#include <game/collision.h>

bool CCollision::AStar(vec2 Start, vec2 End)
{
	// Define points to work with
	CWaypoint *StartWP = GetClosestWaypoint(Start);
	CWaypoint *EndWP = GetClosestWaypoint(End);
	CWaypoint *CurrentWP = 0;

	if(!StartWP || !EndWP)
		return false;

	for(int i = 0; i < m_WaypointCount; i++)
	{
		if(m_apWaypoint[i])
			m_apWaypoint[i]->ClearForAStar();
	}

	CWaypoint *apOpen[MAX_WAYPOINTS];
	int OpenCount = 0;
	unsigned int n = 0;
	const float AcidLevel = m_GlobalAcid ? GetGlobalAcidLevel() : 0.0f;

	apOpen[OpenCount++] = StartWP;
	StartWP->m_Opened = true;

	while(n < 2000 && OpenCount > 0)
	{
		// Look for the smallest F value in apOpen and make it the current point
		int BestIdx = 0;
		CurrentWP = apOpen[0];
		for(int i = 1; i < OpenCount; ++i)
		{
			if(apOpen[i]->m_F <= CurrentWP->m_F)
			{
				CurrentWP = apOpen[i];
				BestIdx = i;
			}
		}

		// Stop if we reached the end
		if(CurrentWP == EndWP)
			break;

		// O(1) swap-remove from apOpen
		apOpen[BestIdx] = apOpen[--OpenCount];
		CurrentWP->m_Opened = false;
		CurrentWP->m_Closed = true;

		// Get all current's adjacent walkable points
		for(int w = 0; w < CurrentWP->m_ConnectionCount; w++)
		{
			CWaypoint *ChildWP = CurrentWP->m_apConnection[w];
			if(!ChildWP || ChildWP->m_Closed)
				continue;

			if(m_GlobalAcid && AcidLevel < ChildWP->m_Pos.y)
				continue;

			if(ChildWP->m_Opened)
			{
				if(ChildWP->m_G > ChildWP->GetGScore(CurrentWP, EndWP->m_Pos))
				{
					ChildWP->m_pParent = CurrentWP;
					ChildWP->ComputeScores(EndWP->m_Pos);
				}
			}
			else if(OpenCount < MAX_WAYPOINTS)
			{
				apOpen[OpenCount++] = ChildWP;
				ChildWP->m_Opened = true;
				ChildWP->m_pParent = CurrentWP;
				ChildWP->ComputeScores(EndWP->m_Pos);
			}
		}

		n++;
	}

	if(m_pPath)
	{
		delete m_pPath;
		m_pPath = 0;
	}
	if(CurrentWP != EndWP)
		return false;

	// Resolve the path starting from the end point in O(N) using tail pointer
	CWaypointPath *pTail = 0;
	while(CurrentWP->m_pParent && CurrentWP != StartWP)
	{
		CWaypointPath *pNode = new CWaypointPath(CurrentWP->m_Pos);
		if(!m_pPath)
		{
			m_pPath = pNode;
			pTail = pNode;
		}
		else
		{
			pTail->m_pNext = pNode;
			pNode->m_pParent = pTail;
			pTail = pNode;
		}
		CurrentWP = CurrentWP->m_pParent;
	}

	// for displaying the chosen waypoints
	for(int w = 0; w < 99; w++)
		m_aPath[w] = vec2(0, 0);

	if(m_pPath)
	{
		CWaypointPath *Wp = m_pPath;

		for(int w = 0; w < 80; w++)
		{
			m_PathLen = w;
			m_aPath[w] = Wp->m_Pos;

			if(Wp->m_pNext)
				Wp = Wp->m_pNext;
			else
				break;
		}
		return true;
	}

	return false;
}
