/* UI strings, language chosen at build time (make APP_LANG=de|en, decision D8). */
#ifndef MTG_STRINGS_H
#define MTG_STRINGS_H

#ifdef APP_LANG_DE
#define S_PLAYER_PREFIX "S"
#define S_PLAYERS "Spieler"
#define S_START_LIFE "Startleben"
#define S_NEW_GAME "Neues Spiel"
#define S_MENU "Menü"
#define S_DONE "Fertig"
#define S_BACK "Zurück"
#define S_LIFE "Leben"
#define S_POISON "Gift"
#define S_COMMANDER_FROM "Kommandeur von"
#define S_OUT "RAUS"
#else
#define S_PLAYER_PREFIX "P"
#define S_PLAYERS "Players"
#define S_START_LIFE "Starting life"
#define S_NEW_GAME "New game"
#define S_MENU "Menu"
#define S_DONE "Done"
#define S_BACK "Back"
#define S_LIFE "Life"
#define S_POISON "Poison"
#define S_COMMANDER_FROM "Commander from"
#define S_OUT "OUT"
#endif

#endif /* MTG_STRINGS_H */
