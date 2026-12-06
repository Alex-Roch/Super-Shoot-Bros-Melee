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

PAUSE

UIMENU_INGAME, opened by START during a match. The match is paused while
it is up (one local connection, see SV_CheckPaused). Restart and quit ask
again before acting, since a stray press would end the match.

=======================================================================
*/

#include "ui_local.h"

#define PAUSE_X			180
#define PAUSE_Y			120
#define PAUSE_W			280
#define PAUSE_H			220
#define PAUSE_ROW_H		40

typedef enum {
	PAUSE_RESUME,
	PAUSE_RESTART,
	PAUSE_QUIT,
	PAUSE_NUM_ITEMS
} pauseItem_t;

static const char *pauseItemNames[PAUSE_NUM_ITEMS] = {
	"RESUME",
	"RESTART",
	"QUIT TO TITLE"
};

typedef struct {
	menuframework_s	menu;
	int				cursor;
	qboolean		confirm;	// asking again for restart or quit
} pauseMenu_t;

static pauseMenu_t	s_pause;

/*
=================
InGame_Cache
=================
*/
void InGame_Cache( void ) {
}

/*
=================
Pause_Draw
=================
*/
static void Pause_Draw( void ) {
	int i, y;

	UI_DimScreen( 0.6f );
	UI_DrawPanel( PAUSE_X, PAUSE_Y, PAUSE_W, PAUSE_H, uiColorFocus );
	UI_DrawBigString( 320, PAUSE_Y + 14, "PAUSED", 1.0f, UI_CENTER | UI_DROPSHADOW, uiColorText );

	if ( s_pause.confirm ) {
		UI_DrawProportionalString( 320, PAUSE_Y + 80, pauseItemNames[s_pause.cursor], UI_CENTER | UI_DROPSHADOW, (float *)uiColorFocus );
		UI_DrawProportionalString( 320, PAUSE_Y + 120, "ARE YOU SURE?", UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW, (float *)uiColorText );
		UI_DrawHints( "A: YES     B: NO" );
		return;
	}

	for ( i = 0; i < PAUSE_NUM_ITEMS; i++ ) {
		y = PAUSE_Y + 70 + i * PAUSE_ROW_H;
		if ( i == s_pause.cursor ) {
			UI_DrawFocusBar( PAUSE_X + 3, y - 6, PAUSE_W - 6, PAUSE_ROW_H - 4 );
		}
		UI_DrawProportionalString( 320, y, pauseItemNames[i], UI_CENTER | UI_DROPSHADOW,
			(float *)( i == s_pause.cursor ? uiColorFocus : uiColorText ) );
	}

	UI_DrawHints( "UP/DOWN: CHOOSE     A: SELECT     B/START: RESUME" );
}

/*
=================
Pause_Activate
=================
*/
static void Pause_Activate( void ) {
	switch ( s_pause.cursor ) {
	case PAUSE_RESTART:
		UI_ForceMenuOff();
		trap_Cmd_ExecuteText( EXEC_INSERT, "map_restart 0\n" );
		break;
	case PAUSE_QUIT:
		// the title screen comes up by itself once disconnected
		UI_ForceMenuOff();
		trap_Cmd_ExecuteText( EXEC_INSERT, "disconnect\n" );
		break;
	case PAUSE_RESUME:
	default:
		UI_ForceMenuOff();
		break;
	}
}

/*
=================
Pause_Key
=================
*/
static sfxHandle_t Pause_Key( int key ) {
	padAction_t action = UI_PadAction( key, NULL );

	if ( s_pause.confirm ) {
		if ( action == PAD_ACCEPT || action == PAD_START ) {
			Pause_Activate();
			return 0;
		}
		if ( action == PAD_BACK ) {
			s_pause.confirm = qfalse;
			return menu_out_sound;
		}
		return 0;
	}

	switch ( action ) {
	case PAD_UP:
		s_pause.cursor = ( s_pause.cursor + PAUSE_NUM_ITEMS - 1 ) % PAUSE_NUM_ITEMS;
		return menu_move_sound;
	case PAD_DOWN:
		s_pause.cursor = ( s_pause.cursor + 1 ) % PAUSE_NUM_ITEMS;
		return menu_move_sound;
	case PAD_ACCEPT:
		if ( s_pause.cursor == PAUSE_RESUME ) {
			UI_ForceMenuOff();
			return 0;
		}
		s_pause.confirm = qtrue;
		return menu_in_sound;
	case PAD_BACK:
	case PAD_START:
		UI_ForceMenuOff();
		return 0;
	default:
		return 0;
	}
}

/*
=================
UI_InGameMenu
=================
*/
void UI_InGameMenu( void ) {
	memset( &s_pause, 0, sizeof( s_pause ) );
	s_pause.menu.draw = Pause_Draw;
	s_pause.menu.key = Pause_Key;
	s_pause.menu.fullscreen = qfalse;

	uis.menusp = 0;
	UI_PushMenu( &s_pause.menu );
}
