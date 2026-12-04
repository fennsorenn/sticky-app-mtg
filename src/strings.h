/* UI strings, language chosen at build time (make APP_LANG=de|en, decision D8). */
#ifndef MTG_STRINGS_H
#define MTG_STRINGS_H

#ifdef APP_LANG_DE
#define S_PLAYER_PREFIX "S"
#define S_PLAYERS "Spieler"
#define S_START_LIFE "Startleben"
#define S_SEATING4 "Sitzordnung bei 4"
#define S_NEW_GAME "Neues Spiel"
#define S_MENU "Menü"
#define S_DONE "Fertig"
#define S_BACK "Zurück"
#define S_LIFE "Leben"
#define S_POISON "Gift"
#define S_TAX "Steuer"
#define S_SPEED "Tempo"
#define S_ENERGY "Energie"
#define S_EXPERIENCE "Erfahrung"
#define S_RAD "Strahlung"
#define S_MONARCH "Monarch"
#define S_INITIATIVE "Initiative"
#define S_COMMANDER "Kommandeur"
#define S_CMD_DAMAGE "Kommandeurschaden"
#define S_OUT "RAUS"
#else
#define S_PLAYER_PREFIX "P"
#define S_PLAYERS "Players"
#define S_START_LIFE "Starting life"
#define S_SEATING4 "Seating for 4"
#define S_NEW_GAME "New game"
#define S_MENU "Menu"
#define S_DONE "Done"
#define S_BACK "Back"
#define S_LIFE "Life"
#define S_POISON "Poison"
#define S_TAX "Tax"
#define S_SPEED "Speed"
#define S_ENERGY "Energy"
#define S_EXPERIENCE "Experience"
#define S_RAD "Rad"
#define S_MONARCH "Monarch"
#define S_INITIATIVE "Initiative"
#define S_COMMANDER "Commander"
#define S_CMD_DAMAGE "Commander damage"
#define S_OUT "OUT"
#endif

#endif /* MTG_STRINGS_H */
