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

#pragma once

class DebugDisplayInterface;

enum ObjectDebugDisplayMode CPP_11(: Int)
{
	OBJECT_DEBUG_DISPLAY_OFF,
	OBJECT_DEBUG_DISPLAY_SELECTED,	///< Show selected objects only
	OBJECT_DEBUG_DISPLAY_ALL,				///< Show all objects in view
};

/// Turns the given mode on, or turns the overlay off if that mode is already showing. Returns the resulting mode.
ObjectDebugDisplayMode toggleObjectDebugDisplay( ObjectDebugDisplayMode mode );

/// The overlay reveals the state of enemy objects and therefore must not be usable in a live multiplayer match.
Bool isObjectDebugDisplayAllowed();

/// Callback for Display::setDebugDisplayCallback
void ObjectDebugDisplay( DebugDisplayInterface *dd, void *userData, FILE *fp );
