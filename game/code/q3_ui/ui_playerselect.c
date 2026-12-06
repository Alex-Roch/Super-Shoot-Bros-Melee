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

PLAYERS

One panel per seat, and each panel only listens to its own pad's keys
(UI_PadAction tells the seat from the key range):

  START   join; once joined, ready (and go on when everyone is ready)
  stick   left/right picks a character, up/down the team in team games
  A       ready
  B       un-ready, then leave; seat 1 cannot leave, its B goes back

Seat 1 always plays, as the old start server menu had it. The choices
become cl_localPlayers, model/headmodel and teampref in UI_StartMatch.

=======================================================================
*/

#include "ui_local.h"

#define PANEL_Y			84
#define PANEL_H			320
#define PANEL_GAP		10
#define PANEL_HEADER_H	30
#define PORTRAIT_SIZE		112

typedef struct {
	menuframework_s	menu;
	qboolean		ready[MAX_SPLITVIEW];
} playerSelectMenu_t;

static playerSelectMenu_t	s_players;

/*
=================
Players_AllReady
=================
*/
static qboolean Players_AllReady( void ) {
	int seat;

	for ( seat = 0; seat < UI_MaxSplitView(); seat++ ) {
		if ( ( uiMatch.joined & ( 1 << seat ) ) && !s_players.ready[seat] ) {
			return qfalse;
		}
	}
	return qtrue;
}

/*
=================
Players_DrawPanel
=================
*/
static void Players_DrawPanel( int seat, float x, float w ) {
	const float	*seatColor = CG_HudSeatColor( seat );
	const char	*name;
	char		upper[MAX_QPATH];
	qhandle_t	icon;
	vec4_t		teamColor;
	float		cx = x + w * 0.5f;
	float		y = PANEL_Y;
	int			count;

	UI_DrawPanel( x, y, w, PANEL_H, ( uiMatch.joined & ( 1 << seat ) ) ? seatColor : NULL );
	CG_FillRect( x, y, w, PANEL_HEADER_H, seatColor );
	UI_DrawProportionalString( cx, y + 2, va( "P%d", seat + 1 ), UI_CENTER | UI_DROPSHADOW, colorWhite );

	if ( !( uiMatch.joined & ( 1 << seat ) ) ) {
		UI_DrawProportionalString( cx, y + 150, "PRESS", UI_CENTER | UI_SMALLFONT | UI_PULSE | UI_DROPSHADOW, (float *)uiColorDim );
		UI_DrawProportionalString( cx, y + 172, "START", UI_CENTER | UI_SMALLFONT | UI_PULSE | UI_DROPSHADOW, (float *)uiColorDim );
		return;
	}

	count = UI_NumCharacters();
	name = UI_CharacterName( uiMatch.character[seat] );
	icon = UI_CharacterIcon( uiMatch.character[seat] );

	// portrait
	y += PANEL_HEADER_H + 16;
	CG_FillRect( cx - PORTRAIT_SIZE / 2, y, PORTRAIT_SIZE, PORTRAIT_SIZE, colorBlack );
	if ( icon ) {
		CG_DrawPic( cx - PORTRAIT_SIZE / 2, y, PORTRAIT_SIZE, PORTRAIT_SIZE, icon );
	}
	CG_DrawRect( cx - PORTRAIT_SIZE / 2 - 3, y - 3, PORTRAIT_SIZE + 6, PORTRAIT_SIZE + 6, 3, seatColor );

	if ( !s_players.ready[seat] && count > 1 ) {
		UI_DrawProportionalString( x + 4, y + PORTRAIT_SIZE / 2 - 14, "<", UI_LEFT | UI_DROPSHADOW, (float *)uiColorFocus );
		UI_DrawProportionalString( x + w - 4, y + PORTRAIT_SIZE / 2 - 14, ">", UI_RIGHT | UI_DROPSHADOW, (float *)uiColorFocus );
	}

	// name
	y += PORTRAIT_SIZE + 12;
	Q_strncpyz( upper, name ? name : "NO CHARACTERS", sizeof( upper ) );
	Q_strupr( upper );
	UI_DrawString( cx, y, upper, UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW, colorWhite );

	// team
	y += 30;
	if ( uiMatch.mode == UI_MODE_TEAM ) {
		if ( uiMatch.team[seat] == TEAM_BLUE ) {
			Vector4Set( teamColor, 0.2f, 0.4f, 1.0f, 1.0f );
		} else {
			Vector4Set( teamColor, 0.95f, 0.2f, 0.2f, 1.0f );
		}
		CG_FillRect( x + 10, y, w - 20, 26, teamColor );
		UI_DrawString( cx, y + 5, uiMatch.team[seat] == TEAM_BLUE ? "BLUE TEAM" : "RED TEAM",
			UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW, colorWhite );
		if ( !s_players.ready[seat] ) {
			UI_DrawString( cx, y + 30, "UP/DOWN: TEAM", UI_CENTER | UI_SMALLFONT, (float *)uiColorDim );
		}
	}

	// ready state
	y = PANEL_Y + PANEL_H - 50;
	if ( s_players.ready[seat] ) {
		CG_FillRect( x + 3, y, w - 6, 40, uiColorFocus );
		UI_DrawProportionalString( cx, y + 6, "READY", UI_CENTER, colorBlack );
	} else {
		UI_DrawString( cx, y + 12, "A: READY", UI_CENTER | UI_SMALLFONT, (float *)uiColorDim );
	}
}

/*
=================
Players_Draw
=================
*/
static void Players_Draw( void ) {
	int		seat, seats = UI_MaxSplitView();
	float	w = ( 600.0f - ( seats - 1 ) * PANEL_GAP ) / seats;

	UI_DrawMenuTitle( "PLAYERS" );

	for ( seat = 0; seat < seats; seat++ ) {
		Players_DrawPanel( seat, 20 + seat * ( w + PANEL_GAP ), w );
	}

	if ( Players_AllReady() ) {
		UI_DrawProportionalString( 320, PANEL_Y + PANEL_H + 6, "PRESS START", UI_CENTER | UI_PULSE | UI_DROPSHADOW, (float *)uiColorFocus );
	}

	UI_DrawHints( "START: JOIN     STICK: CHARACTER     A: READY     B: BACK" );
}

/*
=================
Players_Key
=================
*/
static sfxHandle_t Players_Key( int key ) {
	padAction_t	action;
	int			seat, bit, count;

	action = UI_PadAction( key, &seat );
	if ( action == PAD_NONE || seat >= UI_MaxSplitView() ) {
		return 0;
	}

	bit = 1 << seat;
	count = UI_NumCharacters();

	if ( !( uiMatch.joined & bit ) ) {
		if ( action == PAD_START || action == PAD_ACCEPT ) {
			uiMatch.joined |= bit;
			s_players.ready[seat] = qfalse;
			return menu_in_sound;
		}
		return 0;
	}

	switch ( action ) {
	case PAD_LEFT:
	case PAD_RIGHT:
		if ( s_players.ready[seat] || count < 2 ) {
			return 0;
		}
		uiMatch.character[seat] = ( uiMatch.character[seat] + count + ( action == PAD_LEFT ? -1 : 1 ) ) % count;
		return menu_move_sound;

	case PAD_UP:
	case PAD_DOWN:
		if ( s_players.ready[seat] || uiMatch.mode != UI_MODE_TEAM ) {
			return 0;
		}
		uiMatch.team[seat] = ( uiMatch.team[seat] == TEAM_BLUE ) ? TEAM_RED : TEAM_BLUE;
		return menu_move_sound;

	case PAD_ACCEPT:
		if ( s_players.ready[seat] ) {
			return 0;
		}
		s_players.ready[seat] = qtrue;
		return menu_in_sound;

	case PAD_START:
		s_players.ready[seat] = qtrue;
		if ( Players_AllReady() ) {
			UI_MatchSave();
			UI_StageMenu();
			return 0;
		}
		return menu_in_sound;

	case PAD_BACK:
		if ( s_players.ready[seat] ) {
			s_players.ready[seat] = qfalse;
			return menu_out_sound;
		}
		if ( seat != 0 ) {
			uiMatch.joined &= ~bit;
			return menu_out_sound;
		}
		UI_MatchSave();
		UI_PopMenu();
		return 0;

	default:
		return 0;
	}
}

/*
=================
UI_PlayerSelectMenu
=================
*/
void UI_PlayerSelectMenu( void ) {
	memset( &s_players, 0, sizeof( s_players ) );
	s_players.menu.draw = Players_Draw;
	s_players.menu.key = Players_Key;
	s_players.menu.fullscreen = qtrue;

	UI_PushMenu( &s_players.menu );
}
