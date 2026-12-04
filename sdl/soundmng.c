#include	"compiler.h"
#include	"parts.h"
#include	"soundmng.h"
#include	"sound.h"
#if defined(VERMOUTH_LIB)
#include	"vermouth.h"

MIDIMOD vermouth_module = NULL;
#endif


#define	NSNDBUF				2

typedef struct {
	BOOL	opened;
	int		nsndbuf;
	int		samples;
	int		mul;				// device rate / mixing rate
	SINT16	last[2];
	SINT16	*buf[NSNDBUF];
} SOUNDMNG;

static	SOUNDMNG	soundmng;


// 11025/22050 Hz -> 44100 Hz, linear. (sdl12-compat always opens 44100 Hz and
// would convert with SDL2's floating point filter, which is slow)
static void upsample(SINT16 *dst, const SINT16 *src, int frames, int mul,
														SINT16 *last) {

	int		l, r, i;

	l = last[0];
	r = last[1];
	if (mul == 2) {
		while(frames--) {
			dst[0] = (SINT16)((l + src[0]) >> 1);
			dst[1] = (SINT16)((r + src[1]) >> 1);
			dst[2] = l = src[0];
			dst[3] = r = src[1];
			dst += 4;
			src += 2;
		}
	}
	else {
		while(frames--) {
			for (i=1; i<=mul; i++) {
				dst[0] = (SINT16)(l + ((src[0] - l) * i) / mul);
				dst[1] = (SINT16)(r + ((src[1] - r) * i) / mul);
				dst += 2;
			}
			l = src[0];
			r = src[1];
			src += 2;
		}
	}
	last[0] = (SINT16)l;
	last[1] = (SINT16)r;
}

static void sound_play_cb(void *userdata, BYTE *stream, int len) {

	int			length;
	SINT16		*dst;
const SINT32	*src;

	length = min(len / soundmng.mul, (int)(soundmng.samples * 2 * sizeof(SINT16)));
	dst = soundmng.buf[soundmng.nsndbuf];
	src = sound_pcmlock();
	if (src) {
		satuation_s16(dst, src, length);
		sound_pcmunlock(src);
	}
	else {
		ZeroMemory(dst, length);
	}
	if (soundmng.mul > 1) {
		upsample((SINT16 *)stream, dst, length / 4, soundmng.mul, soundmng.last);
	}
	else {
		CopyMemory(stream, dst, length);
	}
	if ((length * soundmng.mul) < len) {
		ZeroMemory(stream + (length * soundmng.mul), len - (length * soundmng.mul));
	}
	soundmng.nsndbuf = (soundmng.nsndbuf + 1) % NSNDBUF;
	(void)userdata;
}

UINT soundmng_create(UINT rate, UINT ms) {

	SDL_AudioSpec	fmt;
	UINT			s;
	UINT			samples;
	SINT16			*tmp;

	if (soundmng.opened) {
		goto smcre_err1;
	}
	if (SDL_InitSubSystem(SDL_INIT_AUDIO | SDL_INIT_TIMER) < 0) {
		fprintf(stderr, "Error: SDL_Init: %s\n", SDL_GetError());
		goto smcre_err1;
	}

	s = rate * ms / (NSNDBUF * 1000);
	samples = 1;
	while(s > samples) {
		samples <<= 1;
	}
	soundmng.nsndbuf = 0;
	soundmng.samples = samples;
	soundmng.mul = 1;
	if ((getenv("NP2_SND_NATIVE") == NULL) && (rate) && (rate < 44100) &&
		((44100 % rate) == 0) &&
		((samples * (44100 / rate)) <= 32768)) {	/* SDL_AudioSpec.samples is 16 bit */
		soundmng.mul = 44100 / rate;
	}
	soundmng.last[0] = 0;
	soundmng.last[1] = 0;
	for (s=0; s<NSNDBUF; s++) {
		tmp = (SINT16 *)_MALLOC(samples * 2 * sizeof(SINT16), "buf");
		if (tmp == NULL) {
			goto smcre_err2;
		}
		soundmng.buf[s] = tmp;
		ZeroMemory(tmp, samples * 2 * sizeof(SINT16));
	}

	ZeroMemory(&fmt, sizeof(fmt));
	fmt.freq = rate * soundmng.mul;
	fmt.format = AUDIO_S16SYS;
	fmt.channels = 2;
	fmt.samples = samples * soundmng.mul;
	fmt.callback = sound_play_cb;
	if (SDL_OpenAudio(&fmt, NULL) < 0) {
		fprintf(stderr, "Error: SDL_OpenAudio: %s\n", SDL_GetError());
		goto smcre_err2;			// (0 = no sound; FAILURE would be 1 sample)
	}
#if defined(VERMOUTH_LIB)
	vermouth_module = midimod_create(rate);
	midimod_loadall(vermouth_module);
#endif
	soundmng.opened = TRUE;
	return(samples);

smcre_err2:
	for (s=0; s<NSNDBUF; s++) {
		tmp = soundmng.buf[s];
		soundmng.buf[s] = NULL;
		if (tmp) {
			_MFREE(tmp);
		}
	}

smcre_err1:
	return(0);
}

void soundmng_destroy(void) {

	int		i;
	SINT16	*tmp;

	if (soundmng.opened) {
		soundmng.opened = FALSE;
		SDL_PauseAudio(1);
		SDL_CloseAudio();
		for (i=0; i<NSNDBUF; i++) {
			tmp = soundmng.buf[i];
			soundmng.buf[i] = NULL;
			_MFREE(tmp);
		}
#if defined(VERMOUTH_LIB)
		midimod_destroy(vermouth_module);
		vermouth_module = NULL;
#endif
	}
}

void soundmng_play(void) {

	if (soundmng.opened) {
		SDL_PauseAudio(0);
	}
}

void soundmng_stop(void) {

	if (soundmng.opened) {
		SDL_PauseAudio(1);
	}
}


// ----

void soundmng_initialize(void) {
}

void soundmng_deinitialize(void) {

	soundmng_destroy();
}

