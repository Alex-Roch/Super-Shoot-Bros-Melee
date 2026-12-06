/*
===========================================================================
This file is part of newgame, built on Spearmint Source Code.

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
===========================================================================
*/
/*
=======================================================================

MATCH SETUP

State shared by the setup screens (Rules -> Players -> Stage), reading
pad buttons per seat, the common look of the menus, and starting a match.

The settings live in archived cvars (ui_match*) so they survive the cgame
restart at every map load and are offered again after a match.

=======================================================================
*/

#include "ui_local.h"

uiMatch_t	uiMatch;

const vec4_t	uiColorText = { 0.93f, 0.95f, 1.0f, 1.0f };
const vec4_t	uiColorDim = { 0.55f, 0.6f, 0.7f, 1.0f };
const vec4_t	uiColorFocus = { 1.0f, 0.78f, 0.15f, 1.0f };
const vec4_t	uiColorPanel = { 0.11f, 0.13f, 0.19f, 0.94f };

static const vec4_t	uiColorBack = { 0.05f, 0.06f, 0.1f, 1.0f };
static const vec4_t	uiColorHintBar = { 0.0f, 0.0f, 0.0f, 0.55f };

static int			uiNumCharacters;
static qboolean		uiCharactersLoaded;
static char			uiCharacterNames[UI_MAX_CHARACTERS][MAX_QPATH];
static qhandle_t	uiCharacterIcons[UI_MAX_CHARACTERS];
static qboolean		uiCharacterIconTried[UI_MAX_CHARACTERS];


/*
=================
UI_PadAction

Maps a key to a menu action and the seat whose pad sent it. Each pad has
its own key range (K_JOY_* is seat 1, K_2JOY_* seat 2, ...); the keyboard
counts as seat 1 so the menus can be used on a desktop.
=================
*/
padAction_t UI_PadAction( int key, int *seat ) {
	int span = K_FIRST_2JOY - K_FIRST_JOY;
	int s = 0;

	if ( key >= K_FIRST_JOY && key < K_FIRST_JOY + span * MAX_SPLITVIEW ) {
		s = ( key - K_FIRST_JOY ) / span;
		key = K_FIRST_JOY + ( key - K_FIRST_JOY ) % span;
	}

	if ( seat ) {
		*seat = s;
	}

	switch ( key ) {
	case K_JOY_DPAD_UP:
	case K_JOY_LEFTSTICK_UP:
	case K_UPARROW:
	case K_KP_UPARROW:
		return PAD_UP;

	case K_JOY_DPAD_DOWN:
	case K_JOY_LEFTSTICK_DOWN:
	case K_DOWNARROW:
	case K_KP_DOWNARROW:
		return PAD_DOWN;

	case K_JOY_DPAD_LEFT:
	case K_JOY_LEFTSTICK_LEFT:
	case K_LEFTARROW:
	case K_KP_LEFTARROW:
		return PAD_LEFT;

	case K_JOY_DPAD_RIGHT:
	case K_JOY_LEFTSTICK_RIGHT:
	case K_RIGHTARROW:
	case K_KP_RIGHTARROW:
		return PAD_RIGHT;

	case K_JOY_A:
	case K_ENTER:
	case K_KP_ENTER:
	case K_MOUSE1:
		return PAD_ACCEPT;

	case K_JOY_B:
	case K_ESCAPE:
	case K_BACKSPACE:
	case K_MOUSE2:
		return PAD_BACK;

	case K_JOY_START:
	case K_SPACE:
		return PAD_START;

	default:
		return PAD_NONE;
	}
}

/*
=================
UI_LoadRoster

scripts/characters.txt, when present, lists the selectable characters in
order, one model name per line ("//" comments allowed). Only those are
offered, so stock models still on disk for testing stay out of the menus.
Returns qfalse when there is no roster or none of its names exist.
=================
*/
#define UI_ROSTER_FILE	"scripts/characters.txt"

static qboolean UI_LoadRoster( void ) {
	char			text[2048];
	char			*p, *token;
	fileHandle_t	f, model;
	int				len;

	len = trap_FS_FOpenFile( UI_ROSTER_FILE, &f, FS_READ );
	if ( len <= 0 ) {
		if ( f ) {
			trap_FS_FCloseFile( f );
		}
		return qfalse;
	}
	if ( len >= sizeof( text ) ) {
		Com_Printf( S_COLOR_YELLOW "%s is longer than %d bytes; the rest is ignored\n", UI_ROSTER_FILE, (int)sizeof( text ) - 1 );
		len = sizeof( text ) - 1;
	}
	trap_FS_Read( text, len, f );
	text[len] = '\0';
	trap_FS_FCloseFile( f );

	p = text;
	while ( uiNumCharacters < UI_MAX_CHARACTERS ) {
		token = COM_ParseExt( &p, qtrue );
		if ( !token[0] ) {
			break;
		}
		if ( strlen( token ) >= sizeof( uiCharacterNames[0] ) ) {
			continue;
		}
		if ( trap_FS_FOpenFile( va( "models/players/%s/lower.md3", token ), &model, FS_READ ) <= 0 ) {
			Com_Printf( S_COLOR_YELLOW "%s: no character \"%s\"\n", UI_ROSTER_FILE, token );
			if ( model ) {
				trap_FS_FCloseFile( model );
			}
			continue;
		}
		trap_FS_FCloseFile( model );

		Q_strncpyz( uiCharacterNames[uiNumCharacters], token, sizeof( uiCharacterNames[0] ) );
		uiCharacterIcons[uiNumCharacters] = 0;
		uiCharacterIconTried[uiNumCharacters] = qfalse;
		uiNumCharacters++;
	}

	return ( uiNumCharacters > 0 );
}

/*
=================
UI_LoadCharacters

The roster when there is one (UI_LoadRoster); otherwise every directory
under models/players with an icon_default image.
=================
*/
static void UI_LoadCharacters( void ) {
	char	dirlist[4096];
	char	filelist[2048];
	char	skin[MAX_QPATH];
	char	*dir, *file;
	int		numdirs, numfiles;
	int		dirlen, filelen;
	int		i, j;

	if ( uiCharactersLoaded ) {
		return;
	}
	uiCharactersLoaded = qtrue;
	uiNumCharacters = 0;

	if ( UI_LoadRoster() ) {
		return;
	}

	numdirs = trap_FS_GetFileList( "models/players", "/", dirlist, sizeof( dirlist ) );
	for ( i = 0, dir = dirlist; i < numdirs && uiNumCharacters < UI_MAX_CHARACTERS; i++, dir += dirlen + 1 ) {
		dirlen = strlen( dir );
		if ( dirlen && dir[dirlen - 1] == '/' ) {
			dir[dirlen - 1] = '\0';
		}
		if ( !dir[0] || !strcmp( dir, "." ) || !strcmp( dir, ".." ) || strlen( dir ) >= MAX_QPATH ) {
			continue;
		}

		numfiles = trap_FS_GetFileList( va( "models/players/%s", dir ), "$images", filelist, sizeof( filelist ) );
		for ( j = 0, file = filelist; j < numfiles; j++, file += filelen + 1 ) {
			filelen = strlen( file );
			COM_StripExtension( file, skin, sizeof( skin ) );
			if ( !Q_stricmp( skin, "icon_default" ) ) {
				Q_strncpyz( uiCharacterNames[uiNumCharacters], dir, sizeof( uiCharacterNames[0] ) );
				uiCharacterIcons[uiNumCharacters] = 0;
				uiCharacterIconTried[uiNumCharacters] = qfalse;
				uiNumCharacters++;
				break;
			}
		}
	}
}

/*
=================
UI_NumCharacters
=================
*/
int UI_NumCharacters( void ) {
	UI_LoadCharacters();
	return uiNumCharacters;
}

/*
=================
UI_CharacterName
=================
*/
const char *UI_CharacterName( int index ) {
	UI_LoadCharacters();
	if ( index < 0 || index >= uiNumCharacters ) {
		return NULL;
	}
	return uiCharacterNames[index];
}

/*
=================
UI_CharacterIcon

Registered the first time it is drawn, so only the icons on screen cost
texture memory.
=================
*/
qhandle_t UI_CharacterIcon( int index ) {
	UI_LoadCharacters();
	if ( index < 0 || index >= uiNumCharacters ) {
		return 0;
	}
	if ( !uiCharacterIconTried[index] ) {
		uiCharacterIconTried[index] = qtrue;
		uiCharacterIcons[index] = trap_R_RegisterShaderNoMip(
			va( "models/players/%s/icon_default", uiCharacterNames[index] ) );
	}
	return uiCharacterIcons[index];
}

/*
=================
UI_FindCharacter

Index of the character a model cvar ("name" or "name/skin") names, or -1.
=================
*/
static int UI_FindCharacter( const char *model ) {
	char	name[MAX_QPATH];
	char	*slash;
	int		i;

	Q_strncpyz( name, model, sizeof( name ) );
	slash = strchr( name, '/' );
	if ( slash ) {
		*slash = '\0';
	}

	for ( i = 0; i < UI_NumCharacters(); i++ ) {
		if ( !Q_stricmp( name, uiCharacterNames[i] ) ) {
			return i;
		}
	}
	return -1;
}

/*
=================
UI_ArenaHasMode

Arenas list their game types in "type"; an arena without one is free for
all only, as the game code treats it.
=================
*/
qboolean UI_ArenaHasMode( const char *arenaInfo, int mode ) {
	const char *type;

	if ( !arenaInfo ) {
		return qfalse;
	}

	type = Info_ValueForKey( arenaInfo, "type" );
	if ( !*type ) {
		return ( mode == UI_MODE_FFA );
	}
	return ( strstr( type, mode == UI_MODE_TEAM ? "team" : "ffa" ) != NULL );
}

/*
=================
UI_MatchLoad
=================
*/
void UI_MatchLoad( void ) {
	char	model[MAX_QPATH];
	int		seat, blue, index;

	uiMatch.mode = Com_Clamp( 0, UI_NUM_MODES - 1, trap_Cvar_VariableIntegerValue( "ui_matchMode" ) );
	uiMatch.fraglimit = Com_Clamp( 0, 999, trap_Cvar_VariableIntegerValue( "ui_matchFrags" ) );
	uiMatch.timelimit = Com_Clamp( 0, 999, trap_Cvar_VariableIntegerValue( "ui_matchTime" ) );
	uiMatch.bots = Com_Clamp( 0, UI_MAX_BOTS, trap_Cvar_VariableIntegerValue( "ui_matchBotCount" ) );
	uiMatch.botSkill = Com_Clamp( 1, 5, trap_Cvar_VariableIntegerValue( "ui_matchBotSkill" ) );
	uiMatch.joined = ( trap_Cvar_VariableIntegerValue( "ui_matchSeats" ) | 1 ) & ( ( 1 << UI_MaxSplitView() ) - 1 );
	trap_Cvar_VariableStringBuffer( "ui_matchMap", uiMatch.map, sizeof( uiMatch.map ) );

	blue = trap_Cvar_VariableIntegerValue( "ui_matchBlue" );
	for ( seat = 0; seat < MAX_SPLITVIEW; seat++ ) {
		trap_Cvar_VariableStringBuffer( Com_LocalPlayerCvarName( seat, "model" ), model, sizeof( model ) );
		index = UI_FindCharacter( model );
		if ( index < 0 ) {
			index = UI_NumCharacters() ? seat % UI_NumCharacters() : 0;
		}
		uiMatch.character[seat] = index;
		uiMatch.team[seat] = ( blue & ( 1 << seat ) ) ? TEAM_BLUE : TEAM_RED;
	}
}

/*
=================
UI_MatchSave
=================
*/
void UI_MatchSave( void ) {
	int seat, blue = 0;

	for ( seat = 0; seat < MAX_SPLITVIEW; seat++ ) {
		if ( uiMatch.team[seat] == TEAM_BLUE ) {
			blue |= 1 << seat;
		}
	}

	trap_Cvar_SetValue( "ui_matchMode", uiMatch.mode );
	trap_Cvar_SetValue( "ui_matchFrags", uiMatch.fraglimit );
	trap_Cvar_SetValue( "ui_matchTime", uiMatch.timelimit );
	trap_Cvar_SetValue( "ui_matchBotCount", uiMatch.bots );
	trap_Cvar_SetValue( "ui_matchBotSkill", uiMatch.botSkill );
	trap_Cvar_SetValue( "ui_matchSeats", uiMatch.joined );
	trap_Cvar_SetValue( "ui_matchBlue", blue );
	trap_Cvar_Set( "ui_matchMap", uiMatch.map );
}

/*
=================
UI_AddMatchBot
=================
*/
static void UI_AddMatchBot( char *cmd, int size, const char *name, char added[UI_MAX_BOTS][MAX_QPATH], int *count ) {
	int i;

	if ( !*name || *count >= uiMatch.bots || *count >= UI_MAX_BOTS ) {
		return;
	}
	for ( i = 0; i < *count; i++ ) {
		if ( !Q_stricmp( added[i], name ) ) {
			return;
		}
	}

	Q_strncpyz( added[*count], name, MAX_QPATH );
	(*count)++;
	Q_strcat( cmd, size, va( "addbot \"%s\" %i\n", name, uiMatch.botSkill ) );
}

/*
=================
UI_AddMatchBots

Appends addbot commands to cmd: first the bots the arena lists in its
"bots" key, in order, then others from the bot list starting at a random
entry. Each bot is added once.
=================
*/
static void UI_AddMatchBots( char *cmd, int size ) {
	char		added[UI_MAX_BOTS][MAX_QPATH];
	char		list[MAX_INFO_VALUE];
	const char	*info;
	char		*bot, *p, *token;
	int			numBots, start, i, count;

	if ( uiMatch.bots <= 0 ) {
		return;
	}
	count = 0;

	info = UI_GetArenaInfoByMap( uiMatch.map );
	if ( info ) {
		Q_strncpyz( list, Info_ValueForKey( info, "bots" ), sizeof( list ) );
		p = list;
		while ( count < uiMatch.bots ) {
			token = COM_Parse( &p );
			if ( !token[0] ) {
				break;
			}
			bot = UI_GetBotInfoByName( token );
			if ( bot ) {
				UI_AddMatchBot( cmd, size, Info_ValueForKey( bot, "name" ), added, &count );
			}
		}
	}

	numBots = UI_GetNumBots();
	if ( numBots <= 0 ) {
		return;
	}
	srand( trap_Milliseconds() );
	start = rand() % numBots;
	for ( i = 0; i < numBots && count < uiMatch.bots; i++ ) {
		bot = UI_GetBotInfoByNumber( ( start + i ) % numBots );
		if ( bot ) {
			UI_AddMatchBot( cmd, size, Info_ValueForKey( bot, "name" ), added, &count );
		}
	}
}

/*
=================
UI_StartMatch

Launch logic from the old ui_startserver.c (ServerOptions_Start), cut down
to local play.
=================
*/
void UI_StartMatch( void ) {
	char		cmd[1024];
	const char	*name;
	const char	*pref;
	int			gametype;
	int			seat;

	gametype = ( uiMatch.mode == UI_MODE_TEAM ) ? GT_TEAM : GT_FFA;

	UI_MatchSave();

	for ( seat = 0; seat < UI_MaxSplitView(); seat++ ) {
		pref = "";

		if ( uiMatch.joined & ( 1 << seat ) ) {
			name = UI_CharacterName( uiMatch.character[seat] );
			if ( name ) {
				trap_Cvar_Set( Com_LocalPlayerCvarName( seat, "model" ), name );
				trap_Cvar_Set( Com_LocalPlayerCvarName( seat, "headmodel" ), name );
				trap_Cvar_Set( Com_LocalPlayerCvarName( seat, "team_model" ), name );
				trap_Cvar_Set( Com_LocalPlayerCvarName( seat, "team_headmodel" ), name );
			}
			if ( gametype >= GT_TEAM ) {
				pref = ( uiMatch.team[seat] == TEAM_BLUE ) ? "blue" : "red";
			}
		}

		trap_Cvar_Set( Com_LocalPlayerCvarName( seat, "teampref" ), pref );
	}

	trap_Cvar_SetValue( "cl_localPlayers", uiMatch.joined );

	// room for every seat, so pads can still drop in during the match
	trap_Cvar_SetValue( "sv_maxclients", UI_MaxSplitView() + uiMatch.bots );
	trap_Cvar_SetValue( "fraglimit", uiMatch.fraglimit );
	trap_Cvar_SetValue( "timelimit", uiMatch.timelimit );
	trap_Cvar_SetValue( "capturelimit", 0 );
	trap_Cvar_SetValue( "g_teamAutoJoin", gametype >= GT_TEAM );
	trap_Cvar_SetValue( "dedicated", 0 );
	trap_Cvar_SetValue( "sv_public", 0 );

	cmd[0] = '\0';

	// "map" on a running server keeps the players connected, with their old
	// seats and teams. Start from a fresh connection instead; killserver
	// disconnects without opening the title screen, and this menu stays up
	// until the new map has loaded.
	if ( trap_Cvar_VariableValue( "sv_running" ) ) {
		Q_strcat( cmd, sizeof( cmd ), "killserver\n" );
	}

	Q_strcat( cmd, sizeof( cmd ), va( "wait ; wait ; g_gametype %d ; map %s\nwait 3\n", gametype, uiMatch.map ) );
	UI_AddMatchBots( cmd, sizeof( cmd ) );

	// ahead of anything already queued, so the match starts now
	trap_Cmd_ExecuteText( EXEC_INSERT, cmd );
}

/*
=================
UI_ReturnToSetup

After a match: back to the Players screen, with Title and Rules beneath it
so B always leads somewhere. The finished match stays loaded (paused) until
a new one starts.
=================
*/
void UI_ReturnToSetup( void ) {
	UI_MatchLoad();
	uis.menusp = 0;
	UI_TitleMenu();
	UI_RulesMenu();
	UI_PlayerSelectMenu();
}

/*
=======================================================================

COMMON LOOK

Flat panels and hard edges: 480i output and 16-bit textures band any
gradient. Art is optional; "menu/background" replaces the flat backdrop.

=======================================================================
*/

/*
=================
UI_DrawMenuBackground
=================
*/
void UI_DrawMenuBackground( void ) {
	CG_SetScreenPlacement( PLACE_STRETCH, PLACE_STRETCH );
	CG_FillRect( 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, uiColorBack );
	if ( uis.menuBackground ) {
		CG_DrawPic( 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, uis.menuBackground );
	}
	CG_PopScreenPlacement();
}

/*
=================
UI_DimScreen
=================
*/
void UI_DimScreen( float alpha ) {
	vec4_t color;

	Vector4Set( color, 0, 0, 0, alpha );
	CG_SetScreenPlacement( PLACE_STRETCH, PLACE_STRETCH );
	CG_FillRect( 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, color );
	CG_PopScreenPlacement();
}

/*
=================
UI_DrawBigString

Banner font at any scale (1.0 is the 36 pixel banner size).
=================
*/
void UI_DrawBigString( int x, int y, const char *str, float scale, int style, const float *color ) {
	float	textScale = scale * PROPB_HEIGHT / 48.0f;
	float	width, decent;

	width = Text_Width( str, &uis.fontPropB, textScale, 0 );
	switch ( style & UI_FORMATMASK ) {
	case UI_CENTER:
		x -= width / 2;
		break;
	case UI_RIGHT:
		x -= width;
		break;
	default:
		break;
	}

	// y is the top of the line, Text_Paint wants the baseline
	decent = -uis.fontPropB.glyphs[(int)'g'].top + uis.fontPropB.glyphs[(int)'g'].height;
	y = y + scale * PROPB_HEIGHT - decent * textScale * uis.fontPropB.glyphScale;

	Text_Paint( x, y, &uis.fontPropB, textScale, color, str, 0, 0, ( style & UI_DROPSHADOW ) ? 2 : 0, 0, qfalse, qfalse );
}

/*
=================
UI_DrawMenuTitle
=================
*/
void UI_DrawMenuTitle( const char *title ) {
	UI_DrawBigString( 320, 20, title, 1.0f, UI_CENTER | UI_DROPSHADOW, uiColorText );
	CG_FillRect( 40, 64, 560, 3, uiColorFocus );
}

/*
=================
UI_DrawHints

The button legend along the bottom of every screen.
=================
*/
void UI_DrawHints( const char *hints ) {
	CG_SetScreenPlacement( PLACE_STRETCH, PLACE_BOTTOM );
	CG_FillRect( 0, 444, SCREEN_WIDTH, 28, uiColorHintBar );
	CG_PopScreenPlacement();
	UI_DrawString( 320, 450, hints, UI_CENTER | UI_SMALLFONT, (float *)uiColorDim );
}

/*
=================
UI_DrawPanel
=================
*/
void UI_DrawPanel( float x, float y, float w, float h, const float *border ) {
	CG_FillRect( x, y, w, h, uiColorPanel );
	if ( border ) {
		CG_DrawRect( x, y, w, h, 3, border );
	}
}

/*
=================
UI_DrawFocusBar

Highlight behind the selected row.
=================
*/
void UI_DrawFocusBar( float x, float y, float w, float h ) {
	vec4_t color;

	Vector4Set( color, uiColorFocus[0], uiColorFocus[1], uiColorFocus[2], 0.22f );
	CG_FillRect( x, y, w, h, color );
	CG_FillRect( x, y, 6, h, uiColorFocus );
}
