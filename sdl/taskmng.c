#include	"compiler.h"
// #include	<signal.h>
#include	"inputmng.h"
#include	"taskmng.h"
#include	"sdlkbd.h"
#include	"vramhdl.h"
#include	"menubase.h"
#include	"sysmenu.h"
#include	"mousemng.h"
#include	"scrnmng.h"
#include	<dirent.h>
#include	<fcntl.h>
#include	<unistd.h>
#include	<linux/input.h>


	BOOL	task_avail;


void sighandler(int signo) {

	(void)signo;
	task_avail = FALSE;
}


void taskmng_initialize(void) {

	task_avail = TRUE;
}

void taskmng_exit(void) {

	task_avail = FALSE;
}

/* NetWalker: the Star touch key (CAP1014, KEY_F24) opens/closes the menu
 * like F11. SDL 1.2 has no F24, so read the touch-key device directly.
 * Not under X, where the window manager owns the touch keys. */
static void menu_toggle(void) {

	if (menuvram == NULL) {
		sysmenu_menuopen(0, 0, 0);
	}
	else {
		menubase_close();
	}
}

static int touchkeys_open(void) {

	DIR		*d;
	struct dirent	*de;
	char	path[300], name[64];
	int		fd = -1;
	ssize_t	n;

	if (getenv("DISPLAY") || !(d = opendir("/sys/class/input"))) {
		return -1;
	}
	while (fd < 0 && (de = readdir(d)) != NULL) {
		if (strncmp(de->d_name, "event", 5)) {
			continue;
		}
		snprintf(path, sizeof(path), "/sys/class/input/%s/device/name", de->d_name);
		fd = open(path, O_RDONLY);
		if (fd < 0) {
			continue;
		}
		n = read(fd, name, sizeof(name) - 1);
		close(fd);
		fd = -1;
		if (n > 0 && !strncmp(name, "CAP1014", 7)) {
			snprintf(path, sizeof(path), "/dev/input/%s", de->d_name);
			fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		}
	}
	closedir(d);
	return fd;
}

static void touchkeys_poll(void) {

	static int	fd = -2;
	struct input_event	ev[8];
	ssize_t	n;
	int		i;

	if (fd == -2) {
		fd = touchkeys_open();
	}
	if (fd < 0) {
		return;
	}
	while ((n = read(fd, ev, sizeof(ev))) > 0) {
		for (i = 0; i < (int)(n / sizeof(ev[0])); i++) {
			if (ev[i].type == EV_KEY && ev[i].code == KEY_F24 && ev[i].value == 1) {
				menu_toggle();
			}
		}
	}
}

void taskmng_rol(void) {

	SDL_Event	e;

	if (task_avail) {
		touchkeys_poll();
	}
	if ((!task_avail) || (!SDL_PollEvent(&e))) {
		return;
	}
	switch(e.type) {
		case SDL_MOUSEMOTION:
			if (menuvram == NULL)
				mousemng_onmove(&e.motion);
			else {
				menubase_moving(e.motion.x, e.motion.y, 0);
				scrnmng_updatecursor();	/* NetWalker: redraw the software pointer */
			}
			break;

		case SDL_MOUSEBUTTONUP:
			if (menuvram == NULL) {
				if (e.button.button == SDL_BUTTON_MIDDLE)
					sysmenu_menuopen(0, e.button.x, e.button.y);
				else
					mousemng_buttonevent(&e.button);
			}
            else {
				switch (e.button.button) {
				case SDL_BUTTON_LEFT:
					menubase_moving(e.button.x, e.button.y, 2);
					break;
				case SDL_BUTTON_MIDDLE:
					menubase_close();
					break;
				}
			}
			break;

		case SDL_MOUSEBUTTONDOWN:
			if (menuvram == NULL)
				mousemng_buttonevent(&e.button);
            else {
				if (e.button.button == SDL_BUTTON_LEFT)
					menubase_moving(e.button.x, e.button.y, 1);
			}
			break;

		case SDL_KEYDOWN:
			if ((e.key.keysym.sym == SDLK_F11) && (e.key.keysym.mod & KMOD_CTRL)) {
				/* NetWalker: Ctrl+F11 = quit (np2.cfg is saved as with menu Exit) */
				taskmng_exit();
			}
			else if (e.key.keysym.sym == SDLK_F11) {
				menu_toggle();
			}
			else {
				sdlkbd_keydown(e.key.keysym.sym);
			}
			break;

		case SDL_KEYUP:
			sdlkbd_keyup(e.key.keysym.sym);
			break;

		case SDL_QUIT:
			task_avail = FALSE;
			break;
	}
}

BOOL taskmng_sleep(UINT32 tick) {

	UINT32	base;

	base = GETTICK();
	while((task_avail) && ((GETTICK() - base) < tick)) {
		taskmng_rol();
#ifndef WIN32
		usleep(960);
#else
		Sleep(1);
#endif
	}
	return(task_avail);
}

