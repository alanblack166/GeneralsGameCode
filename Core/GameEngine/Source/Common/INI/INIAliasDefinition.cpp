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

// FILE: INIAliasDefinition.cpp ///////////////////////////////////////////////////////////////////
// Desc:   Parsing AliasDefinition INI entries
//
// TheSuperHackers @feature han 23/12/2026
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/INIException.h"
#include "Common/AliasDefinition.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** Parse AliasDefinition entry.
	*
	* Each entry has the form:
	*
	*     <Family> <PredefinedName> = <AliasName>
	*
	* The '=' is decorative - it is part of the INI delimiter set - so the tokens are simply
	* <Family> <PredefinedName> <AliasName>. All validation (unknown family, target not a
	* predefined name, alias collisions, duplicates) is done by AliasDefinition::addAlias;
	* invalid entries are logged and skipped so that one bad line does not abort the file.
	* A missing "End" token is a hard error, like in every other INI block.
	*
	* Blocks in map.ini and solo.ini are skipped: the registry lives for the whole process, so
	* map aliases would leak into later matches and differ between clients. */
//-------------------------------------------------------------------------------------------------
void INI::parseAliasDefinition( INI* ini )
{
	Bool done = FALSE;

	// the block is still read up to its end token, so that the rest of the map file parses normally
	const Bool isMapOverride = ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES;
	if( isMapOverride )
	{
		DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition is not supported in map INI files, ignoring block",
			ini->getLineNum(), ini->getFilename().str()));
	}

	// the "AliasDefinition" block header line has already been consumed by INI::load, so we
	// start at the next line - exactly like INI::initFromINIMulti does
	while( !done )
	{
		// read next line
		ini->readLine();

		// first token of the line is the family name (or the end token)
		const char* field = strtok( ini->m_buffer, INI::getSeps() );
		if( field )
		{
			if( stricmp( field, ini->getEndToken() ) == 0 )
			{
				done = TRUE;
			}
			else if( !isMapOverride )
			{
				const char* target = ini->getNextTokenOrNull();
				const char* alias = ini->getNextTokenOrNull();
				const char* extra = ini->getNextTokenOrNull();

				if( target == nullptr || alias == nullptr )
				{
					DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition entry '%s' must have the form: <Family> <Name> = <Alias>",
						ini->getLineNum(), ini->getFilename().str(), field));
				}
				else if( extra != nullptr )
				{
					DEBUG_CRASH(("[LINE: %d - FILE: '%s'] AliasDefinition entry '%s' has too many tokens",
						ini->getLineNum(), ini->getFilename().str(), field));
				}
				else
				{
					AliasDefinition::addAlias(field, target, alias, ini->getFilename().str(), ini->getLineNum());
				}
			}
		}

		// sanity check for reaching end of file with no closing end token
		if( done == FALSE && ini->isEOF() == TRUE )
		{
			done = TRUE;
			DEBUG_CRASH(("Error parsing block 'AliasDefinition', in INI file '%s'.  Missing '%s' token",
				ini->getFilename().str(), ini->getEndToken()));
			throw INI_MISSING_END_TOKEN;
		}
	}
}