#include "compiler.h"
// #include <sys/time.h>
// #include <signal.h>
// #include <unistd.h>
#include	"strres.h"
#include	"np2.h"
#include	"dosio.h"
#include	"commng.h"
#include	"fontmng.h"
#include	"inputmng.h"
#include	"mousemng.h"
#include	"scrnmng.h"
#include	"soundmng.h"
#include	"sysmng.h"
#include	"taskmng.h"
#include	"sdlkbd.h"
#include	"ini.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"scrndraw.h"
#include	"s98.h"
#include	"diskdrv.h"
#include	"fddfile.h"
#include	"sxsi.h"
#include	"timing.h"
#include	"keystat.h"
#include	"vramhdl.h"
#include	"menubase.h"
#include	"sysmenu.h"


NP2OSCFG np2oscfg = {
	0,			/* NOWAIT */
	0,			/* DRAW_SKIP */
	0,			/* F12KEY */

	{ COMPORT_MIDI, 0, 0x3e, 19200, "", "", "", "" },	/* mpu */

	0,			/* resume */
	0,			/* jastsnd */

	{ "", "" }, 		/* MIDIDEV */
	0,			/* MIDIWAIT */

	KEY_KEY106,	/* KEYBOARD */
};
static	UINT		framecnt;
static	UINT		waitcnt;
static	UINT		framemax = 1;
static	char		datadir[MAX_PATH] = "./";


static void usage(const char *progname) {

	printf("Usage: %s [options] [HDD1 [HDD2]] [CD] [FDD1 [FDD2 [FDD3 [FDD4]]]]\n", progname);
	printf("\t--help   [-h]       : print this message\n");
	printf("\t--cd FILE           : CD image (iso/cue/bin)\n");
	printf("\tHDDn: hard disk image ending in .hdi, .thd or .nhd, for this session\n");
	printf("\tCD: CD image ending in .iso or .cue\n");
	printf("\tFDDn: floppy image (d88/fdi/hdm/xdf/...) inserted at start\n");
}


// ---- resume

static void getstatfilename(char *path, const char *ext, int size) {

	file_cpyname(path, datadir, size);
	file_cutext(path);
	file_catname(path, "np2sdl.", size);
	file_catname(path, ext, size);
}

static int flagsave(const char *ext) {

	int		ret;
	char	path[MAX_PATH];

	getstatfilename(path, ext, sizeof(path));
	ret = statsave_save(path);
	if (ret) {
		file_delete(path);
	}
	return(ret);
}

static void flagdelete(const char *ext) {

	char	path[MAX_PATH];

	getstatfilename(path, ext, sizeof(path));
	file_delete(path);
}

static int flagload(const char *ext, const char *title, BOOL force) {

	int		ret;
	int		id;
	char	path[MAX_PATH];
	char	buf[1024];
	char	buf2[1024 + 256];

	getstatfilename(path, ext, sizeof(path));
	id = DID_YES;
	ret = statsave_check(path, buf, sizeof(buf));
	if (ret & (~STATFLAG_DISKCHG)) {
		menumbox("Couldn't restart", title, MBOX_OK | MBOX_ICONSTOP);
		id = DID_NO;
	}
	else if ((!force) && (ret & STATFLAG_DISKCHG)) {
		SPRINTF(buf2, "Conflict!\n\n%s\nContinue?", buf);
		id = menumbox(buf2, title, MBOX_YESNOCAN | MBOX_ICONQUESTION);
	}
	if (id == DID_YES) {
		statsave_load(path);
	}
	return(id);
}


// ---- proc

#define	framereset(cnt)		framecnt = 0

static void processwait(UINT cnt) {

	if (timing_getcount() >= cnt) {
		timing_setcount(0);
		framereset(cnt);
	}
	else {
		taskmng_sleep(1);
	}
}

// ---- benchmark hook (only active when NP2_BENCH_FRAMES is set)
//  NP2_BENCH_FRAMES=N    run exactly N emulated frames as fast as possible, then exit
//  NP2_BENCH_DRAW=K      draw every K-th frame (default 1; 0 = never draw)
//  NP2_BENCH_START=F     report the speed of frames F..N separately (default 0)
//  NP2_BENCH_KEYS="F:text;F:text"  type text (a-z 0-9 space . \ and | = Enter) from frame F
//  NP2_BENCH_SHOT="F,F"  write the emulated screen to bench_F.bmp at the end of frame F
//  NP2_BENCH_MARK="F,F"  print elapsed time at frame F
#include	<sys/time.h>
#include	<signal.h>
#include	<ucontext.h>
#include	"scrnbmp.h"

//  NP2_BENCH_NOFLIP=1    draw into the SDL surface but do not present it (SDL_Flip)
//  NP2_BENCH_PROF=file   SIGPROF PC sampler (1 kHz CPU time) -> "offset count" lines,
//                        offsets relative to __executable_start (symbolize with addr2line)
#define	BENCH_PROF_MAX	65536
extern char __executable_start[];
static UINT32 *bench_prof_pc;
static UINT32 *bench_prof_cnt;
static UINT bench_prof_lost;

static void bench_prof_handler(int sig, siginfo_t *si, void *ctx) {
	ucontext_t *uc = (ucontext_t *)ctx;
	UINT32 pc = (UINT32)uc->uc_mcontext.arm_pc;
	UINT h = ((pc >> 2) * 2654435761U) >> 16;
	UINT i;
	for (i=0; i<64; i++) {
		UINT k = (h + i) & (BENCH_PROF_MAX - 1);
		if (bench_prof_pc[k] == pc) { bench_prof_cnt[k]++; return; }
		if (bench_prof_pc[k] == 0) { bench_prof_pc[k] = pc; bench_prof_cnt[k] = 1; return; }
	}
	bench_prof_lost++;
}

static void bench_prof_start(void) {
	struct sigaction sa;
	struct itimerval it;
	bench_prof_pc = (UINT32 *)calloc(BENCH_PROF_MAX, 4);
	bench_prof_cnt = (UINT32 *)calloc(BENCH_PROF_MAX, 4);
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = bench_prof_handler;
	sa.sa_flags = SA_SIGINFO | SA_RESTART;
	sigaction(SIGPROF, &sa, NULL);
	it.it_interval.tv_sec = 0;
	it.it_interval.tv_usec = 1000;
	it.it_value = it.it_interval;
	setitimer(ITIMER_PROF, &it, NULL);
}

static void bench_prof_stop(const char *file) {
	struct itimerval it;
	FILE *fp;
	UINT i;
	memset(&it, 0, sizeof(it));
	setitimer(ITIMER_PROF, &it, NULL);
	fp = fopen(file, "w");
	if (fp == NULL) return;
	fprintf(fp, "# base %p lost %u\n", (void *)__executable_start, bench_prof_lost);
	{
		FILE *mp = fopen("/proc/self/maps", "r");
		char line[512];
		while((mp) && (fgets(line, sizeof(line), mp))) {
			fprintf(fp, "#map %s", line);
		}
		if (mp) fclose(mp);
	}
	for (i=0; i<BENCH_PROF_MAX; i++) {
		if (bench_prof_pc[i]) {
			fprintf(fp, "%x %u\n", bench_prof_pc[i] - (UINT32)__executable_start, bench_prof_cnt[i]);
		}
	}
	fclose(fp);
}

extern int		scrnmng_bench_timing;
extern double	scrnmng_bench_flip_time;
extern UINT		scrnmng_bench_flip_count;

static double bench_now(void) {
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return(tv.tv_sec + tv.tv_usec / 1000000.0);
}

static REG8 bench_key(char c) {
	static const char row1[] = "1234567890";
	static const char rowq[] = "qwertyuiop";
	static const char rowa[] = "asdfghjkl";
	static const char rowz[] = "zxcvbnm";
	const char *p;
	if ((p = strchr(row1, c)) != NULL) return((REG8)(0x01 + (p - row1)));
	if ((p = strchr(rowq, c)) != NULL) return((REG8)(0x10 + (p - rowq)));
	if ((p = strchr(rowa, c)) != NULL) return((REG8)(0x1d + (p - rowa)));
	if ((p = strchr(rowz, c)) != NULL) return((REG8)(0x29 + (p - rowz)));
	switch(c) {
		case ' ': return(0x34);
		case '.': return(0x31);
		case '\\': return(0x0d);
		case '|': return(0x1c);
		case '-': return(0x0b);
	}
	return(0xff);
}

static BOOL bench_inlist(const char *list, UINT f) {
	const char *p = list;
	if (p == NULL) return(FALSE);
	while(*p) {
		if ((UINT)strtoul(p, NULL, 10) == f) return(TRUE);
		p = strchr(p, ',');
		if (p == NULL) break;
		p++;
	}
	return(FALSE);
}

// named keys in braces: {esc} {ret} {spc} {n0}..{n9} {up} {dn} {lt} {rt} {f1}..{f10} {bs} {tab} {~} = no key (pause)
static REG8 bench_namedkey(const char *n, int len) {
	static const char *names[] = {"esc","ret","spc","up","dn","lt","rt","bs","tab","~",
		"n0","n1","n2","n3","n4","n5","n6","n7","n8","n9",
		"f1","f2","f3","f4","f5","f6","f7","f8","f9","f10","shift","ctrl","grph","y","n", NULL};
	static const REG8 codes[] = {0x00,0x1c,0x34,0x3a,0x3d,0x3b,0x3c,0x0e,0x0f,0xfe,
		0x4e,0x4a,0x4b,0x4c,0x46,0x47,0x48,0x42,0x43,0x44,
		0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6a,0x6b,0x70,0x74,0x73,0x15,0x2d};
	int i;
	for (i=0; names[i]; i++) {
		if (((int)strlen(names[i]) == len) && (!memcmp(names[i], n, len))) return(codes[i]);
	}
	return(0xff);
}

static void bench_keys(const char *keys, UINT f) {
	// each key: down at F + P*i, up at F + P*i + P/2  (P = NP2_BENCH_KEYP, default 6)
	const char *p = keys;
	UINT per = 6;
	if (getenv("NP2_BENCH_KEYP")) per = (UINT)strtoul(getenv("NP2_BENCH_KEYP"), NULL, 10);
	while((p != NULL) && (*p)) {
		UINT start = (UINT)strtoul(p, NULL, 10);
		const char *t = strchr(p, ':');
		UINT i, n;
		if (t == NULL) break;
		t++;
		for (i=0, n=0; t[i] && (t[i] != ';'); i++, n++) {
			REG8 k;
			if (t[i] == '{') {
				const char *e = strchr(t + i, '}');
				if (e == NULL) break;
				k = bench_namedkey(t + i + 1, (int)(e - (t + i + 1)));
				i = (UINT)(e - t);
			}
			else {
				k = bench_key(t[i]);
			}
			if ((k == 0xff) || (k == 0xfe)) continue;
			if (f == start + n * per) keystat_senddata(k);
			if (f == start + n * per + per / 2) keystat_senddata((REG8)(k | 0x80));
		}
		p = strchr(t, ';');
		if (p) p++;
	}
}

//  NP2_BENCH_DISK="F:drv:file;..."  at frame F insert file into drive drv (1-4, 0 = CD); file "-" ejects
static void bench_disk(const char *list, UINT f) {
	const char *p = list;
	while((p != NULL) && (*p)) {
		UINT at = (UINT)strtoul(p, NULL, 10);
		const char *t = strchr(p, ':');
		const char *e;
		char name[MAX_PATH];
		UINT drv;
		if (t == NULL) break;
		drv = (UINT)strtoul(t + 1, NULL, 10);
		t = strchr(t + 1, ':');
		if (t == NULL) break;
		t++;
		e = strchr(t, ';');
		if (e == NULL) e = t + strlen(t);
		if ((e - t) >= (int)sizeof(name)) break;
		memcpy(name, t, e - t);
		name[e - t] = '\0';
#if defined(SUPPORT_IDEIO)
		if ((at == f) && (drv == 0)) {		// drive 0: the CD drive
			diskdrv_setcd((strcmp(name, "-")) ? name : NULL);
			printf("NP2_BENCH: frame %u CD <- %s\n", f, name);
		}
#endif
		if ((at == f) && (drv >= 1) && (drv <= 4)) {
			diskdrv_setfdd((REG8)(drv - 1), (strcmp(name, "-")) ? name : NULL, 0);
			printf("NP2_BENCH: frame %u drive %u <- %s\n", f, drv, name);
		}
		p = (*e) ? e + 1 : NULL;
	}
}

//  NP2_BENCH_MOUSE="F:dx,dy;F:L;F:l"  at frame F move the mouse relatively / left button down (L) / up (l)
static void bench_mouse(const char *list, UINT f) {
	const char *p = list;
	while((p != NULL) && (*p)) {
		UINT at = (UINT)strtoul(p, NULL, 10);
		const char *t = strchr(p, ':');
		if (t == NULL) break;
		t++;
		if (at == f) {
			if ((*t == 'L') || (*t == 'l')) {
				SDL_MouseButtonEvent b;
				memset(&b, 0, sizeof(b));
				b.button = SDL_BUTTON_LEFT;
				b.state = (*t == 'L') ? SDL_PRESSED : SDL_RELEASED;
				mousemng_buttonevent(&b);
			}
			else {
				SDL_MouseMotionEvent m;
				const char *c = strchr(t, ',');
				memset(&m, 0, sizeof(m));
				m.xrel = (Sint16)strtol(t, NULL, 10);
				m.yrel = (c) ? (Sint16)strtol(c + 1, NULL, 10) : 0;
				mousemng_onmove(&m);
			}
		}
		p = strchr(t, ';');
		if (p) p++;
	}
}

//  NP2_BENCH_REALTIME=1   run with the normal (s_NOWAIT=0, auto skip) timing of the main
//                         loop, i.e. what a user sees: report emulated frames per second
static UINT bench_rt_drawn;
static void bench_realtime_frame(void) {
	for (;;) {
		if (!waitcnt) {
			UINT cnt;
			bench_rt_drawn += (framecnt == 0);
			pccore_exec(framecnt == 0);
			framecnt++;
			cnt = timing_getcount();
			if (framecnt > cnt) {
				waitcnt = framecnt;
				if (framemax > 1) {
					framemax--;
				}
			}
			else if (framecnt >= framemax) {
				if (framemax < 12) {
					framemax++;
				}
				if (cnt >= 12) {
					timing_reset();
				}
				else {
					timing_setcount(cnt - framecnt);
				}
				framereset(0);
			}
			return;
		}
		else {
			processwait(waitcnt);
			waitcnt = framecnt;
		}
	}
}

static void bench_run(UINT frames) {
	const char *e;
	UINT draw = 1, start = 0, f;
	const char *keys = getenv("NP2_BENCH_KEYS");
	const char *shot = getenv("NP2_BENCH_SHOT");
	const char *mark = getenv("NP2_BENCH_MARK");
	double t0, ts = 0, t;
	int nopoll = (getenv("NP2_BENCH_NOPOLL") != NULL);	// skip SDL event polling (test only)
	int realtime = (getenv("NP2_BENCH_REALTIME") != NULL);	// normal timing + auto frame skip
	if ((e = getenv("NP2_BENCH_DRAW")) != NULL) draw = (UINT)strtoul(e, NULL, 10);
	if ((e = getenv("NP2_BENCH_START")) != NULL) start = (UINT)strtoul(e, NULL, 10);
	//  NP2_BENCH_LOAD=file    restore an emulator state (statsave) before frame 0
	//  NP2_BENCH_SAVE=F:file  save the emulator state at the end of frame F
	if ((e = getenv("NP2_BENCH_LOAD")) != NULL) {
		if (statsave_load(e) != SUCCESS) {
			printf("NP2_BENCH: statsave_load(%s) failed\n", e);
		}
	}
	scrnmng_bench_timing = (getenv("NP2_BENCH_NOFLIP") != NULL) ? 2 : 1;
	t0 = bench_now();
	if (start == 0) ts = t0;
	for (f=0; f<frames; f++) {
		if (f == start) {
			ts = bench_now();
			if (getenv("NP2_BENCH_PROF")) bench_prof_start();
		}
		if (!nopoll) taskmng_rol();
		bench_keys(keys, f);
		bench_mouse(getenv("NP2_BENCH_MOUSE"), f);
		bench_disk(getenv("NP2_BENCH_DISK"), f);
		if (!realtime) {
			pccore_exec((draw != 0) && ((f % draw) == 0));
		}
		else {
			bench_realtime_frame();
		}
		if (bench_inlist(shot, f)) {
			SCRNBMP bmp = scrnbmp();
			if (bmp) {
				char name[64];
				FILEH fh;
				sprintf(name, "bench_%u.bmp", f);
				fh = file_create(name);
				if (fh != FILEH_INVALID) {
					file_write(fh, bmp->ptr, bmp->size);
					file_close(fh);
				}
				_MFREE(bmp);
			}
			if (getenv("NP2_BENCH_SURFSHOT")) {		// also the host screen surface
				char name[64];
				sprintf(name, "surf_%u.bmp", f);
				SDL_SaveBMP(SDL_GetVideoSurface(), name);
			}
		}
		if (((e = getenv("NP2_BENCH_SAVE")) != NULL) && ((UINT)strtoul(e, NULL, 10) == f) && strchr(e, ':')) {
			int r = statsave_save(strchr(e, ':') + 1);
			printf("NP2_BENCH: state saved at frame %u (%d)\n", f, r);
		}
		if (bench_inlist(mark, f)) {
			printf("NP2_BENCH mark frame %u: %.3f s  CS:IP %04x:%04x\n", f, bench_now() - t0, CPU_CS, CPU_IP);
			fflush(stdout);
		}
	}
	t = bench_now();
	if (getenv("NP2_BENCH_PROF")) bench_prof_stop(getenv("NP2_BENCH_PROF"));
	printf("NP2_BENCH flips %u: %.3f s in SDL_Flip\n", scrnmng_bench_flip_count, scrnmng_bench_flip_time);
	printf("NP2_BENCH total: %u frames in %.3f s = %.2f fps\n", frames, t - t0, frames / (t - t0));
	if (realtime) {
		printf("NP2_BENCH realtime: %u of %u frames drawn\n", bench_rt_drawn, frames);
	}
	if (start) {
		printf("NP2_BENCH measured: frames %u..%u in %.3f s = %.2f fps\n", start, frames, t - ts, (frames - start) / (t - ts));
	}
	fflush(stdout);
}

// ---- hard disks from the command line: for this session only, like a CD

static	const char	*hddarg[2] = {NULL, NULL};
static	char		hddcfg[2][MAX_PATH];		// what np2.cfg says

static BOOL ishddimage(const char *path) {

const char	*ext;

	ext = file_getext(path);
	return((!milstr_cmp(ext, str_hdi)) || (!milstr_cmp(ext, str_thd)) ||
			(!milstr_cmp(ext, str_nhd)));
}

static void hddarg_set(void) {

	int		i;

	for (i=0; i<2; i++) {
		if (hddarg[i]) {
			file_cpyname(hddcfg[i], np2cfg.sasihdd[i], sizeof(hddcfg[i]));
			file_cpyname(np2cfg.sasihdd[i], hddarg[i], sizeof(np2cfg.sasihdd[i]));
		}
	}
}

static BOOL hddready(const char *path) {

const OEMCHAR	*fname;
	REG8		drv;

	for (drv=0; drv<2; drv++) {			// a bad first image leaves its drive to the second
		fname = sxsi_getfilename(drv);
		if ((fname) && (!strcmp(fname, path))) {
			return(TRUE);
		}
	}
	return(FALSE);
}

// before np2.cfg is written: keep its own entry, unless the menu changed it
static void hddarg_restore(void) {

	int		i;

	for (i=0; i<2; i++) {
		if ((hddarg[i]) && (!strcmp(np2cfg.sasihdd[i], hddarg[i]))) {
			file_cpyname(np2cfg.sasihdd[i], hddcfg[i], sizeof(np2cfg.sasihdd[i]));
		}
	}
}


int SDL_main(int argc, char **argv) {

	int		pos;
	char	*p;
	int		id;
	/* NetWalker: floppy images from the command line (like the Win32 port) */
	const char	*fddarg[4] = {NULL, NULL, NULL, NULL};
	int		nfdd = 0;
	int		nhdd = 0;

	pos = 1;
	while(pos < argc) {
		p = argv[pos++];
		if ((!milstr_cmp(p, "-h")) || (!milstr_cmp(p, "--help"))) {
			usage(argv[0]);
			goto np2main_err1;
		}
#if defined(SUPPORT_IDEIO)
		else if ((!milstr_cmp(p, "--cd")) && (pos < argc)) {
			diskdrv_readycd(argv[pos++]);
		}
		else if ((p[0] != '-') &&
				((!milstr_cmp(file_getext(p), "iso")) ||
				(!milstr_cmp(file_getext(p), "cue")))) {
			diskdrv_readycd(p);
		}
#endif
		else if ((p[0] != '-') && (ishddimage(p))) {
			if (nhdd >= 2) {
				printf("too many hard disk images: %s\n", p);
				goto np2main_err1;
			}
			hddarg[nhdd++] = p;
		}
		else if ((p[0] != '-') && (nfdd < 4)) {
			fddarg[nfdd++] = p;
		}
		else {
			printf("error command: %s\n", p);
			goto np2main_err1;
		}
	}

	dosio_init();
	file_setcd(datadir);
	initload();
	hddarg_set();

	TRACEINIT();

	if (fontmng_init() != SUCCESS) {
		goto np2main_err2;
	}
	inputmng_init();
	keystat_initialize();

	if (sysmenu_create() != SUCCESS) {
		goto np2main_err3;
	}

	mousemng_initialize();

	scrnmng_initialize();
	if (scrnmng_create(FULLSCREEN_WIDTH, FULLSCREEN_HEIGHT) != SUCCESS) {
		goto np2main_err4;
	}

	sdlkbd_initialize();  // this must be after SDL_VIDEO initialized

	soundmng_initialize();
	commng_initialize();
	sysmng_initialize();
	taskmng_initialize();
	pccore_init();
	S98_init();

	mousemng_hidecursor();
	scrndraw_redraw();
	pccore_reset();

	if (np2oscfg.resume) {
		id = flagload(str_sav, str_resume, FALSE);
		if (id == DID_CANCEL) {
			goto np2main_err5;
		}
	}

	for (id=0; id<nhdd; id++) {
		printf("HDD%d: %s (%s)\n", id + 1, hddarg[id], hddready(hddarg[id]) ? "ready" : "cannot be used");
	}
#if defined(SUPPORT_IDEIO)
	if (diskdrv_getcd()[0]) {
		printf("CD: %s (%s)\n", diskdrv_getcd(),
					(sxsi_getfilename(0x02)) ? "ready" : "cannot be used");
	}
#endif
	for (id=0; id<nfdd; id++) {
		diskdrv_readyfdd((REG8)id, fddarg[id], 0);
		printf("FDD%d: %s (equip %02x, ready %d)\n", id + 1, fdd_diskname((REG8)id),
										fdc.equip, fdd_diskready((REG8)id));
	}
	fflush(stdout);

	if (getenv("NP2_BENCH_FRAMES") != NULL) {
		bench_run((UINT)strtoul(getenv("NP2_BENCH_FRAMES"), NULL, 10));
		taskmng_exit();
	}

	while(taskmng_isavail()) {
		taskmng_rol();
		if (np2oscfg.NOWAIT) {
			pccore_exec(framecnt == 0);
			if (np2oscfg.DRAW_SKIP) {			// nowait frame skip
				framecnt++;
				if (framecnt >= np2oscfg.DRAW_SKIP) {
					processwait(0);
				}
			}
			else {							// nowait auto skip
				framecnt = 1;
				if (timing_getcount()) {
					processwait(0);
				}
			}
		}
		else if (np2oscfg.DRAW_SKIP) {		// frame skip
			if (framecnt < np2oscfg.DRAW_SKIP) {
				pccore_exec(framecnt == 0);
				framecnt++;
			}
			else {
				processwait(np2oscfg.DRAW_SKIP);
			}
		}
		else {								// auto skip
			if (!waitcnt) {
				UINT cnt;
				pccore_exec(framecnt == 0);
				framecnt++;
				cnt = timing_getcount();
				if (framecnt > cnt) {
					waitcnt = framecnt;
					if (framemax > 1) {
						framemax--;
					}
				}
				else if (framecnt >= framemax) {
					if (framemax < 12) {
						framemax++;
					}
					if (cnt >= 12) {
						timing_reset();
					}
					else {
						timing_setcount(cnt - framecnt);
					}
					framereset(0);
				}
			}
			else {
				processwait(waitcnt);
				waitcnt = framecnt;
			}
		}
	}

	pccore_cfgupdate();
	if (np2oscfg.resume) {
		flagsave(str_sav);
	}
	else {
		flagdelete(str_sav);
	}
	pccore_term();
	S98_trash();
	soundmng_deinitialize();

	if (sys_updates	& (SYS_UPDATECFG | SYS_UPDATEOSCFG)) {
		hddarg_restore();
		initsave();
	}

	scrnmng_destroy();
	sysmenu_destroy();
	TRACETERM();
	SDL_Quit();
	dosio_term();
	return(SUCCESS);

np2main_err5:
	pccore_term();
	S98_trash();
	soundmng_deinitialize();

np2main_err4:
	scrnmng_destroy();

np2main_err3:
	sysmenu_destroy();

np2main_err2:
	TRACETERM();
	SDL_Quit();
	dosio_term();

np2main_err1:
	return(FAILURE);
}

