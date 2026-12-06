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

TITLE SCREEN

UIMENU_MAIN. Any pad's START leads to the Rules screen. If the last game
ended with an error, the message is shown first and any button clears it.

Art: "menu/title" (a 512x256 logo) replaces the text title when present.

=======================================================================
*/

#include "ui_local.h"

#define TITLE_TEXT		"NEWGAME"

typedef struct {
	menuframework_s	menu;
	qhandle_t		logo;
	char			errorMessage[1024];
} titleMenu_t;

static titleMenu_t	s_title;

/*
=================
MainMenu_Cache
=================
*/
void MainMenu_Cache( void ) {
	s_title.logo = trap_R_RegisterShaderNoMip( "menu/title" );
}

// Which build is running: drawn small on the title screen, and found in the
// QVM by tools/wii/stage_card.sh, which prints it before copying. game/Makefile
// recompiles this file on every build so the stamp is the last build's time.
#define BUILD_STAMP		"NEWGAME BUILD " __DATE__ " " __TIME__

/*
=================
Title_Draw
=================
*/
static void Title_Draw( void ) {
	// "BUILD Dec  6 2026 19:38:12", without the search prefix
	UI_DrawString( 632, 458, BUILD_STAMP + 8, UI_RIGHT | UI_SMALLFONT, (float *)uiColorDim );

	if ( s_title.logo ) {
		CG_DrawPic( 64, 56, 512, 256, s_title.logo );
	} else {
		UI_DrawBigString( 320, 120, TITLE_TEXT, 2.0f, UI_CENTER | UI_DROPSHADOW, uiColorText );
	}

	if ( s_title.errorMessage[0] ) {
		UI_DrawPanel( 60, 300, 520, 120, colorRed );
		UI_DrawProportionalString_AutoWrapped( 320, 316, 480, 22, s_title.errorMessage,
			UI_CENTER | UI_SMALLFONT | UI_DROPSHADOW, colorWhite );
		UI_DrawHints( "PRESS ANY BUTTON" );
		return;
	}

	UI_DrawProportionalString( 320, 340, "PRESS START", UI_CENTER | UI_PULSE | UI_DROPSHADOW, (float *)uiColorFocus );
}

/*
=================
Title_Key
=================
*/
static sfxHandle_t Title_Key( int key ) {
	padAction_t action = UI_PadAction( key, NULL );

	if ( s_title.errorMessage[0] ) {
		if ( action == PAD_NONE ) {
			return 0;
		}
		s_title.errorMessage[0] = '\0';
		trap_Cvar_Set( "com_errorMessage", "" );
		return menu_out_sound;
	}

	if ( action == PAD_START || action == PAD_ACCEPT ) {
		UI_MatchLoad();
		UI_RulesMenu();
	}
	return 0;
}

/*
=================
UI_TitleMenu

Puts the title screen at the bottom of the menu stack without touching a
running game (used after a match).
=================
*/
void UI_TitleMenu( void ) {
	memset( &s_title.menu, 0, sizeof( s_title.menu ) );
	s_title.errorMessage[0] = '\0';
	s_title.menu.draw = Title_Draw;
	s_title.menu.key = Title_Key;
	s_title.menu.fullscreen = qtrue;

	MainMenu_Cache();

	uis.menusp = 0;
	UI_PushMenu( &s_title.menu );
}

/*
=================
UI_MainMenu

UIMENU_MAIN: the engine asks for this when there is no game.
=================
*/
void UI_MainMenu( void ) {
	CG_KillServer();

	UI_TitleMenu();
	trap_Cvar_VariableStringBuffer( "com_errorMessage", s_title.errorMessage, sizeof( s_title.errorMessage ) );
}
