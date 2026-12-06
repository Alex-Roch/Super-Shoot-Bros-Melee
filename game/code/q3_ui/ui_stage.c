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

STAGE

A grid of level shots from the arena list (the .arena files in scripts/,
loaded by UI_InitGameinfo), only the arenas that list the chosen mode.
A or START starts the match.

Art: levelshots/<map> per arena; menu/art/unknownmap when it is missing.
Only the shots on the current page are registered.

=======================================================================
*/

#include "ui_local.h"

#define STAGE_COLUMNS		4
#define STAGE_ROWS			3
#define STAGE_PER_PAGE		( STAGE_COLUMNS * STAGE_ROWS )
#define STAGE_CELL_W		136
#define STAGE_CELL_H		102
#define STAGE_GAP_X			14
#define STAGE_GAP_Y			12
#define STAGE_X				( ( SCREEN_WIDTH - STAGE_COLUMNS * STAGE_CELL_W - ( STAGE_COLUMNS - 1 ) * STAGE_GAP_X ) / 2 )
#define STAGE_Y				104

typedef struct {
	menuframework_s	menu;
	int				numArenas;
	int				arenas[MAX_ARENAS];		// arena numbers offered for this mode
	qhandle_t		shots[MAX_ARENAS];
	qboolean		shotTried[MAX_ARENAS];	// a missing image is searched for once, not every frame
	int				cursor;
	qhandle_t		unknownShot;
} stageMenu_t;

static stageMenu_t	s_stage;

/*
=================
Stage_Shot
=================
*/
static qhandle_t Stage_Shot( int index, const char *map ) {
	if ( !s_stage.shotTried[index] ) {
		s_stage.shotTried[index] = qtrue;
		s_stage.shots[index] = trap_R_RegisterShaderNoMip( va( "levelshots/%s", map ) );
	}
	return s_stage.shots[index] ? s_stage.shots[index] : s_stage.unknownShot;
}

/*
=================
Stage_Info
=================
*/
static const char *Stage_Info( int index ) {
	if ( index < 0 || index >= s_stage.numArenas ) {
		return NULL;
	}
	return UI_GetArenaInfoByNumber( s_stage.arenas[index] );
}

/*
=================
Stage_Draw
=================
*/
static void Stage_Draw( void ) {
	const char	*info;
	const char	*name;
	char		upper[MAX_QPATH];
	qhandle_t	shot;
	vec4_t		dim = { 0, 0, 0, 0.45f };
	int			page, first, i, x, y;

	UI_DrawMenuTitle( "STAGE" );

	if ( !s_stage.numArenas ) {
		UI_DrawProportionalString( 320, 200, "NO STAGES FOUND", UI_CENTER | UI_DROPSHADOW, (float *)uiColorText );
		UI_DrawHints( "B: BACK" );
		return;
	}

	page = s_stage.cursor / STAGE_PER_PAGE;
	first = page * STAGE_PER_PAGE;

	for ( i = 0; i < STAGE_PER_PAGE && first + i < s_stage.numArenas; i++ ) {
		info = Stage_Info( first + i );
		if ( !info ) {
			continue;
		}

		x = STAGE_X + ( i % STAGE_COLUMNS ) * ( STAGE_CELL_W + STAGE_GAP_X );
		y = STAGE_Y + ( i / STAGE_COLUMNS ) * ( STAGE_CELL_H + STAGE_GAP_Y );

		CG_FillRect( x, y, STAGE_CELL_W, STAGE_CELL_H, uiColorPanel );
		shot = Stage_Shot( first + i, Info_ValueForKey( info, "map" ) );
		if ( shot ) {
			CG_DrawPic( x, y, STAGE_CELL_W, STAGE_CELL_H, shot );
		} else {
			UI_DrawString( x + STAGE_CELL_W / 2, y + STAGE_CELL_H / 2 - 8, Info_ValueForKey( info, "map" ),
				UI_CENTER | UI_SMALLFONT, (float *)uiColorText );
		}

		if ( first + i == s_stage.cursor ) {
			CG_DrawRect( x - 4, y - 4, STAGE_CELL_W + 8, STAGE_CELL_H + 8, 4, uiColorFocus );
		} else {
			CG_FillRect( x, y, STAGE_CELL_W, STAGE_CELL_H, dim );
		}
	}

	// name of the selected stage
	info = Stage_Info( s_stage.cursor );
	if ( info ) {
		name = Info_ValueForKey( info, "longname" );
		if ( !*name ) {
			name = Info_ValueForKey( info, "map" );
		}
		Q_strncpyz( upper, name, sizeof( upper ) );
		Q_strupr( upper );
		UI_DrawProportionalString( 320, 72, upper, UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW, (float *)uiColorFocus );
	}

	if ( s_stage.numArenas > STAGE_PER_PAGE ) {
		UI_DrawString( 600, 72, va( "%d/%d", page + 1, ( s_stage.numArenas + STAGE_PER_PAGE - 1 ) / STAGE_PER_PAGE ),
			UI_RIGHT | UI_SMALLFONT, (float *)uiColorDim );
	}

	UI_DrawHints( "STICK: CHOOSE     A/START: PLAY     B: BACK" );
}

/*
=================
Stage_Key
=================
*/
static sfxHandle_t Stage_Key( int key ) {
	padAction_t	action = UI_PadAction( key, NULL );
	const char	*info;
	int			old = s_stage.cursor;
	int			n = s_stage.numArenas;

	switch ( action ) {
	case PAD_LEFT:
		if ( n ) {
			s_stage.cursor = ( s_stage.cursor + n - 1 ) % n;
		}
		break;
	case PAD_RIGHT:
		if ( n ) {
			s_stage.cursor = ( s_stage.cursor + 1 ) % n;
		}
		break;
	case PAD_UP:
		if ( s_stage.cursor >= STAGE_COLUMNS ) {
			s_stage.cursor -= STAGE_COLUMNS;
		}
		break;
	case PAD_DOWN:
		if ( s_stage.cursor + STAGE_COLUMNS < n ) {
			s_stage.cursor += STAGE_COLUMNS;
		}
		break;
	case PAD_ACCEPT:
	case PAD_START:
		info = Stage_Info( s_stage.cursor );
		if ( !info ) {
			return menu_buzz_sound;
		}
		Q_strncpyz( uiMatch.map, Info_ValueForKey( info, "map" ), sizeof( uiMatch.map ) );
		UI_StartMatch();
		return menu_in_sound;
	case PAD_BACK:
		UI_PopMenu();
		return 0;
	default:
		return 0;
	}

	return ( s_stage.cursor != old ) ? menu_move_sound : 0;
}

/*
=================
UI_StageMenu
=================
*/
void UI_StageMenu( void ) {
	const char	*info;
	int			i, num, mode;

	memset( &s_stage, 0, sizeof( s_stage ) );
	s_stage.menu.draw = Stage_Draw;
	s_stage.menu.key = Stage_Key;
	s_stage.menu.fullscreen = qtrue;
	s_stage.unknownShot = trap_R_RegisterShaderNoMip( "menu/art/unknownmap" );

	// arenas that list the mode; all of them if none does
	num = UI_GetNumArenas();
	for ( mode = uiMatch.mode; ; mode = -1 ) {
		for ( i = 0; i < num && s_stage.numArenas < MAX_ARENAS; i++ ) {
			info = UI_GetArenaInfoByNumber( i );
			if ( mode < 0 || UI_ArenaHasMode( info, mode ) ) {
				s_stage.arenas[s_stage.numArenas++] = i;
			}
		}
		if ( s_stage.numArenas || mode < 0 ) {
			break;
		}
	}

	// start on the last stage played
	for ( i = 0; i < s_stage.numArenas; i++ ) {
		info = Stage_Info( i );
		if ( info && !Q_stricmp( Info_ValueForKey( info, "map" ), uiMatch.map ) ) {
			s_stage.cursor = i;
			break;
		}
	}

	UI_PushMenu( &s_stage.menu );
}
