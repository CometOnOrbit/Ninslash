#include <base/system.h>
#include <base/math.h>
#include <base/vmath.h>

#include <algorithm>
#include <math.h>
#include <vector>
#include <engine/map.h>
#include <engine/kernel.h>
#include <engine/shared/mapchunk.h>
#include <engine/shared/mappath.h>

#include <game/mapitems.h>
#include <game/layers.h>
#include <game/collision.h>

static int PixelToTile(int Position)
{
	return Position >= 0 ? Position / 32 : -((-Position + 31) / 32);
}

void CCollision::ClearModifTileCache()
{
	for(int i = 0; i < MODIF_TILE_CACHE_SIZE; i++)
	{
		m_aModifTileGroup[i] = -1;
		m_aModifTileLayer[i] = -1;
		m_apModifTilemap[i] = 0;
		m_apModifTiles[i] = 0;
	}
}

CCollision::CCollision()
{
	m_pTiles = 0;
	m_Width = 0;
	m_Height = 0;
	m_pLayers = 0;
	m_pBlocks = 0;
	m_pLightRays = 0;
	ClearModifTileCache();
	m_pMapChunkRoot = 0;
	m_pMapChunk = 0;
	m_pMapPath = 0;

	m_PathLen = 0;
	m_pPath = 0;
	m_pCenterWaypoint = 0;
	m_WaypointCount = 0;
	m_ConnectionCount = 0;
	m_LastWaypointChunk = 0x7fffffff;
	m_GlobalAcid = true;
	m_Time = 0;

	for(int i = 0; i < MAX_WAYPOINTS; i++)
		m_apWaypoint[i] = 0;
}

CCollision::~CCollision()
{
	if(m_pBlocks)
		delete[] m_pBlocks;

	if(m_pLightRays)
		delete[] m_pLightRays;

	for(int i = 0; i < MAX_WAYPOINTS; i++)
		if(m_apWaypoint[i])
			delete m_apWaypoint[i];

	if(m_pPath)
	{
		delete m_pPath;
		m_pPath = 0;
	}

	// Chunk chain is owned by CLayers.
	m_pMapChunkRoot = 0;
	m_pMapChunk = 0;
	m_pMapPath = 0;
}

void CCollision::Init(class CLayers *pLayers)
{
	m_pLayers = pLayers;
	ClearModifTileCache();
	m_Width = m_pLayers->GameLayer()->m_Width;
	m_Height = m_pLayers->GameLayer()->m_Height;
	m_pTiles = static_cast<CTile *>(m_pLayers->Map()->GetData(m_pLayers->GameLayer()->m_Data));

	m_pMapChunkRoot = m_pLayers->GetMapChunk();
	m_pMapChunk = m_pMapChunkRoot;
	m_pMapPath = m_pLayers->GetMapPath();
	m_ModularBlocks.clear();

	m_pBlocks = new bool[m_Width * m_Height];
	for(int i = 0; i < m_Width * m_Height; i++)
		m_pBlocks[i] = false;

	m_pLightRays = new int[m_Width * m_Height];
	for(int i = 0; i < m_Width * m_Height; i++)
		m_pLightRays[i] = 0;

	m_LowestPoint = 0;
	m_Time = 0;
	m_GlobalAcid = true;

	for(int i = 0; i < m_Width * m_Height; i++)
	{
		int Index = m_pTiles[i].m_Index;

		if(Index > 128)
			continue;
		m_pTiles[i].m_Index = 0;

		switch(Index)
		{
			case TILE_DEATH:
				m_pTiles[i].m_Index = COLFLAG_DEATH;
				break;
			case TILE_SOLID:
				m_pTiles[i].m_Index = COLFLAG_SOLID;
				break;
			case TILE_INSTADEATH:
				m_pTiles[i].m_Index = COLFLAG_INSTADEATH;
				break;
			case TILE_RAMP_LEFT:
				m_pTiles[i].m_Index = COLFLAG_RAMP_LEFT;
				break;
			case TILE_RAMP_RIGHT:
				m_pTiles[i].m_Index = COLFLAG_RAMP_RIGHT;
				break;
			case TILE_ROOFSLOPE_LEFT:
				m_pTiles[i].m_Index = COLFLAG_ROOFSLOPE_LEFT;
				break;
			case TILE_ROOFSLOPE_RIGHT:
				m_pTiles[i].m_Index = COLFLAG_ROOFSLOPE_RIGHT;
				break;
			case TILE_DAMAGEFLUID:
				m_pTiles[i].m_Index = COLFLAG_DAMAGEFLUID;
				break;
			case TILE_MOVELEFT:
				m_pTiles[i].m_Index = COLFLAG_MOVELEFT;
				break;
			case TILE_MOVERIGHT:
				m_pTiles[i].m_Index = COLFLAG_MOVERIGHT;
				break;
			case TILE_HANG:
				m_pTiles[i].m_Index = COLFLAG_HANG;
				break;
			case TILE_PLATFORM:
				m_pTiles[i].m_Index = COLFLAG_PLATFORM;
				break;
			default:
				m_pTiles[i].m_Index = 0;
		}
	}

	m_pCenterWaypoint = 0;

	for(int i = 0; i < MAX_WAYPOINTS; i++)
		m_apWaypoint[i] = 0;

	InitLightRays();
}

void CCollision::RefreshMapgenDimensions()
{
	if(!m_pLayers || !m_pLayers->GameLayer())
		return;

	m_Width = m_pLayers->GameLayer()->m_Width;
	m_Height = m_pLayers->GameLayer()->m_Height;
	m_pTiles = static_cast<CTile *>(m_pLayers->Map()->GetData(m_pLayers->GameLayer()->m_Data));
	ClearModifTileCache();
	m_LowestPoint = 0;
	m_ModularBlocks.clear();

	if(m_pBlocks)
		delete[] m_pBlocks;
	if(m_pLightRays)
		delete[] m_pLightRays;

	m_pBlocks = new bool[m_Width * m_Height];
	m_pLightRays = new int[m_Width * m_Height];
	for(int i = 0; i < m_Width * m_Height; i++)
	{
		m_pBlocks[i] = false;
		m_pLightRays[i] = 0;
	}
}

vec2 CCollision::GetRandomWaypointPos()
{
	if(m_WaypointCount <= 0)
		return vec2(0, 0);

	int n = 0;
	while(n++ < 10)
	{
		int i = rand() % m_WaypointCount;

		if(m_apWaypoint[i])
			return m_apWaypoint[i]->m_Pos;
	}

	return vec2(0, 0);
}

vec2 CCollision::GetWaypointPos(int Index)
{
	if(Index < 0 || Index >= m_WaypointCount || !m_apWaypoint[Index])
		return vec2(0, 0);
	return m_apWaypoint[Index]->m_Pos;
}

bool CCollision::IsSafeStandPos(vec2 Pos)
{
	if(TestBox(Pos, vec2(28.0f, 50.0f)))
		return false;
	if(!CheckPoint(Pos + vec2(0, 46)))
		return false;
	if(IsInFluid(Pos.x, Pos.y) || IsInFluid(Pos.x, Pos.y + 24.0f) || IsInFluid(Pos.x, Pos.y + 40.0f))
		return false;
	return true;
}

vec2 CCollision::SnapToStandPos(vec2 Pos)
{
	vec2 From = Pos - vec2(0, 120);
	vec2 To = Pos + vec2(0, 1000);
	vec2 Hit, Before;
	if(!IntersectLine(From, To, &Hit, &Before))
		return Pos;

	vec2 Grounded = Before - vec2(0, 42);
	if(IsSafeStandPos(Grounded))
		return Grounded;

	for(int dx = -4; dx <= 4; dx++)
	{
		if(dx == 0)
			continue;
		vec2 Try = Grounded + vec2(dx * 20.0f, 0);
		vec2 TryFrom = Try - vec2(0, 80);
		vec2 TryTo = Try + vec2(0, 400);
		vec2 TryHit, TryBefore;
		if(!IntersectLine(TryFrom, TryTo, &TryHit, &TryBefore))
			continue;
		Try = TryBefore - vec2(0, 42);
		if(IsSafeStandPos(Try))
			return Try;
	}
	return Pos;
}

void CCollision::ClearWaypoints()
{
	m_WaypointCount = 0;

	for(int i = 0; i < MAX_WAYPOINTS; i++)
	{
		if(m_apWaypoint[i])
			delete m_apWaypoint[i];

		m_apWaypoint[i] = 0;
	}

	m_pCenterWaypoint = 0;
}

/*
void CCollision::WaypointAreaSize(CWaypoint *Area)
{


}
*/

void CCollision::RemoveClosedAreas()
{
}

void CCollision::AddWaypoint(vec2 Position, bool InnerCorner)
{
	if(m_WaypointCount >= MAX_WAYPOINTS)
		return;

	m_apWaypoint[m_WaypointCount] = new CWaypoint(Position, InnerCorner);
	m_WaypointCount++;
}

void CCollision::GenerateWaypoints()
{
	if(m_pMapPath || m_pMapChunkRoot)
	{
		GenerateWaypointsAround(0);
		return;
	}

	ClearWaypoints();

	for(int x = 2; x < m_Width - 2; x++)
	{
		for(int y = 2; y < m_Height - 2; y++)
		{
			if(m_pTiles[y * m_Width + x].m_Index == 214)
			{
				AddWaypoint(vec2(x, y));
				continue;
			}

			if(m_pTiles[y * m_Width + x].m_Index && m_pTiles[y * m_Width + x].m_Index < 130)
				continue;

			bool SawbladeNearby = false;
			for(int yy = -1; yy <= 1 && !SawbladeNearby; yy++)
				for(int xx = -1; xx <= 1; xx++)
					if(m_pTiles[(y + yy) * m_Width + x + xx].m_Index == ENTITY_SAWBLADE + ENTITY_OFFSET)
					{
						SawbladeNearby = true;
						break;
					}
			if(SawbladeNearby)
				continue;

			auto IsSolidNeighbor = [this, x, y](int OffsetX, int OffsetY)
			{
				const int TileX = x + OffsetX;
				const int TileY = y + OffsetY;
				const int Index = TileY * m_Width + TileX;
				const int Tile = m_pTiles[Index].m_Index;
				if(Tile == ENTITY_SAWBLADE + ENTITY_OFFSET ||
				   (m_pBlocks[Index] && TileX > 0 && TileY > 0 && TileX < m_Width - 1 && TileY < m_Height - 1) ||
				   Tile == COLFLAG_MOVELEFT || Tile == COLFLAG_MOVERIGHT || Tile == COLFLAG_PLATFORM)
					return true;
				if(Tile > 128)
					return false;
				if(Tile & COLFLAG_SOLID)
					return true;
				if(Tile & COLFLAG_RAMP_LEFT)
					return true;
				if(Tile & COLFLAG_RAMP_RIGHT)
					return false;
				return (Tile & COLFLAG_ROOFSLOPE_LEFT) != 0 || (Tile & COLFLAG_ROOFSLOPE_RIGHT) != 0;
			};

			// find all outer corners
			if((IsSolidNeighbor(-1, -1) && !IsSolidNeighbor(-1, 0) && !IsSolidNeighbor(0, -1)) ||
			   (IsSolidNeighbor(-1, 1) && !IsSolidNeighbor(-1, 0) && !IsSolidNeighbor(0, 1)) ||
			   (IsSolidNeighbor(1, 1) && !IsSolidNeighbor(1, 0) && !IsSolidNeighbor(0, 1)) ||
			   (IsSolidNeighbor(1, -1) && !IsSolidNeighbor(1, 0) && !IsSolidNeighbor(0, -1)))
			{
				// outer corner found -> create a waypoint

				// check validity (solid tiles under the corner)
				/*
				bool Found = false;
				for (int i = 0; i < 20; ++i)
					if (IsTileSolid(x*32, (y+i)*32))
						Found = true;
					*/

				bool Found = true;

				// count slopes
				int Slopes = 0;

				for(int xx = -2; xx <= 2; xx++)
					for(int yy = -2; yy <= 2; yy++)
						if(GetTile((x + xx) * 32, (y + yy) * 32) >= COLFLAG_RAMP_LEFT)
							Slopes++;

				if(Found && Slopes < 3)
					AddWaypoint(vec2(x, y));
			}
			else
				// find all inner corners
				if((IsSolidNeighbor(1, 0) || IsSolidNeighbor(-1, 0)) &&
				   (IsSolidNeighbor(0, -1) || IsSolidNeighbor(0, 1)))
				{
					// inner corner found -> create a waypoint
					// AddWaypoint(vec2(x, y), true);

					// check validity (solid tiles under the corner)
					bool Found = false;
					for(int i = 0; i < 20; ++i)
						if(IsTileSolid(x * 32, (y + i) * 32))
							Found = true;

					// count slopes
					int Slopes = 0;

					for(int xx = -2; xx <= 2; xx++)
						for(int yy = -2; yy <= 2; yy++)
							if(GetTile((x + xx) * 32, (y + yy) * 32) >= COLFLAG_RAMP_LEFT)
								Slopes++;

					// too tight spots to go
					if((IsSolidNeighbor(0, -1) && IsSolidNeighbor(0, 1)) ||
					   (IsSolidNeighbor(-1, 0) && IsSolidNeighbor(1, 0)))
						Found = false;

					if(Found && Slopes < 3)
						AddWaypoint(vec2(x, y));
				}
		}
	}

	if(m_WaypointCount == 0)
	{
		m_ConnectionCount = 0;
		RemoveClosedAreas();
		return;
	}

	std::vector<signed char> aVisibilityCache(MAX_WAYPOINTS * MAX_WAYPOINTS, -1);
	std::vector<unsigned char> aWaypointCollisionTiles(m_Width * m_Height, 0);
	const int CollisionTileMask = COLFLAG_SOLID | COLFLAG_DEATH | COLFLAG_INSTADEATH | COLFLAG_RAMP_LEFT |
								  COLFLAG_RAMP_RIGHT | COLFLAG_ROOFSLOPE_LEFT | COLFLAG_ROOFSLOPE_RIGHT;
	for(int y = 0; y < m_Height; y++)
	{
		for(int x = 0; x < m_Width; x++)
		{
			const int Index = y * m_Width + x;
			const int Tile = m_pTiles[Index].m_Index;
			aWaypointCollisionTiles[Index] =
				Tile == ENTITY_SAWBLADE + ENTITY_OFFSET ||
				(m_pBlocks[Index] && x > 0 && y > 0 && x < m_Width - 1 && y < m_Height - 1) ||
				Tile == COLFLAG_MOVELEFT || Tile == COLFLAG_MOVERIGHT ||
				(Tile <= COLFLAG_DAMAGEFLUID && (Tile & CollisionTileMask));
		}
	}

	bool KeepGoing = true;
	bool ConnectionsCurrent = false;
	int i = 0;

	while(KeepGoing && i++ < 10)
	{
		ConnectWaypoints(&aVisibilityCache[0], &aWaypointCollisionTiles[0]);
		ConnectionsCurrent = true;
		KeepGoing = GenerateSomeMoreWaypoints();
		if(KeepGoing)
			ConnectionsCurrent = false;
	}
	if(!ConnectionsCurrent)
		ConnectWaypoints(&aVisibilityCache[0], &aWaypointCollisionTiles[0]);

	RemoveClosedAreas();
}

void CCollision::GenerateWaypointsAround(int WorldTileX)
{
	if(m_pMapPath)
	{
		// The Roam course is small enough to keep one stable graph for every
		// racer. A graph centered only around the leading player strands bots
		// that fall more than two placements behind.
		const int PathGraphKey = 0x40000000;
		if(m_LastWaypointChunk == PathGraphKey)
			return;
		m_LastWaypointChunk = PathGraphKey;
		ClearWaypoints();
		int aWaypointPlacement[MAX_WAYPOINTS];
		for(int Index = 0; Index < m_pMapPath->PlacementCount(); Index++)
		{
			const CMapPathPlacementData *pPlacement = m_pMapPath->Placement(Index);
			if(!pPlacement)
				continue;
			const int StartX = pPlacement->m_GridX * m_pMapPath->Info().m_ChunkWidth;
			const int StartY = pPlacement->m_GridY * m_pMapPath->Info().m_ChunkHeight;
			for(int lx = 2; lx < m_pMapPath->Info().m_ChunkWidth - 2 && m_WaypointCount < MAX_WAYPOINTS; lx++)
				for(int ly = 2; ly < m_pMapPath->Info().m_ChunkHeight - 2 && m_WaypointCount < MAX_WAYPOINTS; ly++)
				{
					const int x = StartX + lx;
					const int y = StartY + ly;
					const int WorldPixelX = x * 32 + 16;
					const int WorldPixelY = y * 32 + 16;
					const bool Passable =
						!IsTileSolid(WorldPixelX, WorldPixelY) &&
						!IsTileSolid(WorldPixelX - 32, WorldPixelY) &&
						!IsTileSolid(WorldPixelX + 32, WorldPixelY) &&
						!IsTileSolid(WorldPixelX, WorldPixelY - 32);
					if(!Passable)
						continue;

					// Keep every platform edge (important for jumps and drops), then
					// sparsely sample long flat runs. Vertical Roam segments also require
					// air waypoints: their valid action chain uses wallrun/jetpack space and
					// cannot be represented by grounded nodes alone.
					const bool Grounded = IsTileSolid(WorldPixelX, WorldPixelY + 32);
					const bool Edge = Grounded &&
						(!IsTileSolid(WorldPixelX - 32, WorldPixelY + 32) ||
						 !IsTileSolid(WorldPixelX + 32, WorldPixelY + 32));
					const bool AirSample = lx % 4 == 0 && ly % 4 == 0;
					if(Edge || (Grounded && lx % 4 == 0) || AirSample)
					{
						const int WaypointIndex = m_WaypointCount;
						AddWaypoint(vec2(x, y));
						if(m_WaypointCount > WaypointIndex)
							aWaypointPlacement[WaypointIndex] = Index;
					}
				}
		}
		struct CWaypointEdge
		{
			int m_First;
			int m_Second;
			float m_DistanceSquared;
			bool m_CrossesPort;
		};
		std::vector<CWaypointEdge> vEdges;
		for(int i = 0; i < m_WaypointCount; i++)
			for(int j = i + 1; j < m_WaypointCount; j++)
			{
				const vec2 Delta = m_apWaypoint[i]->m_Pos - m_apWaypoint[j]->m_Pos;
				const float DistanceSquared = dot(Delta, Delta);
				if(DistanceSquared > 1200.0f * 1200.0f)
					continue;
				if(FastIntersectLine(m_apWaypoint[i]->m_Pos, m_apWaypoint[j]->m_Pos))
					continue;
				const bool CrossesPort = abs(aWaypointPlacement[i] - aWaypointPlacement[j]) == 1;
				vEdges.push_back({i, j, DistanceSquared, CrossesPort});
			}
		std::sort(vEdges.begin(), vEdges.end(), [](const CWaypointEdge &Left, const CWaypointEdge &Right)
		{
			if(Left.m_CrossesPort != Right.m_CrossesPort)
				return Left.m_CrossesPort;
			return Left.m_DistanceSquared < Right.m_DistanceSquared;
		});
		m_ConnectionCount = 0;
		for(const CWaypointEdge &Edge : vEdges)
		{
			CWaypoint *pFirst = m_apWaypoint[Edge.m_First];
			CWaypoint *pSecond = m_apWaypoint[Edge.m_Second];
			if(pFirst->m_ConnectionCount < MAX_WAYPOINTCONNECTIONS &&
			   pSecond->m_ConnectionCount < MAX_WAYPOINTCONNECTIONS && pFirst->Connect(pSecond))
				m_ConnectionCount++;
		}
		RemoveClosedAreas();
		return;
	}

	if(!m_pMapChunkRoot || GetChunkSize() <= 0)
		return;

	const int CenterChunk = WorldTileX >= 0 ?
		WorldTileX / GetChunkSize() :
		-((-WorldTileX + GetChunkSize() - 1) / GetChunkSize());
	if(CenterChunk == m_LastWaypointChunk)
		return;
	m_LastWaypointChunk = CenterChunk;

	ClearWaypoints();
	const int StartX = (CenterChunk - 2) * GetChunkSize();
	const int EndX = (CenterChunk + 3) * GetChunkSize();
	for(int x = StartX; x < EndX && m_WaypointCount < MAX_WAYPOINTS; x++)
	{
		for(int y = 2; y < m_Height - 2 && m_WaypointCount < MAX_WAYPOINTS; y++)
		{
			const int WorldPixelX = x * 32 + 16;
			const int WorldPixelY = y * 32 + 16;
			if(IsTileSolid(WorldPixelX, WorldPixelY) || !IsTileSolid(WorldPixelX, WorldPixelY + 32))
				continue;

			const bool Edge = !IsTileSolid(WorldPixelX - 32, WorldPixelY + 32) ||
				!IsTileSolid(WorldPixelX + 32, WorldPixelY + 32);
			if(Edge || CMapChunk::ModPositive(x, 8) == 0)
				AddWaypoint(vec2(x, y));
		}
	}

	m_ConnectionCount = 0;
	for(int i = 0; i < m_WaypointCount; i++)
	{
		for(int j = i + 1; j < m_WaypointCount; j++)
		{
			if(m_apWaypoint[i]->m_ConnectionCount >= MAX_WAYPOINTCONNECTIONS)
				break;
			if(m_apWaypoint[j]->m_ConnectionCount >= MAX_WAYPOINTCONNECTIONS)
				continue;
			if(distance(m_apWaypoint[i]->m_Pos, m_apWaypoint[j]->m_Pos) > 800.0f)
				continue;
			if(FastIntersectLine(m_apWaypoint[i]->m_Pos, m_apWaypoint[j]->m_Pos))
				continue;
			if(m_apWaypoint[i]->Connect(m_apWaypoint[j]))
				m_ConnectionCount++;
		}
	}
	RemoveClosedAreas();
}

// create a new waypoints between connected, far apart ones
bool CCollision::GenerateSomeMoreWaypoints()
{
	bool Result = false;

	for(int i = 0; i < m_WaypointCount; i++)
	{
		CWaypoint *pWaypoint = m_apWaypoint[i];
		if(!pWaypoint)
			continue;

		for(int j = 0; j < m_WaypointCount; j++)
		{
			CWaypoint *pOther = m_apWaypoint[j];
			if(!pOther || !pWaypoint->Connected(pOther))
				continue;

			// Process a two-way connection only on its first traversal.
			if(j < i && pOther->Connected(pWaypoint))
				continue;

			if(abs(pWaypoint->m_X - pOther->m_X) > 20 && pWaypoint->m_Y == pOther->m_Y)
			{
				int x = (pWaypoint->m_X + pOther->m_X) / 2;

				if(IsTileSolid(x * 32, (pWaypoint->m_Y + 1) * 32) || IsTileSolid(x * 32, (pWaypoint->m_Y - 1) * 32))
				{
					AddWaypoint(vec2(x, pWaypoint->m_Y));
					Result = true;
				}
			}

			if(abs(pWaypoint->m_Y - pOther->m_Y) > 30 && pWaypoint->m_X == pOther->m_X)
			{
				int y = (pWaypoint->m_Y + pOther->m_Y) / 2;

				if(IsTileSolid((pWaypoint->m_X + 1) * 32, y * 32) || IsTileSolid((pWaypoint->m_X - 1) * 32, y * 32))
				{
					AddWaypoint(vec2(pWaypoint->m_X, y));
					Result = true;
				}
			}
		}
	}

	return Result;
}

CWaypoint *CCollision::GetWaypointAt(int x, int y)
{
	for(int i = 0; i < m_WaypointCount; i++)
	{
		if(m_apWaypoint[i])
		{
			if(m_apWaypoint[i]->m_X == x && m_apWaypoint[i]->m_Y == y)
				return m_apWaypoint[i];
		}
	}
	return 0;
}

bool CCollision::WaypointLineBlocked(vec2 Pos0, vec2 Pos1, const unsigned char *pTileCanCollide)
{
	const float Distance = distance(Pos0, Pos1);
	if(Distance <= 0.0f)
	{
		const int X = round_to_int(Pos0.x);
		const int Y = round_to_int(Pos0.y);
		const int Nx = clamp(X / 32, 0, m_Width - 1);
		const int Ny = clamp(Y / 32, 0, m_Height - 1);
		return pTileCanCollide[Ny * m_Width + Nx] && SolidState(X, Y, true, true, true) != SS_NOCOL;
	}

	const float InvDistance = 1.0f / Distance;
	const int End = int(Distance + 1.0f);
	auto TileIndexAt = [this, Pos0, Pos1, InvDistance](int Sample)
	{
		const float a = Sample * InvDistance;
		const vec2 Pos = mix(Pos0, Pos1, a);
		const int X = round_to_int(Pos.x);
		const int Y = round_to_int(Pos.y);
		const int Nx = clamp(X / 32, 0, m_Width - 1);
		const int Ny = clamp(Y / 32, 0, m_Height - 1);
		return Ny * m_Width + Nx;
	};

	for(int i = 0; i < End; i++)
	{
		const float a = i * InvDistance;
		const vec2 Pos = mix(Pos0, Pos1, a);
		const int X = round_to_int(Pos.x);
		const int Y = round_to_int(Pos.y);
		const int Nx = clamp(X / 32, 0, m_Width - 1);
		const int Ny = clamp(Y / 32, 0, m_Height - 1);
		const int TileIndex = Ny * m_Width + Nx;
		if(pTileCanCollide[TileIndex])
		{
			if(SolidState(X, Y, true, true, true) != SS_NOCOL)
				return true;
			continue;
		}

		const int Probe = i + 32 < End ? i + 32 : End - 1;
		if(Probe <= i)
			continue;

		if(TileIndexAt(Probe) == TileIndex)
		{
			i = Probe;
			continue;
		}

		// Tile coordinates are monotonic along a line, so locate the last
		// original sample that remains inside this known-safe tile.
		int LastInside = i;
		int FirstOutside = Probe;
		while(LastInside + 1 < FirstOutside)
		{
			const int Middle = (LastInside + FirstOutside) / 2;
			if(TileIndexAt(Middle) == TileIndex)
				LastInside = Middle;
			else
				FirstOutside = Middle;
		}
		i = LastInside;
	}
	return false;
}

void CCollision::ConnectWaypoints(signed char *pVisibilityCache, const unsigned char *pTileCanCollide)
{
	m_ConnectionCount = 0;

	// clear existing connections
	for(int i = 0; i < m_WaypointCount; i++)
	{
		if(!m_apWaypoint[i])
			continue;

		m_apWaypoint[i]->ClearConnections();
	}

	for(int i = 0; i < m_WaypointCount; i++)
	{
		if(!m_apWaypoint[i])
			continue;

		int x, y;

		x = m_apWaypoint[i]->m_X - 1;
		y = m_apWaypoint[i]->m_Y;

		// find waypoints at left
		while(y > 0 && x > 0 && (!m_pTiles[y * m_Width + x].m_Index || m_pTiles[y * m_Width + x].m_Index >= 128))
		{
			CWaypoint *W = GetWaypointAt(x, y);

			if(W)
			{
				if(m_apWaypoint[i]->Connect(W))
					m_ConnectionCount++;
				break;
			}

			// if (!IsTileSolid(x*32, (y-1)*32) && !IsTileSolid(x*32, (y+1)*32))
			if(!IsTileSolid(x * 32, (y + 1) * 32))
				break;

			x--;
		}

		x = m_apWaypoint[i]->m_X;
		y = m_apWaypoint[i]->m_Y - 1;

		int n = 0;

		// find waypoints at up
		// bool SolidFound = false;
		while(y > 0 && x > 0 && (!m_pTiles[y * m_Width + x].m_Index || m_pTiles[y * m_Width + x].m_Index >= 128) &&
			  n++ < 10)
		{
			CWaypoint *W = GetWaypointAt(x, y);

			// if (IsTileSolid((x+1)*32, y*32) || IsTileSolid((x+1)*32, y*32))
			//	SolidFound = true;

			// if (W && SolidFound)
			if(W)
			{
				if(m_apWaypoint[i]->Connect(W))
					m_ConnectionCount++;
				break;
			}

			y--;
		}
	}

	// connect to near, visible waypoints
	for(int i = 0; i < m_WaypointCount; i++)
	{
		CWaypoint *pWaypoint = m_apWaypoint[i];
		if(!pWaypoint || pWaypoint->m_InnerCorner)
			continue;

		for(int j = 0; j < m_WaypointCount; j++)
		{
			if(pWaypoint->m_ConnectionCount >= MAX_WAYPOINTCONNECTIONS)
				break;

			CWaypoint *pOther = m_apWaypoint[j];
			if(pOther && pOther->m_InnerCorner)
				continue;

			if(!pOther || pWaypoint->m_Pos.y == pOther->m_Pos.y)
				continue;

			const vec2 Delta = pWaypoint->m_Pos - pOther->m_Pos;
			if(dot(Delta, Delta) >= 1000.0f * 1000.0f || pWaypoint->Connected(pOther))
				continue;

			signed char &Visibility = pVisibilityCache[i * MAX_WAYPOINTS + j];
			if(Visibility < 0)
				Visibility = WaypointLineBlocked(pWaypoint->m_Pos, pOther->m_Pos, pTileCanCollide) ? 0 : 1;

			if(Visibility && pWaypoint->Connect(pOther))
				m_ConnectionCount++;
		}
	}
}

vec2 CCollision::GetClosestWaypointPos(vec2 Pos)
{
	CWaypoint *Wp = GetClosestWaypoint(Pos);

	if(Wp)
		return Wp->m_Pos;

	return vec2(0, 0);
}

CWaypoint *CCollision::GetClosestWaypoint(vec2 Pos)
{
	if(m_GlobalAcid && GetGlobalAcidLevel() < Pos.y)
		return 0;

	CWaypoint *W = 0;
	int BestDist = 9000;

	for(int i = 0; i < m_WaypointCount; i++)
	{
		CWaypoint *pWp = m_apWaypoint[i];
		if(!pWp)
			continue;

		const vec2 Delta = pWp->m_Pos - Pos;
		const float Limit = (float)min(BestDist, 800);
		if(dot(Delta, Delta) >= Limit * Limit)
			continue;

		const int d = (int)sqrtf(dot(Delta, Delta));
		if(d < BestDist && d < 800)
		{
			if(!FastIntersectLine(pWp->m_Pos, Pos) || BestDist == 9000)
			{
				W = pWp;
				BestDist = d;
			}
		}
	}

	return W;
}

void CCollision::SetWaypointCenter(vec2 Position)
{
	m_pCenterWaypoint = GetClosestWaypoint(Position);

	// clear path weights
	for(int i = 0; i < m_WaypointCount; i++)
	{
		if(m_apWaypoint[i])
			m_apWaypoint[i]->m_PathDistance = 0;
	}

	if(m_pCenterWaypoint)
		m_pCenterWaypoint->SetCenter();
}

void CCollision::AddWeight(vec2 Pos, int Weight)
{
	CWaypoint *Wp = GetClosestWaypoint(Pos);

	if(Wp)
		Wp->AddWeight(Weight);
}

void CCollision::InitLightRays()
{
	for(int y = m_Height - 1; y > 0; y--)
		for(int x = 0; x < m_Width; x++)
		{
			// This cache is stored in atlas coordinates.  In MapPath mode these
			// coordinates are not world coordinates, so routing them through
			// GetTileRay would resolve the path a second time and join unrelated
			// templates at their edges.
			const int Tile = m_pTiles[y * m_Width + x].m_Index;
			const int LeftTile = x > 0 ? m_pTiles[y * m_Width + x - 1].m_Index : 0;
			const int UpTile = y > 0 ? m_pTiles[(y - 1) * m_Width + x].m_Index : 0;
			const int UpLeftTile = x > 0 && y > 0 ? m_pTiles[(y - 1) * m_Width + x - 1].m_Index : 0;
			int &LightRay = m_pLightRays[y * m_Width + x];

			// outer corners
			if(Tile == COLFLAG_SOLID && !LeftTile && !UpTile)
				LightRay = 1;

			if(!Tile && LeftTile == COLFLAG_SOLID && !UpTile && !UpLeftTile)
				LightRay = 1;

			if(!Tile && UpTile == COLFLAG_SOLID && !UpLeftTile)
				LightRay = 1;

			if(!Tile && UpLeftTile == COLFLAG_SOLID && !UpTile && !LeftTile)
				LightRay = 1;

			// inner corners
			if(Tile == COLFLAG_SOLID && !UpTile && UpLeftTile == COLFLAG_SOLID)
				LightRay = 1;

			if(Tile == COLFLAG_SOLID && UpTile == COLFLAG_SOLID && LeftTile == COLFLAG_SOLID && !UpLeftTile)
				LightRay = 1;

			if(!Tile && UpTile == COLFLAG_SOLID && LeftTile == COLFLAG_SOLID)
				LightRay = 1;

			if(Tile == COLFLAG_SOLID && UpTile == COLFLAG_SOLID && !LeftTile && UpLeftTile == COLFLAG_SOLID)
				LightRay = 1;

			// slope & ramp corners
			if(Tile == COLFLAG_ROOFSLOPE_RIGHT && (UpLeftTile == COLFLAG_SOLID || !UpLeftTile))
				LightRay = 1;

			if((!Tile || Tile == COLFLAG_SOLID) && UpLeftTile == COLFLAG_ROOFSLOPE_RIGHT)
				LightRay = 1;

			if(!Tile && UpTile == COLFLAG_ROOFSLOPE_LEFT && (LeftTile == COLFLAG_SOLID || !LeftTile))
				LightRay = 1;

			if(!Tile && (UpTile == COLFLAG_SOLID || !UpTile) && LeftTile == COLFLAG_ROOFSLOPE_LEFT)
				LightRay = 1;

			if((Tile == COLFLAG_SOLID || !Tile) && UpLeftTile == COLFLAG_RAMP_LEFT)
				LightRay = 1;

			if(Tile == COLFLAG_RAMP_LEFT && (!UpLeftTile || UpLeftTile == COLFLAG_SOLID))
				LightRay = 1;

			if((Tile == COLFLAG_SOLID || !Tile) && UpTile == COLFLAG_RAMP_RIGHT &&
			   (!LeftTile || LeftTile == COLFLAG_SOLID))
				LightRay = 1;

			if((Tile == COLFLAG_SOLID || !Tile) && LeftTile == COLFLAG_RAMP_RIGHT &&
			   (!UpTile || UpTile == COLFLAG_SOLID))
				LightRay = 1;

			// screen border helpers
			if(!LightRay)
			{
				if((!Tile && LeftTile) || (Tile && !LeftTile))
					LightRay = -1;

				if((!Tile && UpTile) || (Tile && !UpTile))
					LightRay -= 2;
			}
		}
}

int CCollision::GetLightRay(ivec2 Pos)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(Pos.x / 32, Pos.y / 32, &Nx, &Ny))
		return 0;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);
	return m_pLightRays[Ny * m_Width + Nx];
}

void CCollision::SetBlock(ivec2 Pos, bool Block)
{
	const int WorldX = PixelToTile(Pos.x);
	const int WorldY = PixelToTile(Pos.y);
	if(IsMapModular())
	{
		if(m_pMapPath && !m_pMapPath->HasPlacementAtWorldTile(WorldX, WorldY))
			return;
		const std::pair<int, int> Key(WorldX, WorldY);
		if(Block)
			m_ModularBlocks.insert(Key);
		else
			m_ModularBlocks.erase(Key);
		return;
	}

	int Ny = clamp(WorldY, 0, m_Height - 1);
	int Nx = clamp(WorldX, 0, m_Width - 1);
	m_pBlocks[Ny * m_Width + Nx] = Block;
}

bool CCollision::GetBlock(int x, int y)
{
	const int WorldX = PixelToTile(x);
	const int WorldY = PixelToTile(y);
	if(IsMapModular())
		return m_ModularBlocks.find(std::pair<int, int>(WorldX, WorldY)) != m_ModularBlocks.end();

	int Ny = clamp(WorldY, 0, m_Height - 1);
	int Nx = clamp(WorldX, 0, m_Width - 1);
	if(Nx > 0 && Ny > 0 && Nx < m_Width - 1 && Ny < m_Height - 1)
		return m_pBlocks[Ny * m_Width + Nx];

	return 0;
}

bool CCollision::CanBuildBlock(int x, int y)
{
	const int WorldX = PixelToTile(x);
	const int WorldY = PixelToTile(y);
	if(m_pMapPath)
	{
		if(!m_pMapPath->HasPlacementAtWorldTile(WorldX, WorldY))
			return false;
		const int LocalX = CMapPath::ModPositive(WorldX, m_pMapPath->Info().m_ChunkWidth);
		const int LocalY = CMapPath::ModPositive(WorldY, m_pMapPath->Info().m_ChunkHeight);
		// Keep port mouths clear so course connectivity stays playable.
		return LocalX > 2 && LocalX < m_pMapPath->Info().m_ChunkWidth - 3 &&
			LocalY > 1 && LocalY < m_pMapPath->Info().m_ChunkHeight - 2;
	}
	if(IsMapModular())
		return WorldY > 0 && WorldY < m_Height - 1;

	int Ny = clamp(WorldY, 0, m_Height - 1);
	int Nx = clamp(WorldX, 0, m_Width - 1);
	if(Nx > 0 && Ny > 0 && Nx < m_Width - 1 && Ny < m_Height - 1)
		return true;

	return false;
}

int CCollision::GetChunkSize()
{
	if(m_pMapPath)
		return m_pMapPath->Info().m_ChunkWidth;
	return m_pMapChunkRoot ? m_pMapChunkRoot->GetSize() : 0;
}

int CCollision::GetChunkHeight()
{
	if(m_pMapPath)
		return m_pMapPath->Info().m_ChunkHeight;
	return m_Height;
}

void CCollision::PruneMapChunks(int LowTileX, int HighTileX)
{
	if(m_pMapPath)
		return;
	if(!m_pLayers || !m_pMapChunkRoot)
		return;
	m_pLayers->PruneMapChunks(LowTileX, HighTileX);
	m_pMapChunkRoot = m_pLayers->GetMapChunk();
	m_pMapChunk = m_pMapChunkRoot;
}

bool CCollision::ResolveAtlasTile(int WorldTileX, int WorldTileY, int *pAtlasX, int *pAtlasY) const
{
	if(m_pMapPath)
		return m_pMapPath->ResolveTile(WorldTileX, WorldTileY, pAtlasX, pAtlasY);
	if(m_pMapChunkRoot)
	{
		CMapChunk *pChunk = const_cast<CMapChunk *>(m_pMapChunkRoot)->GetMapChunk(WorldTileX);
		if(WorldTileX < pChunk->GetX() || (int64)WorldTileX >= (int64)pChunk->GetX() + pChunk->GetSize())
			return false;
		*pAtlasX = CMapChunk::ModPositive(WorldTileX, pChunk->GetSize()) + pChunk->GetIndex() * pChunk->GetSize();
		*pAtlasY = clamp(WorldTileY, 0, m_Height - 1);
		return true;
	}
	*pAtlasX = clamp(WorldTileX, 0, m_Width - 1);
	*pAtlasY = clamp(WorldTileY, 0, m_Height - 1);
	return true;
}

int CCollision::GetModularPos(int x)
{
	if(m_pMapPath)
	{
		int AtlasX = 0;
		int AtlasY = 0;
		if(!m_pMapPath->ResolveTile(x, 0, &AtlasX, &AtlasY))
			return -1;
		return AtlasX;
	}
	if(m_pMapChunkRoot)
	{
		if(!m_pMapChunk)
			m_pMapChunk = m_pMapChunkRoot;
		CMapChunk *pChunk = m_pMapChunk->GetMapChunk(x);
		if(x < pChunk->GetX() || (int64)x >= (int64)pChunk->GetX() + pChunk->GetSize())
			return -1;
		m_pMapChunk = pChunk;
		const int Chunk = m_pMapChunk->GetIndex();
		const int ChunkSize = m_pMapChunk->GetSize();
		return CMapChunk::ModPositive(x, ChunkSize) + Chunk * ChunkSize;
	}

	return x;
}

int CCollision::GetTile(int x, int y, bool Down, bool IncludeBlocks)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(PixelToTile(x), PixelToTile(y), &Nx, &Ny))
		return COLFLAG_SOLID;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);

	if(m_pTiles[Ny * m_Width + Nx].m_Index == ENTITY_SAWBLADE + ENTITY_OFFSET)
		return COLFLAG_SOLID;

	if(IncludeBlocks && GetBlock(x, y))
		return COLFLAG_SOLID;

	if(m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVELEFT ||
	   m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVERIGHT)
		return COLFLAG_SOLID;

	if(!Down && m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_PLATFORM)
		return COLFLAG_SOLID;

	return m_pTiles[Ny * m_Width + Nx].m_Index > 128 ? 0 : m_pTiles[Ny * m_Width + Nx].m_Index;
}

int CCollision::GetTileRay(int x, int y, bool Down)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(PixelToTile(x), PixelToTile(y), &Nx, &Ny))
		return COLFLAG_SOLID;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);

	if(m_pTiles[Ny * m_Width + Nx].m_Index == ENTITY_SAWBLADE + ENTITY_OFFSET)
		return COLFLAG_SOLID;

	if(GetBlock(x, y))
		return COLFLAG_SOLID;

	if(m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVELEFT ||
	   m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVERIGHT)
		return COLFLAG_SOLID;

	if(!Down && m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_PLATFORM)
		return COLFLAG_SOLID;

	int i = m_pTiles[Ny * m_Width + Nx].m_Index > 128 ? 0 : m_pTiles[Ny * m_Width + Nx].m_Index;

	if(i == COLFLAG_SOLID || i == COLFLAG_RAMP_LEFT || i == COLFLAG_RAMP_RIGHT || i == COLFLAG_ROOFSLOPE_LEFT ||
	   i == COLFLAG_ROOFSLOPE_RIGHT)
		return i;

	return 0;
}

int CCollision::GetLowestPoint()
{
	if(!m_pLayers || !m_Height)
		return 0;

	if(!m_LowestPoint)
		for(int y = m_Height - 1; y > 0; y--)
			for(int x = 0; x < m_Width; x++)
			{
				if(!IsTileSolid(x * 32, y * 32))
				{
					m_LowestPoint = (y + 1) * 32;
					return m_LowestPoint;
				}
			}

	return m_LowestPoint;
}

float CCollision::GetGlobalAcidLevel()
{
	return GetLowestPoint() + m_Time;
}

int CCollision::ForceState(int x, int y)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(PixelToTile(x), PixelToTile(y), &Nx, &Ny))
		return 0;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);

	if(m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVELEFT)
		return -1;

	if(m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVERIGHT)
		return 1;

	return 0;
}

bool CCollision::IsHangTile(float x, float y)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(PixelToTile(round_to_int(x)), PixelToTile(round_to_int(y)), &Nx, &Ny))
		return false;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);
	return m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_HANG;
}

bool CCollision::IsPlatform(float x, float y)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(PixelToTile(round_to_int(x)), PixelToTile(round_to_int(y)), &Nx, &Ny))
		return false;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);
	return m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_PLATFORM;
}

bool CCollision::IsSawblade(float x, float y)
{
	int Nx = 0;
	int Ny = 0;
	if(!ResolveAtlasTile(PixelToTile(round_to_int(x)), PixelToTile(round_to_int(y)), &Nx, &Ny))
		return false;
	Nx = clamp(Nx, 0, m_Width - 1);
	Ny = clamp(Ny, 0, m_Height - 1);
	return m_pTiles[Ny * m_Width + Nx].m_Index == ENTITY_SAWBLADE + ENTITY_OFFSET;
}

int CCollision::SolidState(int x, int y, bool IncludeDeath, bool Down, bool IncludeBlocks)
{
	unsigned char sol = GetTile(x, y, Down, IncludeBlocks);

	if(sol & COLFLAG_SOLID || (IncludeDeath && (sol & COLFLAG_DEATH || sol & COLFLAG_INSTADEATH)))
		return true;
	else if(sol & COLFLAG_RAMP_LEFT)
	{
		// return ((31-x%32) > (31-y%32));
		return ((31 - x % 32) > (31 - y % 32) ? SS_COL : ((31 - x % 32) == (31 - y % 32) ? SS_COL_RL : SS_NOCOL));
	}
	else if(sol & COLFLAG_RAMP_RIGHT)
	{
		// return (x%32 > (31-y%32));
		return (x % 32 > (31 - y % 32) ? SS_COL : (x % 32 == (31 - y % 32) ? SS_COL_RR : SS_NOCOL));
	}
	else if(sol & COLFLAG_ROOFSLOPE_LEFT)
	{
		// return ((31-x%32)> y%32);
		return ((31 - x % 32) > y % 32 ? SS_COL : ((31 - x % 32) == y % 32 ? SS_COL_HL : SS_NOCOL));
	}
	else if(sol & COLFLAG_ROOFSLOPE_RIGHT)
	{
		return (x % 32 > y % 32 ? SS_COL : (x % 32 == y % 32 ? SS_COL_HR : SS_NOCOL));
	}
	else
		return 0;
	// return GetTile(x, y)&COLFLAG_SOLI
}

bool CCollision::IsTileSolid(int x, int y, bool IncludeDeath)
{
	/*
	int t = GetTile(x, y);
	if (IncludeDeath && GetTile(x, y)&COLFLAG_DEATH)
		return true;

	return GetTile(x, y)&COLFLAG_SOLID;
	*/

	return SolidState(x, y) != SS_NOCOL;
}

int CCollision::GetRayPoint(int x, int y)
{
	int Nx = GetModularPos(x);
	Nx = clamp(Nx, 0, m_Width - 1);
	int Ny = clamp(y, 0, m_Height - 1);

	if(m_pTiles[Ny * m_Width + Nx].m_Index == ENTITY_SAWBLADE + ENTITY_OFFSET)
		return COLFLAG_SOLID;

	if(m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVELEFT ||
	   m_pTiles[Ny * m_Width + Nx].m_Index == COLFLAG_MOVERIGHT)
		return COLFLAG_SOLID;

	return m_pTiles[Ny * m_Width + Nx].m_Index > 128 ? 0 : m_pTiles[Ny * m_Width + Nx].m_Index;

	return 0;
}

int CCollision::IsInFluid(float x, float y)
{
	if(m_GlobalAcid && y > GetGlobalAcidLevel())
		return true;

	return GetTile(round_to_int(x), round_to_int(y)) == CCollision::COLFLAG_DAMAGEFLUID;
}

int CCollision::FastIntersectLine(vec2 Pos0, vec2 Pos1)
{
	const float Distance = distance(Pos0, Pos1);
	if(Distance <= 0.0f)
		return CheckPoint(Pos0.x, Pos0.y) ? GetCollisionAt(Pos0.x, Pos0.y) : 0;
	const float InvDistance = 1.0f / Distance;
	const int End = int(Distance + 1.0f);
	const vec2 Step = (Pos1 - Pos0) * InvDistance;
	const float InvAbsStepX = fabsf(Step.x) > 1e-6f ? (1.0f / fabsf(Step.x)) : 1e9f;
	const float InvAbsStepY = fabsf(Step.y) > 1e-6f ? (1.0f / fabsf(Step.y)) : 1e9f;
	const int SolidMask =
		COLFLAG_SOLID | COLFLAG_RAMP_LEFT | COLFLAG_RAMP_RIGHT | COLFLAG_ROOFSLOPE_LEFT | COLFLAG_ROOFSLOPE_RIGHT;

	for(int i = 0; i < End; i++)
	{
		const float a = i * InvDistance;
		const vec2 Pos = mix(Pos0, Pos1, a);
		if(Pos.x != Pos.x || Pos.y != Pos.y || Pos.x <= -2147483000.0f || Pos.x >= 2147483000.0f ||
		   Pos.y <= -2147483000.0f || Pos.y >= 2147483000.0f)
			return GetCollisionAt(Pos.x, Pos.y);

		const int Rx = round_to_int(Pos.x);
		const int Ry = round_to_int(Pos.y);
		const int Tile = GetTile(Rx, Ry, true, true);
		if((Tile & SolidMask) == 0)
		{
			const int Tx = PixelToTile(Rx);
			const int Ty = PixelToTile(Ry);
			const float MarginX = Step.x > 0.0f ? ((Tx * 32 + 31) - Pos.x) : (Pos.x - Tx * 32);
			const float MarginY = Step.y > 0.0f ? ((Ty * 32 + 31) - Pos.y) : (Pos.y - Ty * 32);
			int Probe = i + min(End - 1 - i, max(0, (int)min(MarginX * InvAbsStepX, MarginY * InvAbsStepY)));
			if(Probe > i)
			{
				vec2 ProbePos = mix(Pos0, Pos1, Probe * InvDistance);
				if(PixelToTile(round_to_int(ProbePos.x)) != Tx || PixelToTile(round_to_int(ProbePos.y)) != Ty)
				{
					--Probe;
					ProbePos = mix(Pos0, Pos1, Probe * InvDistance);
				}
				if(Probe > i && PixelToTile(round_to_int(ProbePos.x)) == Tx && PixelToTile(round_to_int(ProbePos.y)) == Ty)
				{
					i = Probe;
					continue;
				}
			}
			continue;
		}
		if(SolidState(Rx, Ry, false, true, true))
			return Tile;
	}
	return 0;
}

int CCollision::IntersectLine(vec2 Pos0,
							  vec2 Pos1,
							  vec2 *pOutCollision,
							  vec2 *pOutBeforeCollision,
							  bool IncludeDeath,
							  bool IncludePlatforms,
							  bool IncludeBlocks)
{
	const bool Down = !IncludePlatforms;
	const float Distance = distance(Pos0, Pos1);
	if(Distance <= 0.0f)
	{
		if(pOutCollision)
			*pOutCollision = Pos0;
		if(pOutBeforeCollision)
			*pOutBeforeCollision = Pos0;
		return CheckPoint(Pos0.x, Pos0.y, IncludeDeath, Down, IncludeBlocks)
				   ? GetCollisionAt(Pos0.x, Pos0.y, Down, IncludeBlocks)
				   : 0;
	}
	const float InvDistance = 1.0f / Distance;
	const int End = int(Distance + 1.0f);
	const vec2 Step = (Pos1 - Pos0) * InvDistance;
	const float InvAbsStepX = fabsf(Step.x) > 1e-6f ? (1.0f / fabsf(Step.x)) : 1e9f;
	const float InvAbsStepY = fabsf(Step.y) > 1e-6f ? (1.0f / fabsf(Step.y)) : 1e9f;
	const int SolidMask = COLFLAG_SOLID | COLFLAG_RAMP_LEFT | COLFLAG_RAMP_RIGHT | COLFLAG_ROOFSLOPE_LEFT |
						  COLFLAG_ROOFSLOPE_RIGHT | (IncludeDeath ? (COLFLAG_DEATH | COLFLAG_INSTADEATH) : 0);
	vec2 Last = Pos0;

	for(int i = 0; i < End; i++)
	{
		const float a = i * InvDistance;
		const vec2 Pos = mix(Pos0, Pos1, a);
		if(Pos.x != Pos.x || Pos.y != Pos.y || Pos.x <= -2147483000.0f || Pos.x >= 2147483000.0f ||
		   Pos.y <= -2147483000.0f || Pos.y >= 2147483000.0f)
		{
			if(pOutCollision)
				*pOutCollision = Pos;
			if(pOutBeforeCollision)
				*pOutBeforeCollision = Last;
			return GetCollisionAt(Pos.x, Pos.y, Down, IncludeBlocks);
		}

		const int Rx = round_to_int(Pos.x);
		const int Ry = round_to_int(Pos.y);
		const int Tile = GetTile(Rx, Ry, Down, IncludeBlocks);
		if((Tile & SolidMask) == 0)
		{
			const int Tx = PixelToTile(Rx);
			const int Ty = PixelToTile(Ry);
			const float MarginX = Step.x > 0.0f ? ((Tx * 32 + 31) - Pos.x) : (Pos.x - Tx * 32);
			const float MarginY = Step.y > 0.0f ? ((Ty * 32 + 31) - Pos.y) : (Pos.y - Ty * 32);
			int Probe = i + min(End - 1 - i, max(0, (int)min(MarginX * InvAbsStepX, MarginY * InvAbsStepY)));
			if(Probe > i)
			{
				vec2 ProbePos = mix(Pos0, Pos1, Probe * InvDistance);
				if(PixelToTile(round_to_int(ProbePos.x)) != Tx || PixelToTile(round_to_int(ProbePos.y)) != Ty)
				{
					--Probe;
					ProbePos = mix(Pos0, Pos1, Probe * InvDistance);
				}
				if(Probe > i && PixelToTile(round_to_int(ProbePos.x)) == Tx && PixelToTile(round_to_int(ProbePos.y)) == Ty)
				{
					i = Probe;
					Last = ProbePos;
					continue;
				}
			}
			Last = Pos;
			continue;
		}
		if(SolidState(Rx, Ry, IncludeDeath, Down, IncludeBlocks))
		{
			if(pOutCollision)
				*pOutCollision = Pos;
			if(pOutBeforeCollision)
				*pOutBeforeCollision = Last;
			return Tile;
		}
		Last = Pos;
	}
	if(pOutCollision)
		*pOutCollision = Pos1;
	if(pOutBeforeCollision)
		*pOutBeforeCollision = Pos1;
	return 0;
}

bool CCollision::IntersectBlocks(vec2 Pos0, vec2 Pos1)
{
	const float Distance = distance(Pos0, Pos1);
	if(Distance <= 0.0f)
		return GetBlock(Pos0.x, Pos0.y);
	if(!IsMapModular() && !m_pBlocks)
		return false;

	const float InvDistance = 1.0f / Distance;
	const int End = int(Distance + 1.0f);
	const vec2 Step = (Pos1 - Pos0) * InvDistance;
	const float InvAbsStepX = fabsf(Step.x) > 1e-6f ? (1.0f / fabsf(Step.x)) : 1e9f;
	const float InvAbsStepY = fabsf(Step.y) > 1e-6f ? (1.0f / fabsf(Step.y)) : 1e9f;

	for(int i = 0; i < End; i++)
	{
		const float a = i * InvDistance;
		const vec2 Pos = mix(Pos0, Pos1, a);
		const int Ix = (int)Pos.x;
		const int Iy = (int)Pos.y;
		if(GetBlock(Ix, Iy))
			return true;

		const int Tx = PixelToTile(Ix);
		const int Ty = PixelToTile(Iy);
		const float MarginX = Step.x > 0.0f ? ((Tx * 32 + 31) - Pos.x) : (Pos.x - Tx * 32);
		const float MarginY = Step.y > 0.0f ? ((Ty * 32 + 31) - Pos.y) : (Pos.y - Ty * 32);
		int Probe = i + min(End - 1 - i, max(0, (int)min(MarginX * InvAbsStepX, MarginY * InvAbsStepY)));
		if(Probe > i)
		{
			vec2 ProbePos = mix(Pos0, Pos1, Probe * InvDistance);
			if(PixelToTile((int)ProbePos.x) != Tx || PixelToTile((int)ProbePos.y) != Ty)
			{
				--Probe;
				ProbePos = mix(Pos0, Pos1, Probe * InvDistance);
			}
			if(Probe > i && PixelToTile((int)ProbePos.x) == Tx && PixelToTile((int)ProbePos.y) == Ty)
				i = Probe;
		}
	}

	return false;
}

// TODO: OPT: rewrite this smarter!
bool CCollision::MovePoint(vec2 *pInoutPos, vec2 *pInoutVel, float Elasticity, int *pBounces, bool IgnoreCollision)
{
	bool Bounced = false;

	if(pBounces)
		*pBounces = 0;

	vec2 Pos = *pInoutPos;
	vec2 Vel = *pInoutVel;
	if(!IgnoreCollision && CheckPoint(Pos + Vel))
	{
		int Affected = 0;
		if(CheckPoint(Pos.x + Vel.x, Pos.y))
		{
			pInoutVel->x *= -Elasticity;
			if(pBounces)
				(*pBounces)++;
			Affected++;

			Bounced = true;
		}

		if(CheckPoint(Pos.x, Pos.y + Vel.y))
		{
			pInoutVel->y *= -Elasticity;
			if(pBounces)
				(*pBounces)++;
			Affected++;

			Bounced = true;
		}

		if(Affected == 0)
		{
			pInoutVel->x *= -Elasticity;
			pInoutVel->y *= -Elasticity;
		}
	}
	else
	{
		*pInoutPos = Pos + Vel;
	}

	return Bounced;
}

int CCollision::TestBox(vec2 Pos, vec2 Size, bool Down)
{
	Size *= 0.5f;
	if(Pos.x == Pos.x && Pos.y == Pos.y && Size.x >= 0.0f && Size.y >= 0.0f &&
	   Pos.x - Size.x > -2147483000.0f && Pos.x + Size.x < 2147483000.0f &&
	   Pos.y - Size.y > -2147483000.0f && Pos.y + Size.y < 2147483000.0f)
	{
		const int MinTx = PixelToTile(round_to_int(Pos.x - Size.x));
		const int MaxTx = PixelToTile(round_to_int(Pos.x + Size.x));
		const int MinTy = PixelToTile(round_to_int(Pos.y - Size.y));
		const int MaxTy = PixelToTile(round_to_int(Pos.y + Size.y));
		const int SolidMask =
			COLFLAG_SOLID | COLFLAG_RAMP_LEFT | COLFLAG_RAMP_RIGHT | COLFLAG_ROOFSLOPE_LEFT | COLFLAG_ROOFSLOPE_RIGHT;
		bool AnyBlockingTile = false;

		for(int Tx = MinTx; Tx <= MaxTx && !AnyBlockingTile; ++Tx)
		{
			if((GetTile(Tx * 32, MinTy * 32, (MinTy == MaxTy) ? Down : true, true) & SolidMask) != 0)
				AnyBlockingTile = true;
			else if(MaxTy != MinTy && (GetTile(Tx * 32, MaxTy * 32, Down, true) & SolidMask) != 0)
				AnyBlockingTile = true;
		}
		for(int Ty = MinTy + 1; Ty < MaxTy && !AnyBlockingTile; ++Ty)
		{
			if((GetTile(MinTx * 32, Ty * 32, true, true) & SolidMask) != 0)
				AnyBlockingTile = true;
			else if(MaxTx != MinTx && (GetTile(MaxTx * 32, Ty * 32, true, true) & SolidMask) != 0)
				AnyBlockingTile = true;
		}

		if(!AnyBlockingTile)
			return 0;
	}

	int r;
	for(int x = 0; x <= Size.x; x++)
	{
		if((r = CheckPoint(Pos.x + x, Pos.y - Size.y, false, true)))
			return r;
		if((r = CheckPoint(Pos.x + x, Pos.y + Size.y, false, Down)))
			return r;

		if(x > 0)
		{
			if((r = CheckPoint(Pos.x - x, Pos.y - Size.y, false, true)))
				return r;
			if((r = CheckPoint(Pos.x - x, Pos.y + Size.y, false, Down)))
				return r;
		}
	}

	for(int y = 0; y <= Size.y; y++)
	{
		if((r = CheckPoint(Pos.x - Size.x, Pos.y + y, false, true)))
			return r;
		if((r = CheckPoint(Pos.x + Size.x, Pos.y + y, false, true)))
			return r;

		if(y > 0)
		{
			if((r = CheckPoint(Pos.x - Size.x, Pos.y - y, false, true)))
				return r;
			if((r = CheckPoint(Pos.x + Size.x, Pos.y - y, false, true)))
				return r;
		}
	}

	return 0;
}

float VectorDotProduct(vec2 v1, vec2 v2)
{
	return v1.x * v2.x + v1.y * v2.y;
}

vec2 CCollision::Reflect(vec2 v, vec2 n)
{
	return v - n * 2.0f * VectorDotProduct(v, n);
}

vec2 CCollision::WallReflect(vec2 Pos, vec2 Direction, int Collision)
{
	if(Collision == COLFLAG_RAMP_LEFT)
		return Reflect(Direction, normalize(vec2(1, -1)));
	else if(Collision == COLFLAG_RAMP_RIGHT)
		return Reflect(Direction, normalize(vec2(-1, -1)));
	else if(Collision == COLFLAG_ROOFSLOPE_LEFT)
		return Reflect(Direction, normalize(vec2(1, 1)));
	else if(Collision == COLFLAG_ROOFSLOPE_RIGHT)
		return Reflect(Direction, normalize(vec2(-1, 1)));
	else
	{
		if(!GetCollisionAt(Pos.x, Pos.y - 8) || !GetCollisionAt(Pos.x, Pos.y + 8))
			return Reflect(Direction, normalize(vec2(0, -1)));
		else
			return Reflect(Direction, normalize(vec2(-1, 0)));
	}
}

void CCollision::MoveBox(vec2 *pInoutPos, vec2 *pInoutVel, vec2 Size, float Elasticity, bool check_speed, bool Down)
{
	// do the move
	vec2 Pos = *pInoutPos;
	vec2 Vel = *pInoutVel;

	if(Vel.y < 0.0f)
		Down = true;

	auto ProjectOntoSlope = [&](int Collision, vec2 *pVelocity)
	{
		const vec2 Before = *pVelocity;
		vec2 Projected;
		if(Collision == SS_COL_RR && Before.x >= -Before.y && (!check_speed || fabs(Before.x) > 0.005f))
		{
			const float Force = Before.x * invsqrt2 - Before.y * invsqrt2;
			Projected = vec2(Force * invsqrt2, -Force * invsqrt2);
		}
		else if(Collision == SS_COL_RL && Before.x <= Before.y && (!check_speed || fabs(Before.x) > 0.005f))
		{
			const float Force = -Before.x * invsqrt2 - Before.y * invsqrt2;
			Projected = vec2(-Force * invsqrt2, -Force * invsqrt2);
		}
		else
			return false;

		// A large downward velocity at the seam between a ramp and flat ground
		// can make the slope projection point backwards. Collision response may
		// reduce horizontal speed, but must not reverse the player's direction.
		if(fabs(Before.x) > 0.005f && Projected.x * Before.x < 0.0f)
			return false;
		*pVelocity = Projected;
		return true;
	};

	float Distance = length(Vel);
	int Max = (int)Distance;

	if(Distance > 0.00001f)
	{
		// vec2 old_pos = pos;
		float Fraction = 1.0f / (float)(Max + 1);
		for(int i = 0; i <= Max; i++)
		{
			// float amount = i/(float)max;
			// if(max == 0)
			// amount = 0;

			vec2 NewPos = Pos + Vel * Fraction; // TODO: this row is not nice
			int rr = TestBox(vec2(NewPos.x, NewPos.y), Size, Down);

			/*if (rr == SS_COL_RL || rr == SS_COL_RR) {
				std::cerr << "COL: " << rr << std::endl;
				int r = 0;
				if(rr == SS_COL_RL) {
					//Vel.x *= invsqrt2;
					Vel.y = Vel.x;
				}
				else if(rr == SS_COL_RR) {
					//Vel.x *= invsqrt2;
					Vel.y = -Vel.x;
				}
				//NewPos = Pos;
			}
			else*/
			if(rr)
			{
				int Hits = 0;
				int r = 0;

				if((r = TestBox(vec2(Pos.x, NewPos.y), Size, Down)))
				{
					// bool taken_care = false;
					NewPos.y = Pos.y;
					if(!ProjectOntoSlope(r, &Vel))
						Vel.y *= -Elasticity;
					Hits++;
					// Vel.y *= -Elasticity;
					// NewPos.y = Pos.y;
				}

				if((r = TestBox(vec2(NewPos.x, Pos.y), Size, Down)))
				{

					/*bool climbing = false;
					//std::cerr << "Oh" << std::endl;
					for(int y = 1; y <= 2; y++) {
						if(!TestBox(vec2(NewPos.x, NewPos.y-y), Size)) {
							//std::cerr << "WUI " << y << std::endl;
							NewPos = vec2(NewPos.x, NewPos.y-y);
							climbing = true;
							break;
						}
					}
					if(!climbing) {*/
					// bool taken_care = false;
					NewPos.x = Pos.x;
					if(!ProjectOntoSlope(r, &Vel))
						Vel.x *= -Elasticity;

					//} else {
					// Vel.x *= 0.85f;
					// float newvely = -abs(Vel.x/2.0f);

					// if(Vel.y > newvely)
					//	Vel.y = newvely;
					//}

					Hits++;
					// Vel.x *= -Elasticity;
					// NewPos.x = Pos.x;
				}

				// neither of the tests got a collision.
				// this is a real _corner case_!
				if(Hits == 0)
				{
					NewPos.y = Pos.y;
					Vel.y *= -Elasticity;
					NewPos.x = Pos.x;
					Vel.x *= -Elasticity;
				}
			}
			/*else if(rr != 0) {
				NewPos.y = Pos.y;
				Vel.y *= -Elasticity;
				NewPos.x = Pos.x;
				Vel.x *= -Elasticity;
			}*/

			Pos = NewPos;
		}
	}

	/*if(Vel.y >= 0) {
		bool was_hitting = false;
		for(int y = 3; y >= 0; y--) {
			bool hitting = TestBox(vec2(Pos.x, Pos.y+y), Size);
			if(!hitting && was_hitting) {
				Pos.y+=y;
				break;
			}
			else if (hitting) {
				was_hitting = true;
			}
		}
	}*/

	*pInoutPos = Pos;
	*pInoutVel = Vel;
}

bool CCollision::ClearTileLayer(int group, int layer)
{
	const unsigned CacheHash = static_cast<unsigned>(group) * 31u + static_cast<unsigned>(layer);
	const int CacheIndex = CacheHash & (MODIF_TILE_CACHE_SIZE - 1);
	if(m_aModifTileGroup[CacheIndex] != group || m_aModifTileLayer[CacheIndex] != layer)
	{
		CMapItemGroup *pGroup = m_pLayers->GetGroup(group);
		CMapItemLayer *pLayer = m_pLayers->GetLayer(pGroup->m_StartLayer + layer);
		m_aModifTileGroup[CacheIndex] = group;
		m_aModifTileLayer[CacheIndex] = layer;
		m_apModifTilemap[CacheIndex] =
			pLayer->m_Type == LAYERTYPE_TILES ? reinterpret_cast<CMapItemLayerTilemap *>(pLayer) : 0;
		m_apModifTiles[CacheIndex] =
			!m_apModifTilemap[CacheIndex] ? 0
			: m_apModifTilemap[CacheIndex] == m_pLayers->GameLayer()
				? m_pTiles
				: static_cast<CTile *>(m_pLayers->Map()->GetData(m_apModifTilemap[CacheIndex]->m_Data));
	}

	CMapItemLayerTilemap *pTilemap = m_apModifTilemap[CacheIndex];
	if(!pTilemap || pTilemap->m_Width != m_Width || pTilemap->m_Height != m_Height)
		return false;

	mem_zero(m_apModifTiles[CacheIndex], m_Width * m_Height * sizeof(CTile));
	return true;
}

bool CCollision::ModifTile(ivec2 pos, int group, int layer, int tile, int flags, int reserved)
{
	const unsigned CacheHash = static_cast<unsigned>(group) * 31u + static_cast<unsigned>(layer);
	const int CacheIndex = CacheHash & (MODIF_TILE_CACHE_SIZE - 1);
	if(m_aModifTileGroup[CacheIndex] != group || m_aModifTileLayer[CacheIndex] != layer)
	{
		CMapItemGroup *pGroup = m_pLayers->GetGroup(group);
		CMapItemLayer *pLayer = m_pLayers->GetLayer(pGroup->m_StartLayer + layer);
		m_aModifTileGroup[CacheIndex] = group;
		m_aModifTileLayer[CacheIndex] = layer;
		m_apModifTilemap[CacheIndex] =
			pLayer->m_Type == LAYERTYPE_TILES ? reinterpret_cast<CMapItemLayerTilemap *>(pLayer) : 0;
		m_apModifTiles[CacheIndex] =
			!m_apModifTilemap[CacheIndex] ? 0
			: m_apModifTilemap[CacheIndex] == m_pLayers->GameLayer()
				? m_pTiles
				: static_cast<CTile *>(m_pLayers->Map()->GetData(m_apModifTilemap[CacheIndex]->m_Data));
	}
	if(!m_apModifTilemap[CacheIndex])
		return false;

	CMapItemLayerTilemap *pTilemap = m_apModifTilemap[CacheIndex];
	int TotalTiles = pTilemap->m_Width * pTilemap->m_Height;
	int tpos = (int)pos.y * pTilemap->m_Width + (int)pos.x;
	if(tpos < 0 || tpos >= TotalTiles)
		return false;

	if(pTilemap != m_pLayers->GameLayer())
	{
		CTile *pTiles = m_apModifTiles[CacheIndex];
		pTiles[tpos].m_Flags = flags;
		pTiles[tpos].m_Index = tile;
		pTiles[tpos].m_Reserved = reserved;
	}
	else
	{
		m_pTiles[tpos].m_Index = tile;
		m_pTiles[tpos].m_Flags = flags;
		m_pTiles[tpos].m_Reserved = reserved;

		switch(tile)
		{
			case TILE_DEATH:
				m_pTiles[tpos].m_Index = COLFLAG_DEATH;
				break;
			case TILE_SOLID:
				m_pTiles[tpos].m_Index = COLFLAG_SOLID;
				break;
			case TILE_DAMAGEFLUID:
				m_pTiles[tpos].m_Index = COLFLAG_DAMAGEFLUID;
				break;
			case TILE_MOVELEFT:
				m_pTiles[tpos].m_Index = COLFLAG_MOVELEFT;
				break;
			case TILE_MOVERIGHT:
				m_pTiles[tpos].m_Index = COLFLAG_MOVERIGHT;
				break;
			case TILE_RAMP_LEFT:
				m_pTiles[tpos].m_Index = COLFLAG_RAMP_LEFT;
				break;
			case TILE_RAMP_RIGHT:
				m_pTiles[tpos].m_Index = COLFLAG_RAMP_RIGHT;
				break;
			case TILE_ROOFSLOPE_LEFT:
				m_pTiles[tpos].m_Index = COLFLAG_ROOFSLOPE_LEFT;
				break;
			case TILE_ROOFSLOPE_RIGHT:
				m_pTiles[tpos].m_Index = COLFLAG_ROOFSLOPE_RIGHT;
				break;
			case TILE_HANG:
				m_pTiles[tpos].m_Index = COLFLAG_HANG;
				break;
			case TILE_PLATFORM:
				m_pTiles[tpos].m_Index = COLFLAG_PLATFORM;
				break;
			default:
				if(tile <= 128)
					m_pTiles[tpos].m_Index = 0;
		}
	}

	return true;
}

// Set here for CMake building
void CWaypoint::SetCenter(int Distance)
{
	// set self's distance
	m_PathDistance = Distance;

	// set connections' distance
	for(int i = 0; i < m_ConnectionCount; i++)
	{
		if(m_apConnection[i])
		{
			if(m_apConnection[i]->m_PathDistance == 0)
			{
				m_apConnection[i]->m_PathDistance = Distance + m_aDistance[i];
			}
		}
	}

	// visit connections
	for(int i = 0; i < m_ConnectionCount; i++)
	{
		if(m_apConnection[i])
		{
			if(m_apConnection[i]->m_PathDistance >= Distance + m_aDistance[i])
			{
				m_apConnection[i]->SetCenter(Distance + m_aDistance[i]);
			}
		}
	}
}
