#include	"compiler.h"
#include	<strings.h>
#include	"strres.h"
#include	"textfile.h"
#include	"dosio.h"
#include	"sysmng.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"sxsi.h"

// CD images: .iso, raw .bin and .cue (several FILEs, PREGAP, INDEX 00/01)

#define	CDFILE_MAX		99
#define	CDTRK_MAX		99

static const UINT8 cd001[7] = {0x01,'C','D','0','0','1',0x01};
static const UINT8 cdsync[12] = {0x00,0xff,0xff,0xff,0xff,0xff,
								0xff,0xff,0xff,0xff,0xff,0x00};

typedef struct {
	OEMCHAR	*path;
	UINT32	head;				// bytes before the first sector (WAVE header)
	UINT32	size;				// bytes of sector data
	UINT8	swap;				// 16bit big endian samples (MOTOROLA)
} CDFILE;

typedef struct {
	FILEH	fh;
	UINT	curfile;			// the file fh belongs to
	UINT	files;
	CDFILE	file[CDFILE_MAX];
	UINT	trks;
	_CDTRK	trk[CDTRK_MAX + 1];
} _CDINFO, *CDINFO;


// ---- read

static BRESULT selfile(CDINFO cdinfo, UINT num) {

	FILEH	fh;

	if (num == cdinfo->curfile) {
		return(SUCCESS);
	}
	if (num >= cdinfo->files) {
		return(FAILURE);
	}
	fh = file_open_rb(cdinfo->file[num].path);
	if (fh == FILEH_INVALID) {
		return(FAILURE);
	}
	file_close(cdinfo->fh);
	cdinfo->fh = fh;
	cdinfo->curfile = num;
	return(SUCCESS);
}

static CDTRK findtrk(CDINFO cdinfo, UINT32 pos) {

	UINT	i;

	if (pos >= cdinfo->trk[cdinfo->trks].start) {
		return(NULL);
	}
	for (i=cdinfo->trks; i--; ) {
		if (cdinfo->trk[i].start <= pos) {
			return(cdinfo->trk + i);
		}
	}
	return(NULL);
}

static UINT8 tobcd(UINT v) {

	return((UINT8)(((v / 10) << 4) + (v % 10)));
}

// reads one sector as 2352 bytes. Parts that the file does not have
// (sync, header, gaps) are made up; made-up EDC/ECC bytes are zero
static BRESULT readsec(CDINFO cdinfo, UINT32 pos, UINT8 *buf) {

	CDTRK	trk;
	CDFILE	*file;
	UINT32	num;
	long	fpos;
	UINT	ofs;
	UINT	size;
	UINT	i;
	UINT8	tmp;
	BOOL	stored;

	trk = findtrk(cdinfo, pos);
	if (trk == NULL) {
		return(FAILURE);
	}
	num = pos - trk->filepos;
	stored = ((pos >= trk->filepos) && (num < trk->filelen));
	ofs = 0;
	size = 2352;
	if (trk->secsize == 2048) {
		ofs = 16;
		size = 2048;
	}
	else if (trk->secsize == 2336) {
		ofs = 16;
		size = 2336;
	}
	if ((size != 2352) || (!stored)) {
		ZeroMemory(buf, 2352);
	}
	if (stored) {
		if (selfile(cdinfo, trk->file) != SUCCESS) {
			return(FAILURE);
		}
		file = cdinfo->file + trk->file;
		fpos = (long)(file->head + trk->offset + (num * trk->secsize));
		if ((file_seek(cdinfo->fh, fpos, FSEEK_SET) != fpos) ||
			(file_read(cdinfo->fh, buf + ofs, size) != size)) {
			return(FAILURE);
		}
		if (file->swap) {
			for (i=0; i<2352; i+=2) {
				tmp = buf[i];
				buf[i] = buf[i + 1];
				buf[i + 1] = tmp;
			}
		}
	}
	if ((trk->type == CDTRK_DATA) && ((ofs) || (!stored))) {
		CopyMemory(buf, cdsync, 12);
		num = pos + 150;
		buf[12] = tobcd(num / (60 * 75));
		buf[13] = tobcd((num / 75) % 60);
		buf[14] = tobcd(num % 75);
		buf[15] = (trk->xa) ? 2 : 1;
	}
	return(SUCCESS);
}

// 2048 bytes of user data per sector
static REG8 sec_read(SXSIDEV sxsi, long pos, UINT8 *buf, UINT size) {

	CDINFO	cdinfo;
	CDTRK	trk;
	CDFILE	*file;
	long	fpos;
	UINT	rsize;
	UINT8	raw[2352];

	if (sxsi_prepare(sxsi) != SUCCESS) {
		return(0x60);
	}
	if ((pos < 0) || (pos >= sxsi->totals)) {
		return(0x40);
	}
	cdinfo = (CDINFO)sxsi->hdl;
	while(size) {
		rsize = min(size, 2048);
		CPU_REMCLOCK -= rsize;
		trk = findtrk(cdinfo, pos);
		if ((trk == NULL) || (trk->type != CDTRK_DATA)) {
			return(0xd0);
		}
		if ((trk->secsize == 2048) && ((UINT32)pos >= trk->filepos) &&
			((pos - trk->filepos) < trk->filelen)) {
			if (selfile(cdinfo, trk->file) != SUCCESS) {
				return(0xd0);
			}
			file = cdinfo->file + trk->file;
			fpos = (long)(file->head + trk->offset +
											((pos - trk->filepos) * 2048));
			if ((file_seek(cdinfo->fh, fpos, FSEEK_SET) != fpos) ||
				(file_read(cdinfo->fh, buf, rsize) != rsize)) {
				return(0xd0);
			}
		}
		else {
			if (readsec(cdinfo, pos, raw) != SUCCESS) {
				return(0xd0);
			}
			// the header says where the data starts: mode 1 or mode 2 (XA)
			CopyMemory(buf, raw + ((raw[15] == 2) ? 24 : 16), rsize);
		}
		buf += rsize;
		size -= rsize;
		pos++;
	}
	return(0x00);
}


// ---- device

static BRESULT cd_reopen(SXSIDEV sxsi) {

	CDINFO	cdinfo;
	FILEH	fh;

	cdinfo = (CDINFO)sxsi->hdl;
	fh = file_open_rb(cdinfo->file[cdinfo->curfile].path);
	if (fh != FILEH_INVALID) {
		cdinfo->fh = fh;
		return(SUCCESS);
	}
	else {
		return(FAILURE);
	}
}

static void cd_close(SXSIDEV sxsi) {

	CDINFO	cdinfo;

	cdinfo = (CDINFO)sxsi->hdl;
	file_close(cdinfo->fh);
}

static void freeinfo(CDINFO cdinfo) {

	UINT	i;

	for (i=0; i<cdinfo->files; i++) {
		_MFREE(cdinfo->file[i].path);
	}
	_MFREE(cdinfo);
}

static void cd_destroy(SXSIDEV sxsi) {

	freeinfo((CDINFO)sxsi->hdl);
	sxsi->hdl = (INTPTR)NULL;
}

// takes over cdinfo
static BRESULT setdev(SXSIDEV sxsi, CDINFO cdinfo) {

	UINT	i;
	UINT	mediatype;
	UINT32	totals;

	if (cdinfo->trks == 0) {
		goto setdev_err;
	}
	cdinfo->fh = file_open_rb(cdinfo->file[0].path);
	cdinfo->curfile = 0;
	if (cdinfo->fh == FILEH_INVALID) {
		goto setdev_err;
	}
	mediatype = 0;
	for (i=0; i<cdinfo->trks; i++) {
		mediatype |= (cdinfo->trk[i].type == CDTRK_DATA) ?
										SXSIMEDIA_DATA : SXSIMEDIA_AUDIO;
	}
	totals = cdinfo->trk[cdinfo->trks].pos;

	sxsi->reopen = cd_reopen;
	sxsi->read = sec_read;
	sxsi->close = cd_close;
	sxsi->destroy = cd_destroy;
	sxsi->hdl = (INTPTR)cdinfo;
	sxsi->totals = (long)totals;
	sxsi->cylinders = 0;
	sxsi->size = 2048;
	sxsi->sectors = 1;
	sxsi->surfaces = 1;
	sxsi->headersize = 0;
	sxsi->mediatype = (UINT8)mediatype;
	return(SUCCESS);

setdev_err:
	freeinfo(cdinfo);
	return(FAILURE);
}

static void setleadout(CDINFO cdinfo, UINT32 pos) {

	CDTRK	trk;

	trk = cdinfo->trk + cdinfo->trks;
	ZeroMemory(trk, sizeof(_CDTRK));
	trk->type = (cdinfo->trks) ? trk[-1].type : CDTRK_DATA;
	trk->track = 0xaa;
	trk->pos = pos;
	trk->start = pos;
}

static CDFILE *addfile(CDINFO cdinfo, const OEMCHAR *path) {

	FILEH	fh;
	CDFILE	*file;
	UINT	leng;

	if (cdinfo->files >= CDFILE_MAX) {
		return(NULL);
	}
	fh = file_open_rb(path);
	if (fh == FILEH_INVALID) {
		return(NULL);
	}
	file = cdinfo->file + cdinfo->files;
	leng = (UINT)OEMSTRLEN(path) + 1;
	file->path = (OEMCHAR *)_MALLOC(leng * sizeof(OEMCHAR), "cdpath");
	if (file->path) {
		file_cpyname(file->path, path, leng);
		file->head = 0;
		file->size = file_getsize(fh);
		file->swap = 0;
		cdinfo->files++;
	}
	else {
		file = NULL;
	}
	file_close(fh);
	return(file);
}


// ---- single file

static BOOL isvoldesc(FILEH fh, long fpos) {

	UINT8	buf[132];

	if ((file_seek(fh, fpos, FSEEK_SET) != fpos) ||
		(file_read(fh, buf, sizeof(buf)) != sizeof(buf))) {
		return(FALSE);
	}
	return((!memcmp(buf, cd001, 7)) && (LOADINTELWORD(buf + 128) == 2048));
}

static BRESULT openimg(SXSIDEV sxsi, const OEMCHAR *path) {

	CDINFO	cdinfo;
	CDTRK	trk;
	FILEH	fh;
	UINT	secsize;

	fh = file_open_rb(path);
	if (fh == FILEH_INVALID) {
		return(FAILURE);
	}
	secsize = 0;
	if (isvoldesc(fh, 16 * 2048)) {
		secsize = 2048;
	}
	else if (isvoldesc(fh, (16 * 2352) + 16) ||
			isvoldesc(fh, (16 * 2352) + 24)) {
		secsize = 2352;
	}
	else if (isvoldesc(fh, (16 * 2336) + 8)) {
		secsize = 2336;
	}
	file_close(fh);
	if (secsize == 0) {
		return(FAILURE);
	}

	cdinfo = (CDINFO)_MALLOC(sizeof(_CDINFO), path);
	if (cdinfo == NULL) {
		return(FAILURE);
	}
	ZeroMemory(cdinfo, sizeof(_CDINFO));
	if (addfile(cdinfo, path) != NULL) {
		trk = cdinfo->trk;
		trk->type = CDTRK_DATA;
		trk->track = 1;
		trk->secsize = (UINT16)secsize;
		trk->xa = (secsize == 2336);
		trk->filelen = cdinfo->file[0].size / secsize;
		cdinfo->trks = 1;
		setleadout(cdinfo, trk->filelen);
	}
	return(setdev(sxsi, cdinfo));
}


// ---- cue sheet

typedef struct {
	const OEMCHAR	*name;
	UINT8			type;
	UINT8			xa;
	UINT16			secsize;
} CUEMODE;

static const CUEMODE cuemode[] = {
	{OEMTEXT("AUDIO"),		CDTRK_AUDIO,	0,	2352},
	{OEMTEXT("CDG"),		CDTRK_AUDIO,	0,	2448},
	{OEMTEXT("MODE1/2048"),	CDTRK_DATA,		0,	2048},
	{OEMTEXT("MODE1/2352"),	CDTRK_DATA,		0,	2352},
	{OEMTEXT("MODE2/2048"),	CDTRK_DATA,		0,	2048},
	{OEMTEXT("MODE2/2336"),	CDTRK_DATA,		1,	2336},
	{OEMTEXT("MODE2/2352"),	CDTRK_DATA,		1,	2352},
	{OEMTEXT("CDI/2336"),	CDTRK_DATA,		1,	2336},
	{OEMTEXT("CDI/2352"),	CDTRK_DATA,		1,	2352}};

static BRESULT getmsf(const OEMCHAR *str, UINT32 *pos) {

	UINT	val[3];
	UINT	i;

	for (i=0; i<3; i++) {
		if ((*str < '0') || (*str > '9')) {
			return(FAILURE);
		}
		val[i] = 0;
		while((*str >= '0') && (*str <= '9')) {
			val[i] = (val[i] * 10) + (*str++ - '0');
		}
		if ((i < 2) && (*str++ != ':')) {
			return(FAILURE);
		}
	}
	*pos = (((val[0] * 60) + val[1]) * 75) + val[2];
	return(SUCCESS);
}

// FILE "name" TYPE -> name, returns the type
static OEMCHAR *getcuefile(OEMCHAR *buf, OEMCHAR **name) {

	OEMCHAR	*p;
	OEMCHAR	*q;

	p = buf;
	while((*p == ' ') || (*p == '\t')) {
		p++;
	}
	p += 4;									// "FILE"
	while((*p == ' ') || (*p == '\t')) {
		p++;
	}
	if (*p == '"') {
		p++;
		q = strrchr(p, '"');
	}
	else {
		q = p + OEMSTRLEN(p);
		while((q > p) && ((q[-1] == ' ') || (q[-1] == '\t'))) {
			*--q = '\0';
		}
		while((q > p) && (q[-1] != ' ') && (q[-1] != '\t')) {
			q--;
		}
		if (q > p) {
			q--;
		}
	}
	if ((q == NULL) || (q <= p)) {
		return(NULL);
	}
	*q++ = '\0';
	while((*q == ' ') || (*q == '\t') || (*q == '"')) {
		q++;
	}
	*name = p;
	p = q;
	while(*p > ' ') {
		p++;
	}
	*p = '\0';
	return(q);
}

// the named file lies next to the cue sheet; the case may differ
static CDFILE *opencuefile(CDINFO cdinfo, const OEMCHAR *cue, OEMCHAR *name) {

	OEMCHAR	path[MAX_PATH];
	OEMCHAR	dir[MAX_PATH];
	OEMCHAR	*p;
	FLISTH	flh;
	FLINFO	fli;
	CDFILE	*ret;

	file_cpyname(dir, cue, NELEMENTS(dir));
	file_cutname(dir);
	if (name[0] == '/') {
		ret = addfile(cdinfo, name);
		if (ret) {
			return(ret);
		}
	}
	else {
		file_cpyname(path, dir, NELEMENTS(path));
		file_catname(path, name, NELEMENTS(path));
		ret = addfile(cdinfo, path);
		if (ret) {
			return(ret);
		}
	}

	for (p=name; *p; p++) {					// drop a (Windows) directory
		if ((*p == '\\') || (*p == '/')) {
			name = p + 1;
		}
	}
	if (dir[0] == '\0') {
		file_cpyname(dir, "./", NELEMENTS(dir));
	}
	flh = file_list1st(dir, &fli);
	if (flh == FLISTH_INVALID) {
		return(NULL);
	}
	do {
		if (!strcasecmp(fli.path, name)) {
			file_cpyname(path, dir, NELEMENTS(path));
			file_catname(path, fli.path, NELEMENTS(path));
			ret = addfile(cdinfo, path);
			break;
		}
	} while(file_listnext(flh, &fli) == SUCCESS);
	file_listclose(flh);
	return(ret);
}

// finds the samples: only 44100 Hz 16bit stereo PCM
static BRESULT setwave(CDFILE *file) {

	FILEH	fh;
	UINT8	buf[16];
	UINT32	pos;
	UINT32	size;
	BOOL	fmt;
	BRESULT	ret;

	ret = FAILURE;
	fmt = FALSE;
	fh = file_open_rb(file->path);
	if (fh == FILEH_INVALID) {
		return(FAILURE);
	}
	if ((file_read(fh, buf, 12) == 12) &&
		(!memcmp(buf, "RIFF", 4)) && (!memcmp(buf + 8, "WAVE", 4))) {
		pos = 12;
		while((pos + 8) <= file->size) {
			if ((file_seek(fh, (long)pos, FSEEK_SET) != (long)pos) ||
				(file_read(fh, buf, 8) != 8)) {
				break;
			}
			size = LOADINTELDWORD(buf + 4);
			pos += 8;
			if (!memcmp(buf, "fmt ", 4)) {
				fmt = (size >= 16) && (file_read(fh, buf, 16) == 16) &&
						(LOADINTELWORD(buf + 2) == 2) &&
						(LOADINTELDWORD(buf + 4) == 44100) &&
						(LOADINTELWORD(buf + 14) == 16);
			}
			else if (!memcmp(buf, "data", 4)) {
				file->head = pos;
				file->size = min(size, file->size - pos);
				if (fmt) {
					ret = SUCCESS;
				}
				break;
			}
			if (size > file->size) {
				break;
			}
			pos += (size + 1) & (~1);
		}
	}
	file_close(fh);
	return(ret);
}

// Places the tracks of one file on the disc. Before this, trk->filepos and
// trk->pos count from the start of the file, trk->start is the PREGAP and
// trk->offset the POSTGAP of the track (both are not in the file)
static BRESULT placefile(CDINFO cdinfo, UINT first, UINT32 *disc) {

	CDFILE	*file;
	CDTRK	trk;
	UINT	i;
	UINT32	offset;
	UINT32	leng;
	UINT32	pregap;
	UINT32	postgap;

	if (first >= cdinfo->trks) {
		return(SUCCESS);
	}
	file = cdinfo->file + cdinfo->trk[first].file;
	offset = cdinfo->trk[first].filepos * cdinfo->trk[first].secsize;
	for (i=first; i<cdinfo->trks; i++) {
		trk = cdinfo->trk + i;
		pregap = trk->start;
		postgap = trk->offset;
		if (offset >= file->size) {
			return(FAILURE);
		}
		if ((i + 1) < cdinfo->trks) {
			if (trk[1].filepos < trk->filepos) {
				return(FAILURE);
			}
			leng = trk[1].filepos - trk->filepos;
		}
		else {
			leng = (file->size - offset) / trk->secsize;
		}
		leng = min(leng, (file->size - offset) / trk->secsize);
		trk->start = *disc;
		trk->pos = *disc + pregap + (trk->pos - trk->filepos);
		trk->filepos = *disc + pregap;
		trk->filelen = leng;
		trk->offset = offset;
		*disc += pregap + leng + postgap;
		offset += leng * trk->secsize;
	}
	return(SUCCESS);
}

static BRESULT opencue(SXSIDEV sxsi, const OEMCHAR *fname) {

	CDINFO		cdinfo;
	TEXTFILEH	tfh;
	OEMCHAR		buf[1024];
	OEMCHAR		work[1024];
	OEMCHAR		*argv[4];
	OEMCHAR		*name;
	OEMCHAR		*type;
	OEMCHAR		*cmd;
	int			argc;
	UINT		i;
	UINT		first;
	UINT		num;
	UINT32		pos;
	UINT32		disc;
	CDFILE		*file;
	CDTRK		trk;
	UINT		index;				// bit0: INDEX 00, bit1: INDEX 01

	tfh = textfile_open(fname, 0x800);
	if (tfh == NULL) {
		return(FAILURE);
	}
	cdinfo = (CDINFO)_MALLOC(sizeof(_CDINFO), fname);
	if (cdinfo == NULL) {
		textfile_close(tfh);
		return(FAILURE);
	}
	ZeroMemory(cdinfo, sizeof(_CDINFO));
	file = NULL;
	trk = NULL;
	first = 0;
	disc = 0;
	index = 0;
	while(textfile_read(tfh, buf, NELEMENTS(buf)) == SUCCESS) {
		cmd = buf;
		if (!memcmp(cmd, "\xef\xbb\xbf", 3)) {
			cmd += 3;
		}
		milstr_ncpy(work, cmd, NELEMENTS(work));
		argc = milstr_getarg(cmd, argv, NELEMENTS(argv));
		if (argc < 2) {
			continue;
		}
		if (!milstr_cmp(argv[0], "FILE")) {
			if ((trk) && (!(index & 2))) {
				goto cue_err;
			}
			if (placefile(cdinfo, first, &disc) != SUCCESS) {
				goto cue_err;
			}
			first = cdinfo->trks;
			trk = NULL;
			type = getcuefile(work, &name);
			if (type == NULL) {
				goto cue_err;
			}
			file = opencuefile(cdinfo, fname, name);
			if (file == NULL) {
				fprintf(stderr, "CD: no file %s\n", name);
				goto cue_err;
			}
			if (!milstr_cmp(type, "MOTOROLA")) {
				file->swap = 1;
			}
			else if (!milstr_cmp(type, "WAVE")) {
				if (setwave(file) != SUCCESS) {
					fprintf(stderr, "CD: %s: not 44.1kHz 16bit stereo\n", name);
					goto cue_err;
				}
			}
			else if ((type[0]) && (milstr_cmp(type, "BINARY"))) {
				fprintf(stderr, "CD: file type %s is not supported\n", type);
				goto cue_err;
			}
		}
		else if ((!milstr_cmp(argv[0], "TRACK")) && (argc >= 3)) {
			if ((file == NULL) || (cdinfo->trks >= CDTRK_MAX) ||
				((trk) && (!(index & 2)))) {
				goto cue_err;
			}
			trk = cdinfo->trk + cdinfo->trks;
			for (i=0; i<NELEMENTS(cuemode); i++) {
				if (!milstr_cmp(argv[2], cuemode[i].name)) {
					break;
				}
			}
			if (i >= NELEMENTS(cuemode)) {
				fprintf(stderr, "CD: track mode %s is not supported\n", argv[2]);
				goto cue_err;
			}
			cdinfo->trks++;
			trk->track = (UINT8)milstr_solveINT(argv[1]);
			trk->type = cuemode[i].type;
			trk->xa = cuemode[i].xa;
			trk->secsize = cuemode[i].secsize;
			trk->file = (UINT8)(file - cdinfo->file);
			index = 0;
		}
		else if ((!milstr_cmp(argv[0], "INDEX")) && (argc >= 3) && (trk)) {
			num = (UINT)milstr_solveINT(argv[1]);
			if (getmsf(argv[2], &pos) != SUCCESS) {
				goto cue_err;
			}
			if ((num == 0) && (!index)) {
				trk->filepos = pos;
				index |= 1;
			}
			else if ((num == 1) && (!(index & 2))) {
				if (!index) {
					trk->filepos = pos;
				}
				if (pos < trk->filepos) {
					goto cue_err;
				}
				trk->pos = pos;
				index |= 2;
			}
		}
		else if ((!milstr_cmp(argv[0], "PREGAP")) && (trk)) {
			// (the 2 seconds before the first data track are not counted)
			if ((getmsf(argv[1], &pos) == SUCCESS) &&
				((cdinfo->trks > 1) || (trk->type == CDTRK_AUDIO))) {
				trk->start = pos;
			}
		}
		else if ((!milstr_cmp(argv[0], "POSTGAP")) && (trk)) {
			if (getmsf(argv[1], &pos) == SUCCESS) {
				trk->offset = pos;
			}
		}
	}
	if ((trk) && (!(index & 2))) {
		goto cue_err;
	}
	if (placefile(cdinfo, first, &disc) != SUCCESS) {
		goto cue_err;
	}
	textfile_close(tfh);
	setleadout(cdinfo, disc);
	return(setdev(sxsi, cdinfo));

cue_err:
	fprintf(stderr, "CD: cannot use %s\n", fname);
	textfile_close(tfh);
	freeinfo(cdinfo);
	return(FAILURE);
}


// ----

BRESULT sxsicd_open(SXSIDEV sxsi, const OEMCHAR *fname) {

const OEMCHAR	*ext;

	ext = file_getext(fname);
	if (!milstr_cmp(ext, "cue")) {
		return(opencue(sxsi, fname));
	}
	return(openimg(sxsi, fname));
}

CDTRK sxsicd_gettrk(SXSIDEV sxsi, UINT *tracks) {

	CDINFO	cdinfo;

	cdinfo = (CDINFO)sxsi->hdl;
	if (tracks) {
		*tracks = cdinfo->trks;
	}
	return(cdinfo->trk);
}

CDTRK sxsicd_findtrk(SXSIDEV sxsi, UINT32 pos) {

	return(findtrk((CDINFO)sxsi->hdl, pos));
}

BRESULT sxsicd_readraw(SXSIDEV sxsi, long pos, void *buf) {

	if (sxsi_prepare(sxsi) != SUCCESS) {
		return(FAILURE);
	}
	if ((pos < 0) || (pos >= sxsi->totals)) {
		return(FAILURE);
	}
	return(readsec((CDINFO)sxsi->hdl, (UINT32)pos, (UINT8 *)buf));
}

