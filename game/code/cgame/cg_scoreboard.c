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
// cg_scoreboard -- draw the scoreboard on top of the game screen
#include "cg_local.h"

#ifndef MISSIONPACK_HUD

// The scoreboard, restyled for four-seat splitscreen (FEATURE_PLAN item 4a):
// one flat panel per viewport with place, portrait, name and score per row.
// Ping and time are left out: every player is on this console or a bot.
// Rows of players sitting at this console carry their seat's colour on the
// left, as their HUD panels do.

#define SB_X				56
#define SB_W				528
#define SB_TOP				104
#define SB_BOTTOM			420		// the HUD panels start below this
#define SB_NORMAL_HEIGHT	44		// row height when everyone fits
#define SB_MIN_HEIGHT		26		// rows shrink to this before players are left out
#define SB_TAB_W			10
#define SB_TEXT_SCALE		0.55f	// of 48 virtual pixels, UI_NOSCALE

static qboolean localPlayer; // true if local player has been displayed

/*
=================
CG_ScoreboardSeat

The splitscreen seat this player is sitting in, or -1.
=================
*/
static int CG_ScoreboardSeat( int playerNum ) {
	int i;

	for ( i = 0; i < CG_MaxSplitView(); i++ ) {
		if ( cg.localPlayers[i].playerNum == playerNum ) {
			return i;
		}
	}
	return -1;
}

/*
=================
CG_DrawPlayerScore
=================
*/
static void CG_DrawPlayerScore( int y, score_t *score, int place, float fade, int lineHeight, int rowIndex ) {
	char		string[64];
	vec3_t		headAngles;
	vec4_t		rowColor, textColor, tabColor;
	playerInfo_t	*pi;
	float		scale, iconSize, textY;
	int			seat, x;

	if ( score->playerNum < 0 || score->playerNum >= cgs.maxplayers ) {
		Com_Printf( "Bad score->playerNum: %i\n", score->playerNum );
		return;
	}

	pi = &cgs.playerinfo[score->playerNum];
	seat = CG_ScoreboardSeat( score->playerNum );
	if ( cg.cur_ps && score->playerNum == cg.cur_ps->playerNum ) {
		localPlayer = qtrue;
	}

	scale = SB_TEXT_SCALE * lineHeight / SB_NORMAL_HEIGHT;
	iconSize = lineHeight - 6;
	textY = y + lineHeight / 2;

	// row background, a little lighter on every other row and for this viewport's player
	if ( cg.cur_ps && score->playerNum == cg.cur_ps->playerNum ) {
		Vector4Set( rowColor, 0.22f, 0.22f, 0.26f, 0.8f * fade );
	} else if ( rowIndex & 1 ) {
		Vector4Set( rowColor, 0.1f, 0.1f, 0.13f, 0.65f * fade );
	} else {
		Vector4Set( rowColor, 0.04f, 0.04f, 0.06f, 0.65f * fade );
	}
	CG_FillRect( SB_X, y, SB_W, lineHeight - 2, rowColor );

	// seat colour tab for players at this console
	if ( seat >= 0 ) {
		Vector4Copy( CG_HudSeatColor( seat ), tabColor );
		tabColor[3] = fade;
		CG_FillRect( SB_X, y, SB_TAB_W, lineHeight - 2, tabColor );
	}

	Vector4Set( textColor, 1, 1, 1, fade );
	x = SB_X + SB_TAB_W + 8;

	// place
	if ( place > 0 ) {
		Com_sprintf( string, sizeof( string ), "%i", place );
		CG_DrawStringExt( x + 36, textY, string, UI_RIGHT|UI_VA_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, textColor, scale, 0, 2 );
	}
	x += 44;

	// portrait (2D icon unless cg_draw3dIcons is set), with the flag carried over it
	VectorClear( headAngles );
	headAngles[YAW] = 180;
	CG_DrawHead( x, y + 2, iconSize, iconSize, score->playerNum, headAngles );
	if ( pi->powerups & ( 1 << PW_NEUTRALFLAG ) ) {
		CG_DrawFlagModel( x + iconSize / 2, y + 2 + iconSize / 2, iconSize / 2, iconSize / 2, TEAM_FREE, qtrue );
	} else if ( pi->powerups & ( 1 << PW_REDFLAG ) ) {
		CG_DrawFlagModel( x + iconSize / 2, y + 2 + iconSize / 2, iconSize / 2, iconSize / 2, TEAM_RED, qtrue );
	} else if ( pi->powerups & ( 1 << PW_BLUEFLAG ) ) {
		CG_DrawFlagModel( x + iconSize / 2, y + 2 + iconSize / 2, iconSize / 2, iconSize / 2, TEAM_BLUE, qtrue );
	}
	x += iconSize + 10;

	// name, and the ready marker during intermission
	CG_DrawStringExt( x, textY, pi->name, UI_LEFT|UI_VA_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, textColor, scale, 16, 2 );
	if ( Com_ClientListContains( &cg.readyPlayers, score->playerNum ) ) {
		CG_DrawStringExt( SB_X + SB_W - 110, textY, "READY", UI_RIGHT|UI_VA_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE|UI_FORCECOLOR, colorGreen, scale * 0.8f, 0, 2 );
	}

	// score
	if ( score->ping == -1 ) {
		Q_strncpyz( string, "...", sizeof( string ) );
	} else if ( pi->team == TEAM_SPECTATOR ) {
		Q_strncpyz( string, "SPECT", sizeof( string ) );
	} else {
		Com_sprintf( string, sizeof( string ), "%i", score->score );
	}
	CG_DrawStringExt( SB_X + SB_W - 12, textY, string, UI_RIGHT|UI_VA_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, textColor, scale, 0, 2 );
}

/*
=================
CG_TeamScoreboard

Rows for one team (or all players in free for all), in score order, with
places that share a number when scores tie.
=================
*/
static int CG_TeamScoreboard( int y, team_t team, float fade, int maxPlayers, int lineHeight, qboolean numbered ) {
	int		i;
	score_t	*score;
	int		count, place, lastScore;
	playerInfo_t	*pi;

	count = 0;
	place = 0;
	lastScore = 0;
	for ( i = 0 ; i < cg.numScores && count < maxPlayers ; i++ ) {
		score = &cg.scores[i];
		pi = &cgs.playerinfo[ score->playerNum ];

		if ( team != pi->team ) {
			continue;
		}

		if ( count == 0 || score->score != lastScore ) {
			place = count + 1;
		}
		lastScore = score->score;

		CG_DrawPlayerScore( y + lineHeight * count, score, numbered ? place : 0, fade, lineHeight, count );

		count++;
	}

	return count;
}

/*
=================
CG_TeamHeader

A strip in the team's colour with its name and score above its rows.
=================
*/
static int CG_TeamHeader( int y, team_t team, float fade ) {
	vec4_t	color;
	int		h = 26;

	if ( team == TEAM_RED ) {
		Vector4Set( color, 0.75f, 0.1f, 0.1f, 0.8f * fade );
	} else {
		Vector4Set( color, 0.1f, 0.2f, 0.8f, 0.8f * fade );
	}
	CG_FillRect( SB_X, y, SB_W, h, color );

	Vector4Set( color, 1, 1, 1, fade );
	CG_DrawStringExt( SB_X + 12, y + h / 2, team == TEAM_RED ? "RED" : "BLUE",
		UI_LEFT|UI_VA_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, color, 0.4f, 0, 2 );
	CG_DrawStringExt( SB_X + SB_W - 12, y + h / 2, va( "%i", cg.teamScores[ team == TEAM_RED ? 0 : 1 ] ),
		UI_RIGHT|UI_VA_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, color, 0.4f, 0, 2 );

	return h + 2;
}

/*
=================
CG_DrawScoreboard

Draw the normal in-game scoreboard
=================
*/
qboolean CG_DrawOldScoreboard( void ) {
	int		y, i, n;
	float	fade;
	float	*fadeColor;
	char	*s;
	int		maxPlayers, players;
	int		lineHeight;
	team_t	first, second;

	CG_SetScreenPlacement(PLACE_CENTER, PLACE_CENTER);

	// don't draw amuthing if the menu or console is up
	if ( cg_paused.integer ) {
		return qfalse;
	}

	if ( cgs.gametype == GT_SINGLE_PLAYER && cg.cur_lc && cg.cur_lc->predictedPlayerState.pm_type == PM_INTERMISSION ) {
		return qfalse;
	}

	// don't draw scoreboard during death while warmup up
	if ( cg.warmup && cg.cur_lc && !cg.cur_lc->showScores ) {
		return qfalse;
	}

	if ( !cg.cur_lc || cg.cur_lc->showScores || cg.cur_lc->predictedPlayerState.pm_type == PM_DEAD ||
		 cg.cur_lc->predictedPlayerState.pm_type == PM_INTERMISSION ) {
		fade = 1.0;
		fadeColor = colorWhite;
	} else {
		fadeColor = CG_FadeColor( cg.cur_lc->scoreFadeTime, FADE_TIME );
		
		if ( !fadeColor ) {
			// next time scoreboard comes up, don't print killer
			cg.cur_lc->killerName[0] = 0;
			return qfalse;
		}
		fade = fadeColor[3];
	}

	// fragged by ... line
	if ( cg.cur_lc && cg.cur_lc->killerName[0] ) {
		s = va("Fragged by %s", cg.cur_lc->killerName );
		CG_DrawStringExt( SCREEN_WIDTH / 2, 34, s, UI_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, fadeColor, 0.5f, 0, 2 );
	}

	// current place, or which team leads
	if ( cgs.gametype < GT_TEAM) {
		if (cg.cur_ps && cg.cur_ps->persistant[PERS_TEAM] != TEAM_SPECTATOR ) {
			s = va("%s place with %i",
				CG_PlaceString( cg.cur_ps->persistant[PERS_RANK] + 1 ),
				cg.cur_ps->persistant[PERS_SCORE] );
			CG_DrawStringExt( SCREEN_WIDTH / 2, 64, s, UI_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, fadeColor, 0.65f, 0, 2 );
		}
	} else {
		if ( cg.teamScores[0] == cg.teamScores[1] ) {
			s = va("Teams are tied at %i", cg.teamScores[0] );
		} else if ( cg.teamScores[0] >= cg.teamScores[1] ) {
			s = va("Red leads %i to %i",cg.teamScores[0], cg.teamScores[1] );
		} else {
			s = va("Blue leads %i to %i",cg.teamScores[1], cg.teamScores[0] );
		}
		CG_DrawStringExt( SCREEN_WIDTH / 2, 64, s, UI_CENTER|UI_DROPSHADOW|UI_BIGFONT|UI_NOSCALE, fadeColor, 0.65f, 0, 2 );
	}

	// full-size rows when everyone fits, otherwise shrink them to fit (a
	// quadrant shows this at half size, so they cannot get much smaller)
	players = cg.numScores + ( cgs.gametype >= GT_TEAM ? 2 : 0 );
	lineHeight = SB_NORMAL_HEIGHT;
	if ( players > 0 && players * lineHeight > SB_BOTTOM - SB_TOP ) {
		lineHeight = ( SB_BOTTOM - SB_TOP ) / players;
		if ( lineHeight < SB_MIN_HEIGHT ) {
			lineHeight = SB_MIN_HEIGHT;
		}
	}
	maxPlayers = ( SB_BOTTOM - SB_TOP ) / lineHeight;

	localPlayer = qfalse;
	y = SB_TOP;

	if ( cgs.gametype >= GT_TEAM ) {
		// leading team first
		if ( cg.teamScores[0] >= cg.teamScores[1] ) {
			first = TEAM_RED;
			second = TEAM_BLUE;
		} else {
			first = TEAM_BLUE;
			second = TEAM_RED;
		}
		y += CG_TeamHeader( y, first, fade );
		n = CG_TeamScoreboard( y, first, fade, maxPlayers, lineHeight, qfalse );
		y += n * lineHeight + 4;
		maxPlayers -= n + 1;

		y += CG_TeamHeader( y, second, fade );
		n = CG_TeamScoreboard( y, second, fade, maxPlayers, lineHeight, qfalse );
		y += n * lineHeight + 4;
		maxPlayers -= n + 1;
	} else {
		n = CG_TeamScoreboard( y, TEAM_FREE, fade, maxPlayers, lineHeight, qtrue );
		y += n * lineHeight + 4;
		maxPlayers -= n;
	}
	n = CG_TeamScoreboard( y, TEAM_SPECTATOR, fade, maxPlayers, lineHeight, qfalse );
	y += n * lineHeight;

	if (cg.cur_ps && !localPlayer) {
		// this viewport's player did not fit: draw them at the bottom
		for ( i = 0 ; i < cg.numScores ; i++ ) {
			if ( cg.scores[i].playerNum == cg.cur_ps->playerNum ) {
				CG_DrawPlayerScore( SB_BOTTOM - lineHeight, &cg.scores[i], 0, fade, lineHeight, 0 );
				break;
			}
		}
	}

	return qtrue;
}

#endif // !MISSIONPACK_HUD

//================================================================================

static void CG_CenterGiantLine( float y, const char *string ) {
	CG_DrawString( 320, y, string, UI_CENTER|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
}

/*
=================
CG_DrawTourneyScoreboard

Draw the oversize scoreboard for tournements
=================
*/
void CG_DrawTourneyScoreboard( void ) {
	const char		*s;
	vec4_t			color;
	int				min, tens, ones;
	playerInfo_t	*pi;
	int				y;
	int				i;

	CG_SetScreenPlacement(PLACE_CENTER, PLACE_CENTER);

	// request more scores regularly
	if ( cg.scoresRequestTime + 2000 < cg.time ) {
		cg.scoresRequestTime = cg.time;
		trap_SendClientCommand( "score" );
	}

	// draw the dialog background
	color[0] = color[1] = color[2] = 0;
	color[3] = 1;
	CG_SetScreenPlacement(PLACE_STRETCH, PLACE_STRETCH);
	CG_FillRect( 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, color );
	CG_PopScreenPlacement();

	// print the mesage of the day
	s = CG_ConfigString( CS_MOTD );
	if ( !s[0] ) {
		s = "Scoreboard";
	}

	// print optional title
	CG_CenterGiantLine( 8, s );

	// print server time
	ones = cg.time / 1000;
	min = ones / 60;
	ones %= 60;
	tens = ones / 10;
	ones %= 10;
	s = va("%i:%i%i", min, tens, ones );

	CG_CenterGiantLine( 64, s );


	// print the two scores

	y = 160;
	if ( cgs.gametype >= GT_TEAM ) {
		//
		// teamplay scoreboard
		//
		CG_DrawString( 8, y, "Red Team", UI_LEFT|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
		s = va("%i", cg.teamScores[0] );
		CG_DrawString( 632, y, s, UI_RIGHT|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
		
		y += GIANTCHAR_HEIGHT + 16;

		CG_DrawString( 8, y, "Blue Team", UI_LEFT|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
		s = va("%i", cg.teamScores[1] );
		CG_DrawString( 632, y, s, UI_RIGHT|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
	} else if ( cgs.gametype == GT_TOURNAMENT ) {
		//
		// tournament scoreboard
		//
		for ( i = 0 ; i < MAX_CLIENTS ; i++ ) {
			pi = &cgs.playerinfo[i];
			if ( !pi->infoValid ) {
				continue;
			}
			if ( pi->team != TEAM_FREE ) {
				continue;
			}

			CG_DrawString( 8, y, pi->name, UI_LEFT|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
			s = va("%i", pi->score );
			CG_DrawString( 632, y, s, UI_RIGHT|UI_DROPSHADOW|UI_GIANTFONT|UI_NOSCALE, NULL );
			y += GIANTCHAR_HEIGHT + 16;
		}
	} else {
		//
		// free for all scoreboard (players sorted by score)
		//
		int style, gap;

		style = UI_GIANTFONT;
		gap = GIANTCHAR_HEIGHT + 16;

		// use smaller font if not all players fit
		if ( cg.numScores > ( SCREEN_HEIGHT - y ) / gap ) {
			style = UI_BIGFONT;
			gap = BIGCHAR_HEIGHT + 4;
		}

		for ( i = 0 ; i < cg.numScores; i++ ) {
			pi = &cgs.playerinfo[ cg.scores[i].playerNum ];
			if ( !pi->infoValid ) {
				continue;
			}
			if ( pi->team != TEAM_FREE ) {
				continue;
			}

			CG_DrawString( 8, y, pi->name, UI_LEFT|UI_DROPSHADOW|UI_NOSCALE|style, NULL );
			s = va("%i", pi->score );
			CG_DrawString( 632, y, s, UI_RIGHT|UI_DROPSHADOW|UI_NOSCALE|style, NULL );
			y += gap;

			if ( y >= SCREEN_HEIGHT ) {
				break;
			}
		}
	}


}

