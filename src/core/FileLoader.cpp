#include "common.h"
#include <ctype.h>
#if BR_ASSETS
#include "br_bridge.h"
#include "br_catalog.h"
#include "br_fs.h"
#include <algorithm>
#include <unordered_map>
#include <set>
#include <string>
#include <vector>
#include <strings.h>
#include "Pools.h"
#endif
#include "main.h"

#include "General.h"
#include "Quaternion.h"
#include "ModelInfo.h"
#include "ModelIndices.h"
#include "TempColModels.h"
#include "VisibilityPlugins.h"
#include "FileMgr.h"
#include "HandlingMgr.h"
#include "CarCtrl.h"
#include "PedType.h"
#include "AnimManager.h"
#include "Game.h"
#include "RwHelper.h"
#include "NodeName.h"
#include "TxdStore.h"
#include "PathFind.h"
#include "ObjectData.h"
#include "DummyObject.h"
#include "World.h"
#include "Zones.h"
#include "ZoneCull.h"
#include "CdStream.h"
#include "FileLoader.h"
#include "MemoryHeap.h"
#include "Streaming.h"
#include "ColStore.h"
#include "Occlusion.h"

char CFileLoader::ms_line[256];

const char*
GetFilename(const char *filename)
{
	char *s = strrchr((char*)filename, '\\');
	return s ? s+1 : filename;
}

void
LoadingScreenLoadingFile(const char *filename)
{
	sprintf(gString, "Loading %s", GetFilename(filename));
	LoadingScreen("Loading the Game", gString, nil);
}

void
CFileLoader::LoadLevel(const char *filename)
{
	int fd;
	RwTexDictionary *savedTxd;
	bool objectsLoaded;
	char *line;
	char txdname[64];

	savedTxd = RwTexDictionaryGetCurrent();
	objectsLoaded = false;
	if(savedTxd == nil){
		savedTxd = RwTexDictionaryCreate();
		RwTexDictionarySetCurrent(savedTxd);
	}
	fd = CFileMgr::OpenFile(filename, "r");
	assert(fd > 0);

	for(line = LoadLine(fd); line; line = LoadLine(fd)){
		if(*line == '#')
			continue;

		if(strncmp(line, "EXIT", 4) == 0)
			break;

		if(strncmp(line, "IMAGEPATH", 9) == 0){
			RwImageSetPath(line + 10);
		}else if(strncmp(line, "TEXDICTION", 10) == 0){
			PUSH_MEMID(MEMID_TEXTURES);
			strcpy(txdname, line+11);
			LoadingScreenLoadingFile(txdname);
			RwTexDictionary *txd = LoadTexDictionary(txdname);
			AddTexDictionaries(savedTxd, txd);
			RwTexDictionaryDestroy(txd);
			POP_MEMID();
		}else if(strncmp(line, "COLFILE", 7) == 0){
			LoadingScreenLoadingFile(line+10);
			LoadCollisionFile(line+10, 0);
		}else if(strncmp(line, "MODELFILE", 9) == 0){
			LoadingScreenLoadingFile(line + 10);
			LoadModelFile(line + 10);
		}else if(strncmp(line, "HIERFILE", 8) == 0){
			LoadingScreenLoadingFile(line + 9);
			LoadClumpFile(line + 9);
		}else if(strncmp(line, "IDE", 3) == 0){
			LoadingScreenLoadingFile(line + 4);
			LoadObjectTypes(line + 4);
		}else if(strncmp(line, "IPL", 3) == 0){
			if(!objectsLoaded){
				LoadingScreenLoadingFile("Collision");
				PUSH_MEMID(MEMID_WORLD);
				CObjectData::Initialise("DATA\\OBJECT.DAT");
				CStreaming::Init();
				POP_MEMID();
				PUSH_MEMID(MEMID_COLLISION);
				CColStore::LoadAllCollision();
				POP_MEMID();
				for(int i = 0; i < MODELINFOSIZE; i++)
					if(CModelInfo::GetModelInfo(i))
						CModelInfo::GetModelInfo(i)->ConvertAnimFileIndex();
				objectsLoaded = true;
			}
			PUSH_MEMID(MEMID_WORLD);
			LoadingScreenLoadingFile(line + 4);
#if BR_ASSETS
			// With a BR asset cache present the BR world replaces the original
			// GTA3 IPL: the two describe the same city and would overlap.
			if(!br::GetCatalog().Find("Arz_terN_185.mod"))
#endif
				LoadScene(line + 4);
			POP_MEMID();
		}else if(strncmp(line, "SPLASH", 6) == 0){
#ifndef DISABLE_LOADING_SCREEN
			LoadSplash(GetRandomSplashScreen());
#endif
#ifndef GTA_PS2
		}else if(strncmp(line, "CDIMAGE", 7) == 0){
			CdStreamAddImage(line + 8);
#endif
		}
	}

	CFileMgr::CloseFile(fd);
	RwTexDictionarySetCurrent(savedTxd);

	int i;
	for(i = 1; i < COLSTORESIZE; i++)
		if(CColStore::GetSlot(i))
			CColStore::GetBoundingBox(i).Grow(120.0f);
	CWorld::RepositionCertainDynamicObjects();
	CColStore::RemoveAllCollision();
}

#if BR_ASSETS
// Build a static collision mesh from the same terrain vertices the renderer uses.
static CColModel *TerrainCollision(RpGeometry *geo)
{
	const int nv = geo->numVertices, nt = geo->numTriangles;
	if(nv <= 0 || nv > 65535 || nt <= 0 || nt > 32767 || !geo->triangles || !geo->numMorphTargets){
		BRLOGW("BRWORLD","collision: bad geometry nv=%d nt=%d tris=%p morph=%d",
		       nv, nt, (void*)geo->triangles, geo->numMorphTargets);
		return nil;
	}
	RwV3d *v = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geo, 0));
	if(!v) return nil;
	CVector lo(256,256,256), hi(-256,-256,-256);
	for(int i = 0; i < nv; i++){
		lo.x = Min(lo.x,v[i].x); lo.y = Min(lo.y,v[i].y); lo.z = Min(lo.z,v[i].z);
		hi.x = Max(hi.x,v[i].x); hi.y = Max(hi.y,v[i].y); hi.z = Max(hi.z,v[i].z);
	}
	CColModel *col = new CColModel;
	if(!col) return nil;
	col->level = 0;
	col->boundingBox.min = lo - CVector(.05f,.05f,.05f);
	col->boundingBox.max = hi + CVector(.05f,.05f,.05f);
	col->boundingSphere.center = (hi + lo)*0.5f;
	col->boundingSphere.radius = (hi - lo).Magnitude()*0.5f + .1f;
	col->vertices = (CompressedVector*)RwMalloc(nv*sizeof(CompressedVector));
	col->triangles = (CColTriangle*)RwMalloc(nt*sizeof(CColTriangle));
	if(!col->vertices || !col->triangles){ delete col; return nil; }
	for(int i = 0; i < nv; i++) col->vertices[i].Set(v[i].x,v[i].y,v[i].z);
	for(int i = 0; i < nt; i++){
		const auto &idx = geo->triangles[i].v;
		if(idx[0] >= nv || idx[1] >= nv || idx[2] >= nv) continue;
		CVector a = col->vertices[idx[0]].Get();
		CVector normal = CrossProduct(col->vertices[idx[2]].Get()-a, col->vertices[idx[1]].Get()-a);
		if(normal.MagnitudeSqr() < 1e-10f) continue;
		col->triangles[col->numTriangles++].Set(idx[0], idx[normal.z < 0 ? 2 : 1], idx[normal.z < 0 ? 1 : 2], 0);
	}
	if(!col->numTriangles){ delete col; return nil; }
	return col;
}

namespace {
struct MapItem {
	CVector pos;
	CQuaternion rot;
	char name[MAX_MODEL_NAME];
	int area, id, lod;
	CBuilding *entity;
};
struct MapModel { int slot, users; size_t bytes; };
std::unordered_map<int, std::vector<MapItem>> cells;
std::unordered_map<std::string, MapModel> models;
std::vector<int> available;
std::vector<MapItem*> active, pending;
std::set<std::string> failed;
CVector lastCentre;
int lastArea = -1;

// How much memory the models around the player take, and how much they may
// take. The models of the city are large - the biggest one is two megabytes
// - so the number of them alone does not say how much memory the game uses.
//
// On the phone the whole city does not fit in the memory, so only the models
// around the player are kept and the limit says how big they may get. The
// limit of 128 megabytes is the size of the city around the player in the
// densest part of the map. A smaller limit would leave holes in the city
// there, and a hole in the city is worse than a little more memory.
size_t ms_nModelBytes = 0;
#if defined ANDROID
	const size_t ms_nModelBytesMax = 128*1024*1024;
	const size_t ms_nModelCountMax = 900;
#else
	const size_t ms_nModelBytesMax = 1024*1024*1024;
	const size_t ms_nModelCountMax = 8192;
#endif

// How many models were dropped and why. The city has thousands of models,
// so the per-model warnings cannot be read in one screen.
int rejectedNoClump = 0;
int rejectedNoGeometry = 0;
int rejectedNoSimpleSlot = 0;
int rejectedNoFreeSlot = 0;
int rejectedOutOfWorld = 0;

int Cell(float x) { return int(floorf(x/100.0f)); }
int CellKey(int x, int y) { return (x+64)*128+y+64; }

// The name of the model file in the cache. Not every model of the city has
// a file of its own: the archives hold the plain model and the placements
// of the level ask for numbered variants of it, like "SM_flg_chnt_C001"
// where the archive only has "SM_flg_chnt_C". The variants are tried one
// after the other, from the most exact one to the plainest.
//
// Without this the city keeps 33 holes in it: 21 of the names that the
// placements ask for have a plain model in the archive.
static bool FindModelMember(const char *name, char *out, size_t outSize)
{
	char member[32];
	snprintf(member,sizeof(member),"%s.mod",name);
	if(br::GetCatalog().Find(member)){
		snprintf(out,outSize,"%s",member);
		return true;
	}
	// The tail of the name is cut off piece by piece: the number of the
	// variant, then the letters that go with it.
	char base[32];
	snprintf(base,sizeof(base),"%s",name);
	size_t len = strlen(base);
	static const char *suffixes[] = {"_001","_002","_003","_004","_005","_a890","_a889","_dance"};
	for(size_t s=0; s<sizeof(suffixes)/sizeof(suffixes[0]); ++s){
		size_t sl = strlen(suffixes[s]);
		if(len > sl && strcasecmp(base+len-sl,suffixes[s])==0){
			len -= sl;
			base[len] = 0;
			snprintf(member,sizeof(member),"%s.mod",base);
			if(br::GetCatalog().Find(member)){
				snprintf(out,outSize,"%s",member);
				return true;
			}
		}
	}
	// The trailing digits are cut off as well.
	while(len > 0 && base[len-1] >= '0' && base[len-1] <= '9'){
		--len;
		base[len] = 0;
		snprintf(member,sizeof(member),"%s.mod",base);
		if(br::GetCatalog().Find(member)){
			snprintf(out,outSize,"%s",member);
			return true;
		}
	}
	return false;
}

// The size of a model in the cache. The city models are large - the biggest
// one is two megabytes - so the loader keeps an eye on how much memory the
// models around the player take.
size_t MapModelSize(const char *name)
{
	char member[32];
	if(!FindModelMember(name, member, sizeof(member))) return 0;
	const br::ZipEntry *entry = br::GetCatalog().Find(member);
	return entry ? entry->uncompressedSize : 0;
}

int LoadMapModel(const char *name)
{
	if(available.empty()){
		BRLOGW("BRWORLD","model %s: no free model slot", name);
		rejectedNoFreeSlot++;
		return -1;
	}
	int slot = available.back();
	{
		char member[32];
		if(!FindModelMember(name, member, sizeof(member))){
			BRLOGW("BRWORLD","model %s: not in the cache", name);
			rejectedNoClump++;
			return -1;
		}
		RpClump *clump = br::LoadModAsClump(member);
		if(!clump){
			BRLOGW("BRWORLD","model %s: no clump", name);
			rejectedNoClump++;
			return -1;
		}
		RpAtomic *atomic = GetFirstAtomic(clump);
		RpGeometry *geo = atomic ? RpAtomicGetGeometry(atomic) : nil;
		if(!geo){
			BRLOGW("BRWORLD","model %s: no geometry", name);
			rejectedNoGeometry++;
			RpClumpDestroy(clump);
			return -1;
		}
		// Foliage (trees/bushes) loads without collision: let the player walk
		// through leaves instead of hitting an invisible wall around a trunk.
		const bool foliage = strstr(name,"Drevo") || strstr(name,"tree") ||
			strstr(name,"Tree") || strstr(name,"birch") || strstr(name,"Birch") ||
			strstr(name,"palm") || strstr(name,"Palm") || strstr(name,"Bush") ||
			strstr(name,"bush") || strstr(name,"spruce") || strstr(name,"Spruce");
		CColModel *col = (geo && !foliage) ? TerrainCollision(geo) : nil;
		if(!foliage && !col){
			// A block without a collision mesh is still worth showing: the city
			// has to appear even where the collision could not be built.
			BRLOGW("BRWORLD","no collision for %s", name);
		}
		if(!col){
			// Keep an empty colmodel so collision call-sites deref safely.
			col = new CColModel;
			if(!col){ RpClumpDestroy(clump); return -1; }
			col->level = 0;
			// CEntity::GetBoundRadius()/GetBoundCentre() read the colmodel's bounding
			// sphere for frustum culling. A zeroed sphere at the origin makes the
			// renderer cull the model the moment its origin leaves the screen (objects
			// vanish at an angle). Derive a real bounding sphere from the vertices.
			RwV3d *verts = (geo && geo->numMorphTargets) ?
				RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geo, 0)) : nil;
			if(verts && geo->numVertices > 0){
				CVector mn( 1e9f, 1e9f, 1e9f), mx(-1e9f,-1e9f,-1e9f);
				for(int i=0;i<geo->numVertices;i++){
					RwV3d &v = verts[i];
					mn.x=Min(mn.x,v.x); mn.y=Min(mn.y,v.y); mn.z=Min(mn.z,v.z);
					mx.x=Max(mx.x,v.x); mx.y=Max(mx.y,v.y); mx.z=Max(mx.z,v.z);
				}
				col->boundingBox.min = mn;
				col->boundingBox.max = mx;
				col->boundingSphere.center = (mn + mx) * 0.5f;
				col->boundingSphere.radius = (mx - mn).Magnitude() * 0.5f;
			}else{
				col->boundingBox.min = CVector(0,0,0);
				col->boundingBox.max = CVector(0,0,0);
				col->boundingSphere.center = CVector(0,0,0);
				col->boundingSphere.radius = 0.0f;
			}
		}
		// The slot may already hold a model of another kind (a ped or a
		// vehicle with the same id), so the type has to be checked before
		// the pointer is used.
		CBaseModelInfo *slotInfo = CModelInfo::GetModelInfo(slot);
		CSimpleModelInfo *mi = (slotInfo && slotInfo->GetModelType() == MITYPE_SIMPLE) ?
			static_cast<CSimpleModelInfo*>(slotInfo) : nil;
		if(!mi) mi = CModelInfo::AddSimpleModel(slot);
		if(!mi){
			BRLOGW("BRWORLD","model %s: no room for a simple model (slot %d)", name, slot);
			rejectedNoSimpleSlot++;
			delete col; RpClumpDestroy(clump);
			return -1;
		}
		mi->Init();
		mi->SetModelName(name);
		mi->SetTexDictionary("generic");
		mi->SetColModel(col,true);
		mi->SetNumAtomics(1);
		mi->m_lodDistances[0] = 450.0f;
		mi->m_alpha = 255;
		mi->m_noFade = true;
		if(geo->numTexCoordSets && geo->texCoords[0])
			for(int i=0;i<geo->numVertices;i++) geo->texCoords[0][i].v = 1.0f-geo->texCoords[0][i].v;
		CVisibilityPlugins::SetAtomicRenderCallback(atomic,nil);
		mi->SetAtomic(0,atomic);
		RpClumpRemoveAtomic(clump,atomic);
		RpAtomicSetFrame(atomic,RwFrameCreate());
		CVisibilityPlugins::SetAtomicModelInfo(atomic,mi);
		RpClumpDestroy(clump);
		CStreamingInfo &info = CStreaming::ms_aInfoForModel[slot];
		info.m_flags = STREAMFLAGS_DONT_REMOVE;
		info.m_loadState = STREAMSTATE_LOADED;
		available.pop_back();
		return slot;
	}
}

void ReleaseMapItem(MapItem &item)
{
	if(item.entity){
		CWorld::Remove(item.entity);
		delete item.entity;
		item.entity = nil;
	}
	auto it = models.find(item.name);
	if(it == models.end()) return;
	MapModel &model = it->second;
	if(--model.users > 0) return;
	CBaseModelInfo *mi = CModelInfo::GetModelInfo(model.slot);
	if(mi){
		// The model is still used by something else, so it cannot be shut
		// down and the slot must not be given back: another model would
		// take the slot and the old one would be left in the way.
		if(mi->GetNumRefs()) return;
		mi->Shutdown();
		mi->SetModelName("");
	}
	auto &info = CStreaming::ms_aInfoForModel[model.slot];
	info.m_flags = 0;
	info.m_loadState = STREAMSTATE_NOTLOADED;
	available.push_back(model.slot);
	ms_nModelBytes -= model.bytes;
	models.erase(item.name);
}

// Gives the models back that were still in use when they were put back the
// first time. A model that something else holds keeps its slot, and the slot
// would be lost for good otherwise.
static void ReleaseUnusedModels()
{
	for(auto it = models.begin(); it != models.end(); ){
		if(it->second.users > 0){ ++it; continue; }
		CBaseModelInfo *mi = CModelInfo::GetModelInfo(it->second.slot);
		if(mi && mi->GetNumRefs()){ ++it; continue; }
		if(mi){
			mi->Shutdown();
			mi->SetModelName("");
		}
		auto &info = CStreaming::ms_aInfoForModel[it->second.slot];
		info.m_flags = 0;
		info.m_loadState = STREAMSTATE_NOTLOADED;
		available.push_back(it->second.slot);
		ms_nModelBytes -= it->second.bytes;
		it = models.erase(it);
	}
}
}

void CFileLoader::ClearBrWorld()
{
	for(auto item : active) ReleaseMapItem(*item);
	active.clear(); pending.clear(); cells.clear(); models.clear();
	available.clear(); failed.clear(); lastArea = -1;
	ms_nModelBytes = 0;
}

void CFileLoader::LoadBrWorld()
{
	if(!br::GetCatalog().Find("Arz_terN_185.mod")) return;
	std::set<std::string> files;

	// The manifests list only part of the placement files: the Black Russia
	// cache ships 51 .ipl files, but data/config.dat names 26 of them and
	// data/GTA_VC.DAT 20 more. The city maps (Level_Arzamas_*, Level_Nizhe-
	// gorodsk, ...) live both in the cache root and in data/maps/level_town/
	// and are not referenced by any manifest at all, so the city would be
	// missing its own geometry. Walk the cache instead and take every
	// placement file that is there.
	{
		std::vector<std::string> dirFiles, subDirs;
		std::vector<std::string> queue;
		queue.push_back(CFileMgr::GetRootDirName());
		while(!queue.empty()){
			std::string dir = queue.back();
			queue.pop_back();
			dirFiles.clear(); subDirs.clear();
			if(!br::ListDirectory(dir, dirFiles, subDirs)) continue;
			for(const auto &f : dirFiles){
				if(f.size() > 4 && !strcasecmp(f.c_str() + f.size() - 4, ".ipl"))
					files.insert(dir + "/" + f);
			}
			for(const auto &d : subDirs)
				queue.push_back(dir + "/" + d);
		}
	}

	// Keep the manifest entries as well: they may point at files that are
	// stored outside the cache directory.
	for(const char *manifest : {"data/config.dat", "data/GTA_VC.DAT"}){
		int fd = CFileMgr::OpenFile(manifest,"r");
		if(fd <= 0) continue;
		while(char *line = LoadLine(fd)){
			char path[256];
			if(sscanf(line,"IPL %255s",path)!=1) continue;
			for(char *p=path; *p; ++p) *p = *p=='\\' ? '/' : tolower((unsigned char)*p);
			// The manifest paths are relative to the storage root.
			std::string full = CFileMgr::GetRootDirName();
			full += path;
			files.insert(full);
		}
		CFileMgr::CloseFile(fd);
	}
	int count=0, opened=0;
	// The same placement file is shipped twice: once in the cache root and
	// once in data/maps/level_town/. Loading both would place every object
	// of the city twice, so identical files are only taken once.
	std::set<uint64_t> seenFiles;
	for(const auto &file : files){
		int fd = CFileMgr::OpenFile(file.c_str(),"r");
		if(fd<=0){ BRLOGW("BRWORLD","missing %s",file.c_str()); continue; }
		uint64_t hash = 1469598103934665603ULL;
		{
			char chunk[4096];
			for(;;){
				size_t n = CFileMgr::Read(fd, chunk, sizeof(chunk));
				if(n == 0) break;
				for(size_t i = 0; i < n; i++){
					hash ^= (uint8_t)chunk[i];
					hash *= 1099511628211ULL;
				}
			}
		}
		CFileMgr::Seek(fd, 0, SEEK_SET);
		if(!seenFiles.insert(hash).second){
			// Same file under a different name.
			CFileMgr::CloseFile(fd);
			continue;
		}
		++opened;
		bool inst=false;
		while(char *line=LoadLine(fd)){
			if(!strncmp(line,"inst",4)) inst=true;
			if(!strncmp(line,"end",3)) inst=false;
			if(!inst) continue;
			MapItem m = {};
			auto &p=m.pos; auto &q=m.rot;
			if(sscanf(line,"%d %20s %d %f %f %f %f %f %f %f %d",&m.id,m.name,&m.area,&p.x,&p.y,&p.z,
			          &q.x,&q.y,&q.z,&q.w,&m.lod)!=11 || !(Abs(p.x)<4000 && Abs(p.y)<4000 && Abs(p.z)<10000) ||
			   !(q.GetLengthSquared()>0.5f && q.GetLengthSquared()<1.5f)) continue;
			q.Normalise(); q.w = -q.w;
			cells[CellKey(Cell(p.x),Cell(p.y))].push_back(m);
			++count;
		}
		CFileMgr::CloseFile(fd);
	}
	for(int slot=1001;slot<MODELINFOSIZE;slot++){
		auto &info=CStreaming::ms_aInfoForModel[slot];
		if(!CModelInfo::GetModelInfo(slot) && !info.GetCdSize() && info.m_loadState==STREAMSTATE_NOTLOADED)
			available.push_back(slot);
	}
	BRLOGI("BRWORLD","IPL=%d/%d placements=%d cells=%d slots=%d",opened,int(files.size()),count,int(cells.size()),int(available.size()));
	StreamBrWorld(CVector(493.5f,703.1f,12),0,true);
	bool found = false;
	float ground = CWorld::FindGroundZFor3DCoord(493.5f,703.1f,30.0f,&found);
	BRLOGI("BRWORLD","spawn ground=%f found=%d",ground,found);
}

void CFileLoader::StreamBrWorld(const CVector &pos, int area, bool initial)
{
	if(cells.empty() || !(Abs(pos.x)<4000 && Abs(pos.y)<4000)) return;
	auto distance = [&pos](const MapItem *m){ return (m->pos-pos).MagnitudeSqr(); };
	// The Black Russia city is not centred on the spawn point: most of it
	// lies far away from it. The first pass therefore has to cover the
	// whole map, otherwise the player starts in an empty world and only
	// the few objects around the spawn are ever there.
	//
	// On the phone the city does not fit in the memory: the models of it
	// take half a gigabyte. There the city is streamed around the player
	// instead, the same way the desktop version does it after the player
	// has walked away from the spawn: the part around the player is
	// loaded, and what the player walks away from is freed again.
	//
	// The radius of 700 units holds about 640 models at the spawn and
	// about 790 at the densest part of the map, so the city around the
	// player is there after a second or two.
#if defined ANDROID
	const float loadRadius = 700.0f;
	const float keepRadius = 750.0f;
#else
	const float loadRadius = initial ? 4000.0f : 220.0f;
	const float keepRadius = 280.0f;
#endif
	const float loadRadiusSqr = loadRadius * loadRadius;
	// How far the player has walked since the last frame. The number is
	// needed before the place of the player is written down.
	const float moved = (pos-lastCentre).MagnitudeSqr();
#if defined ANDROID
	// On the phone the list of the neighbourhood is put together again in
	// every frame: the player walks through the city and the part he comes
	// to has to be there. The list is small - only the placements around
	// the player that are not in the world yet - so this costs little.
	const bool rebuild = true;
#else
	const bool rebuild = initial || area!=lastArea || moved>144;
#endif
	if(rebuild){
		lastCentre=pos; lastArea=area;
		pending.clear();
		for(size_t i=0;i<active.size();){
			MapItem *m=active[i];
			if(m->area==area && distance(m)<keepRadius*keepRadius){ ++i; continue; }
			ReleaseMapItem(*m);
			active[i]=active.back(); active.pop_back();
		}
		// The first pass collects the whole city, the later ones only the
		// neighbourhood of the player.
		int x0, x1, y0, y1;
		if(initial){
#if defined ANDROID
			// On the phone the first pass only reaches as far as the
			// player can see. The rest of the city comes in while the
			// player walks through it.
			x0 = Cell(pos.x-loadRadius); x1 = Cell(pos.x+loadRadius);
			y0 = Cell(pos.y-loadRadius); y1 = Cell(pos.y+loadRadius);
#else
			x0 = -64; x1 = 64; y0 = -64; y1 = 64;
#endif
		}else{
			x0 = Cell(pos.x-loadRadius); x1 = Cell(pos.x+loadRadius);
			y0 = Cell(pos.y-loadRadius); y1 = Cell(pos.y+loadRadius);
		}
		for(int x=x0;x<=x1;x++)
			for(int y=y0;y<=y1;y++){
				auto cell=cells.find(CellKey(x,y));
				if(cell==cells.end()) continue;
				for(auto &m : cell->second)
					if(!m.entity && m.area==area && distance(&m)<loadRadiusSqr && strncasecmp(m.name,"LOD",3) && !failed.count(m.name))
						pending.push_back(&m);
			}
		// The nearest placement is taken first, so that the ground under
		// the player is there before the far side of the horizon.
		std::sort(pending.begin(),pending.end(),[&](MapItem *a,MapItem *b){ return distance(a)>distance(b); });
	}
	// Reading a model out of the archive takes a while, and a phone cannot
	// read hundreds of them in one frame without the picture stopping. So
	// the number of the models that are read in a frame grows in the first
	// frames: the ground under the player comes up at once, and the city
	// around it follows.
	static int fillFrames = 0;
	if(initial) fillFrames = 0;
#if defined ANDROID
	// The number of the models that are read in a frame grows in the first
	// frames: the ground under the player comes up at once, and the city
	// around it follows. Once the neighbourhood is full, only one model is
	// read in a frame, so that the game keeps its pace while the player
	// walks through the city.
	int budget = fillFrames < 3 ? 4 : (fillFrames < 12 ? 12 : 32);
	const int maxIterations = 256;
	++fillFrames;
	// The neighbourhood is full when there is nothing left in it that could
	// be put in the world.
	if(pending.empty()) fillFrames = 1000;
	if(fillFrames > 12){
		budget = 2;
	}
	// The player has walked into a part of the city that is not there yet.
	// The models are read faster again, so that the street he walks down
	// comes up quickly.
	if(moved > 300.0f*300.0f && fillFrames > 12)
		fillFrames = 12;
#else
	int budget=initial ? 512 : 1;
	const int maxIterations = initial ? 4096 : 128;
#endif
	for(int n=0; !pending.empty() && budget && n<maxIterations; ++n){
		MapItem &m=*pending.back();
		if(distance(&m)>loadRadius*loadRadius) break;
		pending.pop_back();
		if(failed.count(m.name)) continue;
		if(!models.count(m.name)){
			// The city has more than nine thousand different models, and the
			// pool of the model infos holds them all, so keep them loaded.
			//
			// On the phone only the models around the player are kept, and
			// the loader also keeps an eye on the memory they take: the
			// biggest model of the city is two megabytes.
			size_t size = MapModelSize(m.name);
			if(models.size()>=ms_nModelCountMax || ms_nModelBytes+size > ms_nModelBytesMax) continue;
			--budget;
			int slot=LoadMapModel(m.name);
			if(slot<0){ failed.insert(m.name); continue; }
			models[m.name]=MapModel{slot,0,size};
			ms_nModelBytes += size;
		}
		MapModel &model=models.at(m.name);
		CBuilding *b=new CBuilding;
		if(!b) break;
		b->SetModelIndexNoCreate(model.slot);
		RwMatrix matrix;
		RwMatrixSetIdentity(&matrix);
		m.rot.Get(&matrix);
		b->GetMatrix()=CMatrix(&matrix);
		b->SetPosition(m.pos);
		b->m_area=area;
		b->m_level=CTheZones::GetLevelFromPosition(&b->GetPosition());
		CRect rect=b->GetBoundRect();
		if(rect.left<WORLD_MIN_X || rect.right>=WORLD_MAX_X || rect.top<WORLD_MIN_Y || rect.bottom>=WORLD_MAX_Y){ delete b; rejectedOutOfWorld++; continue; }
		CWorld::Add(b);
		m.entity=b; ++model.users; active.push_back(&m);
	}
	// The models that were still in use are given back as soon as the last
	// user lets them go.
	ReleaseUnusedModels();
	if(initial || (pending.empty() && !budget)){
		BRLOGI("BRWORLD","active=%d meshes=%d pending=%d failed=%d",
			int(active.size()),int(models.size()),int(pending.size()),int(failed.size()));
		// The city has thousands of models, so the per-model warnings are
		// impossible to read. One summary line tells how many models were
		// dropped and why.
		BRLOGI("BRWORLD","rejected: noClump=%d noGeometry=%d noSimpleSlot=%d noFreeSlot=%d outOfWorld=%d",
			rejectedNoClump, rejectedNoGeometry, rejectedNoSimpleSlot, rejectedNoFreeSlot, rejectedOutOfWorld);
		if(initial && models.empty()){
			// Nothing loaded at all: name the first few models that failed so
			// the reason can be found in the log.
			int shown = 0;
			for(const auto &name : failed){
				BRLOGW("BRWORLD","failed model: %s", name.c_str());
				if(++shown >= 8) break;
			}
		}
	}
	// The city takes a while to come in, so say how far it got from time
	// to time: the first line alone does not tell whether it is still growing.
	{
		static int reportCounter = 0;
		if(initial || (++reportCounter % 600) == 0){
			reportCounter = 0;
			BRLOGI("BRWORLD","progress: active=%d meshes=%d pending=%d",
				int(active.size()),int(models.size()),int(pending.size()));
		}
	}
}
#endif

char*
CFileLoader::LoadLine(int fd)
{
	int i;
	char *line;

	if(CFileMgr::ReadLine(fd, ms_line, 256) == false)
		return nil;
	for(i = 0; ms_line[i] != '\0'; i++)
		if(ms_line[i] < ' ' || ms_line[i] == ',')
			ms_line[i] = ' ';
	for(line = ms_line; *line <= ' ' && *line != '\0'; line++);
	return line;
}

RwTexDictionary*
CFileLoader::LoadTexDictionary(const char *filename)
{
	RwTexDictionary *txd;
	RwStream *stream;

	txd = nil;
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	debug("Loading texture dictionary file %s\n", filename);
	if(stream){
		if(RwStreamFindChunk(stream, rwID_TEXDICTIONARY, nil, nil))
			txd = RwTexDictionaryGtaStreamRead(stream);
		RwStreamClose(stream, nil);
	}
	if(txd == nil)
		txd = RwTexDictionaryCreate();
	return txd;
}

struct ColHeader
{
	uint32 ident;
	uint32 size;
};

void
CFileLoader::LoadCollisionFile(const char *filename, uint8 colSlot)
{
	int fd;
	char modelname[24];
	CBaseModelInfo *mi;
	ColHeader header;

	PUSH_MEMID(MEMID_COLLISION);

	debug("Loading collision file %s\n", filename);
	fd = CFileMgr::OpenFile(filename, "rb");
	assert(fd > 0);

	while(CFileMgr::Read(fd, (char*)&header, sizeof(header))){
		assert(header.ident == 'LLOC');
		CFileMgr::Read(fd, (char*)work_buff, header.size);
		memcpy(modelname, work_buff, 24);

		mi = CModelInfo::GetModelInfo(modelname, nil);
		if(mi){
			if(mi->GetColModel() && mi->DoesOwnColModel()){
				LoadCollisionModel(work_buff+24, *mi->GetColModel(), modelname);
			}else{
				CColModel *model = new CColModel;
				model->level = colSlot;
				LoadCollisionModel(work_buff+24, *model, modelname);
				mi->SetColModel(model, true);
			}
		}else{
			debug("colmodel %s can't find a modelinfo\n", modelname);
		}
	}

	CFileMgr::CloseFile(fd);

	POP_MEMID();
}


bool
CFileLoader::LoadCollisionFileFirstTime(uint8 *buffer, uint32 size, uint8 colSlot)
{
	uint32 modelsize;
	char modelname[24];
	CBaseModelInfo *mi;
	ColHeader *header;
	int modelIndex;

	while(size > 8){
		header = (ColHeader*)buffer;
		modelsize = header->size;
		if(header->ident != 'LLOC')
			return size-8 < CDSTREAM_SECTOR_SIZE;
		memcpy(modelname, buffer+8, 24);
		memcpy(work_buff, buffer+32, modelsize-24);
		size -= 32 + (modelsize-24);
		buffer += 32 + (modelsize-24);
		if(modelsize > 15*1024)
			debug("colmodel %s is huge, size %d\n", modelname, modelsize);

		mi = CModelInfo::GetModelInfo(modelname, &modelIndex);
		if(mi){
			CColStore::IncludeModelIndex(colSlot, modelIndex);
			CColModel *model = new CColModel;
			model->level = colSlot;
			LoadCollisionModel(work_buff, *model, modelname);
			mi->SetColModel(model, true);
		}else{
			debug("colmodel %s can't find a modelinfo\n", modelname);
		}
	}
	return true;
}

bool
CFileLoader::LoadCollisionFile(uint8 *buffer, uint32 size, uint8 colSlot)
{
	uint32 modelsize;
	char modelname[24];
	CBaseModelInfo *mi;
	ColHeader *header;

	while(size > 8){
		header = (ColHeader*)buffer;
		modelsize = header->size;
		if(header->ident != 'LLOC')
			return size-8 < CDSTREAM_SECTOR_SIZE;
		memcpy(modelname, buffer+8, 24);
		memcpy(work_buff, buffer+32, modelsize-24);
		size -= 32 + (modelsize-24);
		buffer += 32 + (modelsize-24);
		if(modelsize > 15*1024)
			debug("colmodel %s is huge, size %d\n", modelname, modelsize);

		mi = CModelInfo::GetModelInfo(modelname, CColStore::GetSlot(colSlot)->minIndex, CColStore::GetSlot(colSlot)->maxIndex);
		if(mi){
			if(mi->GetColModel()){
				LoadCollisionModel(work_buff, *mi->GetColModel(), modelname);
			}else{
				CColModel *model = new CColModel;
				model->level = colSlot;
				LoadCollisionModel(work_buff, *model, modelname);
				mi->SetColModel(model, true);
			}
		}else{
			debug("colmodel %s can't find a modelinfo\n", modelname);
		}
	}
	return true;
}

void
CFileLoader::LoadCollisionModel(uint8 *buf, CColModel &model, char *modelname)
{
	int i;

	model.boundingSphere.radius = *(float*)(buf);
	model.boundingSphere.center.x = *(float*)(buf+4);
	model.boundingSphere.center.y = *(float*)(buf+8);
	model.boundingSphere.center.z = *(float*)(buf+12);
	model.boundingBox.min.x = *(float*)(buf+16);
	model.boundingBox.min.y = *(float*)(buf+20);
	model.boundingBox.min.z = *(float*)(buf+24);
	model.boundingBox.max.x = *(float*)(buf+28);
	model.boundingBox.max.y = *(float*)(buf+32);
	model.boundingBox.max.z = *(float*)(buf+36);
	model.numSpheres = *(int16*)(buf+40);
	buf += 44;
	if(model.numSpheres > 0){
		model.spheres = (CColSphere*)RwMalloc(model.numSpheres*sizeof(CColSphere));
		REGISTER_MEMPTR(&model.spheres);
		for(i = 0; i < model.numSpheres; i++){
			model.spheres[i].Set(*(float*)buf, *(CVector*)(buf+4), buf[16], buf[17]);
			buf += 20;
		}
	}else
		model.spheres = nil;

	model.numLines = *(int16*)buf;
	buf += 4;
	if(model.numLines > 0){
		//model.lines = (CColLine*)RwMalloc(model.numLines*sizeof(CColLine));
		REGISTER_MEMPTR(&model.lines);
		for(i = 0; i < model.numLines; i++){
			//model.lines[i].Set(*(CVector*)buf, *(CVector*)(buf+12));
			buf += 24;
		}
	}else
		model.lines = nil;
	model.numLines = 0;
	model.lines = nil;

	model.numBoxes = *(int16*)buf;
	buf += 4;
	if(model.numBoxes > 0){
		model.boxes = (CColBox*)RwMalloc(model.numBoxes*sizeof(CColBox));
		REGISTER_MEMPTR(&model.boxes);
		for(i = 0; i < model.numBoxes; i++){
			model.boxes[i].Set(*(CVector*)buf, *(CVector*)(buf+12), buf[24], buf[25]);
			buf += 28;
		}
	}else
		model.boxes = nil;

	int32 numVertices = *(int16*)buf;
	buf += 4;
	if(numVertices > 0){
		model.vertices = (CompressedVector*)RwMalloc(numVertices*sizeof(CompressedVector));
		REGISTER_MEMPTR(&model.vertices);
		for(i = 0; i < numVertices; i++){
			model.vertices[i].Set(*(float*)buf, *(float*)(buf+4), *(float*)(buf+8));
#if 0
			if(Abs(*(float*)buf) >= 256.0f ||
			   Abs(*(float*)(buf+4)) >= 256.0f ||
			   Abs(*(float*)(buf+8)) >= 256.0f)
				printf("%s:Collision volume too big\n", modelname);
#endif
			buf += 12;
		}
	}else
		model.vertices = nil;

	model.numTriangles = *(int16*)buf;
	buf += 4;
	if(model.numTriangles > 0){
		model.triangles = (CColTriangle*)RwMalloc(model.numTriangles*sizeof(CColTriangle));
		REGISTER_MEMPTR(&model.triangles);
		for(i = 0; i < model.numTriangles; i++){
			model.triangles[i].Set(*(int32*)buf, *(int32*)(buf+4), *(int32*)(buf+8), buf[12]);
			buf += 16;
		}
	}else
		model.triangles = nil;
}

static void
GetNameAndLOD(char *nodename, char *name, int *n)
{
	char *underscore = nil;
	for(char *s = nodename; *s != '\0'; s++){
		if(s[0] == '_' && (s[1] == 'l' || s[1] == 'L') && isdigit(s[2]))
			underscore = s;
	}
	if(underscore){
		strncpy(name, nodename, underscore - nodename);
		name[underscore - nodename] = '\0';
		*n = atoi(underscore + 2);
	}else{
		strncpy(name, nodename, 24);
		*n = 0;
	}
}

RpAtomic*
CFileLoader::FindRelatedModelInfoCB(RpAtomic *atomic, void *data)
{
	CSimpleModelInfo *mi;
	char *nodename, name[24];
	int n;
	RpClump *clump = (RpClump*)data;

	nodename = GetFrameNodeName(RpAtomicGetFrame(atomic));
	GetNameAndLOD(nodename, name, &n);
	mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(name, nil);
	if(mi){
		assert(mi->IsSimple());
		CVisibilityPlugins::SetAtomicRenderCallback(atomic, nil);
		mi->SetAtomic(n, atomic);
		RpClumpRemoveAtomic(clump, atomic);
		RpAtomicSetFrame(atomic, RwFrameCreate());
		CVisibilityPlugins::SetAtomicModelInfo(atomic, mi);
	}else{
		debug("Can't find Atomic %s\n", name);
	}

	return atomic;
}

#ifdef LIBRW
void
InitClump(RpClump *clump)
{
	RpClumpForAllAtomics(clump, ConvertPlatformAtomic, nil);
}
#else
#define InitClump(clump)
#endif

void
CFileLoader::LoadModelFile(const char *filename)
{
	RwStream *stream;
	RpClump *clump;

	debug("Loading model file %s\n", filename);
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)){
		clump = RpClumpStreamRead(stream);
		if(clump){
			InitClump(clump);
			RpClumpForAllAtomics(clump, FindRelatedModelInfoCB, clump);
			RpClumpDestroy(clump);
		}
	}
	RwStreamClose(stream, nil);
}

void
CFileLoader::LoadClumpFile(const char *filename)
{
	RwStream *stream;
	RpClump *clump;
	char *nodename, name[24];
	int n;
	CClumpModelInfo *mi;

	debug("Loading model file %s\n", filename);
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	while(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)){
		clump = RpClumpStreamRead(stream);
		if(clump){
			nodename = GetFrameNodeName(RpClumpGetFrame(clump));
			GetNameAndLOD(nodename, name, &n);
			mi = (CClumpModelInfo*)CModelInfo::GetModelInfo(name, nil);
			if(mi){
				InitClump(clump);
				assert(mi->IsClump());
				mi->SetClump(clump);
			}else
				RpClumpDestroy(clump);
		}
	}
	RwStreamClose(stream, nil);
}

bool
CFileLoader::LoadClumpFile(RwStream *stream, uint32 id)
{
	RpClump *clump;
	CClumpModelInfo *mi;

	if(!RwStreamFindChunk(stream, rwID_CLUMP, nil, nil))
		return false;
	clump = RpClumpStreamRead(stream);
	if(clump == nil)
		return false;
	InitClump(clump);
	mi = (CClumpModelInfo*)CModelInfo::GetModelInfo(id);
	mi->SetClump(clump);
	return true;
}

bool
CFileLoader::StartLoadClumpFile(RwStream *stream, uint32 id)
{
	if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)){
		printf("Start loading %s\n", CModelInfo::GetModelInfo(id)->GetModelName());
		return RpClumpGtaStreamRead1(stream);
	}else{
		printf("FAILED\n");
		return false;
	}
}

bool
CFileLoader::FinishLoadClumpFile(RwStream *stream, uint32 id)
{
	RpClump *clump;
	CClumpModelInfo *mi;

	printf("Finish loading %s\n", CModelInfo::GetModelInfo(id)->GetModelName());
	clump = RpClumpGtaStreamRead2(stream);

	if(clump){
		InitClump(clump);
		mi = (CClumpModelInfo*)CModelInfo::GetModelInfo(id);
		mi->SetClump(clump);
		return true;
	}else{
		printf("FAILED\n");
		return false;
	}
}

CSimpleModelInfo *gpRelatedModelInfo;

bool
CFileLoader::LoadAtomicFile(RwStream *stream, uint32 id)
{
	RpClump *clump;

	if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)){
		clump = RpClumpStreamRead(stream);
		if(clump == nil)
			return false;
		InitClump(clump);
		gpRelatedModelInfo = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
		RpClumpForAllAtomics(clump, SetRelatedModelInfoCB, clump);
		RpClumpDestroy(clump);
	}
	return true;
}

RpAtomic*
CFileLoader::SetRelatedModelInfoCB(RpAtomic *atomic, void *data)
{
	char *nodename, name[24];
	int n;
	RpClump *clump = (RpClump*)data;

	nodename = GetFrameNodeName(RpAtomicGetFrame(atomic));
	GetNameAndLOD(nodename, name, &n);
	CVisibilityPlugins::SetAtomicRenderCallback(atomic, nil);
	gpRelatedModelInfo->SetAtomic(n, atomic);
	RpClumpRemoveAtomic(clump, atomic);
	RpAtomicSetFrame(atomic, RwFrameCreate());
	CVisibilityPlugins::SetAtomicModelInfo(atomic, gpRelatedModelInfo);
	return atomic;
}

RpClump*
CFileLoader::LoadAtomicFile2Return(const char *filename)
{
	RwStream *stream;
	RpClump *clump;

	clump = nil;
	debug("Loading model file %s\n", filename);
	stream = RwStreamOpen(rwSTREAMFILENAME, rwSTREAMREAD, filename);
	if(stream){
		if(RwStreamFindChunk(stream, rwID_CLUMP, nil, nil))
			clump = RpClumpStreamRead(stream);
		RwStreamClose(stream, nil);
	}
#if BR_ASSETS
	else {
		// BR assets live in the .bpc cache as .mod members, but the original
		// game data still refers to them by their .dff name.
		const char *base = strrchr(filename, '/');
		base = base ? base + 1 : filename;
		const char *ext = strrchr(base, '.');
		if(ext && !strcasecmp(ext, ".dff") && ext - base < 32){
			char member[36];
			snprintf(member, sizeof(member), "%.*s.mod", int(ext - base), base);
			clump = br::LoadModAsClump(member);
		}
	}
#endif
	if(clump)
		InitClump(clump);
	return clump;
}

static RwTexture*
MoveTexturesCB(RwTexture *texture, void *pData)
{
	RwTexDictionaryAddTexture((RwTexDictionary*)pData, texture);
	return texture;
}

void
CFileLoader::AddTexDictionaries(RwTexDictionary *dst, RwTexDictionary *src)
{
	RwTexDictionaryForAllTextures(src, MoveTexturesCB, dst);
}

#define isLine3(l, a, b, c) ((l[0] == a) && (l[1] == b) && (l[2] == c))
#define isLine4(l, a, b, c, d) ((l[0] == a) && (l[1] == b) && (l[2] == c) && (l[3] == d))

void
CFileLoader::LoadObjectTypes(const char *filename)
{
	enum {
		NONE,
		OBJS,
		MLO,	// unused but enum still has it
		TOBJ,
		WEAP,
		HIER,
		CARS,
		PEDS,
		PATH,
		TWODFX
	};
	char *line;
	int fd;
	int section;
	int pathIndex;
	int id, pathType;
	int minID, maxID;

	section = NONE;
	minID = INT32_MAX;
	maxID = -1;
	pathIndex = -1;
	debug("Loading object types from %s...\n", filename);

	fd = CFileMgr::OpenFile(filename, "rb");
	assert(fd > 0);
	for(line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)){
		if(*line == '\0' || *line == '#')
			continue;

		if(section == NONE){
			if(isLine4(line, 'o','b','j','s')) section = OBJS;
			else if(isLine4(line, 't','o','b','j')) section = TOBJ;
			else if(isLine4(line, 'w','e','a','p')) section = WEAP;
			else if(isLine4(line, 'h','i','e','r')) section = HIER;
			else if(isLine4(line, 'c','a','r','s')) section = CARS;
			else if(isLine4(line, 'p','e','d','s')) section = PEDS;
			else if(isLine4(line, 'p','a','t','h')) section = PATH;
			else if(isLine4(line, '2','d','f','x')) section = TWODFX;
		}else if(isLine3(line, 'e','n','d')){
			section = NONE;
		}else switch(section){
		case OBJS:
			id = LoadObject(line);
			if(id < 0) break;
			if(id > maxID) maxID = id;
			if(id < minID) minID = id;
			break;
		case TOBJ:
			id = LoadTimeObject(line);
			if(id < 0) break;
			if(id > maxID) maxID = id;
			if(id < minID) minID = id;
			break;
		case WEAP:
			LoadWeaponObject(line);
			break;
		case HIER:
			LoadClumpObject(line);
			break;
		case CARS:
			LoadVehicleObject(line);
			break;
		case PEDS:
			LoadPedObject(line);
			break;
		case PATH:
			if(pathIndex == -1){
				id = LoadPathHeader(line, pathType);
				pathIndex = 0;
			}else{
				if(pathType == 0)
					LoadPedPathNode(line, id, pathIndex);
				else if (pathType == 1)
					LoadCarPathNode(line, id, pathIndex, false);
				else if (pathType == 2)
					LoadCarPathNode(line, id, pathIndex, true);
				pathIndex++;
				if(pathIndex == 12)
					pathIndex = -1;
			}
			break;
		case TWODFX:
			Load2dEffect(line);
			break;
		}
	}
	CFileMgr::CloseFile(fd);

	for(id = minID; id <= maxID; id++){
		CSimpleModelInfo *mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
		if(mi && mi->IsBuilding())
			mi->SetupBigBuilding(minID, maxID);
	}
}

void
SetModelInfoFlags(CSimpleModelInfo *mi, uint32 flags)
{
	mi->m_wetRoadReflection =	!!(flags & 1);
	mi->m_noFade =	!!(flags & 2);
	mi->m_drawLast =	!!(flags & (4|8));
	mi->m_additive =	!!(flags & 8);
	mi->m_isSubway =	!!(flags & 0x10);
	mi->m_ignoreLight =	!!(flags & 0x20);
	mi->m_noZwrite =	!!(flags & 0x40);
	mi->m_noShadows =	!!(flags & 0x80);
	mi->m_ignoreDrawDist =	!!(flags & 0x100);
	mi->m_isCodeGlass =	!!(flags & 0x200);
	mi->m_isArtistGlass =	!!(flags & 0x400);
}

// Compact IDE rows omit the atomic count. Normalize only those rows so
// the original multi-distance parser still handles legacy models.
static const char *NormalizeIdeRow(const char *line, bool timed, char (&buf)[160])
{
	int id, on = 0, off = 0;
	char model[24], txd[24], extra;
	float distance;
	unsigned flags;
	int n = sscanf(line, "%d %23s %23s %f %u %d %d %c", &id, model, txd, &distance, &flags, &on, &off, &extra);
	if(n < 5 || id < 0 || id >= MODELINFOSIZE || strlen(model) >= MAX_MODEL_NAME || strlen(txd) >= 20)
		return nil;
	if(n != (timed ? 7 : 5))
		return line;
	snprintf(buf, sizeof(buf), "%d %s %s 1 %.9g %u %d %d", id, model, txd, distance, flags, on, off);
	return buf;
}

int
CFileLoader::LoadObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24];
	float dist[3] = {};
	uint32 flags = 0;
	int damaged;
	CSimpleModelInfo *mi;

	char buf[160];
	line = NormalizeIdeRow(line, false, buf);
	if(!line || sscanf(line, "%d %23s %23s %d", &id, model, txd, &numObjs) != 4 || numObjs < 1 || numObjs > 3)
		return -1;

	switch(numObjs){
	case 1:
		sscanf(line, "%d %s %s %d %f %d",
			&id, model, txd, &numObjs, &dist[0], &flags);
		damaged = 0;
		break;
	case 2:
		sscanf(line, "%d %s %s %d %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &flags);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
			0 :	// Yes, no damage model
			1;	// No, 1 is damaged
		break;
	case 3:
		sscanf(line, "%d %s %s %d %f %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &dist[2], &flags);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
				(dist[1] < dist[2] ? 0 : 2) :	// Yes, only 2 can still be a damage model
			1;	// No, 1 and 2 are damaged
		break;
	}

	// The same model is described in more than one .ide file, so the id is
	// already taken by the time the second file is read. Allocating a new
	// entry for it would eat the model pool (the Black Russia .ide files
	// hold 18k rows) and the city would end up empty, so reuse the model
	// that is already there.
	CBaseModelInfo *existing = CModelInfo::GetModelInfo(id);
	if(existing && existing->GetModelType() == MITYPE_SIMPLE)
		mi = static_cast<CSimpleModelInfo*>(existing);
	else
		mi = CModelInfo::AddSimpleModel(id);
	if(!mi) return -1;
	mi->SetModelName(model);
	mi->SetNumAtomics(numObjs);
	mi->SetLodDistances(dist);
	SetModelInfoFlags(mi, flags);
	mi->m_firstDamaged = damaged;
	mi->SetTexDictionary(txd);
	MatchModelString(model, id);

	return id;
}

int
CFileLoader::LoadTimeObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24];
	float dist[3] = {};
	uint32 flags = 0;
	int timeOn = 0, timeOff = 0;
	int damaged;
	CTimeModelInfo *mi, *other;

	char buf[160];
	line = NormalizeIdeRow(line, true, buf);
	if(!line || sscanf(line, "%d %23s %23s %d", &id, model, txd, &numObjs) != 4 || numObjs < 1 || numObjs > 3)
		return -1;

	switch(numObjs){
	case 1:
		sscanf(line, "%d %s %s %d %f %d %d %d",
			&id, model, txd, &numObjs, &dist[0], &flags, &timeOn, &timeOff);
		damaged = 0;
		break;
	case 2:
		sscanf(line, "%d %s %s %d %f %f %d %d %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &flags, &timeOn, &timeOff);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
			0 :	// Yes, no damage model
			1;	// No, 1 is damaged
		break;
	case 3:
		sscanf(line, "%d %s %s %d %f %f %f %d %d %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &dist[2], &flags, &timeOn, &timeOff);
		damaged = dist[0] < dist[1] ?	// Are distances increasing?
				(dist[1] < dist[2] ? 0 : 2) :	// Yes, only 2 can still be a damage model
			1;	// No, 1 and 2 are damaged
		break;
	}

	CBaseModelInfo *existing = CModelInfo::GetModelInfo(id);
	if(existing && existing->GetModelType() == MITYPE_TIME)
		mi = static_cast<CTimeModelInfo*>(existing);
	else
		mi = CModelInfo::AddTimeModel(id);
	if(!mi) return -1;
	mi->SetModelName(model);
	mi->SetNumAtomics(numObjs);
	mi->SetLodDistances(dist);
	SetModelInfoFlags(mi, flags);
	mi->m_firstDamaged = damaged;
	mi->SetTimes(timeOn, timeOff);
	mi->SetTexDictionary(txd);
	other = mi->FindOtherTimeModel();
	if(other)
		other->SetOtherTimeModel(id);
	MatchModelString(model, id);

	return id;
}

int
CFileLoader::LoadWeaponObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24], animFile[16];
	float dist;
	CWeaponModelInfo *mi;

	if(sscanf(line, "%d %23s %23s %15s %d %f", &id, model, txd, animFile, &numObjs, &dist) != 6)
		return -1;

	CBaseModelInfo *existing = CModelInfo::GetModelInfo(id);
	if(existing && existing->GetModelType() == MITYPE_WEAPON)
		mi = static_cast<CWeaponModelInfo*>(existing);
	else
		mi = CModelInfo::AddWeaponModel(id);
	if(!mi)
		return -1;
	mi->SetModelName(model);
	mi->SetNumAtomics(1);
	mi->m_lodDistances[0] = dist;
	mi->SetTexDictionary(txd);
	mi->SetAnimFile(animFile);
	mi->SetColModel(&CTempColModels::ms_colModelWeapon);
	MatchModelString(model, id);
	return id;
}

void
CFileLoader::LoadClumpObject(const char *line)
{
	int id;
	char model[24], txd[24];
	CClumpModelInfo *mi;

	if(sscanf(line, "%d %s %s", &id, model, txd) == 3){
		mi = CModelInfo::AddClumpModel(id);
		mi->SetModelName(model);
		mi->SetTexDictionary(txd);
		mi->SetColModel(&CTempColModels::ms_colModelBBox);
	}
}

void
CFileLoader::LoadVehicleObject(const char *line)
{
	int id;
	char model[24], txd[24];
	char type[8], handlingId[16], gamename[32], animFile[16], vehclass[12];
	uint32 frequency, comprules;
	int32 level, misc = -1;
	float wheelScale = 1.0f;
	CVehicleModelInfo *mi;
	char *p;

	int fields = sscanf(line, "%d %23s %23s %7s %15s %31s %15s %11s %u %d %x %d %f",
		&id, model, txd,
		type, handlingId, gamename, animFile, vehclass,
		&frequency, &level, &comprules, &misc, &wheelScale);

	if(fields < 11 || id < 0 || id >= MODELINFOSIZE || strlen(model) >= MAX_MODEL_NAME)
		return;
	// Ignore unsupported IDE types before reserving a vehicle slot.
	if(strcmp(type, "car") && strcmp(type, "bike") && strcmp(type, "boat") &&
	   strcmp(type, "train") && strcmp(type, "heli") && strcmp(type, "plane"))
		return;
	CBaseModelInfo *existing = CModelInfo::GetModelInfo(id);
	if(existing && existing->GetModelType() == MITYPE_VEHICLE)
		mi = static_cast<CVehicleModelInfo*>(existing);
	else
		mi = CModelInfo::AddVehicleModel(id);
	if(!mi)
		return;
	mi->SetModelName(model);
	mi->SetTexDictionary(txd);
	mi->SetAnimFile(animFile);
	for(p = gamename; *p; p++)
		if(*p == '_') *p = ' ';
	snprintf(mi->m_gameName, sizeof(mi->m_gameName), "%s", gamename);
	mi->m_level = level;
	mi->m_compRules = comprules;

	if(strcmp(type, "car") == 0){
		mi->m_wheelId = misc;
		mi->m_wheelScale = wheelScale;
		mi->m_vehicleType = VEHICLE_TYPE_CAR;
	}else if(strcmp(type, "boat") == 0){
		mi->m_vehicleType = VEHICLE_TYPE_BOAT;
	}else if(strcmp(type, "train") == 0){
		mi->m_vehicleType = VEHICLE_TYPE_TRAIN;
	}else if(strcmp(type, "heli") == 0){
		mi->m_vehicleType = VEHICLE_TYPE_HELI;
	}else if(strcmp(type, "plane") == 0){
		mi->m_planeLodId = misc;
		mi->m_wheelScale = 1.0f;
		mi->m_vehicleType = VEHICLE_TYPE_PLANE;
	}else if(strcmp(type, "bike") == 0){
		mi->m_bikeSteerAngle = misc;
		mi->m_wheelScale = wheelScale;
		mi->m_vehicleType = VEHICLE_TYPE_BIKE;
	}else
		assert(0);

	mi->m_handlingId = mod_HandlingManager.GetHandlingId(handlingId);

	if(strcmp(vehclass, "normal") == 0)
		mi->m_vehicleClass = CCarCtrl::NORMAL;
	else if(strcmp(vehclass, "poorfamily") == 0)
		mi->m_vehicleClass = CCarCtrl::POOR;
	else if(strcmp(vehclass, "richfamily") == 0)
		mi->m_vehicleClass = CCarCtrl::RICH;
	else if(strcmp(vehclass, "executive") == 0)
		mi->m_vehicleClass = CCarCtrl::EXEC;
	else if(strcmp(vehclass, "worker") == 0)
		mi->m_vehicleClass = CCarCtrl::WORKER;
	else if(strcmp(vehclass, "big") == 0)
		mi->m_vehicleClass = CCarCtrl::BIG;
	else if(strcmp(vehclass, "taxi") == 0)
		mi->m_vehicleClass = CCarCtrl::TAXI;
	else if(strcmp(vehclass, "moped") == 0)
		mi->m_vehicleClass = CCarCtrl::MOPED;
	else if(strcmp(vehclass, "motorbike") == 0)
		mi->m_vehicleClass = CCarCtrl::MOTORBIKE;
	else if(strcmp(vehclass, "leisureboat") == 0)
		mi->m_vehicleClass = CCarCtrl::LEISUREBOAT;
	else if(strcmp(vehclass, "workerboat") == 0)
		mi->m_vehicleClass = CCarCtrl::WORKERBOAT;
	else {
		mi->m_vehicleClass = -1;
		return;
	}
	CCarCtrl::AddToCarArray(id, mi->m_vehicleClass);
	mi->m_frequency = frequency;
}

void
CFileLoader::LoadPedObject(const char *line)
{
	int id;
	char model[24], txd[24];
	char pedType[24], pedStats[24], animGroup[24], animFile[16];
	int carsCanDrive;
	CPedModelInfo *mi;
	int animGroupId;
	int radio1, radio2;

	// Extended IDE rows have an extra numeric flag before the animation file.
	unsigned int mask;
	int fields = sscanf(line, "%d %23s %23s %23s %23s %23s %x %*d %15s %d %d",
	                    &id, model, txd, pedType, pedStats, animGroup, &mask, animFile, &radio1, &radio2);
	if(fields != 10)
		fields = sscanf(line, "%d %23s %23s %23s %23s %23s %x %15s %d %d",
		                &id, model, txd, pedType, pedStats, animGroup, &mask, animFile, &radio1, &radio2);
	if(fields != 10 || id < 0 || id >= MODELINFOSIZE || strlen(model) >= MAX_MODEL_NAME)
		return;
	carsCanDrive = mask;

	CBaseModelInfo *existing = CModelInfo::GetModelInfo(id);
	if(existing && existing->GetModelType() == MITYPE_PED)
		mi = static_cast<CPedModelInfo*>(existing);
	else
		mi = CModelInfo::AddPedModel(id);
	if(!mi)
		return;
	mi->SetModelName(model);
	mi->SetTexDictionary(txd);
	mi->SetAnimFile(animFile);
	mi->SetColModel(&CTempColModels::ms_colModelPed1);
	mi->m_pedType = CPedType::FindPedType(pedType);
	mi->m_pedStatType = CPedStats::GetPedStatType(pedStats);
	if(mi->m_pedStatType == NUM_PEDSTATS)
		mi->m_pedStatType = id == MI_PLAYER ? PEDSTAT_PLAYER : PEDSTAT_SENSIBLE_GUY;
	for(animGroupId = 0; animGroupId < NUM_ANIM_ASSOC_GROUPS; animGroupId++)
		if(strcmp(animGroup, CAnimManager::GetAnimGroupName((AssocGroupId)animGroupId)) == 0)
			break;
	if(animGroupId == NUM_ANIM_ASSOC_GROUPS)
		animGroupId = ASSOCGRP_STD;
	mi->m_animGroup = animGroupId;
	mi->m_carsCanDrive = carsCanDrive;
	mi->radio1 = radio1;
	mi->radio2 = radio2;
}

int
CFileLoader::LoadPathHeader(const char *line, int &type)
{
	int id;
	char modelname[32];

	sscanf(line, "%d %d %s", &type, &id, modelname);
	return id;
}

void
CFileLoader::LoadPedPathNode(const char *line, int id, int node)
{
	int type, next, cross, numLeft, numRight, speed, flags;
	float x, y, z, width, spawnRate;

	if(sscanf(line, "%d %d %d %f %f %f %f %d %d %d %d %f",
			&type, &next, &cross, &x, &y, &z, &width, &numLeft, &numRight,
			&speed, &flags, &spawnRate) != 12)
		spawnRate = 1.0f;

	if(id == -1)
		ThePaths.StoreDetachedNodeInfoPed(node, type, next, x, y, z,
			width, !!cross, !!(flags&1), !!(flags&4), spawnRate*15.0f);
	else
		ThePaths.StoreNodeInfoPed(id, node, type, next, x, y, z,
			width, !!cross, spawnRate*15.0f);
}

void
CFileLoader::LoadCarPathNode(const char *line, int id, int node, bool waterPath)
{
	int type, next, cross, numLeft, numRight, speed, flags;
	float x, y, z, width, spawnRate;

	if(sscanf(line, "%d %d %d %f %f %f %f %d %d %d %d %f",
			&type, &next, &cross, &x, &y, &z, &width, &numLeft, &numRight,
			&speed, &flags, &spawnRate) != 12)
		spawnRate = 1.0f;

	if(id == -1)
		ThePaths.StoreDetachedNodeInfoCar(node, type, next, x, y, z, width, numLeft, numRight,
			!!(flags&1), !!(flags&4), speed, !!(flags&2), waterPath, spawnRate * 15, false);
	else
		ThePaths.StoreNodeInfoCar(id, node, type, next, x, y, z, 0, numLeft, numRight,
			!!(flags&1), !!(flags&4), speed, !!(flags&2), waterPath, spawnRate * 15);
}


void
CFileLoader::Load2dEffect(const char *line)
{
	int id, r, g, b, a, type, ptype;
	float x, y, z;
	char corona[32], shadow[32];
	int shadowIntens, lightType, roadReflection, flare, flags, probability;
	CBaseModelInfo *mi;
	C2dEffect *effect;
	char *p;

	sscanf(line, "%d %f %f %f %d %d %d %d %d", &id, &x, &y, &z, &r, &g, &b, &a, &type);

	CTxdStore::PushCurrentTxd();
	CTxdStore::SetCurrentTxd(CTxdStore::FindTxdSlot("particle"));

	mi = CModelInfo::GetModelInfo(id);
	effect = CModelInfo::Get2dEffectStore().Alloc();
	mi->Add2dEffect(effect);
	effect->pos = CVector(x, y, z);
	effect->col = CRGBA(r, g, b, a);
	effect->type = type;

	switch(effect->type){
	case EFFECT_LIGHT:
		while(*line++ != '"');
		p = corona;
		while(*line != '"') *p++ = *line++;
		*p = '\0';
		line++;

		while(*line++ != '"');
		p = shadow;
		while(*line != '"') *p++ = *line++;
		*p = '\0';
		line++;

		sscanf(line, "%f %f %f %f %d %d %d %d %d",
			&effect->light.dist,
			&effect->light.range,
			&effect->light.size,
			&effect->light.shadowSize,
			&shadowIntens, &lightType, &roadReflection, &flare, &flags);
		effect->light.corona = RwTextureRead(corona, nil);
		effect->light.shadow = RwTextureRead(shadow, nil);
		effect->light.shadowIntensity = shadowIntens;
		effect->light.lightType = lightType;
		effect->light.roadReflection = roadReflection;
		effect->light.flareType = flare;

		if(flags & LIGHTFLAG_FOG_ALWAYS)
			flags &= ~LIGHTFLAG_FOG_NORMAL;
		effect->light.flags = flags;
		break;

	case EFFECT_PARTICLE:
		sscanf(line, "%d %f %f %f %d %d %d %d %d %d %f %f %f %f",
			&id, &x, &y, &z, &r, &g, &b, &a, &type,
			&effect->particle.particleType,
			&effect->particle.dir.x,
			&effect->particle.dir.y,
			&effect->particle.dir.z,
			&effect->particle.scale);
		break;

	case EFFECT_ATTRACTOR:
		sscanf(line, "%d %f %f %f %d %d %d %d %d %d %f %f %f %d",
			&id, &x, &y, &z, &r, &g, &b, &a, &type,
			&flags,
			&effect->attractor.dir.x,
			&effect->attractor.dir.y,
			&effect->attractor.dir.z,
			&probability);
		effect->attractor.type = flags;
#ifdef FIX_BUGS
		effect->attractor.probability = Clamp(probability, 0, 255);
#else
		effect->attractor.probability = probability;
#endif
		break;
	case EFFECT_PED_ATTRACTOR:
		sscanf(line, "%d %f %f %f %d %d %d %d %d %d %f %f %f %f %f %f",
			&id, &x, &y, &z, &r, &g, &b, &a, &type,
			&ptype,
			&effect->pedattr.queueDir.x,
			&effect->pedattr.queueDir.y,
			&effect->pedattr.queueDir.z,
			&effect->pedattr.useDir.x,
			&effect->pedattr.useDir.y,
			&effect->pedattr.useDir.z);
		effect->pedattr.type = ptype;
		break;
	}

	CTxdStore::PopCurrentTxd();
}

void
CFileLoader::LoadScene(const char *filename)
{
	enum {
		NONE,
		INST,
		ZONE,
		CULL,
		OCCL,
		PICK,
		PATH,
	};
	char *line;
	int fd;
	int section;
	int pathType, pathIndex;

	section = NONE;
	pathIndex = -1;
	debug("Creating objects from %s...\n", filename);

	fd = CFileMgr::OpenFile(filename, "rb");
	assert(fd > 0);
	for(line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)){
		if(*line == '\0' || *line == '#')
			continue;

		if(section == NONE){
			if(isLine4(line, 'i','n','s','t')) section = INST;
			else if(isLine4(line, 'z','o','n','e')) section = ZONE;
			else if(isLine4(line, 'c','u','l','l')) section = CULL;
			else if(isLine4(line, 'p','i','c','k')) section = PICK;
			else if(isLine4(line, 'p','a','t','h')) section = PATH;
			else if(isLine4(line, 'o','c','c','l')) section = OCCL;
		}else if(isLine3(line, 'e','n','d')){
			section = NONE;
		}else switch(section){
		case INST:
			LoadObjectInstance(line);
			break;
		case ZONE:
			LoadZone(line);
			break;
		case CULL:
			LoadCullZone(line);
			break;
		case OCCL:
			LoadOcclusionVolume(line);
			break;
		case PICK:
			// unused
			LoadPickup(line);
			break;
		case PATH:
			if(pathIndex == -1){
				LoadPathHeader(line, pathType);
				pathIndex = 0;
			}else{
				if(pathType == 0)
					LoadPedPathNode(line, -1, pathIndex);
				else if (pathType == 1)
					LoadCarPathNode(line, -1, pathIndex, false);
				else if (pathType == 2)
					LoadCarPathNode(line, -1, pathIndex, true);
				pathIndex++;
				if(pathIndex == 12)
					pathIndex = -1;
			}
			break;
		}
	}
	CFileMgr::CloseFile(fd);

	debug("Finished loading IPL\n");
}

void
CFileLoader::LoadObjectInstance(const char *line)
{
	int id;
	char name[24];
	RwV3d trans, scale, axis;
	float angle;
	CSimpleModelInfo *mi;
	RwMatrix *xform;
	CEntity *entity;
	float area;

	if(sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %f %f %f",
	          &id, name, &area,
	          &trans.x, &trans.y, &trans.z,
	          &scale.x, &scale.y, &scale.z,
	          &axis.x, &axis.y, &axis.z, &angle) != 13){
		if(sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %f %f",
		          &id, name,
		          &trans.x, &trans.y, &trans.z,
		          &scale.x, &scale.y, &scale.z,
		          &axis.x, &axis.y, &axis.z, &angle) == 12){
			area = 0;
		}else{
			// Compact IPL: area, position, quaternion and a trailing LOD index.
			int lod;
			if(sscanf(line, "%d %23s %f %f %f %f %f %f %f %f %d", &id, name, &area,
			          &trans.x, &trans.y, &trans.z, &axis.x, &axis.y, &axis.z, &angle, &lod) != 11)
				return;
			scale.x = scale.y = scale.z = 1.0f;
		}
	}

	if(id < 0 || id >= MODELINFOSIZE)
		return;
	mi = (CSimpleModelInfo*)CModelInfo::GetModelInfo(id);
	if(mi == nil || !mi->IsSimple())
		return;
	// World insertion needs bounds even for models without collision geometry.
	if(!mi->GetColModel())
		mi->SetColModel(&CTempColModels::ms_colModelBBox);

	if(!CStreaming::IsObjectInCdImage(id))
		debug("Not in cdimage %s\n", mi->GetModelName());

	angle = -RADTODEG(2.0f * Acos(angle));
	xform = RwMatrixCreate();
	RwMatrixRotate(xform, &axis, angle, rwCOMBINEREPLACE);
	RwMatrixTranslate(xform, &trans, rwCOMBINEPOSTCONCAT);

	// BR placements can extend beyond the fixed world sector grid.
	CMatrix placement(xform);
	const auto &box = mi->GetColModel()->boundingBox;
	for(int corner = 0; corner < 8; ++corner){
		CVector point = placement * CVector(corner & 1 ? box.max.x : box.min.x,
		                                    corner & 2 ? box.max.y : box.min.y,
		                                    corner & 4 ? box.max.z : box.min.z);
		if(!(point.x >= WORLD_MIN_X && point.x < WORLD_MAX_X &&
		     point.y >= WORLD_MIN_Y && point.y < WORLD_MAX_Y) ||
		   CWorld::GetSectorIndexX(point.x) >= NUMSECTORS_X || CWorld::GetSectorIndexY(point.y) >= NUMSECTORS_Y){
			RwMatrixDestroy(xform);
			return;
		}
	}

	if(mi->GetObjectID() == -1){
		if(ThePaths.IsPathObject(id)){
			entity = new CTreadable;
			ThePaths.RegisterMapObject((CTreadable*)entity);
		}else
			entity = new CBuilding;
		entity->SetModelIndexNoCreate(id);
		entity->GetMatrix() = CMatrix(xform);
		entity->m_level = CTheZones::GetLevelFromPosition(&entity->GetPosition());
		entity->m_area = area;
		if(mi->IsBuilding()){
			if(mi->m_isBigBuilding)
				entity->SetupBigBuilding();
			if(mi->m_isSubway)
				entity->bIsSubway = true;
		}
		if(mi->GetLargestLodDistance() < 2.0f)
			entity->bIsVisible = false;
		CWorld::Add(entity);

		CColModel *col = entity->GetColModel();
		// A model with no collision data at all (m_colModel never set --
		// e.g. its COLFILE never loaded) is a legitimate case the engine
		// already anticipates elsewhere; this just didn't check for it.
		if(col == nil)
			entity->bUsesCollision = false;
		else{
			if(col->numSpheres || col->numBoxes || col->numTriangles){
				if(col->level != 0)
					CColStore::GetBoundingBox(col->level).ContainRect(entity->GetBoundRect());
			}else
				entity->bUsesCollision = false;

			if(entity->GetPosition().z + col->boundingBox.min.z < 6.0f)
				entity->bUnderwater = true;
		}
	}else{
		entity = new CDummyObject;
		entity->SetModelIndexNoCreate(id);
		if(mi->GetColModel() == &CTempColModels::ms_colModelBBox)
			entity->bUsesCollision = false;
		entity->GetMatrix() = CMatrix(xform);
		CWorld::Add(entity);
		if(IsGlass(entity->GetModelIndex()) && !mi->m_isArtistGlass)
			entity->bIsVisible = false;
		entity->m_level = CTheZones::GetLevelFromPosition(&entity->GetPosition());
		entity->m_area = area;
	}

	RwMatrixDestroy(xform);
}

void
CFileLoader::LoadZone(const char *line)
{
	char name[24];
	int type, level;
	float minx, miny, minz;
	float maxx, maxy, maxz;

	if(sscanf(line, "%s %d %f %f %f %f %f %f %d", name, &type, &minx, &miny, &minz, &maxx, &maxy, &maxz, &level) == 9)
		CTheZones::CreateZone(name, (eZoneType)type, minx, miny, minz, maxx, maxy, maxz, (eLevelName)level);
}

void
CFileLoader::LoadCullZone(const char *line)
{
	CVector pos;
	float minx, miny, minz;
	float maxx, maxy, maxz;
	int flags;
	int wantedLevelDrop = 0;

	sscanf(line, "%f %f %f %f %f %f %f %f %f %d %d",
		&pos.x, &pos.y, &pos.z,
		&minx, &miny, &minz,
		&maxx, &maxy, &maxz,
		&flags, &wantedLevelDrop);
	CCullZones::AddCullZone(pos, minx, maxx, miny, maxy, minz, maxz, flags, wantedLevelDrop);
}

// unused
void
CFileLoader::LoadPickup(const char *line)
{
	int id;
	float x, y, z;

	sscanf(line, "%d %f %f %f", &id, &x, &y, &z);
}

void
CFileLoader::LoadOcclusionVolume(const char *line)
{
	float x, y, z;
	float width, length, height;
	float angle;

	sscanf(line, "%f %f %f %f %f %f %f",
		&x, &y, &z,
		&width, &length, &height,
		&angle);
	COcclusion::AddOne(x, y, z + height/2.0f, width, length, height, angle);
}


// unused
void
CFileLoader::ReloadPaths(const char *filename)
{
	enum {
		NONE,
		PATH,
	};
	char *line;
	int section = NONE;
	int id, pathType, pathIndex = -1;
	debug("Reloading paths from %s...\n", filename);

	int fd = CFileMgr::OpenFile(filename, "r");
	assert(fd > 0);
	for (line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)) {
		if (*line == '\0' || *line == '#')
			continue;

		if (section == NONE) {
			if (isLine4(line, 'p','a','t','h')) {
				section = PATH;
				ThePaths.AllocatePathFindInfoMem(4500);
			}
		} else if (isLine3(line, 'e','n','d')) {
			section = NONE;
		} else {
			switch (section) {
				case PATH:
					if (pathIndex == -1) {
						id = LoadPathHeader(line, pathType);
						pathIndex = 0;
					} else {
						if(pathType == 0)
							LoadPedPathNode(line, id, pathIndex);
						else if (pathType == 1)
							LoadCarPathNode(line, id, pathIndex, false);
						else if (pathType == 2)
							LoadCarPathNode(line, id, pathIndex, true);
						pathIndex++;
						if (pathIndex == 12)
							pathIndex = -1;
					}
					break;
				default:
					break;
			}
		}
	}
	CFileMgr::CloseFile(fd);
}

void
CFileLoader::ReloadObjectTypes(const char *filename)
{
	enum {
		NONE,
		OBJS,
		TOBJ,
		TWODFX
	};
	char *line;
	int section = NONE;
	CModelInfo::ReInit2dEffects();
	debug("Reloading object types from %s...\n", filename);

	CFileMgr::ChangeDir("\\DATA\\MAPS\\");
	int fd = CFileMgr::OpenFile(filename, "r");
	assert(fd > 0);
	CFileMgr::ChangeDir("\\");
	for (line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)) {
		if (*line == '\0' || *line == '#')
			continue;

		if (section == NONE) {
			if (isLine4(line, 'o','b','j','s')) section = OBJS;
			else if (isLine4(line, 't','o','b','j')) section = TOBJ;
			else if (isLine4(line, '2','d','f','x')) section = TWODFX;
		} else if (isLine3(line, 'e','n','d')) {
			section = NONE;
		} else {
			switch (section) {
				case OBJS:
				case TOBJ:
					ReloadObject(line);
					break;
				case TWODFX:
					Load2dEffect(line);
					break;
				default:
					break;
			}
		}
	}
	CFileMgr::CloseFile(fd);
}

void
CFileLoader::ReloadObject(const char *line)
{
	int id, numObjs;
	char model[24], txd[24];
	float dist[3];
	uint32 flags;
	CSimpleModelInfo *mi;

	if(sscanf(line, "%d %s %s %d", &id, model, txd, &numObjs) != 4)
		return;

	switch(numObjs){
	case 1:
		sscanf(line, "%d %s %s %d %f %d",
			&id, model, txd, &numObjs, &dist[0], &flags);
		break;
	case 2:
		sscanf(line, "%d %s %s %d %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &flags);
		break;
	case 3:
		sscanf(line, "%d %s %s %d %f %f %f %d",
			&id, model, txd, &numObjs, &dist[0], &dist[1], &dist[2], &flags);
		break;
	}

	mi = (CSimpleModelInfo*) CModelInfo::GetModelInfo(id);
	if (
#ifdef FIX_BUGS
		mi &&
#endif
	    mi->GetModelType() == MITYPE_SIMPLE && !strcmp(mi->GetModelName(), model) && mi->m_numAtomics == numObjs) {
		mi->SetLodDistances(dist);
		SetModelInfoFlags(mi, flags);
	} else {
		printf("Can't reload %s\n", model);
	}
}

// unused mobile function - crashes
void
CFileLoader::ReLoadScene(const char *filename)
{
	char *line;
	CFileMgr::ChangeDir("\\DATA\\");
	int fd = CFileMgr::OpenFile(filename, "r");
	assert(fd > 0);
	CFileMgr::ChangeDir("\\");

	for (line = CFileLoader::LoadLine(fd); line; line = CFileLoader::LoadLine(fd)) {
		if (*line == '#')
			continue;

		if (strncmp(line, "EXIT", 4) == 0)
			break;

		if (strncmp(line, "IDE", 3) == 0) {
			LoadObjectTypes(line + 4);
		}
	}
	CFileMgr::CloseFile(fd);
}
