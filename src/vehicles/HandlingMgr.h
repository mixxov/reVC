#ifndef __GTA_HANDLINGMGR_H__
#define __GTA_HANDLINGMGR_H__

#include "Transmission.h"

enum tVehicleType
{
	HANDLING_LANDSTAL,
	HANDLING_IDAHO,
	HANDLING_STINGER,
	HANDLING_LINERUN,
	HANDLING_PEREN,
	HANDLING_SENTINEL,
	HANDLING_PATRIOT,
	HANDLING_FIRETRUK,
	HANDLING_TRASH,
	HANDLING_STRETCH,
	HANDLING_MANANA,
	HANDLING_INFERNUS,
	HANDLING_PONY,
	HANDLING_MULE,
	HANDLING_CHEETAH,
	HANDLING_AMBULAN,
	HANDLING_FBICAR,
	HANDLING_MOONBEAM,
	HANDLING_ESPERANT,
	HANDLING_TAXI,
	HANDLING_KURUMA,
	HANDLING_BOBCAT,
	HANDLING_MRWHOOP,
	HANDLING_BFINJECT,
	HANDLING_POLICE,
	HANDLING_ENFORCER,
	HANDLING_SECURICA,
	HANDLING_BANSHEE,
	HANDLING_BUS,
	HANDLING_RHINO,
	HANDLING_BARRACKS,
	HANDLING_TRAIN,
	HANDLING_HELI,
	HANDLING_DODO,
	HANDLING_COACH,
	HANDLING_CABBIE,
	HANDLING_STALLION,
	HANDLING_RUMPO,
	HANDLING_RCBANDIT,
	HANDLING_MAFIA,
	HANDLING_AIRTRAIN,
	HANDLING_DEADDODO,
	HANDLING_FLATBED,
	HANDLING_YANKEE,
	HANDLING_GOLFCART,
	HANDLING_VOODOO,
	HANDLING_WASHING,
	HANDLING_CUBAN,
	HANDLING_ROMERO,
	HANDLING_PACKER,
	HANDLING_ADMIRAL,
	HANDLING_GANGBUR,
	HANDLING_ZEBRA,
	HANDLING_TOPFUN,
	HANDLING_GLENDALE,
	HANDLING_OCEANIC,
	HANDLING_HERMES,
	HANDLING_SABRE1,
	HANDLING_SABRETUR,
	HANDLING_PHEONIX,
	HANDLING_WALTON,
	HANDLING_REGINA,
	HANDLING_COMET,
	HANDLING_DELUXO,
	HANDLING_BURRITO,
	HANDLING_SPAND,
	HANDLING_BAGGAGE,
	HANDLING_KAUFMAN,
	HANDLING_RANCHER,
	HANDLING_FBIRANCH,
	HANDLING_VIRGO,
	HANDLING_GREENWOO,
	HANDLING_HOTRING,
	HANDLING_SANDKING,
	HANDLING_BLISTAC,
	HANDLING_BOXVILLE,
	HANDLING_BENSON,
	HANDLING_DESPERAD,
	HANDLING_LOVEFIST,
	HANDLING_BLOODRA,
	HANDLING_BLOODRB,

	HANDLING_BIKE,
	HANDLING_MOPED,
	HANDLING_DIRTBIKE,
	HANDLING_ANGEL,
	HANDLING_FREEWAY,

	HANDLING_PREDATOR,
	HANDLING_SPEEDER,
	HANDLING_REEFER,
	HANDLING_RIO,
	HANDLING_SQUALO,
	HANDLING_TROPIC,
	HANDLING_COASTGRD,
	HANDLING_DINGHY,
	HANDLING_MARQUIS,
	HANDLING_CUPBOAT,
	HANDLING_SEAPLANE,	// both boat and plane!
	HANDLING_SPARROW,
	HANDLING_SEASPAR,
	HANDLING_MAVERICK,
	HANDLING_COASTMAV,
	HANDLING_POLMAV,
	HANDLING_HUNTER,
	HANDLING_RCBARON,
	HANDLING_RCGOBLIN,
	HANDLING_RCCOPTER,

	NUMHANDLINGS,

	NUMBIKEHANDLINGS = HANDLING_FREEWAY+1 - HANDLING_BIKE,
	NUMFLYINGHANDLINGS = HANDLING_RCCOPTER+1 - HANDLING_SEAPLANE,
	NUMBOATHANDLINGS = HANDLING_SEAPLANE+1 - HANDLING_PREDATOR,
};

enum tField // most likely a handling field enum, never used so :shrug:
{

};

enum
{
	HANDLING_1G_BOOST = 1,
	HANDLING_2G_BOOST = 2,
	HANDLING_REV_BONNET = 4,
	HANDLING_HANGING_BOOT = 8,
	HANDLING_NO_DOORS = 0x10,
	HANDLING_IS_VAN = 0x20,
	HANDLING_IS_BUS = 0x40,
	HANDLING_IS_LOW = 0x80,
	HANDLING_DBL_EXHAUST = 0x100,
	HANDLING_TAILGATE_BOOT = 0x200,
	HANDLING_NOSWING_BOOT = 0x400,
	HANDLING_NONPLAYER_STABILISER = 0x800,
	HANDLING_NEUTRALHANDLING = 0x1000,
	HANDLING_HAS_NO_ROOF = 0x2000,
	HANDLING_IS_BIG = 0x4000,
	HANDLING_HALOGEN_LIGHTS = 0x8000,
	HANDLING_IS_BIKE = 0x10000,
	HANDLING_IS_HELI = 0x20000,
	HANDLING_IS_PLANE = 0x40000,
	HANDLING_IS_BOAT = 0x80000,
	HANDLING_NO_EXHAUST = 0x100000,
	HANDLING_REARWHEEL_1ST = 0x200000,
	HANDLING_HANDBRAKE_TYRE = 0x400000,
	HANDLING_SIT_IN_BOAT = 0x800000,
	HANDLING_FAT_REARW = 0x1000000,
	HANDLING_NARROW_FRONTW = 0x2000000,
	HANDLING_GOOD_INSAND = 0x4000000,
	HANDLING_UNKNOWN = 0x8000000,	// something for helis and planes
};

struct tHandlingData
{
	tVehicleType nIdentifier;
	float fMass;
	float fInvMass;
	float fTurnMass;
	CVector Dimension;
	CVector CentreOfMass;
	int8 nPercentSubmerged;
	float fBuoyancy;
	float fTractionMultiplier;
	cTransmission Transmission;
	float fBrakeDeceleration;
	float fBrakeBias;
	int8 bABS;
	float fSteeringLock;
	float fTractionLoss;
	float fTractionBias;
	float fUnused;
	float fSuspensionForceLevel;
	float fSuspensionDampingLevel;
	float fSuspensionUpperLimit;
	float fSuspensionLowerLimit;
	float fSuspensionBias;
	float fSuspensionAntidiveMultiplier;
	float fCollisionDamageMultiplier;
	uint32 Flags;
	float fSeatOffsetDistance;
	int32 nMonetaryValue;
	int8 FrontLights;
	int8 RearLights;
};

struct tBikeHandlingData
{
	tVehicleType nIdentifier;
	float fLeanFwdCOM;
	float fLeanFwdForce;
	float fLeanBakCOM;
	float fLeanBackForce;
	float fMaxLean;
	float fFullAnimLean;
	float fDesLean;
	float fSpeedSteer;
	float fSlipSteer;
	float fNoPlayerCOMz;
	float fWheelieAng;
	float fStoppieAng;
	float fWheelieSteer;
	float fWheelieStabMult;
	float fStoppieStabMult;
};

struct tBoatHandlingData
{
	tVehicleType nIdentifier;
	float fThrustY;
	float fThrustZ;
	float fThrustAppZ;
	float fAqPlaneForce;
	float fAqPlaneLimit;
	float fAqPlaneOffset;
	float fWaveAudioMult;
	float fLook_L_R_BehindCamHeight;
	CVector vecMoveRes;
	CVector vecTurnRes;
};

struct  tFlyingHandlingData
{
	tVehicleType nIdentifier;
	float fThrust;
	float fThrustFallOff;
	float fYaw;
	float fYawStab;
	float fSideSlip;
	float fRoll;
	float fRollStab;
	float fPitch;
	float fPitchStab;
	float fFormLift;
	float fAttackLift;
	float fMoveRes;
	CVector vecTurnRes;
	CVector vecSpeedRes;
};

// The kinds of the handling data. Black Russia's handling.cfg has a
// section for every kind: the plain section holds the data of every
// vehicle, and the sections of the bikes, of the flying vehicles and of
// the boats hold the data that is special for their kind.
enum tHandlingKind {
	HANDLING_KIND_CAR = 0,
	HANDLING_KIND_BIKE = 1,
	HANDLING_KIND_FLYING = 2,
	HANDLING_KIND_BOAT = 3,
};

class CVehicle;

// Black Russia has a lot more vehicles than the vanilla game: its
// handling.cfg knows a few hundred handling names, while the table of
// this build only has the 106 vanilla ones. The handling data is
// therefore stored in dynamic arrays, and every name that is read from
// the file gets an id of its own.
//
// The id of a handling is the index of its entry in the arrays, and the
// first NUMHANDLINGS ids are the ones of the tVehicleType enum, so that
// the code which uses HANDLING_LANDSTAL and friends as an index still
// works.
#define MAXHANDLINGNAMES 1024

class cHandlingDataMgr
{
	float field_0;	// unused it seems
public:
	float fWheelFriction;	// wheel related
private:
	float field_8;	//
	float field_C;	// unused it seems
	float field_10;	//
	tHandlingData *HandlingData;
	tBikeHandlingData *BikeHandlingData;
	tFlyingHandlingData *FlyingHandlingData;
	tBoatHandlingData *BoatHandlingData;
	int32 numHandlingData;
	int32 numBikeHandlingData;
	int32 numFlyingHandlingData;
	int32 numBoatHandlingData;
	// Whether the arrays of the handling data have been made. They cannot
	// be made in the constructor of this class, because it runs before the
	// engine is up.
	bool allocated;

	// The names of the handling entries and the id they got. Black
	// Russia's handling.cfg knows a few hundred names, while the table
	// of this build only has the 106 vanilla ones, so every name that
	// is read from the file gets an entry of its own here.
	//
	// The id of a name is the index of its data in the arrays above. The
	// first NUMHANDLINGS ids are the ones of the vanilla game, so that
	// the code which uses HANDLING_LANDSTAL and friends as an index
	// keeps working.
	struct tExtraName {
		char name[16];
		int32 id;			// id of the handling
		int32 kind;		// 0 = car, 1 = bike, 2 = flying, 3 = boat
	};
	tExtraName ExtraNames[MAXHANDLINGNAMES];
	int32 numExtraNames;

public:
	cHandlingDataMgr(void);
	~cHandlingDataMgr(void);
	void Initialise(void);
	// Makes the arrays of the handling data, if that did not happen yet.
	// The constructor of this class cannot do it: this object is a global
	// one, so the constructor runs before the engine is up.
	void EnsureAllocated(void);
	void LoadHandlingData(void);
	// Gives the entries that have no data of the plain section the data of
	// an entry that has some, so that the mass of a vehicle is never zero.
	void FillMissingHandlingData(void);
	// Fills an entry of the handling data with the data of a car of a
	// usual size.
	void SetDefaultHandlingData(tHandlingData *handling);
	void ConvertDataToWorldUnits(tHandlingData *handling);
	void ConvertDataToGameUnits(tHandlingData *handling);
	void ConvertBikeDataToGameUnits(tBikeHandlingData *handling);
	int32 GetHandlingId(const char *name);
	int32 GetExtraNameId(const char *name, int kind);
	int32 GetExtraNameIdAnyKind(const char *name);
	int32 GetOrAddHandlingId(const char *name, int kind);
	void AddExtraName(const char *name, int kind);
	void GrowHandlingData(int32 count);
	void GrowBikeHandlingData(int32 count);
	void GrowFlyingHandlingData(int32 count);
	void GrowBoatHandlingData(int32 count);
	tHandlingData *GetHandlingData(tVehicleType id);
	tBikeHandlingData *GetBikePointer(int32 id);
	tFlyingHandlingData *GetFlyingPointer(int32 id);
	tBoatHandlingData *GetBoatPointer(int32 id);
	bool HasRearWheelDrive(tVehicleType id) { return GetHandlingData(id)->Transmission.nDriveType != 'F'; }
	bool HasFrontWheelDrive(tVehicleType id) { return GetHandlingData(id)->Transmission.nDriveType != 'R'; }
};
extern cHandlingDataMgr mod_HandlingManager;

#endif // __GTA_HANDLINGMGR_H__
