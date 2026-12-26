#include "common.h"

#include "main.h"
#include "FileMgr.h"
#include "Physical.h"
#include "HandlingMgr.h"

cHandlingDataMgr mod_HandlingManager;

const char *HandlingFilename = "HANDLING.CFG";

const char VehicleNames[NUMHANDLINGS][14] = {
	"LANDSTAL",
	"IDAHO",
	"STINGER",
	"LINERUN",
	"PEREN",
	"SENTINEL",
	"PATRIOT",
	"FIRETRUK",
	"TRASH",
	"STRETCH",
	"MANANA",
	"INFERNUS",
	"PONY",
	"MULE",
	"CHEETAH",
	"AMBULAN",
	"FBICAR",
	"MOONBEAM",
	"ESPERANT",
	"TAXI",
	"KURUMA",
	"BOBCAT",
	"MRWHOOP",
	"BFINJECT",
	"POLICE",
	"ENFORCER",
	"SECURICA",
	"BANSHEE",
	"BUS",
	"RHINO",
	"BARRACKS",
	"TRAIN",
	"HELI",
	"DODO",
	"COACH",
	"CABBIE",
	"STALLION",
	"RUMPO",
	"RCBANDIT",
	"MAFIA",
	"AIRTRAIN",
	"DEADDODO",
	"FLATBED",
	"YANKEE",
	"GOLFCART",
	"VOODOO",
	"WASHING",
	"CUBAN",
	"ROMERO",
	"PACKER",
	"ADMIRAL",
	"GANGBUR",
	"ZEBRA",
	"TOPFUN",
	"GLENDALE",
	"OCEANIC",
	"HERMES",
	"SABRE1",
	"SABRETUR",
	"PHEONIX",
	"WALTON",
	"REGINA",
	"COMET",
	"DELUXO",
	"BURRITO",
	"SPAND",
	"BAGGAGE",
	"KAUFMAN",
	"RANCHER",
	"FBIRANCH",
	"VIRGO",
	"GREENWOO",
	"HOTRING",
	"SANDKING",
	"BLISTAC",
	"BOXVILLE",
	"BENSON",
	"DESPERAD",
	"LOVEFIST",
	"BLOODRA",
	"BLOODRB",
	"BIKE",
	"MOPED",
	"DIRTBIKE",
	"ANGEL",
	"FREEWAY",
	"PREDATOR",
	"SPEEDER",
	"REEFER",
	"RIO",
	"SQUALO",
	"TROPIC",
	"COASTGRD",
	"DINGHY",
	"MARQUIS",
	"CUPBOAT",
	"SEAPLANE",
	"SPARROW",
	"SEASPAR",
	"MAVERICK",
	"COASTMAV",
	"POLMAV",
	"HUNTER",
	"RCBARON",
	"RCGOBLIN",
	"RCCOPTER"
};

cHandlingDataMgr::cHandlingDataMgr(void)
{
	memset(this, 0, sizeof(*this));

	// The memory for the handling data is not taken here: this object is a
	// global one, so this constructor runs before the engine is up, and the
	// memory of the engine cannot be used yet. The arrays are made in
	// EnsureAllocated, which is called the first time they are needed.
}

// Makes the arrays of the handling data, if that did not happen yet.
//
// The vanilla handling data is the base of everything: the ids of the
// tVehicleType enum are the indices of these entries, and the code that
// uses HANDLING_LANDSTAL and friends as an index depends on it.
//
// All four arrays have the same size, because they are indexed with the
// same id: the id of a handling is the index of its entry in the plain
// section, and the sections of the bikes, of the flying vehicles and of
// the boats hold the data of the kind, at the index of the vehicle they
// belong to.
void
cHandlingDataMgr::EnsureAllocated(void)
{
	// The flag is needed: the arrays are only made when the memory has
	// been taken, and Grow*Data cannot be used here, because it calls
	// this function.
	if(allocated)
		return;
	allocated = true;
	GrowHandlingData(NUMHANDLINGS);
	GrowBikeHandlingData(NUMHANDLINGS);
	GrowFlyingHandlingData(NUMHANDLINGS);
	GrowBoatHandlingData(NUMHANDLINGS);
}

cHandlingDataMgr::~cHandlingDataMgr(void)
{
	// The memory of the engine is used to free this, and the engine is
	// still up when this runs: the game never shuts it down.
	if(HandlingData) RwFree(HandlingData);
	if(BikeHandlingData) RwFree(BikeHandlingData);
	if(FlyingHandlingData) RwFree(FlyingHandlingData);
	if(BoatHandlingData) RwFree(BoatHandlingData);
}

void
cHandlingDataMgr::GrowHandlingData(int32 count)
{
	if(count <= 0) return;
	EnsureAllocated();
	HandlingData = (tHandlingData*)RwRealloc(HandlingData, (numHandlingData + count) * sizeof(tHandlingData));
	memset(HandlingData + numHandlingData, 0, count * sizeof(tHandlingData));
	numHandlingData += count;
}

void
cHandlingDataMgr::GrowBikeHandlingData(int32 count)
{
	if(count <= 0) return;
	EnsureAllocated();
	BikeHandlingData = (tBikeHandlingData*)RwRealloc(BikeHandlingData, (numBikeHandlingData + count) * sizeof(tBikeHandlingData));
	memset(BikeHandlingData + numBikeHandlingData, 0, count * sizeof(tBikeHandlingData));
	numBikeHandlingData += count;
}

void
cHandlingDataMgr::GrowFlyingHandlingData(int32 count)
{
	if(count <= 0) return;
	EnsureAllocated();
	FlyingHandlingData = (tFlyingHandlingData*)RwRealloc(FlyingHandlingData, (numFlyingHandlingData + count) * sizeof(tFlyingHandlingData));
	memset(FlyingHandlingData + numFlyingHandlingData, 0, count * sizeof(tFlyingHandlingData));
	numFlyingHandlingData += count;
}

void
cHandlingDataMgr::GrowBoatHandlingData(int32 count)
{
	if(count <= 0) return;
	EnsureAllocated();
	BoatHandlingData = (tBoatHandlingData*)RwRealloc(BoatHandlingData, (numBoatHandlingData + count) * sizeof(tBoatHandlingData));
	memset(BoatHandlingData + numBoatHandlingData, 0, count * sizeof(tBoatHandlingData));
	numBoatHandlingData += count;
}

void
cHandlingDataMgr::AddExtraName(const char *name, int kind)
{
	if(numExtraNames >= MAXHANDLINGNAMES) return;
	strncpy(ExtraNames[numExtraNames].name, name, 15);
	ExtraNames[numExtraNames].name[15] = '\0';
	ExtraNames[numExtraNames].id = -1;
	ExtraNames[numExtraNames].kind = kind;
	numExtraNames++;
}

int32
cHandlingDataMgr::GetExtraNameId(const char *name, int kind)
{
	int32 i;
	for(i = 0; i < numExtraNames; i++)
		if(ExtraNames[i].kind == kind && strncmp(ExtraNames[i].name, name, 15) == 0)
			return ExtraNames[i].id;
	return -1;
}

int32
cHandlingDataMgr::GetExtraNameIdAnyKind(const char *name)
{
	int32 i;
	for(i = 0; i < numExtraNames; i++)
		if(strncmp(ExtraNames[i].name, name, 15) == 0)
			return ExtraNames[i].id;
	return -1;
}

// Returns the id of a handling name.
//
// The names of the vanilla game keep the ids of the tVehicleType enum, so
// that the code which uses HANDLING_LANDSTAL and friends as an index into
// the handling data keeps working.
//
// The names of Black Russia are not in that table: they are given an id of
// their own, after the vanilla ones. The id is remembered, so the same name
// always gets the same id.
//
// The id is the index of the entry in the array of the handling data of the
// plain section, which holds the data of every vehicle of the file: its
// mass, its size and the rest of it. The sections of the bikes, of the
// flying vehicles and of the boats hold the data that is special for their
// kind, and they are indexed with the same id, so that the entry of a bike
// is found with the id of the vehicle it belongs to.
//
// The kind is only used to tell the sections of the file apart. A name can
// be in more than one of them: Black Russia has a line for a bike in the
// plain section as well, and that line is the one with the mass of it.
int32
cHandlingDataMgr::GetOrAddHandlingId(const char *name, int kind)
{
	int i;
	int32 extra;

	// The vanilla names come first. Their ids are the ones of the
	// tVehicleType enum, and they are the same for every kind: a bike of
	// the vanilla game is in the plain section of the file too.
	for(i = 0; i < NUMHANDLINGS; i++)
		if(strncmp(VehicleNames[i], name, 14) == 0)
			return i;

	// A name that is already known gets the id it had. The kind is not
	// looked at, because a name can be in the plain section and in the
	// section of its kind as well, and both are the same vehicle.
	extra = GetExtraNameIdAnyKind(name);
	if(extra >= 0)
		return extra;

	// A new name of Black Russia gets an id and an entry of its own.
	{
		int32 id;
		if(numExtraNames >= MAXHANDLINGNAMES){
			// The table of the names is full. The first entry is used
			// instead, it is a plain car and it always has valid data.
			return 0;
		}
		// The id is the index of the entry in the arrays of the handling
		// data, so all of them have to grow.
		id = numHandlingData;
		if(id < NUMHANDLINGS)
			id = NUMHANDLINGS;
		GrowHandlingData(id + 1 - numHandlingData);
		GrowBikeHandlingData(id + 1 - numBikeHandlingData);
		GrowFlyingHandlingData(id + 1 - numFlyingHandlingData);
		GrowBoatHandlingData(id + 1 - numBoatHandlingData);
		AddExtraName(name, kind);
		if(numExtraNames > 0){
			// AddExtraName appends the name, so its entry is the last one.
			ExtraNames[numExtraNames-1].id = id;
		}
		return id;
	}
}

void
cHandlingDataMgr::Initialise(void)
{
	LoadHandlingData();
	field_0 = 0.1f;
	fWheelFriction = 0.9f;
	field_8 = 1.0f;
	field_C = 0.8f;
	field_10 = 0.98f;
}

void
cHandlingDataMgr::LoadHandlingData(void)
{
	char *start, *end;
	char line[1024];	// Black Russia's handling.cfg has lines > 200 chars
	char delim[4];	// not sure
	char *word;
	int field, handlingId;
	int keepGoing;
	tHandlingData *handling;
	tFlyingHandlingData *flyingHandling;
	tBoatHandlingData *boatHandling;
	tBikeHandlingData *bikeHandling;

	CFileMgr::SetDir("DATA");
	ssize_t handlingLen = CFileMgr::LoadFile(HandlingFilename, work_buff, sizeof(work_buff) - 1, "r");
	CFileMgr::SetDir("");

	if(handlingLen <= 0) {
		// Without this the parser below walks off the end of work_buff
		// looking for a newline that isn't there (the file is missing or
		// unreadable), which crashes the process with no useful log.
		debug("LoadHandlingData: %s not found, handling data left at defaults\n", HandlingFilename);
		return;
	}
	work_buff[handlingLen] = '\0';

	start = (char*)work_buff;
	end = start+1;
	handling = nil;
	flyingHandling = nil;
	boatHandling = nil;
	bikeHandling = nil;
	keepGoing = 1;

	while(keepGoing){
		// find end of line
		while(*end != '\n' && *end != '\0') end++;

		// get line
		int32 lineLength = end - start;
#ifdef GTA_PS2
		// CRs are left untouched. we assume every line ends in one
		lineLength--;
#endif
		int32 copyLen = lineLength;
		if (copyLen >= (int32)sizeof(line))
			copyLen = (int32)sizeof(line) - 1;
		strncpy(line, start, copyLen);
		line[copyLen] = '\0';
		start = end+1;
		end = start+1;

		// yeah, this is kinda crappy
		if(strcmp(line, ";the end") == 0)
			keepGoing = 0;
		else if(line[0] != ';'){
			if(line[0] == '!'){
				// Bike data
				field = 0;
				bikeHandling = nil;
				strcpy(delim, " \t");
				// FIX: game seems to use a do-while loop here
				for(word = strtok(line, delim); word; word = strtok(nil, delim)){
					switch(field){
					case  0: break;
					case  1:
						handlingId = GetOrAddHandlingId(word, HANDLING_KIND_BIKE);
						if (handlingId < 0) {
							word = nil;
							break;
						}
						bikeHandling = GetBikePointer(handlingId);
						if(bikeHandling == nil) { word = nil; break; }
						bikeHandling->nIdentifier = (tVehicleType)handlingId;
						break;
					case  2: bikeHandling->fLeanFwdCOM = atof(word); break;
					case  3: bikeHandling->fLeanFwdForce = atof(word); break;
					case  4: bikeHandling->fLeanBakCOM = atof(word); break;
					case  5: bikeHandling->fLeanBackForce = atof(word); break;
					case  6: bikeHandling->fMaxLean = atof(word); break;
					case  7: bikeHandling->fFullAnimLean = atof(word); break;
					case  8: bikeHandling->fDesLean = atof(word); break;
					case  9: bikeHandling->fSpeedSteer = atof(word); break;
					case 10: bikeHandling->fSlipSteer = atof(word); break;
					case 11: bikeHandling->fNoPlayerCOMz = atof(word); break;
					case 12: bikeHandling->fWheelieAng = atof(word); break;
					case 13: bikeHandling->fStoppieAng = atof(word); break;
					case 14: bikeHandling->fWheelieSteer = atof(word); break;
					case 15: bikeHandling->fWheelieStabMult = atof(word); break;
					case 16: bikeHandling->fStoppieStabMult = atof(word); break;
					}
					field++;
				}
				if(bikeHandling){
					ConvertBikeDataToGameUnits(bikeHandling);
				}
				bikeHandling = nil;
			}else if(line[0] == '$'){
				// Flying data
				field = 0;
				flyingHandling = nil;
				strcpy(delim, " \t");
				// FIX: game seems to use a do-while loop here
				for(word = strtok(line, delim); word; word = strtok(nil, delim)){
					switch(field){
					case  0: break;
					case  1:
						handlingId = GetOrAddHandlingId(word, HANDLING_KIND_FLYING);
						if (handlingId < 0) {
							word = nil;
							break;
						}
						flyingHandling = GetFlyingPointer(handlingId);
						if(flyingHandling == nil) { word = nil; break; }
						flyingHandling->nIdentifier = (tVehicleType)handlingId;
						break;
					case  2: flyingHandling->fThrust = atof(word); break;
					case  3: flyingHandling->fThrustFallOff = atof(word); break;
					case  4: flyingHandling->fYaw = atof(word); break;
					case  5: flyingHandling->fYawStab = atof(word); break;
					case  6: flyingHandling->fSideSlip = atof(word); break;
					case  7: flyingHandling->fRoll = atof(word); break;
					case  8: flyingHandling->fRollStab = atof(word); break;
					case  9: flyingHandling->fPitch = atof(word); break;
					case 10: flyingHandling->fPitchStab = atof(word); break;
					case 11: flyingHandling->fFormLift = atof(word); break;
					case 12: flyingHandling->fAttackLift = atof(word); break;
					case 13: flyingHandling->fMoveRes = atof(word); break;
					case 14: flyingHandling->vecTurnRes.x = atof(word); break;
					case 15: flyingHandling->vecTurnRes.y = atof(word); break;
					case 16: flyingHandling->vecTurnRes.z = atof(word); break;
					case 17: flyingHandling->vecSpeedRes.x = atof(word); break;
					case 18: flyingHandling->vecSpeedRes.y = atof(word); break;
					case 19: flyingHandling->vecSpeedRes.z = atof(word); break;
					}
					field++;
				}
			}else if(line[0] == '%'){
				// Boat data
				field = 0;
				boatHandling = nil;
				strcpy(delim, " \t");
				// FIX: game seems to use a do-while loop here
				for(word = strtok(line, delim); word; word = strtok(nil, delim)){
					switch(field){
					case  0: break;
					case  1:
						handlingId = GetOrAddHandlingId(word, HANDLING_KIND_BOAT);
						if (handlingId < 0) {
							word = nil;
							break;
						}
						boatHandling = GetBoatPointer(handlingId);
						if(boatHandling == nil) { word = nil; break; }
						boatHandling->nIdentifier = (tVehicleType)handlingId;
						break;
					case  2: boatHandling->fThrustY = atof(word); break;
					case  3: boatHandling->fThrustZ = atof(word); break;
					case  4: boatHandling->fThrustAppZ = atof(word); break;
					case  5: boatHandling->fAqPlaneForce = atof(word); break;
					case  6: boatHandling->fAqPlaneLimit = atof(word); break;
					case  7: boatHandling->fAqPlaneOffset = atof(word); break;
					case  8: boatHandling->fWaveAudioMult = atof(word); break;
					case  9: boatHandling->vecMoveRes.x = atof(word); break;
					case 10: boatHandling->vecMoveRes.y = atof(word); break;
					case 11: boatHandling->vecMoveRes.z = atof(word); break;
					case 12: boatHandling->vecTurnRes.x = atof(word); break;
					case 13: boatHandling->vecTurnRes.y = atof(word); break;
					case 14: boatHandling->vecTurnRes.z = atof(word); break;
					case 15: boatHandling->fLook_L_R_BehindCamHeight = atof(word); break;
					}
					field++;
				}
			}else{
				field = 0;
				// Black Russia's handling.cfg uses the SA column layout, NOT the VC one:
				// SA drops one traction column before the gears and adds suspension extra
				// columns before the flags. A VC line has 33 tokens, a BR/SA line has 36.
				//   SA:  1=mass 2=turnMass 3=drag 4=comX 5=comY 6=comZ 7=subm 8=trMult
				//        9=trLoss 10=trBias 11=gears 12=maxvel 13=accel 14=inertia
				//        15=drive 16=engine 17=brake 18=brakebias 19=abs 20=steer
				//        21=suspF 22=suspD 23=suspHigh 24=seat 25=coldmg
				//        26=uppL 27=lowL 28=bias 29=anti 30=monetary 31=anim 32=flags
				//        33=frontL 34=rearL
				int saLayout = 0;
				{
					char probe[1024];
					strncpy(probe, line, sizeof(probe));
					probe[sizeof(probe)-1] = '\0';
					int n = 0;
					for(char *w = strtok(probe, " \t"); w; w = strtok(nil, " \t")) n++;
					saLayout = (n >= 34);
				}
				strcpy(delim, " \t");
				// FIX: game seems to use a do-while loop here
				for(word = strtok(line, delim); word; word = strtok(nil, delim)){
					if(saLayout){
						// SA column mapping
						switch(field){
						case  0:
							handlingId = GetOrAddHandlingId(word, HANDLING_KIND_CAR);
							if (handlingId < 0) { word = nil; break; }
							handling = GetHandlingData((tVehicleType)handlingId);
							handling->nIdentifier = (tVehicleType)handlingId;
							break;
						case  1: handling->fMass = atof(word); break;
						// 2 = turnMass: recomputed by ConvertDataToGameUnits, skip
						case  3: break;	// drag coefficient — VC recomputes air resistance
						case  4: handling->CentreOfMass.x = atof(word); break;
						case  5: handling->CentreOfMass.y = atof(word); break;
						case  6: handling->CentreOfMass.z = atof(word); break;
						case  7: handling->nPercentSubmerged = atoi(word); break;
						case  8: handling->fTractionMultiplier = atof(word); break;
						case  9: handling->fTractionLoss = atof(word); break;
						case 10: handling->fTractionBias = atof(word); break;
						case 11: handling->Transmission.nNumberOfGears = atoi(word); break;
						case 12: handling->Transmission.fMaxVelocity = atof(word); break;
						case 13: handling->Transmission.fEngineAcceleration = atof(word) * 0.4; break;
						case 14: break;	// engine inertia — no VC field
						case 15: handling->Transmission.nDriveType = word[0]; break;
						case 16: handling->Transmission.nEngineType = word[0]; break;
						case 17: handling->fBrakeDeceleration = atof(word); break;
						case 18: handling->fBrakeBias = atof(word); break;
						case 19: handling->bABS = !!atoi(word); break;
						case 20: handling->fSteeringLock = atof(word); break;
						case 21: handling->fSuspensionForceLevel = atof(word); break;
						case 22: handling->fSuspensionDampingLevel = atof(word); break;
						case 23: break;	// suspension high speed damping — no VC field
						case 24: handling->fSeatOffsetDistance = atof(word); break;
						case 25: handling->fCollisionDamageMultiplier = atof(word); break;
						case 26: handling->fSuspensionUpperLimit = atof(word); break;
						case 27: handling->fSuspensionLowerLimit = atof(word); break;
						case 28: handling->fSuspensionBias = atof(word); break;
						case 29: handling->fSuspensionAntidiveMultiplier = atof(word); break;
						case 30: handling->nMonetaryValue = atoi(word); break;
						case 31: break;	// anim group — no VC field
						case 32:
							sscanf(word, "%x", &handling->Flags);
							handling->Transmission.Flags = handling->Flags;
							break;
						case 33: handling->FrontLights = atoi(word); break;
						case 34: handling->RearLights = atoi(word); break;
						}
					}else{
						// original VC column mapping
						switch(field){
						case  0:
							handlingId = GetOrAddHandlingId(word, HANDLING_KIND_CAR);
							if (handlingId < 0) { word = nil; break; }
							handling = GetHandlingData((tVehicleType)handlingId);
							handling->nIdentifier = (tVehicleType)handlingId;
							break;
						case  1: handling->fMass = atof(word); break;
						case  2: handling->Dimension.x = atof(word); break;
						case  3: handling->Dimension.y = atof(word); break;
						case  4: handling->Dimension.z = atof(word); break;
						case  5: handling->CentreOfMass.x = atof(word); break;
						case  6: handling->CentreOfMass.y = atof(word); break;
						case  7: handling->CentreOfMass.z = atof(word); break;
						case  8: handling->nPercentSubmerged = atoi(word); break;
						case  9: handling->fTractionMultiplier = atof(word); break;
						case 10: handling->fTractionLoss = atof(word); break;
						case 11: handling->fTractionBias = atof(word); break;
						case 12: handling->Transmission.nNumberOfGears = atoi(word); break;
						case 13: handling->Transmission.fMaxVelocity = atof(word); break;
						case 14: handling->Transmission.fEngineAcceleration = atof(word) * 0.4; break;
						case 15: handling->Transmission.nDriveType = word[0]; break;
						case 16: handling->Transmission.nEngineType = word[0]; break;
						case 17: handling->fBrakeDeceleration = atof(word); break;
						case 18: handling->fBrakeBias = atof(word); break;
						case 19: handling->bABS = !!atoi(word); break;
						case 20: handling->fSteeringLock = atof(word); break;
						case 21: handling->fSuspensionForceLevel = atof(word); break;
						case 22: handling->fSuspensionDampingLevel = atof(word); break;
						case 23: handling->fSeatOffsetDistance = atof(word); break;
						case 24: handling->fCollisionDamageMultiplier = atof(word); break;
						case 25: handling->nMonetaryValue = atoi(word); break;
						case 26: handling->fSuspensionUpperLimit = atof(word); break;
						case 27: handling->fSuspensionLowerLimit = atof(word); break;
						case 28: handling->fSuspensionBias = atof(word); break;
						case 29: handling->fSuspensionAntidiveMultiplier = atof(word); break;
						case 30:
							sscanf(word, "%x", &handling->Flags);
							handling->Transmission.Flags = handling->Flags;
							break;
						case 31: handling->FrontLights = atoi(word); break;
						case 32: handling->RearLights = atoi(word); break;
						}
					}
					field++;
				}
				if(handling){
					// SA rows don't carry VC dimensions; derive a sane box from the turn
					// mass so air resistance and turn mass don't compute against zeros.
					if(saLayout && handling->Dimension.x == 0.0f){
						handling->Dimension.x = 2.0f;
						handling->Dimension.y = 5.0f;
						handling->Dimension.z = 1.5f;
					}
					ConvertDataToGameUnits(handling);
				}
			}
		}
	}

	FillMissingHandlingData();
}

// Gives the entries of the handling data that have no data of the plain
// section the data of another entry.
//
// The name of a vehicle can be different in the plain section of the file
// and in the section of its kind: Black Russia calls the trike URLTRK in
// the plain section and URALTRIKE in the section of the bikes. Such a
// vehicle gets an id of its own in each of them, and the data of the kind
// is then not with the data of the vehicle.
//
// An entry without data of the plain section has a mass of zero, and the
// physics divide by that mass. So the data of an entry that has some is
// used instead, which keeps the game running.
//
// The entries of the vanilla game are left alone: they are the ones the
// code uses as an index, and the vehicles of the vanilla game are not in
// the file of Black Russia. They get the data of a car of a usual size, so
// that the mass of them is not zero either.
void
cHandlingDataMgr::FillMissingHandlingData(void)
{
	int32 i;
	int32 source = -1;

	// The first entry that has data of the plain section is used for the
	// entries that have none.
	for(i = NUMHANDLINGS; i < numHandlingData; i++){
		if(HandlingData[i].fMass > 0.0f){
			source = i;
			break;
		}
	}

	if(source >= 0){
		for(i = NUMHANDLINGS; i < numHandlingData; i++){
			if(HandlingData[i].fMass > 0.0f)
				continue;
			// The data of the plain section is taken from an entry that
			// has some, but the id of the entry stays the one of the
			// vehicle.
			HandlingData[i] = HandlingData[source];
			HandlingData[i].nIdentifier = (tVehicleType)i;
		}
	}

	// The entries of the vanilla game get the data of a car of a usual
	// size. The file of Black Russia has no vehicle of the vanilla game in
	// it, so there is no data of the plain section for them.
	for(i = 0; i < NUMHANDLINGS && i < numHandlingData; i++){
		if(HandlingData[i].fMass > 0.0f)
			continue;
		SetDefaultHandlingData(&HandlingData[i]);
	}
}

// Fills an entry of the handling data with the data of a car of a usual
// size, so that the mass of it is not zero and the physics can divide by
// it.
void
cHandlingDataMgr::SetDefaultHandlingData(tHandlingData *handling)
{
	handling->fMass = 1000.0f;
	handling->Dimension.x = 2.0f;
	handling->Dimension.y = 5.0f;
	handling->Dimension.z = 1.5f;
	handling->nPercentSubmerged = 100;
	handling->fTractionMultiplier = 1.0f;
	handling->Transmission.nNumberOfGears = 4;
	handling->Transmission.fMaxVelocity = 40.0f;
	handling->Transmission.fEngineAcceleration = 8.0f;
	handling->Transmission.nDriveType = 'R';
	handling->Transmission.nEngineType = 'P';
	handling->fBrakeDeceleration = 8.0f;
	handling->fSteeringLock = 30.0f;
	handling->fSuspensionForceLevel = 1.0f;
	handling->fSuspensionDampingLevel = 1.0f;
	handling->fSuspensionUpperLimit = 0.15f;
	handling->fSuspensionLowerLimit = -0.15f;
	ConvertDataToGameUnits(handling);
}

void
cHandlingDataMgr::ConvertDataToGameUnits(tHandlingData *handling)
{
	// convert distance to m, time to 1/50s
	float velocity, a, b;

	handling->Transmission.fEngineAcceleration *= 1.0f/(50.0f*50.0f);
	handling->Transmission.fMaxVelocity *= 1000.0f/(60.0f*60.0f * 50.0f);
	handling->fBrakeDeceleration *= 1.0f/(50.0f*50.0f);
	handling->fTurnMass = (sq(handling->Dimension.x) + sq(handling->Dimension.y)) * handling->fMass / 12.0f;
	if(handling->fTurnMass < 10.0f)
		handling->fTurnMass *= 5.0f;
	handling->fInvMass = 1.0f/handling->fMass;
	handling->fCollisionDamageMultiplier *= 2000.0f/handling->fMass;
	handling->fBuoyancy = 100.0f/handling->nPercentSubmerged * GRAVITY*handling->fMass;

	// Don't quite understand this. What seems to be going on is that
	// we calculate a drag (air resistance) deceleration for a given velocity and
	// find the intersection between that and the max engine acceleration.
	// at that point the car cannot accelerate any further and we've found the max velocity.
	a = 0.0f;
	b = 100.0f;
	velocity = handling->Transmission.fMaxVelocity;
	while(a < b && velocity > 0.0f){
		velocity -= 0.01f;
		// what's the 1/6?
		a = handling->Transmission.fEngineAcceleration/6.0f;
		// no density or drag coefficient here...
		float a_drag = 0.5f*SQR(velocity) * handling->Dimension.x*handling->Dimension.z / handling->fMass;
		// can't make sense of this... maybe  v - v/(drag + 1)  ? but that doesn't make so much sense either
		b = -velocity * (1.0f/(a_drag + 1.0f) - 1.0f);
	}

	if(handling->nIdentifier == HANDLING_RCBANDIT){
		handling->Transmission.fMaxCruiseVelocity = handling->Transmission.fMaxVelocity;
		handling->Transmission.fMaxReverseVelocity = -handling->Transmission.fMaxVelocity;
	}else if(handling->nIdentifier >= HANDLING_BIKE && handling->nIdentifier <= HANDLING_FREEWAY){
		handling->Transmission.fMaxCruiseVelocity = velocity;
		handling->Transmission.fMaxVelocity = velocity * 1.2f;
		handling->Transmission.fMaxReverseVelocity = -0.05f;
	}else{
		handling->Transmission.fMaxCruiseVelocity = velocity;
		handling->Transmission.fMaxVelocity = velocity * 1.2f;
		handling->Transmission.fMaxReverseVelocity = -0.2f;
	}

	if(handling->Transmission.nDriveType == '4')
		handling->Transmission.fEngineAcceleration /= 4.0f;
	else
		handling->Transmission.fEngineAcceleration /= 2.0f;

	handling->Transmission.InitGearRatios();
}

void
cHandlingDataMgr::ConvertBikeDataToGameUnits(tBikeHandlingData *handling)
{
	handling->fMaxLean = Sin(DEGTORAD(handling->fMaxLean));
	handling->fFullAnimLean = DEGTORAD(handling->fFullAnimLean);
	handling->fWheelieAng = Sin(DEGTORAD(handling->fWheelieAng));
	handling->fStoppieAng = Sin(DEGTORAD(handling->fStoppieAng));
}

int32
cHandlingDataMgr::GetHandlingId(const char *name)
{
	int i;
	for(i = 0; i < NUMHANDLINGS; i++)
		if(strncmp(VehicleNames[i], name, 14) == 0)
			return i;

	// Black Russia has a lot of vehicles that the vanilla game does not
	// have, so the name is not in the table of this build. Such a vehicle
	// got an id of its own while handling.cfg was read. The name of a bike
	// is asked for here as well, so every kind is looked at.
	{
		int32 extra = GetExtraNameIdAnyKind(name);
		if(extra >= 0)
			return extra;
	}

	// An unknown name must never produce an id that is out of range:
	// the id is used as an index of the handling data, and an id past the
	// end of the array makes the game read foreign memory and crash.
	// The first entry is used instead, it is a plain car and it always
	// has valid data.
	return 0;
}

tFlyingHandlingData*
cHandlingDataMgr::GetFlyingPointer(int32 id)
{
	// The id of a handling is the index of its entry in the arrays of the
	// handling data, so an id that is out of range would read foreign
	// memory.
	EnsureAllocated();
	if(id < 0 || id >= numFlyingHandlingData)
		return &FlyingHandlingData[0];
	return &FlyingHandlingData[id];
}

tBoatHandlingData*
cHandlingDataMgr::GetBoatPointer(int32 id)
{
	// The id of a handling is the index of its entry in the arrays of the
	// handling data, so an id that is out of range would read foreign
	// memory.
	EnsureAllocated();
	if(id < 0 || id >= numBoatHandlingData)
		return &BoatHandlingData[0];
	return &BoatHandlingData[id];
}

tBikeHandlingData*
cHandlingDataMgr::GetBikePointer(int32 id)
{
	EnsureAllocated();
	if(id < 0 || id >= numBikeHandlingData)
		return &BikeHandlingData[0];
	return &BikeHandlingData[id];
}

tHandlingData*
cHandlingDataMgr::GetHandlingData(tVehicleType id)
{
	// The id of a handling is the index of its entry in the array of the
	// handling data, so an id that is out of range would read foreign
	// memory.
	EnsureAllocated();
	if(id < 0 || id >= numHandlingData)
		return &HandlingData[0];
	return &HandlingData[id];
}
