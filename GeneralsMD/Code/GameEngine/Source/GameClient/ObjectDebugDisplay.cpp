/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// TheSuperHackers @feature Debug overlay that shows the live state of objects. Available in all build configurations.
//
// This runs on the client during rendering, so it must never change the game logic. Beware that some innocent looking
// getters do have side effects and must not be used here:
// - SpecialPowerModule::getReadyFrame, getPercentReady, isReady: start the player timer of shared special powers.
// - Thing::getHeightAboveTerrain: fills a cache that the game logic reads.
// - Object::getShroudedStatus: updates the shroud state in the partition data.
// - Object::xfer: calls setters on the object, even when saving.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_DEATH_NAMES
#define DEFINE_BODYDAMAGETYPE_NAMES
#define DEFINE_GEOMETRY_NAMES
#define DEFINE_LOCOMOTORSET_NAMES
#define DEFINE_WEAPONBONUSCONDITION_NAMES
#define DEFINE_WEAPONSLOTTYPE_NAMES
#define DEFINE_COMMANDSOURCEMASK_NAMES

#include "GameClient/ObjectDebugDisplay.h"

#include "Common/BitFlagsIO.h"
#include "Common/DisabledTypes.h"
#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"

#include "GameClient/DebugDisplay.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/View.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/CountermeasuresBehavior.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/HordeUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RebuildHoleBehavior.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Module/UpgradeModule.h"


// The debug display positions text in character cells. These match the font size set in W3DDisplay::init.
static const Int CELL_WIDTH = 9;
static const Int CELL_HEIGHT = 13;

static const Int PANEL_COLUMNS = 54;	///< Width of one text column of the detail panel, in characters
static const Int PANEL_FIRST_ROW = 1;
static const Int LABEL_COLUMNS = 40;	///< Max width of an object label, in characters
static const UnsignedInt PANEL_BACK_COLOR = 0xA0000000;

static ObjectDebugDisplayMode s_mode = OBJECT_DEBUG_DISPLAY_OFF;

// State names are otherwise only available with STATE_MACHINE_DEBUG. Keep in sync with AIStateType.
static const char *const TheAIStateNames[] =
{
	"IDLE",
	"MOVE_TO",
	"FOLLOW_WAYPOINT_PATH_AS_TEAM",
	"FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS",
	"FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT",
	"FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT",
	"FOLLOW_PATH",
	"FOLLOW_EXITPRODUCTION_PATH",
	"WAIT",
	"ATTACK_POSITION",
	"ATTACK_OBJECT",
	"FORCE_ATTACK_OBJECT",
	"ATTACK_AND_FOLLOW_OBJECT",
	"DEAD",
	"DOCK",
	"ENTER",
	"GUARD",
	"HUNT",
	"WANDER",
	"PANIC",
	"ATTACK_SQUAD",
	"GUARD_TUNNEL_NETWORK",
	"GET_REPAIRED",
	"MOVE_OUT_OF_THE_WAY",
	"MOVE_AND_TIGHTEN",
	"MOVE_AND_EVACUATE",
	"MOVE_AND_EVACUATE_AND_EXIT",
	"MOVE_AND_DELETE",
	"ATTACK_AREA",
	"HACK_INTERNET",
	"ATTACK_MOVE_TO",
	"ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS",
	"ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM",
	"FACE_OBJECT",
	"FACE_POSITION",
	"RAPPEL_INTO",
	"COMBATDROP",
	"EXIT",
	"PICK_UP_CRATE",
	"MOVE_AWAY_FROM_REPULSORS",
	"WANDER_IN_PLACE",
	"BUSY",
	"EXIT_INSTANTLY",
	"GUARD_RETALIATE",
};
static_assert(ARRAY_SIZE(TheAIStateNames) == AI_GUARD_RETALIATE + 1, "Incorrect array size");

static const char *const TheWeaponStatusNames[] =
{
	"READY",
	"OUT_OF_AMMO",
	"BETWEEN_SHOTS",
	"RELOADING",
	"PRE_ATTACK",
};
static_assert(ARRAY_SIZE(TheWeaponStatusNames) == WEAPON_STATUS_COUNT, "Incorrect array size");

static const char *const TheLocomotorAppearanceNames[] =
{
	"LEGS_TWO",
	"WHEELS_FOUR",
	"TREADS",
	"HOVER",
	"THRUST",
	"WINGS",
	"CLIMBER",
	"OTHER",
	"MOTORCYCLE",
};
static_assert(ARRAY_SIZE(TheLocomotorAppearanceNames) == LOCOMOTOR_APPEARANCE_COUNT, "Incorrect array size");

static const char *const TheDozerTaskNames[] = { "BUILD", "REPAIR", "FORTIFY" };
static_assert(ARRAY_SIZE(TheDozerTaskNames) == DOZER_NUM_TASKS, "Incorrect array size");

static const char *const TheGuardTargetNames[] = { "LOCATION", "OBJECT", "AREA", "NONE" };
static_assert(ARRAY_SIZE(TheGuardTargetNames) == GUARDTARGET_NONE + 1, "Incorrect array size");

static const char *const TheStealthLookNames[] =
{
	"NONE",
	"VISIBLE_FRIENDLY",
	"DISGUISED_ENEMY",
	"VISIBLE_DETECTED",
	"VISIBLE_FRIENDLY_DETECTED",
	"INVISIBLE",
};
static_assert(ARRAY_SIZE(TheStealthLookNames) == STEALTHLOOK_INVISIBLE + 1, "Incorrect array size");

//-------------------------------------------------------------------------------------------------
static const char *getIndexName( const char *const *names, Int count, Int index )
{
	return (index >= 0 && index < count) ? names[index] : "?";
}

#define INDEX_NAME(names, index) getIndexName(names, ARRAY_SIZE(names), index)

//-------------------------------------------------------------------------------------------------
static const char *yesNo( Bool value )
{
	return value ? "yes" : "no";
}

//-------------------------------------------------------------------------------------------------
static UnsignedInt getFramesUntil( UnsignedInt frame )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	return frame > now ? frame - now : 0;
}

//-------------------------------------------------------------------------------------------------
static AsciiString describeObject( const Object *obj )
{
	AsciiString str;
	if (obj)
		str.format("%s #%d", obj->getTemplate()->getName().str(), obj->getID());
	else
		str = "none";
	return str;
}

//-------------------------------------------------------------------------------------------------
static AsciiString describeObject( ObjectID id )
{
	AsciiString str;
	if (id == INVALID_ID)
		str = "none";
	else if (const Object *obj = TheGameLogic->findObjectByID(id))
		str = describeObject(obj);
	else
		str.format("#%d (gone)", id);
	return str;
}

//-------------------------------------------------------------------------------------------------
static AsciiString describeAIState( const AIUpdateInterface *ai )
{
	AsciiString str;
	const Int id = ai->getCurrentStateID();
	if (id >= 0 && id < ARRAY_SIZE(TheAIStateNames))
		str = TheAIStateNames[id];
	else
		str.format("STATE_%d", id); // Special states of derived AI modules

	// Is only filled with STATE_MACHINE_DEBUG
	const AsciiString debugName = ai->getCurrentStateName();
	if (debugName.isNotEmpty())
	{
		str.concat(" ");
		str.concat(debugName);
	}
	return str;
}

//-------------------------------------------------------------------------------------------------
/** Collects lines of text, with word wrap for lists of names */
//-------------------------------------------------------------------------------------------------
class DebugTextLines
{
public:

	DebugTextLines( Int maxColumns ) : m_maxColumns(maxColumns), m_listCount(0) {}

	void add( const char *format, ... )
	{
		char buffer[512];
		va_list args;
		va_start(args, format);
		vsnprintf(buffer, ARRAY_SIZE(buffer), format, args);
		va_end(args);
		buffer[ARRAY_SIZE(buffer) - 1] = 0;
		wrap(buffer);
	}

	void beginList( const char *label )
	{
		m_line = label;
		m_listCount = 0;
	}

	void addItem( const char *name )
	{
		if (m_line.getLength() + 1 + (Int)strlen(name) > m_maxColumns)
		{
			m_lines.push_back(m_line);
			m_line = " ";
		}
		m_line.concat(" ");
		m_line.concat(name);
		++m_listCount;
	}

	/// Lists without items are dropped, unless told to show them.
	void endList( Bool showEmpty = FALSE )
	{
		if (m_listCount == 0 && showEmpty)
			m_line.concat(" none");
		if (m_listCount > 0 || showEmpty)
			m_lines.push_back(m_line);
	}

	template <typename FLAGS>
	void addFlags( const char *label, const FLAGS &flags, Bool showEmpty = FALSE )
	{
		beginList(label);
		for (Int i = 0; i < flags.size(); ++i)
		{
			if (const char *name = flags.getBitNameIfSet(i))
				addItem(name);
		}
		endList(showEmpty);
	}

	Int getCount() const { return (Int)m_lines.size(); }
	const AsciiString &getLine( Int i ) const { return m_lines[i]; }

	Int getLongestLength() const
	{
		Int longest = 0;
		for (Int i = 0; i < getCount(); ++i)
			longest = std::max<Int>(longest, m_lines[i].getLength());
		return longest;
	}

private:

	void wrap( char *text )
	{
		Int indent = 0;
		AsciiString line;
		while ((Int)strlen(text) + indent > m_maxColumns)
		{
			// Break at the last space that fits, or in the middle of the word if there is none.
			Int end = m_maxColumns - indent;
			while (end > 0 && text[end] != ' ')
				--end;
			const Bool hasSpace = end > 0;
			if (!hasSpace)
				end = m_maxColumns - indent;

			const char saved = text[end];
			text[end] = 0;
			line = indent ? "  " : "";
			line.concat(text);
			m_lines.push_back(line);
			text[end] = saved;
			text += hasSpace ? end + 1 : end;
			indent = 2;
		}
		line = indent ? "  " : "";
		line.concat(text);
		m_lines.push_back(line);
	}

	std::vector<AsciiString> m_lines;
	AsciiString m_line;
	Int m_maxColumns;
	Int m_listCount;
};

//-------------------------------------------------------------------------------------------------
static void addIdentity( DebugTextLines &out, Object *obj )
{
	const ThingTemplate *tmpl = obj->getTemplate();
	const Player *player = obj->getControllingPlayer();
	const Team *team = obj->getTeam();
	const Coord3D *pos = obj->getPosition();
	const GeometryInfo &geom = obj->getGeometryInfo();

	out.add("== %s #%d ==  frame %u", tmpl->getName().str(), obj->getID(), TheGameLogic->getFrame());
	if (obj->getName().isNotEmpty())
		out.add("Script name: %s", obj->getName().str());
	if (player)
		out.add("Player: %d %s  Team: %s #%d", player->getPlayerIndex(), player->getSide().str(),
			team ? team->getName().str() : "none", team ? (Int)team->getID() : 0);
	out.add("Producer: %s", describeObject(obj->getProducerID()).str());
	if (obj->getBuilderID() != INVALID_ID)
		out.add("Builder: %s", describeObject(obj->getBuilderID()).str());
	out.add("Pos: %.1f %.1f %.1f  Angle: %.1f  AboveGround: %.1f", pos->x, pos->y, pos->z,
		RAD_TO_DEGF(obj->getOrientation()), pos->z - TheTerrainLogic->getLayerHeight(pos->x, pos->y, obj->getLayer()));
	out.add("Layer: %d (dest %d)  Formation: %d", obj->getLayer(), obj->getDestinationLayer(), obj->getFormationID());
	out.add("Geometry: %s major %.1f minor %.1f height %.1f%s", INDEX_NAME(GeometryNames, geom.getGeomType()),
		geom.getMajorRadius(), geom.getMinorRadius(), geom.getMaxHeightAbovePosition(), geom.getIsSmall() ? " small" : "");
	out.add("Vision: %.0f  ShroudClear: %.0f  Shroud: %.0f", obj->getVisionRange(), obj->getShroudClearingRange(), obj->getShroudRange());
	out.add("Cost: %d  BuildTime: %df  Energy: %d (bonus %d)  Threat: %u", tmpl->calcCostToBuild(player), player ? tmpl->calcTimeToBuild(player) : 0,
		tmpl->getEnergyProduction(), tmpl->getEnergyBonus(), tmpl->getThreatValue());
	out.add("CommandSet: %s", obj->getCommandSetString().str());
	out.add("Crusher: %d  Crushable: %d  TransportSlots: %d", obj->getCrusherLevel(), obj->getCrushableLevel(), obj->getTransportSlotCount());
}

//-------------------------------------------------------------------------------------------------
static void addStatus( DebugTextLines &out, Object *obj )
{
	Int i;

	out.addFlags("Status:", obj->getStatusBits(), TRUE);

	out.beginList("Disabled:");
	for (i = 0; i < DISABLED_COUNT; ++i)
	{
		const DisabledType type = (DisabledType)i;
		if (!obj->isDisabledByType(type))
			continue;
		const UnsignedInt until = obj->getDisabledUntil(type);
		AsciiString item;
		if (until == FOREVER)
			item.format("%s(forever)", DisabledMaskType::getNameFromSingleBit(i));
		else
			item.format("%s(%uf)", DisabledMaskType::getNameFromSingleBit(i), getFramesUntil(until));
		out.addItem(item.str());
	}
	out.endList(TRUE);

	out.beginList("ScriptStatus:");
	if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_DISABLED)) out.addItem("DISABLED");
	if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNPOWERED)) out.addItem("UNPOWERED");
	if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSELLABLE)) out.addItem("UNSELLABLE");
	if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_UNSTEALTHED)) out.addItem("UNSTEALTHED");
	if (obj->testScriptStatusBit(OBJECT_STATUS_SCRIPT_TARGETABLE)) out.addItem("TARGETABLE");
	out.endList();

	out.beginList("Misc:");
	if (obj->isEffectivelyDead()) out.addItem("EFFECTIVELY_DEAD");
	if (obj->getIsUndetectedDefector()) out.addItem("UNDETECTED_DEFECTOR");
	if (obj->isCaptured()) out.addItem("CAPTURED");
	if (obj->isOffMap()) out.addItem("OFF_MAP");
	if (obj->isSelectable()) out.addItem("SELECTABLE");
	if (obj->isMobile()) out.addItem("MOBILE");
	if (obj->isAbleToAttack()) out.addItem("ABLE_TO_ATTACK");
	if (obj->hasSingleUseCommandBeenUsed()) out.addItem("SINGLE_USE_COMMAND_USED");
	if (obj->getReceivingDifficultyBonus()) out.addItem("DIFFICULTY_BONUS");
	out.endList();

	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		out.add("Construction: %.1f%%", obj->getConstructionPercent());

	out.beginList("KindOf:");
	for (i = 0; i < KINDOF_COUNT; ++i)
	{
		if (obj->isKindOf((KindOfType)i))
			out.addItem(KindOfMaskType::getNameFromSingleBit(i));
	}
	out.endList();
}

//-------------------------------------------------------------------------------------------------
static void addBody( DebugTextLines &out, const Object *obj )
{
	BodyModuleInterface *body = obj->getBodyModule();
	if (!body)
		return;

	out.add("-- Body --");
	out.add("Health: %.1f/%.1f (initial %.1f, previous %.1f) %s", body->getHealth(), body->getMaxHealth(),
		body->getInitialHealth(), body->getPreviousHealth(), INDEX_NAME(TheBodyDamageTypeNames, body->getDamageState()));
	out.add("DamageScalar: %.2f  Indestructible: %s", body->getDamageScalar(), yesNo(body->isIndestructible()));
	if (body->hasAnySubdualDamage())
		out.add("Subdual: %.1f (heals %.1f every %uf)", body->getCurrentSubdualDamageAmount(),
			body->getSubdualDamageHealAmount(), body->getSubdualDamageHealRate());
	if (body->getFrontCrushed() || body->getBackCrushed())
		out.add("Crushed: front %s, back %s", yesNo(body->getFrontCrushed()), yesNo(body->getBackCrushed()));

	const DamageInfo *info = body->getLastDamageInfo();
	const UnsignedInt *damageFrame = body->getLastDamageTimestamp();
	// The time stamp has an invalid default value until the first damage was taken.
	if (info && damageFrame && *damageFrame <= TheGameLogic->getFrame())
	{
		out.add("LastDamage: %.1f %s/%s, %uf ago", info->out.m_actualDamageDealt,
			DamageTypeFlags::getNameFromSingleBit(info->in.m_damageType), getIndexName(TheDeathNames, DEATH_NUM_TYPES, info->in.m_deathType),
			TheGameLogic->getFrame() - *damageFrame);
		out.add("  from %s", describeObject(info->in.m_sourceID).str());
	}
	const UnsignedInt *healFrame = body->getLastHealingTimestamp();
	if (healFrame && *healFrame <= TheGameLogic->getFrame())
		out.add("LastHealing: %uf ago", TheGameLogic->getFrame() - *healFrame);
	if (obj->getSoleHealingBenefactor() != INVALID_ID)
		out.add("Healer: %s", describeObject(obj->getSoleHealingBenefactor()).str());

	out.beginList("ArmorSet:");
	for (Int i = 0; i < ARMORSET_COUNT; ++i)
	{
		if (body->testArmorSetFlag((ArmorSetType)i))
			out.addItem(ArmorSetFlags::getNameFromSingleBit(i));
	}
	out.endList();
}

//-------------------------------------------------------------------------------------------------
static void addExperience( DebugTextLines &out, const Object *obj )
{
	const ExperienceTracker *xp = obj->getExperienceTracker();
	if (!xp)
		return;

	const VeterancyLevel level = xp->getVeterancyLevel();
	if (level < LEVEL_LAST)
		out.add("Veterancy: %s  XP: %d (next %d) x%.2f  Trainable: %s", TheVeterancyNames[level], xp->getCurrentExperience(),
			obj->getTemplate()->getExperienceRequired(level + 1), xp->getExperienceScalar(), yesNo(xp->isTrainable()));
	else
		out.add("Veterancy: %s  XP: %d x%.2f", getIndexName(TheVeterancyNames, LEVEL_COUNT, level), xp->getCurrentExperience(), xp->getExperienceScalar());
	if (xp->getExperienceSink() != INVALID_ID)
		out.add("XP goes to: %s", describeObject(xp->getExperienceSink()).str());
}

//-------------------------------------------------------------------------------------------------
static void addWeapons( DebugTextLines &out, const Object *obj )
{
	Int i;

	if (obj->hasAnyWeapon())
	{
		WeaponSlotType curSlot = PRIMARY_WEAPON;
		obj->getCurrentWeapon(&curSlot);

		out.add("-- Weapons --");
		for (i = 0; i < WEAPONSLOT_COUNT; ++i)
		{
			const Weapon *weapon = obj->getWeaponInWeaponSlot((WeaponSlotType)i);
			if (!weapon)
				continue;

			const WeaponStatus status = weapon->getStatus();
			out.add("%s%s: %s", i == curSlot ? "*" : " ", TheWeaponSlotTypeNames[i], weapon->getName().str());
			// The clip size is 0 for weapons with unlimited ammo.
			if (weapon->getClipSize() > 0)
				out.add("  %s %.0f%%  Ammo: %u/%d  ClipReload: %df", INDEX_NAME(TheWeaponStatusNames, status),
					weapon->getPercentReadyToFire() * 100.0f, weapon->getRemainingAmmo(), weapon->getClipSize(), weapon->getClipReloadTime(obj));
			else
				out.add("  %s %.0f%%  Ammo: unlimited", INDEX_NAME(TheWeaponStatusNames, status), weapon->getPercentReadyToFire() * 100.0f);
			out.add("  NextShot: %uf  PreAttack: %uf  LastShot: @%u", getFramesUntil(weapon->getPossibleNextShotFrame()),
				getFramesUntil(weapon->getPreAttackFinishedFrame()), weapon->getLastShotFrame());
			out.add("  Range: %.0f  Radius: %.0f  %s/%s%s%s", weapon->getAttackRange(obj), weapon->getPrimaryDamageRadius(obj),
				DamageTypeFlags::getNameFromSingleBit(weapon->getDamageType()), getIndexName(TheDeathNames, DEATH_NUM_TYPES, weapon->getDeathType()),
				weapon->hasLeechRange() ? " LEECH" : "", weapon->isContactWeapon() ? " CONTACT" : "");
			if (weapon->getMaxShotCount() != NO_MAX_SHOTS_LIMIT)
				out.add("  MaxShots: %d", weapon->getMaxShotCount());
		}
		out.add("Locked: %s  SharedReload: %s  LastVictim: %s", yesNo(obj->isCurWeaponLocked()), yesNo(obj->isReloadTimeShared()),
			describeObject(obj->getLastVictimID()).str());
	}

	out.addFlags("WeaponSet:", obj->getWeaponSetFlags());

	out.beginList("WeaponBonus:");
	for (i = 0; i < WEAPONBONUSCONDITION_COUNT; ++i)
	{
		if (obj->testWeaponBonusCondition((WeaponBonusConditionType)i))
			out.addItem(TheWeaponBonusNames[i]);
	}
	out.endList();
}

//-------------------------------------------------------------------------------------------------
static void addAI( DebugTextLines &out, Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if (!ai)
		return;

	Int i;
	const Coord3D *goal = ai->getGoalPosition();

	out.add("-- AI --");
	out.add("State: %s", describeAIState(ai).str());
	out.beginList("Is:");
	if (ai->isIdle()) out.addItem("IDLE");
	if (ai->isAttacking()) out.addItem("ATTACKING");
	if (ai->isMoving()) out.addItem("MOVING");
	if (ai->isBusy()) out.addItem("BUSY");
	if (ai->isClearingMines()) out.addItem("CLEARING_MINES");
	if (ai->isWaitingForPath()) out.addItem("WAITING_FOR_PATH");
	if (ai->isAttackPath()) out.addItem("ATTACK_PATH");
	if (ai->isBlockedAndStuck()) out.addItem("BLOCKED_AND_STUCK");
	if (ai->isAiInDeadState()) out.addItem("AI_DEAD");
	if (ai->isRecruitable()) out.addItem("RECRUITABLE");
	if (ai->isAllowedToChase()) out.addItem("MAY_CHASE");
	if (ai->canPathThroughUnits()) out.addItem("PATHS_THROUGH_UNITS");
	if (ai->hasNationalism()) out.addItem("NATIONALISM");
	if (ai->hasFanaticism()) out.addItem("FANATICISM");
	out.endList();
	out.add("LastCommand: %s", INDEX_NAME(TheCommandSourceMaskNames, ai->getLastCommandSource()));
	out.add("Victim: %s", describeObject(ai->getCurrentVictim()).str());
	out.add("GoalObject: %s", describeObject(ai->getGoalObject()).str());
	if (goal)
		out.add("GoalPos: %.1f %.1f %.1f", goal->x, goal->y, goal->z);
	out.add("Path: %s, age %uf  Blocked: %df  Cell: %d,%d > %d,%d", yesNo(ai->getPath() != nullptr), ai->getPath() ? ai->getPathAge() : 0,
		ai->getNumFramesBlocked(), ai->getCurPathfindCell()->x, ai->getCurPathfindCell()->y, ai->getPathfindGoalCell()->x, ai->getPathfindGoalCell()->y);
	if (ai->getGuardTargetType() != GUARDTARGET_NONE)
		out.add("Guard: %s mode %d, object %s", INDEX_NAME(TheGuardTargetNames, ai->getGuardTargetType()), ai->getGuardMode(),
			describeObject(ai->getGuardObject()).str());
	out.add("AutoAcquire: %s  NextMoodCheck: %uf", yesNo(ai->canAutoAcquire()), getFramesUntil(ai->getNextMoodCheckTime()));

	for (i = 0; i < MAX_TURRETS; ++i)
	{
		const WhichTurretType turret = (WhichTurretType)i;
		Real angle = 0.0f;
		Real pitch = 0.0f;
		if (!ai->getTurretRotAndPitch(turret, &angle, &pitch))
			continue;
		out.add("Turret%d: angle %.1f pitch %.1f%s%s%s", i, RAD_TO_DEGF(angle), RAD_TO_DEGF(pitch),
			ai->isTurretEnabled(turret) ? "" : " DISABLED", ai->isTurretInNaturalPosition(turret) ? " NATURAL" : "",
			ai->getWhichTurretForCurWeapon() == turret ? " CURWEAPON" : "");
		// Must not clear dead targets, because that modifies the turret.
		if (const Object *target = ai->getTurretTargetObject(turret, FALSE))
			out.add("  target %s", describeObject(target).str());
	}

	if (const Locomotor *loco = ai->getCurLocomotor())
	{
		const BodyDamageType damage = obj->getBodyModule()->getDamageState();
		out.add("Locomotor: %s %s %s", loco->getTemplateName().str(), INDEX_NAME(TheLocomotorAppearanceNames, loco->getAppearance()),
			getIndexName(TheLocomotorSetNames, LOCOMOTORSET_COUNT, ai->getCurLocomotorSetType()));
		out.add("  MaxSpeed: %.2f  Accel: %.3f  Turn: %.3f  Lift: %.2f", loco->getMaxSpeedForCondition(damage),
			loco->getMaxAcceleration(damage), loco->getMaxTurnRate(damage), loco->getMaxLift(damage));
		if (ai->getDesiredSpeed() < FAST_AS_POSSIBLE)
			out.add("  DesiredSpeed: %.2f", ai->getDesiredSpeed());
	}

	if (const JetAIUpdate *jet = ai->getJetAIUpdate())
		out.add("Jet: reloading %s, taxiing %s, takeoff/landing %s, no ammo %s", yesNo(jet->isReloading()), yesNo(jet->isTaxiingToParking()),
			yesNo(jet->friend_isTakeoffOrLandingInProgress()), yesNo(jet->isOutOfSpecialReloadAmmo()));

	if (const SupplyTruckAIInterface *truck = ai->getSupplyTruckAIInterface())
		out.add("Supplies: %d/%d boxes, ferrying %s, dock %s", truck->getNumberBoxes(), truck->getMaxBoxes(),
			yesNo(truck->isCurrentlyFerryingSupplies()), describeObject(truck->getPreferredDockID()).str());

	if (DozerAIInterface *dozer = ai->getDozerAIInterface())
	{
		out.add("Dozer: %s", dozer->getCurrentTask() == DOZER_TASK_INVALID ? "no task" : INDEX_NAME(TheDozerTaskNames, dozer->getCurrentTask()));
		for (i = DOZER_TASK_FIRST; i < DOZER_NUM_TASKS; ++i)
		{
			if (dozer->isTaskPending((DozerTask)i))
				out.add("  %s: %s", TheDozerTaskNames[i], describeObject(dozer->getTaskTarget((DozerTask)i)).str());
		}
	}
}

//-------------------------------------------------------------------------------------------------
static void addPhysics( DebugTextLines &out, const Object *obj )
{
	const PhysicsBehavior *physics = obj->getPhysics();
	if (!physics)
		return;

	const Coord3D *vel = physics->getVelocity();
	const Coord3D *accel = physics->getAcceleration();
	out.add("-- Physics --");
	out.add("Speed: %.2f (forward %.2f)  Vel: %.2f %.2f %.2f", vel->length(), physics->getForwardSpeed2D(), vel->x, vel->y, vel->z);
	out.add("Accel: %.3f %.3f %.3f  Mass: %.1f  Turning: %d", accel->x, accel->y, accel->z, physics->getMass(), physics->getTurning());
	out.beginList("Flags:");
	if (physics->isMotive()) out.addItem("MOTIVE");
	if (physics->getIsInFreeFall()) out.addItem("FREEFALL");
	if (physics->getIsStunned()) out.addItem("STUNNED");
	if (physics->getAllowToFall()) out.addItem("ALLOW_TO_FALL");
	if (physics->getAllowCollideForce()) out.addItem("COLLIDE_FORCE");
	out.endList();
	if (physics->getCurrentOverlap() != INVALID_ID)
		out.add("Overlap: %s", describeObject(physics->getCurrentOverlap()).str());
	if (physics->getLastCollidee() != INVALID_ID)
		out.add("LastCollidee: %s", describeObject(physics->getLastCollidee()).str());
}

//-------------------------------------------------------------------------------------------------
static void addStealth( DebugTextLines &out, const Object *obj )
{
	StealthUpdate *stealth = obj->getStealth();
	if (!stealth)
		return;

	out.add("Stealth: delay %uf, opacity %.2f, level 0x%X%s%s", stealth->getStealthDelay(), stealth->getFriendlyOpacity(),
		stealth->getStealthLevel(), stealth->isGrantedBySpecialPower() ? " BY_POWER" : "", stealth->isTemporaryGrant() ? " TEMPORARY" : "");
	if (stealth->isDisguised())
		out.add("  Disguised as %s of player %d", stealth->getDisguisedTemplate()->getName().str(), stealth->getDisguisedPlayerIndex());
}

//-------------------------------------------------------------------------------------------------
static void addContain( DebugTextLines &out, const Object *obj )
{
	if (obj->getContainedBy())
		out.add("ContainedBy: %s since @%u", describeObject(obj->getContainedBy()).str(), obj->getContainedByFrame());

	ContainModuleInterface *contain = obj->getContain();
	if (!contain)
		return;

	out.add("Contains: %u/%d (stealthed %u, heroes %u)  MayFire: %s", contain->getContainCount(), contain->getContainMax(),
		contain->getStealthUnitsContained(), contain->getHeroUnitsContained(), yesNo(contain->isPassengerAllowedToFire()));

	const ContainedItemsList *items = contain->getContainedItemsList();
	if (!items)
		return;
	out.beginList(" ");
	for (ContainedItemsList::const_iterator it = items->begin(); it != items->end(); ++it)
	{
		AsciiString item;
		item.format("%s#%d", (*it)->getTemplate()->getName().str(), (*it)->getID());
		out.addItem(item.str());
	}
	out.endList();
}

//-------------------------------------------------------------------------------------------------
static void addProduction( DebugTextLines &out, Object *obj )
{
	const ProductionUpdateInterface *production = obj->getProductionUpdateInterface();
	if (!production || production->getProductionCount() == 0)
		return;

	out.add("Production: %u queued", production->getProductionCount());
	for (const ProductionEntry *entry = production->firstProduction(); entry; entry = production->nextProduction(entry))
	{
		const char *name = "?";
		if (entry->getProductionType() == PRODUCTION_UNIT && entry->getProductionObject())
			name = entry->getProductionObject()->getName().str();
		else if (entry->getProductionType() == PRODUCTION_UPGRADE && entry->getProductionUpgrade())
			name = entry->getProductionUpgrade()->getUpgradeName().str();
		out.add("  %s %.1f%% (%d/%d left)", name, entry->getPercentComplete(), entry->getProductionQuantityRemaining(), entry->getProductionQuantity());
	}
}

//-------------------------------------------------------------------------------------------------
static void addUpgrades( DebugTextLines &out, const Object *obj )
{
	out.beginList("Upgrades:");
	for (const UpgradeTemplate *upgrade = TheUpgradeCenter->firstUpgradeTemplate(); upgrade; upgrade = upgrade->friend_getNext())
	{
		if (obj->hasUpgrade(upgrade))
			out.addItem(upgrade->getUpgradeName().str());
	}
	out.endList();
}

//-------------------------------------------------------------------------------------------------
static void addModules( DebugTextLines &out, Object *obj )
{
	BehaviorModule **module;

	for (module = obj->getBehaviorModules(); *module; ++module)
	{
		if (const SpecialPowerModuleInterface *power = (*module)->getSpecialPower())
		{
			// Querying the timer of a shared special power can start it. See comment at the top of this file.
			const SpecialPowerTemplate *tmpl = power->getSpecialPowerTemplate();
			if (!tmpl || tmpl->isSharedNSync())
				out.add("Power: %s (shared timer)", tmpl ? tmpl->getName().str() : "?");
			else
				out.add("Power: %s %.0f%%, ready in %uf", tmpl->getName().str(), power->getPercentReady() * 100.0f, getFramesUntil(power->getReadyFrame()));
		}
		if (const HordeUpdateInterface *horde = (*module)->getHordeUpdateInterface())
			out.add("Horde: in horde %s, true member %s, flag %s", yesNo(horde->isInHorde()), yesNo(horde->isTrueHordeMember()), yesNo(horde->hasFlag()));
		if (const SlavedUpdateInterface *slaved = (*module)->getSlavedUpdateInterface())
			out.add("Slaved to: %s, self tasking %s", describeObject(slaved->getSlaverID()).str(), yesNo(slaved->isSelfTasking()));
		if (const SpawnBehaviorInterface *spawn = (*module)->getSpawnBehaviorInterface())
			out.add("Spawns: %d, freedom %s", spawn->getSlaveCount(), yesNo(spawn->doSlavesHaveFreedom()));
		if (const ProjectileUpdateInterface *projectile = (*module)->getProjectileUpdateInterface())
			out.add("Projectile: armed %s, launcher %s", yesNo(projectile->projectileIsArmed()), describeObject(projectile->projectileGetLauncherID()).str());
		if (const CountermeasuresBehaviorInterface *counter = (*module)->getCountermeasuresBehaviorInterface())
			out.add("Countermeasures: active %s", yesNo(counter->isActive()));
		if (OverchargeBehaviorInterface *overcharge = (*module)->getOverchargeBehaviorInterface())
			out.add("Overcharge: active %s", yesNo(overcharge->isOverchargeActive()));
		if (DockUpdateInterface *dock = (*module)->getDockUpdateInterface())
			out.add("Dock: open %s", yesNo(dock->isDockOpen()));
		if (RebuildHoleBehaviorInterface *hole = (*module)->getRebuildHoleBehaviorInterface())
			out.add("RebuildHole: spawner %s, rebuilding %s", describeObject(hole->getSpawnerID()).str(), describeObject(hole->getReconstructedBuildingID()).str());
	}

	static const NameKeyType warehouseKey = NAMEKEY("SupplyWarehouseDockUpdate");
	if (const SupplyWarehouseDockUpdate *warehouse = (const SupplyWarehouseDockUpdate *)obj->findUpdateModule(warehouseKey))
		out.add("Warehouse: %d boxes", warehouse->getBoxesStored());

	// A plus marks upgrade modules that were triggered.
	out.beginList("Modules:");
	for (module = obj->getBehaviorModules(); *module; ++module)
	{
		AsciiString name = TheNameKeyGenerator->keyToName((*module)->getModuleNameKey());
		const UpgradeModuleInterface *upgrade = (*module)->getUpgrade();
		if (upgrade && upgrade->isAlreadyUpgraded())
			name.concat("+");
		out.addItem(name.str());
	}
	out.endList();
}

//-------------------------------------------------------------------------------------------------
static void addDrawable( DebugTextLines &out, const Object *obj )
{
	Drawable *draw = obj->getDrawable();
	if (!draw)
	{
		out.add("Drawable: none");
		return;
	}

	out.add("Drawable: #%d  Opacity: %.2f%s%s", draw->getID(), draw->getEffectiveOpacity(),
		draw->isDrawableEffectivelyHidden() ? " HIDDEN" : "", draw->getFullyObscuredByShroud() ? " SHROUDED" : "");
	if (draw->getStealthLook() != STEALTHLOOK_NONE)
		out.add("StealthLook: %s", INDEX_NAME(TheStealthLookNames, draw->getStealthLook()));
	out.addFlags("Model:", draw->getModelConditionFlags());
}

//-------------------------------------------------------------------------------------------------
/** Draws everything we know about one object in the top left of the screen */
//-------------------------------------------------------------------------------------------------
static void drawPanel( DebugDisplayInterface *dd, Object *obj )
{
	DebugTextLines lines(PANEL_COLUMNS);
	addIdentity(lines, obj);
	addStatus(lines, obj);
	addBody(lines, obj);
	addExperience(lines, obj);
	addWeapons(lines, obj);
	addAI(lines, obj);
	addPhysics(lines, obj);
	addStealth(lines, obj);
	addContain(lines, obj);
	addProduction(lines, obj);
	addUpgrades(lines, obj);
	addModules(lines, obj);
	addDrawable(lines, obj);

	// Prefer to leave the control bar uncovered, but use the whole screen when there is a lot to show.
	const Int columnWidth = PANEL_COLUMNS + 2;
	const Int maxColumns = std::max<Int>(1, TheDisplay->getWidth() / (columnWidth * CELL_WIDTH));
	const Int screenRows = TheDisplay->getHeight() / CELL_HEIGHT - PANEL_FIRST_ROW - 2;
	Int rows = std::max<Int>(1, screenRows * 3 / 4);
	if (lines.getCount() > rows * maxColumns)
		rows = std::max<Int>(1, screenRows);

	const Int count = std::min<Int>(lines.getCount(), rows * maxColumns);
	const Int hidden = lines.getCount() - count;
	const Int columns = (count + rows - 1) / rows;

	TheDisplay->drawFillRect(0, CELL_HEIGHT * (PANEL_FIRST_ROW + 1), columns * columnWidth * CELL_WIDTH,
		std::min<Int>(count, rows) * CELL_HEIGHT + CELL_HEIGHT / 2, PANEL_BACK_COLOR);

	for (Int i = 0; i < count; ++i)
	{
		dd->setCursorPos(1 + (i / rows) * columnWidth, PANEL_FIRST_ROW + i % rows);
		if (hidden > 0 && i == count - 1)
			dd->printf("... %d more lines do not fit the screen", hidden + 1);
		else
			dd->printf("%s", lines.getLine(i).str());
	}
}

//-------------------------------------------------------------------------------------------------
/** Draws the most important state of one object above it in the world */
//-------------------------------------------------------------------------------------------------
static void drawLabel( DebugDisplayInterface *dd, const Object *obj )
{
	// Contained objects are listed by their container.
	if (obj->isContained() || !obj->getDrawable())
		return;

	Coord3D world;
	ICoord2D screen;
	obj->getHealthBoxPosition(world);
	if (!TheTacticalView->worldToScreen(&world, &screen))
		return;

	DebugTextLines lines(LABEL_COLUMNS);
	lines.add("%s #%d", obj->getTemplate()->getName().str(), obj->getID());

	const BodyModuleInterface *body = obj->getBodyModule();
	if (body && body->getMaxHealth() > 0.0f)
		lines.add("HP %.0f/%.0f %s %s", body->getHealth(), body->getMaxHealth(), INDEX_NAME(TheBodyDamageTypeNames, body->getDamageState()),
			TheVeterancyNames[obj->getVeterancyLevel()]);

	lines.addFlags("Status:", obj->getStatusBits());
	lines.addFlags("Disabled:", obj->getDisabledFlags());

	WeaponSlotType slot = PRIMARY_WEAPON;
	if (const Weapon *weapon = obj->getCurrentWeapon(&slot))
	{
		if (weapon->getClipSize() > 0)
			lines.add("%s: %s %.0f%% %u/%d", TheWeaponSlotTypeNames[slot], INDEX_NAME(TheWeaponStatusNames, weapon->getStatus()),
				weapon->getPercentReadyToFire() * 100.0f, weapon->getRemainingAmmo(), weapon->getClipSize());
		else
			lines.add("%s: %s %.0f%%", TheWeaponSlotTypeNames[slot], INDEX_NAME(TheWeaponStatusNames, weapon->getStatus()),
				weapon->getPercentReadyToFire() * 100.0f);
	}

	if (const AIUpdateInterface *ai = obj->getAI())
	{
		lines.add("AI: %s", describeAIState(ai).str());
		if (const Object *victim = ai->getCurrentVictim())
			lines.add("> %s", describeObject(victim).str());
	}

	const ContainModuleInterface *contain = obj->getContain();
	if (contain && contain->getContainCount() > 0)
		lines.add("Contains: %u/%d", contain->getContainCount(), contain->getContainMax());

	const Int x = std::max<Int>(0, screen.x / CELL_WIDTH - lines.getLongestLength() / 2);
	const Int y = std::max<Int>(0, screen.y / CELL_HEIGHT - 1 - lines.getCount());
	for (Int i = 0; i < lines.getCount(); ++i)
	{
		dd->setCursorPos(x, y + i);
		dd->printf("%s", lines.getLine(i).str());
	}
}

//-------------------------------------------------------------------------------------------------
Bool isObjectDebugDisplayAllowed()
{
	return TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isInMultiplayerGame();
}

//-------------------------------------------------------------------------------------------------
ObjectDebugDisplayMode toggleObjectDebugDisplay( ObjectDebugDisplayMode mode )
{
	const Bool isShowing = TheDisplay->getDebugDisplayCallback() == ObjectDebugDisplay;

	if (isShowing && s_mode == mode)
		s_mode = OBJECT_DEBUG_DISPLAY_OFF;
	else
		s_mode = mode;

	if (s_mode != OBJECT_DEBUG_DISPLAY_OFF)
		TheDisplay->setDebugDisplayCallback(ObjectDebugDisplay);
	else
		TheDisplay->setDebugDisplayCallback(nullptr);

	return s_mode;
}

//-------------------------------------------------------------------------------------------------
void ObjectDebugDisplay( DebugDisplayInterface *dd, void *, FILE * )
{
	// The overlay can still be on when a new game is started, so this needs to be tested here as well.
	if (!dd || !isObjectDebugDisplayAllowed())
		return;

	const DrawableList *selected = TheInGameUI->getAllSelectedDrawables();
	Object *panelObject = nullptr;
	DrawableListCIt it;

	for (it = selected->begin(); it != selected->end() && !panelObject; ++it)
		panelObject = (*it)->getObject();

	if (s_mode == OBJECT_DEBUG_DISPLAY_ALL)
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			drawLabel(dd, obj);
	}
	else if (selected->size() > 1)
	{
		for (it = selected->begin(); it != selected->end(); ++it)
		{
			if (const Object *obj = (*it)->getObject())
				drawLabel(dd, obj);
		}
	}

	// Draw the panel last to have it on top of the labels.
	if (panelObject)
		drawPanel(dd, panelObject);
}
