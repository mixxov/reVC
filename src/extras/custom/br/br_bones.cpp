// br_bones.cpp — see br_bones.h
#include "common.h"

#include "Bones.h"
#include "br_bones.h"

// The bones of the models of Black Russia are named after the anatomy, while
// the engine looks them up by the numbers of the original game. The names of
// the animations of the cache carry those numbers already, so the same
// numbers are used here.
//
// The names come in the spelling of the models of the cache and in the
// spelling of the models of the original game, which is why both are listed.
namespace {

struct BoneName
{
	const char *name;
	int tag;
};

// The numbers of the original game, with the names of the cache.
const BoneName boneNames[] = {
	// The root of the skeleton.
	{ "Normal",	BONE_root },
	{ "Root",	BONE_root },

	// The spine.
	{ "Pelvis",	BONE_pelvis },
	{ "Spine",	BONE_spine },
	{ "Spine1",	BONE_spine1 },
	{ "Spine 1",	BONE_spine1 },
	{ "Neck",	BONE_neck },
	{ "Head",	BONE_head },
	{ "Jaw",	BONE_jaw },
	{ "L Brow",	BONE_l_brow },
	{ "R Brow",	BONE_r_brow },
	{ "Belly",	BONE_belly },
	{ "R breast",	BONE_r_breast },
	{ "L breast",	BONE_l_breast },

	// The right arm.
	{ "Bip01 R Clavicle",	BONE_r_clavicle },
	{ "R Clavicle",	BONE_r_clavicle },
	{ "Bip01 R UpperArm",	BONE_r_upperarm },
	{ "R UpperArm",	BONE_r_upperarm },
	{ "Bip01 R ForeArm",	BONE_r_forearm },
	{ "R ForeArm",	BONE_r_forearm },
	{ "Bip01 R Hand",	BONE_r_hand },
	{ "R Hand",	BONE_r_hand },
	{ "Bip01 R Finger",	BONE_r_finger },
	{ "R Finger",	BONE_r_finger },
	{ "R Finger01",	BONE_r_finger01 },

	// The left arm.
	{ "Bip01 L Clavicle",	BONE_l_clavicle },
	{ "L Clavicle",	BONE_l_clavicle },
	{ "Bip01 L UpperArm",	BONE_l_upperarm },
	{ "L UpperArm",	BONE_l_upperarm },
	{ "Bip01 L ForeArm",	BONE_l_forearm },
	{ "L ForeArm",	BONE_l_forearm },
	{ "Bip01 L Hand",	BONE_l_hand },
	{ "L Hand",	BONE_l_hand },
	{ "Bip01 L Finger",	BONE_l_finger },
	{ "L Finger",	BONE_l_finger },
	{ "L Finger01",	BONE_l_finger01 },

	// The right leg.
	{ "Bip01 R Thigh",	BONE_r_thigh },
	{ "R Thigh",	BONE_r_thigh },
	{ "Bip01 R Calf",	BONE_r_calf },
	{ "R Calf",	BONE_r_calf },
	{ "Bip01 R Foot",	BONE_r_foot },
	{ "R Foot",	BONE_r_foot },
	{ "R Toe0",	BONE_r_toe0 },

	// The left leg.
	{ "Bip01 L Thigh",	BONE_l_thigh },
	{ "L Thigh",	BONE_l_thigh },
	{ "Bip01 L Calf",	BONE_l_calf },
	{ "L Calf",	BONE_l_calf },
	{ "Bip01 L Foot",	BONE_l_foot },
	{ "L Foot",	BONE_l_foot },
	{ "L Toe0",	BONE_l_toe0 },
};

} // namespace

int
br::BoneTagFromName(const char *name)
{
	if(!name || !name[0])
		return -1;
	for(unsigned i = 0; i < sizeof(boneNames) / sizeof(boneNames[0]); i++){
		if(!strcasecmp(name, boneNames[i].name))
			return boneNames[i].tag;
	}
	return -1;
}
