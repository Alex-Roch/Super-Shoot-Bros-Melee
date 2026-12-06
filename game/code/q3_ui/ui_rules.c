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

RULES

Mode, frag limit, time limit, bot count and bot skill. Up/down picks a
row, left/right changes it, START (or A on NEXT) goes on to Players.
Maps to g_gametype, fraglimit, timelimit and addbot in UI_StartMatch.

=======================================================================
*/

#include "ui_local.h"

#define RULES_X			100
#define RULES_W			440
#define RULES_Y			96
#define RULES_ROW_H		46

typedef enum {
	RULE_MODE,
	RULE_FRAGS,
	RULE_TIME,
	RULE_BOTS,
	RULE_SKILL,
	RULE_NEXT,
	NUM_RULES
} ruleRow_t;

static const char *ruleNames[NUM_RULES] = {
	"MODE",
	"FRAG LIMIT",
	"TIME LIMIT",
	"BOTS",
	"BOT SKILL",
	"NEXT"
};

static const char *modeNames[UI_NUM_MODES] = {
	"FREE FOR ALL",
	"TEAMS"
};

static const char *skillNames[5] = {
	"VERY EASY",
	"EASY",
	"NORMAL",
	"HARD",
	"VERY HARD"
};

static const int fragLimits[] = { 0, 5, 10, 15, 20, 25, 30, 50 };
static const int timeLimits[] = { 0, 3, 5, 10, 15, 20, 30 };

typedef struct {
	menuframework_s	menu;
	int				cursor;
} rulesMenu_t;

static rulesMenu_t	s_rules;

/*
=================
Rules_Step

Moves value to the next or previous entry of a list, picking the nearest
entry first if a cvar held something off the list.
=================
*/
static int Rules_Step( const int *list, int count, int value, int dir ) {
	int i, best = 0;

	for ( i = 1; i < count; i++ ) {
		if ( abs( list[i] - value ) < abs( list[best] - value ) ) {
			best = i;
		}
	}
	if ( list[best] == value ) {
		best = ( best + count + dir ) % count;
	}
	return list[best];
}

/*
=================
Rules_RowEnabled
=================
*/
static qboolean Rules_RowEnabled( int row ) {
	return !( row == RULE_SKILL && uiMatch.bots == 0 );
}

/*
=================
Rules_Value
=================
*/
static const char *Rules_Value( int row ) {
	switch ( row ) {
	case RULE_MODE:
		return modeNames[uiMatch.mode];
	case RULE_FRAGS:
		return uiMatch.fraglimit ? va( "%d", uiMatch.fraglimit ) : "NONE";
	case RULE_TIME:
		return uiMatch.timelimit ? va( "%d MIN", uiMatch.timelimit ) : "NONE";
	case RULE_BOTS:
		return uiMatch.bots ? va( "%d", uiMatch.bots ) : "NONE";
	case RULE_SKILL:
		return skillNames[uiMatch.botSkill - 1];
	default:
		return "";
	}
}

/*
=================
Rules_Change
=================
*/
static void Rules_Change( int row, int dir ) {
	switch ( row ) {
	case RULE_MODE:
		uiMatch.mode = ( uiMatch.mode + UI_NUM_MODES + dir ) % UI_NUM_MODES;
		break;
	case RULE_FRAGS:
		uiMatch.fraglimit = Rules_Step( fragLimits, ARRAY_LEN( fragLimits ), uiMatch.fraglimit, dir );
		break;
	case RULE_TIME:
		uiMatch.timelimit = Rules_Step( timeLimits, ARRAY_LEN( timeLimits ), uiMatch.timelimit, dir );
		break;
	case RULE_BOTS:
		uiMatch.bots = ( uiMatch.bots + UI_MAX_BOTS + 1 + dir ) % ( UI_MAX_BOTS + 1 );
		break;
	case RULE_SKILL:
		uiMatch.botSkill = ( uiMatch.botSkill - 1 + 5 + dir ) % 5 + 1;
		break;
	default:
		break;
	}
}

/*
=================
Rules_Draw
=================
*/
static void Rules_Draw( void ) {
	const float	*color;
	int			row, y;

	UI_DrawMenuTitle( "RULES" );

	for ( row = 0; row < RULE_NEXT; row++ ) {
		y = RULES_Y + row * RULES_ROW_H;

		if ( !Rules_RowEnabled( row ) ) {
			color = uiColorDim;
		} else if ( row == s_rules.cursor ) {
			color = uiColorFocus;
		} else {
			color = uiColorText;
		}

		UI_DrawPanel( RULES_X, y, RULES_W, RULES_ROW_H - 6, NULL );
		if ( row == s_rules.cursor ) {
			UI_DrawFocusBar( RULES_X, y, RULES_W, RULES_ROW_H - 6 );
			UI_DrawProportionalString( RULES_X + RULES_W - 216, y + 7, "<", UI_LEFT | UI_DROPSHADOW, (float *)color );
			UI_DrawProportionalString( RULES_X + RULES_W - 16, y + 7, ">", UI_RIGHT | UI_DROPSHADOW, (float *)color );
		}

		UI_DrawProportionalString( RULES_X + 18, y + 7, ruleNames[row], UI_LEFT | UI_DROPSHADOW, (float *)color );
		UI_DrawProportionalString( RULES_X + RULES_W - 116, y + 7, Rules_Value( row ), UI_CENTER | UI_DROPSHADOW, (float *)color );
	}

	// NEXT button
	y = RULES_Y + RULE_NEXT * RULES_ROW_H + 16;
	UI_DrawPanel( 220, y, 200, RULES_ROW_H - 6, s_rules.cursor == RULE_NEXT ? uiColorFocus : NULL );
	UI_DrawProportionalString( 320, y + 7, ruleNames[RULE_NEXT], UI_CENTER | UI_DROPSHADOW,
		(float *)( s_rules.cursor == RULE_NEXT ? uiColorFocus : uiColorText ) );

	if ( !uiMatch.fraglimit && !uiMatch.timelimit ) {
		UI_DrawString( 320, 420, "NO LIMIT: THE MATCH ENDS FROM THE PAUSE MENU", UI_CENTER | UI_SMALLFONT, (float *)uiColorDim );
	}

	UI_DrawHints( "UP/DOWN: CHOOSE     LEFT/RIGHT: CHANGE     START: NEXT     B: BACK" );
}

/*
=================
Rules_Next
=================
*/
static void Rules_Next( void ) {
	UI_MatchSave();
	UI_PlayerSelectMenu();
}

/*
=================
Rules_Key
=================
*/
static sfxHandle_t Rules_Key( int key ) {
	padAction_t action = UI_PadAction( key, NULL );

	switch ( action ) {
	case PAD_UP:
		do {
			s_rules.cursor = ( s_rules.cursor + NUM_RULES - 1 ) % NUM_RULES;
		} while ( !Rules_RowEnabled( s_rules.cursor ) );
		return menu_move_sound;

	case PAD_DOWN:
		do {
			s_rules.cursor = ( s_rules.cursor + 1 ) % NUM_RULES;
		} while ( !Rules_RowEnabled( s_rules.cursor ) );
		return menu_move_sound;

	case PAD_LEFT:
	case PAD_RIGHT:
		if ( s_rules.cursor == RULE_NEXT ) {
			return 0;
		}
		Rules_Change( s_rules.cursor, action == PAD_LEFT ? -1 : 1 );
		return menu_move_sound;

	case PAD_ACCEPT:
		if ( s_rules.cursor != RULE_NEXT ) {
			Rules_Change( s_rules.cursor, 1 );
			return menu_move_sound;
		}
		Rules_Next();
		return 0;

	case PAD_START:
		Rules_Next();
		return 0;

	case PAD_BACK:
		UI_MatchSave();
		UI_PopMenu();
		return 0;

	default:
		return 0;
	}
}

/*
=================
UI_RulesMenu
=================
*/
void UI_RulesMenu( void ) {
	memset( &s_rules, 0, sizeof( s_rules ) );
	s_rules.menu.draw = Rules_Draw;
	s_rules.menu.key = Rules_Key;
	s_rules.menu.fullscreen = qtrue;

	UI_PushMenu( &s_rules.menu );
}
