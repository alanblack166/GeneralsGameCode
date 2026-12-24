/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: AliasDefinition.cpp //////////////////////////////////////////////////////////////////////////////////
// Desc:   Implementation of the AliasDefinition registry (see AliasDefinition.h).
//
// TheSuperHackers @feature han 23/12/2026
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AliasDefinition.h"

// NOTE: KindOf.h and ModelState.h are game-specific headers; they resolve to the copy belonging
// to the game being built (Generals or Zero Hour), exactly like e.g. INIGameData.cpp uses the
// game's GlobalData.h. Every game tree defines the name lists these registrations reference.
#include "Common/KindOf.h"				// KindOfMaskType
#include "Common/ModelState.h"			// ModelConditionFlags
#include "Common/ObjectStatusTypes.h"	// ObjectStatusMaskType
#include "GameLogic/Damage.h"			// DamageTypeFlags, TheDeathNames

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

namespace
{

	struct AliasEntry
	{
		AsciiString	m_alias;			///< the alias name as written in the INI file
		Int				m_index;			///< enum index of the predefined name this aliases
	};

	struct FamilyEntry
	{
		AsciiString					m_familyName;		///< family name as used in the INI file
		ConstCharPtrArray			m_nameList;			///< built-in name list; doubles as family identity
		std::vector<AliasEntry>	m_aliases;			///< registered aliases, in load order
	};

	//-------------------------------------------------------------------------------------------------
	/** All registered families. Populated by registerBuiltinFamilies (and by hand from game code
		* if a future family needs registering outside of it). */
	//-------------------------------------------------------------------------------------------------
	std::vector<FamilyEntry> s_families;

	//-------------------------------------------------------------------------------------------------
	/** Case-insensitive lookup of a registered family by name. Returns nullptr if not found. */
	//-------------------------------------------------------------------------------------------------
	FamilyEntry* findFamilyEntry(const char* familyName)
	{
		for (std::vector<FamilyEntry>::iterator it = s_families.begin(); it != s_families.end(); ++it)
		{
			if (stricmp(it->m_familyName.str(), familyName) == 0)
			{
				return &*it;
			}
		}
		return nullptr;
	}

	//-------------------------------------------------------------------------------------------------
	/** Raw, case-insensitive scan of a built-in name list; returns the index of the name or -1.
		*
		* This is deliberately NOT INI::scanIndexList: alias targets and alias/predefined collision
		* checks must only ever see predefined names, so that aliases can neither target other
		* aliases nor shadow built-in ones. */
	//-------------------------------------------------------------------------------------------------
	Int rawScanIndexList(ConstCharPtrArray nameList, const char* token)
	{
		Int count = 0;
		for (ConstCharPtrArray name = nameList; *name; name++, count++)
		{
			if (stricmp(*name, token) == 0)
			{
				return count;
			}
		}
		return -1;
	}

} // anonymous namespace

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/*static*/ void AliasDefinition::registerFamily(const char* familyName, ConstCharPtrArray nameList)
{
	// sanity
	if (familyName == nullptr || nameList == nullptr || nameList[0] == nullptr)
	{
		DEBUG_CRASH(("AliasDefinition::registerFamily, invalid family '%s'", familyName ? familyName : "(null)"));
		return;
	}

	// idempotent: a name list may only be registered once
	for (std::vector<FamilyEntry>::const_iterator it = s_families.begin(); it != s_families.end(); ++it)
	{
		if (it->m_nameList == nameList)
		{
			return;
		}
	}

	FamilyEntry entry;
	entry.m_familyName = familyName;
	entry.m_nameList = nameList;
	s_families.push_back(entry);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void AliasDefinition::registerBuiltinFamilies()
{
	// TheSuperHackers @feature han 23/12/2026 Families whose INI names may be aliased.
	// The family name is what AliasDefinition.ini writes on an entry; the name list is where
	// the predefined names live. Extend this list (one line per family) to grow coverage.
	registerFamily("DamageType",		DamageTypeFlags::getBitNames());
	registerFamily("DeathType",			TheDeathNames);
	registerFamily("KindOf",				KindOfMaskType::getBitNames());
	registerFamily("ModelCondition",	ModelConditionFlags::getBitNames());
	registerFamily("ObjectStatus",		ObjectStatusMaskType::getBitNames());
}

//-------------------------------------------------------------------------------------------------
/*static*/ Int AliasDefinition::findAlias(ConstCharPtrArray nameList, const char* token)
{
	if (nameList == nullptr || token == nullptr)
	{
		return -1;
	}

	for (std::vector<FamilyEntry>::const_iterator it = s_families.begin(); it != s_families.end(); ++it)
	{
		// family identity is the name list pointer: only a family registered with this exact
		// name array may supply aliases for it
		if (it->m_nameList != nameList)
		{
			continue;
		}

		for (std::vector<AliasEntry>::const_iterator aliasIt = it->m_aliases.begin(); aliasIt != it->m_aliases.end(); ++aliasIt)
		{
			if (stricmp(aliasIt->m_alias.str(), token) == 0)
			{
				return aliasIt->m_index;
			}
		}
	}

	return -1;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool AliasDefinition::addAlias(const char* familyName,
                                         const char* targetName,
                                         const char* aliasName,
                                         const char* filename,
                                         Int lineNum)
{
	// sanity
	if (familyName == nullptr || targetName == nullptr || aliasName == nullptr)
	{
		return FALSE;
	}

	FamilyEntry* family = findFamilyEntry(familyName);
	if (family == nullptr)
	{
		DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition: unknown enum family '%s'",
			lineNum, filename, familyName));
		return FALSE;
	}

	// the target must be a predefined name of the family; this also rejects alias chains,
	// because aliases are never visible to the raw scan
	const Int targetIndex = rawScanIndexList(family->m_nameList, targetName);
	if (targetIndex < 0)
	{
		DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition: '%s' is not a valid %s name",
			lineNum, filename, targetName, family->m_familyName.str()));
		return FALSE;
	}

	// the alias may not shadow a predefined name of the family
	if (rawScanIndexList(family->m_nameList, aliasName) >= 0)
	{
		DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition: '%s' collides with an existing %s name",
			lineNum, filename, aliasName, family->m_familyName.str()));
		return FALSE;
	}

	// an alias may only be defined once per family; the first definition wins
	for (std::vector<AliasEntry>::const_iterator it = family->m_aliases.begin(); it != family->m_aliases.end(); ++it)
	{
		if (stricmp(it->m_alias.str(), aliasName) == 0)
		{
			DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition: duplicate %s alias '%s'",
				lineNum, filename, family->m_familyName.str(), aliasName));
			return FALSE;
		}
	}

	AliasEntry entry;
	entry.m_alias = aliasName;
	entry.m_index = targetIndex;
	family->m_aliases.push_back(entry);

	return TRUE;
}