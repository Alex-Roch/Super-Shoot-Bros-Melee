/*
===========================================================================
Copyright (C) 1999-2010 id Software LLC, a ZeniMax Media company.

This file is part of Spearmint Source Code.

Spearmint Source Code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 3 of the License,
or (at your option) any later version.

Spearmint Source Code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Spearmint Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, Spearmint Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License.  If not, please
request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc.,
Suite 120, Rockville, Maryland 20850 USA.
===========================================================================
*/
//
/*
=======================================================================

USER INTERFACE MAIN

=======================================================================
*/


#include "ui_local.h"

// Called by CG_LoadHud_f() but only matters for missionpack UI.
void UI_Load( void ) {

}

// The pad-only menus have no key binding screen.
qboolean UI_WantsBindKeys( void ) {
	return qfalse;
}

void UI_WindowResized( void ) {

}


/*
================
cvars
================
*/

typedef struct {
	vmCvar_t	*vmCvar;
	char		*cvarName;
	char		*defaultString;
	int			cvarFlags;
} cvarTable_t;

vmCvar_t	ui_menuFont;
vmCvar_t	ui_menuFontProp;
vmCvar_t	ui_menuFontBanner;

static cvarTable_t		cvarTable[] = {
	{ &ui_menuFont, "ui_menuFont", "fonts/LiberationSans-Bold.ttf", CVAR_ARCHIVE | CVAR_LATCH },
	{ &ui_menuFontProp, "ui_menuFontProp", "", CVAR_ARCHIVE | CVAR_LATCH },
	{ &ui_menuFontBanner, "ui_menuFontBanner", "", CVAR_ARCHIVE | CVAR_LATCH },

	// last match settings, read and written by ui_match.c
	{ NULL, "ui_matchMode", "0", CVAR_ARCHIVE },
	{ NULL, "ui_matchFrags", "15", CVAR_ARCHIVE },
	{ NULL, "ui_matchTime", "10", CVAR_ARCHIVE },
	// bots added to a match; none by default, only the joined players. A new
	// name (was ui_matchBots, default 2) so configs saved before keep no bots.
	{ NULL, "ui_matchBotCount", "0", CVAR_ARCHIVE },
	{ NULL, "ui_matchBotSkill", "2", CVAR_ARCHIVE },
	{ NULL, "ui_matchSeats", "1", CVAR_ARCHIVE },
	{ NULL, "ui_matchBlue", "10", CVAR_ARCHIVE },	// seats on the blue team, as bits
	{ NULL, "ui_matchMap", "", CVAR_ARCHIVE },
};

static int cvarTableSize = ARRAY_LEN( cvarTable );


/*
=================
UI_RegisterCvars
=================
*/
void UI_RegisterCvars( void ) {
	int			i;
	cvarTable_t	*cv;

	for ( i = 0, cv = cvarTable ; i < cvarTableSize ; i++, cv++ ) {
		trap_Cvar_Register( cv->vmCvar, cv->cvarName, cv->defaultString, cv->cvarFlags );
	}
}

/*
=================
UI_UpdateCvars
=================
*/
void UI_UpdateCvars( void ) {
	int			i;
	cvarTable_t	*cv;

	for ( i = 0, cv = cvarTable ; i < cvarTableSize ; i++, cv++ ) {
		if ( cv->vmCvar ) {
			trap_Cvar_Update( cv->vmCvar );
		}
	}
}
