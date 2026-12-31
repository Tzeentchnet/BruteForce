#ifndef BRUTEFORCE_MENU_H
#define BRUTEFORCE_MENU_H

/* The process's exit code when the player restarts the game from the menu.
 * tools/launcher.py (RESTART_CODE) starts it again with the saved settings. */
#define BRUTEFORCE_RESTART_CODE 75

/* Puts the options menu in the game's window: Escape, or the controller buttons
 * of the "Options menu buttons" option, opens it. The launcher names the
 * settings file in BRUTEFORCE_SETTINGS; without it there is no menu. Call before
 * the window starts. Returns 0 when the menu cannot be registered. */
int bruteforce_menu_install(void);

#endif
