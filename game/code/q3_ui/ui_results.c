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

RESULTS

UIMENU_POSTGAME, opened by the cgame a few seconds into the intermission
(CG_CheckResultsMenu). Shows the placings, then offers the next step:
play the same match again, back to the Players screen, or quit.

The standings are copied when the screen opens; the server sends the final
scores to everyone when the intermission starts.

=======================================================================
*/

#include "ui_local.h"

#define RESULTS_X			60
#define RESULTS_W			520
#define RESULTS_ROW_H		26
#define RESULTS_BOTTOM		384
#define RESULTS_INPUT_DELAY	600		// msec before a button counts, so held fire does not skip the screen

typedef enum {
	RESULTS_AGAIN,
	RESULTS_PLAYERS,
	RESULTS_QUIT,
	RESULTS_NUM_ACTIONS
} resultsAction_t;

static const char *resultsActionNames[RESULTS_NUM_ACTIONS] = {
	"PLAY AGAIN",
	"PLAYERS",
	"QUIT"
};

typedef struct {
	char		name[MAX_QPATH];
	int			score;
	int			place;
	int			team;
	int			seat;		// local seat, -1 for bots and other players
	qhandle_t	icon;
} resultRow_t;

typedef struct {
	menuframework_s	menu;
	int				gametype;
	int				teamScores[2];
	int				numRows;
	resultRow_t		rows[MAX_CLIENTS];
	int				cursor;
	int				openTime;
} resultsMenu_t;

static resultsMenu_t	s_results;

/*
=================
Results_Capture
=================
*/
static void Results_Capture( void ) {
	resultRow_t		*row;
	playerInfo_t	*pi;
	score_t			*score;
	int				i, seat;

	s_results.gametype = cgs.gametype;
	s_results.teamScores[0] = cg.teamScores[0];
	s_results.teamScores[1] = cg.teamScores[1];
	s_results.numRows = 0;

	// cg.scores comes sorted by score from the server
	for ( i = 0; i < cg.numScores && s_results.numRows < MAX_CLIENTS; i++ ) {
		score = &cg.scores[i];
		if ( score->playerNum < 0 || score->playerNum >= MAX_CLIENTS ) {
			continue;
		}
		pi = &cgs.playerinfo[score->playerNum];
		if ( score->team == TEAM_SPECTATOR ) {
			continue;
		}

		row = &s_results.rows[s_results.numRows];
		Q_strncpyz( row->name, pi->name, sizeof( row->name ) );
		row->score = score->score;
		row->team = score->team;
		row->icon = pi->modelIcon;
		row->seat = -1;
		for ( seat = 0; seat < CG_MaxSplitView(); seat++ ) {
			if ( cg.localPlayers[seat].playerNum == score->playerNum ) {
				row->seat = seat;
				break;
			}
		}

		// equal scores share a place
		if ( s_results.numRows > 0 && s_results.rows[s_results.numRows - 1].score == row->score ) {
			row->place = s_results.rows[s_results.numRows - 1].place;
		} else {
			row->place = s_results.numRows + 1;
		}

		s_results.numRows++;
	}
}

/*
=================
Results_PlaceColor
=================
*/
static const float *Results_PlaceColor( int place ) {
	static const vec4_t gold = { 1.0f, 0.8f, 0.2f, 1.0f };
	static const vec4_t silver = { 0.8f, 0.85f, 0.9f, 1.0f };
	static const vec4_t bronze = { 0.85f, 0.55f, 0.3f, 1.0f };

	switch ( place ) {
	case 1: return gold;
	case 2: return silver;
	case 3: return bronze;
	default: return uiColorDim;
	}
}

/*
=================
Results_Draw
=================
*/
static void Results_Draw( void ) {
	const resultRow_t	*row;
	vec4_t				tab;
	const char			*headline;
	float				rowH;
	int					i, y, top;

	UI_DrawMenuTitle( "RESULTS" );

	top = 80;
	if ( s_results.gametype >= GT_TEAM ) {
		int red = s_results.teamScores[0], blue = s_results.teamScores[1];

		if ( red > blue ) {
			headline = va( "RED WINS  %d - %d", red, blue );
		} else if ( blue > red ) {
			headline = va( "BLUE WINS  %d - %d", blue, red );
		} else {
			headline = va( "DRAW  %d - %d", red, blue );
		}
		UI_DrawProportionalString( 320, top, headline, UI_CENTER | UI_DROPSHADOW, (float *)uiColorFocus );
		top += 36;
	} else if ( s_results.numRows > 0 ) {
		UI_DrawProportionalString( 320, top, va( "%s WINS", s_results.rows[0].name ), UI_CENTER | UI_DROPSHADOW, (float *)uiColorFocus );
		top += 36;
	}

	rowH = RESULTS_ROW_H;
	if ( s_results.numRows > 0 && top + rowH * s_results.numRows > RESULTS_BOTTOM ) {
		rowH = (float)( RESULTS_BOTTOM - top ) / s_results.numRows;
	}

	for ( i = 0; i < s_results.numRows; i++ ) {
		row = &s_results.rows[i];
		y = top + i * rowH;

		UI_DrawPanel( RESULTS_X, y, RESULTS_W, rowH - 2, NULL );

		// tab: team colour in team games, seat colour for local players
		if ( s_results.gametype >= GT_TEAM ) {
			if ( row->team == TEAM_BLUE ) {
				Vector4Set( tab, 0.2f, 0.4f, 1.0f, 1.0f );
			} else {
				Vector4Set( tab, 0.95f, 0.2f, 0.2f, 1.0f );
			}
			CG_FillRect( RESULTS_X, y, 8, rowH - 2, tab );
		} else if ( row->seat >= 0 ) {
			CG_FillRect( RESULTS_X, y, 8, rowH - 2, CG_HudSeatColor( row->seat ) );
		}

		UI_DrawString( RESULTS_X + 40, y + ( rowH - 18 ) / 2, va( "%d", row->place ),
			UI_RIGHT | UI_SMALLFONT | UI_DROPSHADOW, (float *)Results_PlaceColor( row->place ) );
		if ( row->icon ) {
			CG_DrawPic( RESULTS_X + 50, y + 1, rowH - 4, rowH - 4, row->icon );
		}
		UI_DrawString( RESULTS_X + 56 + rowH, y + ( rowH - 18 ) / 2, row->name,
			UI_LEFT | UI_SMALLFONT | UI_DROPSHADOW, colorWhite );
		if ( row->seat >= 0 ) {
			UI_DrawString( RESULTS_X + RESULTS_W - 110, y + ( rowH - 18 ) / 2, va( "P%d", row->seat + 1 ),
				UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW, (float *)CG_HudSeatColor( row->seat ) );
		}
		UI_DrawString( RESULTS_X + RESULTS_W - 16, y + ( rowH - 18 ) / 2, va( "%d", row->score ),
			UI_RIGHT | UI_SMALLFONT | UI_DROPSHADOW, colorWhite );
	}

	// next step
	for ( i = 0; i < RESULTS_NUM_ACTIONS; i++ ) {
		int x = 70 + i * 170;

		UI_DrawPanel( x, 396, 160, 38, i == s_results.cursor ? uiColorFocus : NULL );
		UI_DrawProportionalString( x + 80, 402, resultsActionNames[i], UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW,
			(float *)( i == s_results.cursor ? uiColorFocus : uiColorText ) );
	}

	UI_DrawHints( "LEFT/RIGHT: CHOOSE     A: SELECT" );
}

/*
=================
Results_Key
=================
*/
static sfxHandle_t Results_Key( int key ) {
	padAction_t action = UI_PadAction( key, NULL );

	if ( uis.realtime < s_results.openTime + RESULTS_INPUT_DELAY ) {
		return 0;
	}

	switch ( action ) {
	case PAD_LEFT:
		s_results.cursor = ( s_results.cursor + RESULTS_NUM_ACTIONS - 1 ) % RESULTS_NUM_ACTIONS;
		return menu_move_sound;

	case PAD_RIGHT:
		s_results.cursor = ( s_results.cursor + 1 ) % RESULTS_NUM_ACTIONS;
		return menu_move_sound;

	case PAD_ACCEPT:
	case PAD_START:
		switch ( s_results.cursor ) {
		case RESULTS_AGAIN:
			UI_ForceMenuOff();
			trap_Cmd_ExecuteText( EXEC_INSERT, "map_restart 0\n" );
			break;
		case RESULTS_QUIT:
			UI_ForceMenuOff();
			trap_Cmd_ExecuteText( EXEC_INSERT, "disconnect\n" );
			break;
		case RESULTS_PLAYERS:
		default:
			UI_ReturnToSetup();
			break;
		}
		return 0;

	default:
		return 0;
	}
}

/*
=================
UI_ResultsMenu
=================
*/
void UI_ResultsMenu( void ) {
	memset( &s_results, 0, sizeof( s_results ) );
	s_results.menu.draw = Results_Draw;
	s_results.menu.key = Results_Key;
	s_results.menu.fullscreen = qtrue;
	s_results.cursor = RESULTS_PLAYERS;
	s_results.openTime = uis.realtime;

	Results_Capture();

	uis.menusp = 0;
	UI_PushMenu( &s_results.menu );
}
