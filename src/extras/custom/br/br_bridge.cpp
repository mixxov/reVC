// br_bridge.cpp — see br_bridge.h
#include "br_bridge.h"

#include "common.h"
#include "RwHelper.h"
#include "NodeName.h"
#include "br_catalog.h"
#include "br_log.h"
#include "br_mod.h"
#include "br_bones.h"
#include "Vehicle.h"
#include "VisibilityPlugins.h"
#include "RpAnimBlend.h"

#include <string>

RpClump *br::LoadModAsClump(const char *name)
{
	std::vector<uint8_t> raw;
	if (!GetCatalog().Read(name, raw)) {
		BRLOG("model %s not found in catalog", name);
		return nullptr;
	}

	std::vector<uint8_t> rw;
	int variant = -1;
	if (!DecryptMod(raw.data(), raw.size(), rw, &variant)) {
		BRLOG("model %s: DecryptMod failed", name);
		return nullptr;
	}
	// BR и librw используют ОДНО соглашение: size НЕ включает 12-байтный
	// заголовок (подтверждено эталоном brformats.h:writeNode). Никакого
	// "size += 12" — он даёт чтение на 12 байт дальше и stack corruption.
	BRLOG("model %s: variant=%d, rw=%d bytes (no size fixup)",
	      name, variant, (int)rw.size());

	RwMemory mem;
	mem.start = rw.data();
	mem.length = rw.size();
	RwStream *stream = RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD, &mem);
	if (!stream) {
		BRLOG("model %s: RwStreamOpen failed", name);
		return nullptr;
	}
	RpClump *clump = nullptr;
	if (RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)) {
		clump = RpClumpStreamRead(stream);
		BRLOG("model %s: clump=%p variant=%d rw=%d bytes", name, (void*)clump, variant, (int)rw.size());
	} else {
		BRLOG("model %s: no CLUMP chunk (first bytes %02x %02x %02x %02x)",
			name, rw[0], rw[1], rw[2], rw[3]);
	}
	RwStreamClose(stream, &mem);
	return clump;
}

// Puts the numbers of the original game on the bones of the model.
static void ApplyBoneTags(RpClump *clump, RpHAnimHierarchy *hier);

RpClump *br::LoadPedClump(const char *name)
{
	RpClump *rig = LoadModAsClump(name);
	if(!rig) return nil;
	// The engine clones the mesh of the model, and the clone starts from the
	// root frame: a model without one cannot be cloned at all.
	if(!RpClumpGetFrame(rig)){
		BRLOG("%s: no root frame", name);
		RpClumpDestroy(rig);
		return nil;
	}
	RpHAnimHierarchy *hier = GetAnimHierarchyFromClump(rig);
	RpAtomic *atomic = GetFirstAtomic(rig);
	RpGeometry *geometry = atomic ? RpAtomicGetGeometry(atomic) : nil;
	RpSkin *skin = geometry ? RpSkinGeometryGetSkin(geometry) : nil;
	if(!skin || !hier || !hier->interpolator || hier->numNodes <= 0 || hier->numNodes > 64 ||
	   RpSkinGetNumBones(skin) != (uint32)hier->numNodes){
		BRLOG("%s: incompatible skin/hierarchy", name);
		RpClumpDestroy(rig);
		return nil;
	}
	// BR skin textures use the opposite V origin. Do this once before cloning.
	if(RpGeometryGetNumTexCoordSets(geometry)){
		RwTexCoords *uv = RpGeometryGetVertexTexCoords(geometry, rwTEXTURECOORDINATEINDEX0);
		for(int v = 0; v < RpGeometryGetNumVertices(geometry); ++v)
			uv[v].v = 1.0f - uv[v].v;
	}
	// The engine looks the bones of a ped up by the numbers of the original
	// game, and the bones of the Black Russia models carry their own
	// numbers. The names of the bones are known, so the numbers of the
	// original game are put in their place.
	ApplyBoneTags(rig, hier);
	return rig;
}

static void EnsureWheelFrames(RpClump *clump, const char *name);

RpClump *br::LoadVehicleClump(const char *name)
{
	// BR vehicle meshes use the same V-origin inversion as every other .mod in
	// the cache (see LoadBrWorld's per-model V-flip). Apply it once here.
	RpClump *clump = LoadModAsClump(name);
	if(!clump) return nil;
	// The engine clones the mesh of the model, and the clone starts from the
	// root frame: a model without one cannot be cloned at all.
	if(!RpClumpGetFrame(clump)){
		BRLOG("%s: no root frame", name);
		RpClumpDestroy(clump);
		return nil;
	}
	RpAtomic *atomic = GetFirstAtomic(clump);
	RpGeometry *geometry = atomic ? RpAtomicGetGeometry(atomic) : nil;
	if(geometry && RpGeometryGetNumTexCoordSets(geometry)){
		RwTexCoords *uv = RpGeometryGetVertexTexCoords(geometry, rwTEXTURECOORDINATEINDEX0);
		for(int v = 0; v < RpGeometryGetNumVertices(geometry); ++v)
			uv[v].v = 1.0f - uv[v].v;
	}
	// BR vehicle meshes don't carry the wheel dummy frames that CAutomobile needs
	// (GetWheelPosn -> GetFrameFromId(CAR_WHEEL_*) -> nil -> RwFrameGetMatrix(nil) ->
	// SIGSEGV at 0x60). Synthesize LF/LB/RF/RB wheel frames at the bbox corners so
	// the suspension code finds real frames.
	EnsureWheelFrames(clump, name);
	return clump;
}

// The engine looks the bones of a ped up by the numbers of the original game,
// and the bones of the Black Russia models carry their own numbers. The names
// of the bones are known, so the numbers of the original game are put in
// their place.
//
// The name of a bone is the name of the frame of the model it belongs to. The
// frames of the model and the bones of the hierarchy are in the same order,
// so the name of the frame of a bone is found by walking the frames and the
// bones of the hierarchy together.
struct FrameNameDump
{
	std::string names;
};

// The name of a frame of the model is the name of the bone it belongs to.
static RwFrame *CollectFrameName(RwFrame *frame, void *data)
{
	FrameNameDump *dump = (FrameNameDump *)data;
	const char *name = GetFrameNodeName(frame);
	if(name){
		dump->names += name;
		dump->names += " ";
	}
	RwFrameForAllChildren(frame, CollectFrameName, data);
	return nil;
}

int br::brDumpFrameNames(RpClump *clump)
{
	if(!clump) return 0;
	RwFrame *root = RpClumpGetFrame(clump);
	if(!root) return 0;
	FrameNameDump dump;
	RwFrameForAllChildren(root, CollectFrameName, &dump);
	BRLOG("frames: %s", dump.names.c_str());
	return (int)dump.names.size();
}

// Puts the numbers of the original game on the bones of the model. A bone
// whose name is not known keeps the number it had, so that the bones that
// have no counterpart do not all end up on the root.
static void ApplyBoneTags(RpClump *clump, RpHAnimHierarchy *hier)
{
	if(!clump || !hier) return;
	int mapped = 0;
	for(int i = 0; i < hier->numNodes; i++){
		RwFrame *frame = hier->nodeInfo[i].frame;
		if(!frame) continue;
		const char *name = GetFrameNodeName(frame);
		if(!name) continue;
		int tag = br::BoneTagFromName(name);
		if(tag < 0) continue;
		hier->nodeInfo[i].id = tag;
		// The engine asks the frame of a bone for its number as well.
		CVisibilityPlugins::SetFrameHierarchyId(frame, tag);
		mapped++;
	}
	if(mapped)
		BRLOG("bones: %d of %d got the numbers of the original game", mapped, (int)hier->numNodes);
	// The names of the bones are not always there, so the bones of the model
	// are written down with the number they have.
	{
		std::string bones;
		for(int i = 0; i < hier->numNodes; i++){
			RwFrame *frame = hier->nodeInfo[i].frame;
			const char *name = frame ? GetFrameNodeName(frame) : nil;
			char line[128];
			snprintf(line, sizeof(line), "[%d:%d:%s] ", i, (int)hier->nodeInfo[i].id, name ? name : "?");
			bones += line;
		}
		BRLOG("bone list: %s", bones.c_str());
	}
}

// Attach the four wheel dummy frames (with the hierarchy ids SetupModelNodes /
// GetWheelPosn look up) at the corners of the mesh bounding box. Only adds the
// frames that are actually missing, so a model that does ship its own dummies
// keeps them.
static void EnsureWheelFrames(RpClump *clump, const char *name)
{
	if(!clump) return;
	RwFrame *root = RpClumpGetFrame(clump);
	RpAtomic *atomic = GetFirstAtomic(clump);
	RpGeometry *geometry = atomic ? RpAtomicGetGeometry(atomic) : nil;
	if(!root || !geometry) return;
	// The box of the mesh is taken from the vertices of the morph target, but
	// a model does not have to have one: the box of the atomic is used then.
	// Without a box the wheels cannot be placed and the model is left alone.
	float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
	if(RpGeometryGetNumMorphTargets(geometry) > 0){
		RwV3d *verts = RpMorphTargetGetVertices(RpGeometryGetMorphTarget(geometry, 0));
		if(verts){
			const int nv = RpGeometryGetNumVertices(geometry);
			for(int i = 0; i < nv; i++)
				for(int a = 0; a < 3; a++){
					float c = a == 0 ? verts[i].x : a == 1 ? verts[i].y : verts[i].z;
					if(c < lo[a]) lo[a] = c;
					if(c > hi[a]) hi[a] = c;
				}
		}
	}
	if(lo[0] > hi[0]){
		// The mesh has no morph target, so the sphere around it is used
		// instead of a box: it gives the size of the car well enough to put
		// the wheels in the corners of it.
		RwSphere *sphere = atomic ? RpAtomicGetBoundingSphere(atomic) : nil;
		if(!sphere) return;
		const float r = sphere->radius;
		lo[0] = sphere->center.x - r; hi[0] = sphere->center.x + r;
		lo[1] = sphere->center.y - r; hi[1] = sphere->center.y + r;
		lo[2] = sphere->center.z - r; hi[2] = sphere->center.z + r;
	}
	const float inset = 0.25f;	// keep wheels off the very corners
	const float xl = lo[0] + inset, xr = hi[0] - inset;
	const float yf = hi[1] - inset, yb = lo[1] + inset;
	const float zg = lo[2];		// wheels sit at the bottom of the mesh
	struct { int32 id; float x, y, z; } wheels[] = {
		{ CAR_WHEEL_LF, xl, yf, zg },
		{ CAR_WHEEL_LB, xl, yb, zg },
		{ CAR_WHEEL_RF, xr, yf, zg },
		{ CAR_WHEEL_RB, xr, yb, zg },
	};
	for(int i = 0; i < 4; i++){
		if(CClumpModelInfo::GetFrameFromId(clump, wheels[i].id))
			continue;	// already present
		RwFrame *f = RwFrameCreate();
		if(!f) continue;
		RwFrameSetIdentity(f);
		RwV3d p = { wheels[i].x, wheels[i].y, wheels[i].z };
		RwFrameTranslate(f, &p, rwCOMBINEREPLACE);
		RwFrameAddChild(root, f);
		CVisibilityPlugins::SetFrameHierarchyId(f, wheels[i].id);
		BRLOG("%s: synthesized wheel frame id=%d", name, (int)wheels[i].id);
	}
}

// A skinned instance with its own HAnim interpolator and anim blend data.
// Lives here (not in AnimManager.cpp) so the BR module stays self-contained:
// the loader must not depend on the animation subsystem being wired up.
RpClump *br::LoadAnimationRig(const char *name)
{
	RpClump *rig = br::LoadPedClump(name);
	if(!rig) return nil;
	RpHAnimHierarchy *hier = GetAnimHierarchyFromClump(rig);
	RpHAnimAnimation *anim = HAnimAnimationCreateForHierarchy(hier);
	if(!anim){
		RpClumpDestroy(rig);
		return nil;
	}
	if(!hier->interpolator->setCurrentAnim(anim)){
		RpHAnimAnimationDestroy(anim);
		RpClumpDestroy(rig);
		return nil;
	}
	RpClumpForAllAtomics(rig, [](RpAtomic *part, void *data) -> RpAtomic * {
		if(RpSkinGeometryGetSkin(RpAtomicGetGeometry(part)))
			RpSkinAtomicSetHAnimHierarchy(part, (RpHAnimHierarchy*)data);
		return part;
	}, hier);
	RpAnimBlendClumpInit(rig);
	BRLOG("rig=%s bones=%d", name, hier->numNodes);
	return rig;
}

void br::DestroyAnimationRig(RpClump *rig)
{
	if(!rig) return;
	if(gpAnimBlendClump == *RPANIMBLENDCLUMPDATA(rig)) gpAnimBlendClump = nil;
	RpClumpForAllAtomics(rig, AtomicRemoveAnimFromSkinCB, nil);
	RpClumpDestroy(rig);
}

void br::DebugLoadFirstModel()
{
	// arrow.mod is the smallest well-formed model; use it as the canary.
	RpClump *c = LoadModAsClump("arrow.mod");
	BRLOG("DebugLoadFirstModel: %s", c ? "OK" : "FAILED");
	if (c)
		RpClumpDestroy(c);
}
