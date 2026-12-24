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

// FILE: AliasDefinition.h //////////////////////////////////////////////////////////////////////////////////
// Desc:   Modder-defined aliases for engine enum names.
//
// The registry behind the "AliasDefinition" INI block (Data\INI\AliasDefinition.ini).
// An alias gives an additional, modder-chosen name to an existing enum member, e.g.
//
//     DeathType EXTRA_2 = ZAPPED
//
// makes "ZAPPED" resolve to DEATH_EXTRA_2 everywhere "EXTRA_2" is accepted by the
// INI reader. Resolution happens in INI::scanIndexList as a fallback for tokens that
// are not found in the built-in name list, so every consumer of scanIndexList
// (parseIndexList, BitFlags::parse and friends, parseDeathTypeFlags, ...) picks
// aliases up without any further changes.
//
// TheSuperHackers @feature han 23/12/2026
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/INI.h"		// ConstCharPtrArray, AsciiString (via STLTypedefs), Int/Bool

//-------------------------------------------------------------------------------------------------
/** Registry of modder-defined aliases for engine enum name families
	* (DamageType, DeathType, KindOf, ModelCondition, ObjectStatus, ...).
	*
	* A family is identified by the pointer of its built-in name list: INI::scanIndexList
	* is handed the same static name array that was registered here, so only families that
	* were explicitly registered can receive aliases. Name lookup itself stays
	* case-insensitive, matching INI::scanIndexList.
	*
	* Lifetime: everything is process-static and loaded once during GameEngine::init,
	* before any other INI data that might use aliases.
	*
	* TheSuperHackers @feature han 23/12/2026
*/
//-------------------------------------------------------------------------------------------------
class AliasDefinition
{
public:

	//-------------------------------------------------------------------------------------------------
	/** Register an enum family that may receive aliases from AliasDefinition.ini.
		*
		* nameList must be a stable (static) name list, because the pointer is used as the
		* family identity. Registering the same nameList more than once is a no-op. */
	//-------------------------------------------------------------------------------------------------
	static void registerFamily(const char* familyName, ConstCharPtrArray nameList);

	//-------------------------------------------------------------------------------------------------
	/** Register all built-in families the engine knows about (DamageType, DeathType, KindOf,
		* ModelCondition, ObjectStatus). Must be called once at startup, before any
		* AliasDefinition.ini file is loaded. */
	//-------------------------------------------------------------------------------------------------
	static void registerBuiltinFamilies();

	//-------------------------------------------------------------------------------------------------
	/** Return the enum index of the alias registered for (nameList, token), or -1 when no
		* alias is registered. Used by INI::scanIndexList as a fallback after the built-in
		* name list scan has failed. */
	//-------------------------------------------------------------------------------------------------
	static Int findAlias(ConstCharPtrArray nameList, const char* token);

	//-------------------------------------------------------------------------------------------------
	/** Add a single alias entry: aliasName becomes an alternate spelling of targetName within
		* familyName.
		*
		* Returns TRUE on success. Returns FALSE (and logs the reason) when:
		*   - familyName is not a registered family,
		*   - targetName is not a predefined name of the family (aliases may not target other
		*     aliases, so no alias chains),
		*   - aliasName collides with a predefined name of the family,
		*   - aliasName is already registered within the family (the first definition wins). */
	//-------------------------------------------------------------------------------------------------
	static Bool addAlias(const char* familyName,
	                     const char* targetName,
	                     const char* aliasName,
	                     const char* filename,
	                     Int lineNum);
};