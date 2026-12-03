#include	"compiler.h"

// これ、scsicmdとどう統合するのよ？

#if defined(SUPPORT_IDEIO)

#include	"dosio.h"
#include	"cpucore.h"
#include	"pccore.h"
#include	"iocore.h"
#include	"ideio.h"
#include	"atapicmd.h"
#include	"sxsi.h"
#include	"sound.h"
#include	"sndcsec.h"

#define	YUIDEBUG


// INQUIRY
static const UINT8 cdrom_inquiry[] = {
#ifdef YUIDEBUG
	// うちのドライブの奴 NECCDは Product Level 3.00以上で modesense10のコードがちげー
	0x05,	// CD-ROM
	0x80,	// bit7: Removable Medium Bit, other: Reserved
	0x00,	// version [7-6: ISO, ECMA: 5-3, 2-0: ANSI(00)]
	0x21,	// 7-4: ATAPI version, 3-0: Response Data Format
	0x1f,	// Additional length
	0x00,0x00,0x00,	// Reserved
	'N', 'E', 'C', ' ', ' ', ' ', ' ', ' ',	// Vendor ID
	'C', 'D', '-', 'R', 'O', 'M', ' ', 'D',	// Product ID
	'R', 'I', 'V', 'E', ':', '2', '5', '1',	// Product ID
	'4', '.', '0', '9'	// Product Revision Level
#else
	0x05,	// CD-ROM
	0x80,	// bit7: Removable Medium Bit, other: Reserved
	0x00,	// version [7-6: ISO, ECMA: 5-3, 2-0: ANSI(00)]
	0x21,	// 7-4: ATAPI version, 3-0: Response Data Format
	0x1f,	// Additional length
	0x00,0x00,0x00,	// Reserved
	'N', 'E', 'C', ' ', ' ', ' ', ' ', ' ',	// Vendor ID
	'C', 'D', '-', 'R', 'O', 'M', ' ', 'D',	// Product ID
	'R', 'I', 'V', 'E', ' ', ' ', ' ', ' ',	// Product ID
	'1', '.', '0', ' '	// Product Revision Level
#endif
};

static void setintr(IDEDRV drv) {

	if (!(drv->ctrl & IDECTRL_NIEN)) {
		ideio.bank[0] = ideio.bank[1] | 0x80;			// ????
		pic_setirq(IDE_IRQ);
	}
}

// starts the next transfer of at most drv->limit bytes
static void startdata(IDEDRV drv) {

	UINT	size;
	UINT	limit;

	size = drv->bufsize - drv->bufpos;
	limit = drv->limit & (~1);
	if (limit == 0) {
		limit = 0xfffe;
	}
	size = min(size, limit);
	drv->sc = IDEINTR_IO;
	drv->cy = (UINT16)size;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
	drv->error = 0;
	drv->bufend = drv->bufpos + size;
	setintr(drv);
}

void atapi_nextdata(IDEDRV drv) {

	startdata(drv);
}

static void cmddone(IDEDRV drv) {

	drv->sc = IDEINTR_IO|IDEINTR_CD;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DRQ|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRDY | IDESTAT_DSC;
	drv->error = 0;
	ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NO_SENSE);
	drv->asc = ATAPI_ASC_NO_ADDITIONAL_SENSE_INFORMATION;
	setintr(drv);
}

static void senddata(IDEDRV drv, UINT size, UINT limit) {

	size = min(size, limit);
	if (size == 0) {
		cmddone(drv);
		return;
	}
	ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NO_SENSE);
	drv->asc = ATAPI_ASC_NO_ADDITIONAL_SENSE_INFORMATION;
	drv->bufdir = IDEDIR_IN;
	drv->buftc = IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = size;
	startdata(drv);
}

static void senderror(IDEDRV drv) {

	drv->sc = IDEINTR_IO|IDEINTR_CD;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV|IDESTAT_DRQ);
	drv->status |= IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_CHK;
	drv->error |= IDEERR_ABRT;
	setintr(drv);
}

static void sendsense(IDEDRV drv, UINT sk, UINT16 asc) {

	ATAPI_SET_SENSE_KEY(drv, sk);
	drv->asc = asc;
	senderror(drv);
}

#define	badfield(d)	sendsense(d, ATAPI_SK_ILLEGAL_REQUEST, \
										ATAPI_ASC_INVALID_FIELD_IN_CDB)

// the disc in the drive, or NULL (after sending the error)
static SXSIDEV getdisc(IDEDRV drv) {

	SXSIDEV	sxsi;

	sxsi = sxsi_getptr(drv->sxsidrv);
	if ((!(drv->media & IDEIO_MEDIA_LOADED)) ||
		(sxsi == NULL) || (sxsi->devtype != SXSIDEV_CDROM) ||
		(!(sxsi->flag & SXSIFLAG_READY))) {
		sendsense(drv, ATAPI_SK_NOT_READY, ATAPI_ASC_MEDIUM_NOT_PRESENT);
		return(NULL);
	}
	return(sxsi);
}

// (locked: the sound thread may be reading the image file for CD audio)
static void stopaudio(IDEDRV drv) {

	SNDCSEC_ENTER;
	ideio.daplaying &= ~(1 << (drv->sxsidrv & 3));
	if ((drv->daflag == 0x11) || (drv->daflag == 0x12)) {
		drv->daflag = 0x15;
	}
	drv->dabufrem = 0;
	SNDCSEC_LEAVE;
}

static UINT32 get32(const UINT8 *p) {

	return(((UINT32)p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]);
}

static UINT32 getmsf(const UINT8 *p) {

	UINT32	pos;

	pos = (((p[0] * 60) + p[1]) * 75) + p[2];
	return((pos >= 150)?(pos - 150):0);
}


// ----- ATAPI packet command

static void atapi_cmd_start_stop_unit(IDEDRV drv);
static void atapi_cmd_prevent_allow_medium_removal(IDEDRV drv);
static void atapi_cmd_read_capacity(IDEDRV drv);
static void atapi_cmd_read(IDEDRV drv, UINT32 lba, UINT32 leng);
static void atapi_cmd_readcd(IDEDRV drv, UINT32 lba, UINT32 leng);
static void atapi_cmd_seek(IDEDRV drv, UINT32 lba);
static void atapi_cmd_playaudio(IDEDRV drv, UINT32 pos, UINT32 leng);
static void atapi_cmd_mode_select(IDEDRV drv);
static void atapi_cmd_mode_sense(IDEDRV drv);
static void atapi_cmd_readsubch(IDEDRV drv);
static void atapi_cmd_readtoc(IDEDRV drv);
static void atapi_cmd_pauseresume(IDEDRV drv);

void atapicmd_a0(IDEDRV drv) {

	UINT32	lba, leng;
	UINT8	cmd;

	cmd = drv->buf[0];
	switch (cmd) {
	case 0x00:		// test unit ready
		TRACEOUT(("atapicmd: test unit ready"));
		if (!(drv->media & IDEIO_MEDIA_LOADED)) {
			/* medium not present */
			ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NOT_READY);
			drv->asc = ATAPI_ASC_MEDIUM_NOT_PRESENT;
			senderror(drv);
			break;
		}
		if (drv->media & IDEIO_MEDIA_CHANGED) {
			drv->media &= ~IDEIO_MEDIA_CHANGED;
			sendsense(drv, ATAPI_SK_UNIT_ATTENTION,
								ATAPI_ASC_NOT_READY_TO_READY_TRANSITION);
			break;
		}

		cmddone(drv);
		break;

	case 0x03:		// request sense
		TRACEOUT(("atapicmd: request sense"));
		leng = drv->buf[4];
		ZeroMemory(drv->buf, 18);
		drv->buf[0] = 0x70;
		drv->buf[2] = drv->sk;
		drv->buf[7] = 11;	// length
		drv->buf[12] = (BYTE)(drv->asc & 0xff);
		drv->buf[13] = (BYTE)(drv->asc >> 8);
		senddata(drv, 18, leng);
		break;

	case 0x12:		// inquiry
		TRACEOUT(("atapicmd: inquiry"));
		leng = drv->buf[4];
		CopyMemory(drv->buf, cdrom_inquiry, sizeof(cdrom_inquiry));
		senddata(drv, sizeof(cdrom_inquiry), leng);
		break;

	case 0x1b:		// start stop unit
		TRACEOUT(("atapicmd: start stop unit"));
		atapi_cmd_start_stop_unit(drv);
		break;

	case 0x1e:		// prevent allow medium removal
		TRACEOUT(("atapicmd: prevent allow medium removal"));
		atapi_cmd_prevent_allow_medium_removal(drv);
		break;

	case 0x25:		// read capacity
		TRACEOUT(("atapicmd: read capacity"));
		atapi_cmd_read_capacity(drv);
		break;

	case 0x28:		// read(10)
		TRACEOUT(("atapicmd: read(10)"));
		lba = (drv->buf[2] << 24) + (drv->buf[3] << 16) + (drv->buf[4] << 8) + drv->buf[5];
		leng = (drv->buf[7] << 8) + drv->buf[8];
		atapi_cmd_read(drv, lba, leng);
		break;

	case 0x55:		// mode select
		TRACEOUT(("atapicmd: mode select"));
		atapi_cmd_mode_select(drv);
		break;

	case 0x5a:		// mode sense(10)
		TRACEOUT(("atapicmd: mode sense(10)"));
		atapi_cmd_mode_sense(drv);
		break;

	case 0x42:
		TRACEOUT(("atapicmd: read sub channel"));
		atapi_cmd_readsubch(drv);
		break;

	case 0x43:		// read TOC
		TRACEOUT(("atapicmd: read TOC"));
		atapi_cmd_readtoc(drv);
		break;

	case 0xa8:		// read(12)
		lba = get32(drv->buf + 2);
		leng = get32(drv->buf + 6);
		atapi_cmd_read(drv, lba, leng);
		break;

	case 0xbe:		// read CD
		lba = get32(drv->buf + 2);
		leng = (drv->buf[6] << 16) + (drv->buf[7] << 8) + drv->buf[8];
		atapi_cmd_readcd(drv, lba, leng);
		break;

	case 0xb9:		// read CD MSF
		lba = getmsf(drv->buf + 3);
		leng = getmsf(drv->buf + 6);
		atapi_cmd_readcd(drv, lba, (leng > lba)?(leng - lba):0);
		break;

	case 0x2b:		// seek(10)
		atapi_cmd_seek(drv, get32(drv->buf + 2));
		break;

	case 0x45:		// play audio(10)
		lba = get32(drv->buf + 2);
		leng = (drv->buf[7] << 8) + drv->buf[8];
		atapi_cmd_playaudio(drv, lba, leng);
		break;

	case 0xa5:		// play audio(12)
		lba = get32(drv->buf + 2);
		leng = get32(drv->buf + 6);
		atapi_cmd_playaudio(drv, lba, leng);
		break;

	case 0x47:		// play audio MSF
		if ((drv->buf[3] & drv->buf[4] & drv->buf[5]) == 0xff) {
			lba = 0xffffffff;							// from here on
		}
		else {
			lba = getmsf(drv->buf + 3);
		}
		leng = getmsf(drv->buf + 6);
		if (lba == 0xffffffff) {
			leng = (leng > drv->dacurpos)?(leng - drv->dacurpos):0;
		}
		else {
			leng = (leng > lba)?(leng - lba):0;
		}
		atapi_cmd_playaudio(drv, lba, leng);
		break;

	case 0x4e:		// stop play
		stopaudio(drv);
		cmddone(drv);
		break;

	case 0x46:		// get configuration: a CD-ROM drive without features
		leng = (drv->buf[7] << 8) + drv->buf[8];
		ZeroMemory(drv->buf, 8);
		drv->buf[3] = 4;
		drv->buf[7] = (drv->media & IDEIO_MEDIA_LOADED)?0x08:0x00;
		senddata(drv, 8, leng);
		break;

	case 0xbd:		// mechanism status
		leng = (drv->buf[8] << 8) + drv->buf[9];
		ZeroMemory(drv->buf, 8);
		senddata(drv, 8, leng);
		break;

	case 0x4b:
		TRACEOUT(("atapicmd: pause resume"));
		atapi_cmd_pauseresume(drv);
		break;

	default:
		TRACEOUT(("atapicmd: unknown command = %.2x", cmd));
		sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST,
								ATAPI_ASC_INVALID_COMMAND_OPERATION_CODE);
		break;
	}
}


//-- command

// 0x1b: START/STOP UNIT
static void atapi_cmd_start_stop_unit(IDEDRV drv) {

	UINT	power;

	power = (drv->buf[4] >> 4);
	if (power != 0) {
		/* power control is not supported */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		goto send_error;
	}
	stopaudio(drv);
	if ((drv->buf[4] & 3) == 2) {
		/* the drive can not open its tray itself: use the menu */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		goto send_error;
	}
	if (((drv->buf[4] & 3) == 1) && (getdisc(drv) == NULL)) {
		return;
	}

	cmddone(drv);
	return;

send_error:
	senderror(drv);
}

// 0x1e: PREVENT/ALLOW MEDIUM REMOVAL
static void atapi_cmd_prevent_allow_medium_removal(IDEDRV drv) {

	/* XXX */
	cmddone(drv);
}

// 0x25: READ CAPACITY
static void atapi_cmd_read_capacity(IDEDRV drv) {

	SXSIDEV	sxsi;
	UINT32	last;

	sxsi = getdisc(drv);
	if (sxsi == NULL) {
		return;
	}
	last = (UINT32)sxsi->totals - 1;
	ZeroMemory(drv->buf, 8);
	drv->buf[0] = (UINT8)(last >> 24);
	drv->buf[1] = (UINT8)(last >> 16);
	drv->buf[2] = (UINT8)(last >> 8);
	drv->buf[3] = (UINT8)last;
	drv->buf[6] = 2048 >> 8;
	senddata(drv, 8, 8);
}

// READ CD: cuts the wanted parts out of a raw sector, returns the size
static UINT cutsector(UINT8 *buf, UINT flag, UINT8 trktype) {

	UINT8	*p;
	UINT	pos;
	UINT	size;
	UINT	i;
	UINT8	part[5];
	UINT16	leng[5];

	if (trktype != CDTRK_DATA) {
		return(2352);
	}
	ZeroMemory(part, sizeof(part));
	part[0] = (flag & 0x80)?1:0;			// sync
	part[1] = (flag & 0x20)?1:0;			// header
	part[2] = (flag & 0x40)?1:0;			// subheader (mode 2)
	part[3] = (flag & 0x10)?1:0;			// user data
	part[4] = (flag & 0x08)?1:0;			// EDC/ECC
	leng[0] = 12;
	leng[1] = 4;
	if (buf[15] == 2) {
		leng[2] = 8;
		leng[3] = (buf[18] & 0x20)?2324:2048;
	}
	else {
		leng[2] = 0;
		leng[3] = 2048;
	}
	leng[4] = 2352 - 16 - leng[2] - leng[3];
	p = buf;
	pos = 0;
	size = 0;
	for (i=0; i<5; i++) {
		if (part[i]) {
			memmove(p + size, buf + pos, leng[i]);
			size += leng[i];
		}
		pos += leng[i];
	}
	return(size);
}

// 0x28: READ(10)
void atapi_dataread(IDEDRV drv) {

	SXSIDEV	sxsi;
	CDTRK	trk;
	UINT	size;

	if (drv->nsectors == 0) {
		cmddone(drv);
		return;
	}
	sxsi = getdisc(drv);
	if (sxsi == NULL) {
		return;
	}
	trk = sxsicd_findtrk(sxsi, drv->sector);
	if (trk == NULL) {
		sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST, ATAPI_ASC_LBA_OUT_OF_RANGE);
		return;
	}
	if (!drv->rdtype) {
		if (trk->type != CDTRK_DATA) {
			sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST,
									ATAPI_ASC_ILLEGAL_MODE_FOR_THIS_TRACK);
			return;
		}
		size = 2048;
		if (sxsi_read(drv->sxsidrv, (long)drv->sector, drv->buf, 2048) != 0) {
			size = 0;
		}
	}
	else {
		CPU_REMCLOCK -= 2352;
		size = 0;
		if (sxsicd_readraw(sxsi, (long)drv->sector, drv->buf) == SUCCESS) {
			size = cutsector(drv->buf, drv->rdtype, trk->type);
			if (size == 0) {
				cmddone(drv);
				return;
			}
		}
	}
	if (size == 0) {
		sendsense(drv, ATAPI_SK_MEDIUM_ERROR,
									ATAPI_ASC_UNRECOVERED_READ_ERROR);
		return;
	}
	drv->sector++;
	drv->nsectors--;

	ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_NO_SENSE);
	drv->asc = ATAPI_ASC_NO_ADDITIONAL_SENSE_INFORMATION;
	drv->bufdir = IDEDIR_IN;
	drv->buftc = (drv->nsectors)?IDETC_ATAPIREAD:IDETC_TRANSFEREND;
	drv->bufpos = 0;
	drv->bufsize = size;
	startdata(drv);
}

static BRESULT checkrange(IDEDRV drv, UINT32 lba, UINT32 nsec) {

	SXSIDEV	sxsi;
	UINT32	totals;

	sxsi = getdisc(drv);
	if (sxsi == NULL) {
		return(FAILURE);
	}
	totals = (UINT32)sxsi->totals;
	if ((lba >= totals) || (nsec > (totals - lba))) {
		sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST, ATAPI_ASC_LBA_OUT_OF_RANGE);
		return(FAILURE);
	}
	return(SUCCESS);
}

static void atapi_cmd_read(IDEDRV drv, UINT32 lba, UINT32 nsec) {

	if (checkrange(drv, lba, nsec) != SUCCESS) {
		return;
	}
	stopaudio(drv);
	drv->rdtype = 0;
	drv->sector = lba;
	drv->nsectors = nsec;
	drv->dacurpos = lba;
	atapi_dataread(drv);
}

// 0xbe, 0xb9: READ CD
static void atapi_cmd_readcd(IDEDRV drv, UINT32 lba, UINT32 nsec) {

	SXSIDEV	sxsi;
	CDTRK	trk;
	UINT	type;
	UINT	flag;

	if (checkrange(drv, lba, nsec) != SUCCESS) {
		return;
	}
	stopaudio(drv);
	type = (drv->buf[1] >> 2) & 7;
	flag = drv->buf[9] & 0xf8;
	if (drv->buf[10] & 7) {				// no subchannel data
		badfield(drv);
		return;
	}
	if ((flag == 0) || (nsec == 0)) {
		cmddone(drv);
		return;
	}
	sxsi = sxsi_getptr(drv->sxsidrv);
	trk = sxsicd_findtrk(sxsi, lba);
	if ((trk) && (type) &&
		((type == 1) != (trk->type != CDTRK_DATA))) {
		sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST,
									ATAPI_ASC_ILLEGAL_MODE_FOR_THIS_TRACK);
		return;
	}
	drv->rdtype = (UINT8)flag;
	drv->sector = lba;
	drv->nsectors = nsec;
	drv->dacurpos = lba;
	atapi_dataread(drv);
}

// 0x2b: SEEK(10)
static void atapi_cmd_seek(IDEDRV drv, UINT32 lba) {

	if (checkrange(drv, lba, 0) != SUCCESS) {
		return;
	}
	stopaudio(drv);
	drv->dacurpos = lba;
	cmddone(drv);
}

// -- MODE SELECT/SENSE
#define	PC_01_SIZE	8
#define	PC_0D_SIZE	8
#define	PC_0E_SIZE	16
#define	PC_2A_SIZE	20

// page code changeable value
static const BYTE chgval_pagecode_01[PC_01_SIZE] = {
	0x00, 0x00, 0x37, 0xff, 0x00, 0x00, 0x00, 0x00,
};
static const BYTE chgval_pagecode_0d[PC_0D_SIZE] = {
	0x00, 0x00, 0x00, 0x0f, 0xff, 0xff, 0xff, 0xff,
};
static const BYTE chgval_pagecode_0e[PC_0E_SIZE] = {
	0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0xff, 0xff,
	0x0f, 0xff, 0x0f, 0xff, 0x00, 0x00, 0x00, 0x00,
};
static const BYTE chgval_pagecode_2a[PC_2A_SIZE] = {
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x02, 0xc2, 0x00, 0x02, 0x00, 0x00, 0x02, 0xc2,
	0x00, 0x00, 0x00, 0x00,
};

// page code default value
static const BYTE defval_pagecode_01[PC_01_SIZE] = {
	0x01, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
static const BYTE defval_pagecode_0d[PC_0D_SIZE] = {
	0x0d, 0x06, 0x00, 0x00, 0x00, 0x3c, 0x00, 0x4b,
};
static const BYTE defval_pagecode_0e[PC_0E_SIZE] = {
	0x0e, 0x0e, 0x04, 0x00, 0x00, 0x00, 0x00, 0x4b,
	0x01, 0xff, 0x02, 0xff, 0x00, 0x00, 0x00, 0x00,
};

static const BYTE defval_pagecode_2a[PC_2A_SIZE] = {
#ifdef YUIDEBUG
	0x2a, 0x12, 0x00, 0x00, 0x71, 0x65, 0x89, 0x07,
	0x02, 0xc2, 0x00, 0xff, 0x00, 0x80, 0x02, 0xc2,
	0x00, 0x00, 0x00, 0x00,
#else
	0x2a, 0x12, 0x00, 0x00, 0x00, 0x00, 0x20, 0x03,
	0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
#endif
};

// 0x55: MODE SELECT
static void atapi_cmd_mode_select(IDEDRV drv) {

	UINT	leng;

	if (drv->buf[1] & 1) {
		/* Saved Page is not supported */
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		senderror(drv);
		return;
	}

	leng = (drv->buf[7] << 8) + drv->buf[8];
	if (leng == 0) {
		cmddone(drv);
		return;
	}
	if (leng > 256) {
		sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST,
									ATAPI_ASC_PARAMETER_LIST_LENGTH_ERROR);
		return;
	}
	// the parameter list comes from the host
	drv->sc = 0;
	drv->cy = (UINT16)leng;
	drv->status &= ~(IDESTAT_BSY|IDESTAT_DMRD|IDESTAT_SERV|IDESTAT_CHK);
	drv->status |= IDESTAT_DRDY | IDESTAT_DSC | IDESTAT_DRQ;
	drv->error = 0;
	drv->bufdir = IDEDIR_OUT;
	drv->buftc = IDETC_ATAPISELECT;
	drv->bufpos = 0;
	drv->bufsize = leng;
	drv->bufend = leng;
	setintr(drv);
}

// the parameter list is complete. Only the audio volume is used
void atapi_modeselect(IDEDRV drv) {

	UINT	pos;
	UINT	leng;
const UINT8	*p;

	pos = 8 + (drv->buf[6] << 8) + drv->buf[7];
	while((pos + 2) <= drv->bufsize) {
		p = drv->buf + pos;
		leng = p[1] + 2;
		if ((pos + leng) > drv->bufsize) {
			break;
		}
		if (((p[0] & 0x3f) == 0x0e) && (leng >= 16)) {
			// output port 0 = left, 1 = right
			drv->davol[0] = (p[8] & 0x0f)?p[9]:0;
			drv->davol[1] = (p[10] & 0x0f)?p[11]:0;
		}
		pos += leng;
	}
	drv->buftc = IDETC_TRANSFEREND;
	cmddone(drv);
}

// 0x5a: MODE SENSE
static void atapi_cmd_mode_sense(IDEDRV drv) {

	const BYTE	*ptr;
	UINT		leng;
	UINT		cnt;
	UINT8		pctrl, pcode;

	leng = (drv->buf[7] << 8) + drv->buf[8];
	pctrl = (drv->buf[2] >> 6) & 3;	// 0: current, 1: changeable, 2: default
	pcode = drv->buf[2] & 0x3f;

	if (pctrl == 3) {
		/* Saved Page is not supported */
		TRACEOUT(("Saved Page is not supported"));
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_SAVING_PARAMETERS_NOT_SUPPORTED;
		senderror(drv);
		return;
	}

	/* Mode Parameter Header */
	ZeroMemory(drv->buf, 8);
	if (!(drv->media & IDEIO_MEDIA_LOADED)) {
		drv->buf[2] = 0x70;	// Door closed, no disc present
	}
	else if ((drv->media & (IDEIO_MEDIA_COMBINE)) == IDEIO_MEDIA_AUDIO) {
		drv->buf[2] = 0x02;	// 120mm CD-ROM audio only
	}
	else if ((drv->media & (IDEIO_MEDIA_COMBINE)) == IDEIO_MEDIA_COMBINE) {
		drv->buf[2] = 0x03;	// 120mm CD-ROM data & audio combined
	}
	else {
		drv->buf[2] = 0x01;	// 120mm CD-ROM data only
	}
	cnt = 8;
	if (cnt > leng) {
		goto length_exceeded;
	}

	/* Mode Page */
	TRACEOUT(("pcode = %.2x", pcode));
	switch (pcode) {
	case 0x3f:
		/*FALLTHROUGH*/

	case 0x01:	/* Read Error Recovery Parameters Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_01;
		}
		else {
			ptr = defval_pagecode_01;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_01_SIZE));
		cnt += PC_01_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		if (pcode == 0x01) {
			break;
		}
		/*FALLTHROUGH*/

	case 0x0d:	/* CD-ROM Device Parameters Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_0d;
		}
		else {
			ptr = defval_pagecode_0d;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_0D_SIZE));
		cnt += PC_0D_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		if (pcode == 0x0d) {
			break;
		}
		/*FALLTHROUGH*/

	case 0x0e:	/* CD-ROM Audio Control Paramater Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_0e;
		}
		else {
			ptr = defval_pagecode_0e;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_0E_SIZE));
		if (pctrl == 0) {
			if (drv->davol[0] != 0xff) {
				drv->buf[cnt + 9] = drv->davol[0];
			}
			if (drv->davol[1] != 0xff) {
				drv->buf[cnt + 11] = drv->davol[1];
			}
		}
		cnt += PC_0E_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
		if (pcode == 0x0e) {
			break;
		}
		/*FALLTHROUGH*/

	case 0x2a:	/* CD-ROM Capabilities & Mechanical Status Page */
		if (pctrl == 1) {
			ptr = chgval_pagecode_2a;
		}
		else {
			ptr = defval_pagecode_2a;
		}
		CopyMemory(drv->buf + cnt, ptr, min((leng - cnt), PC_2A_SIZE));
		cnt += PC_2A_SIZE;
		if (cnt > leng) {
			goto length_exceeded;
		}
#if 0
		/*FALLTHROUGH*/

	case 0x00:
#endif
		break;

	default:
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		senderror(drv);
		return;
	}

	drv->buf[0] = (UINT8)((cnt - 2) >> 8);
	drv->buf[1] = (UINT8)(cnt - 2);
	senddata(drv, cnt, leng);
	return;

length_exceeded:
	if (cnt >= 65536) {
		ATAPI_SET_SENSE_KEY(drv, ATAPI_SK_ILLEGAL_REQUEST);
		drv->asc = ATAPI_ASC_INVALID_FIELD_IN_CDB;
		senderror(drv);
		return;
	}

	drv->buf[0] = (UINT8)((leng - 2) >> 8);
	drv->buf[1] = (UINT8)(leng - 2);
	senddata(drv, cnt, leng);
}


// ---- Audio

static void storemsf(UINT8 *ptr, UINT32 pos) {

	UINT	f;
	UINT	m;

	f = pos % 75;
	pos = pos / 75;
	m = pos % 60;
	pos = pos / 60;
	ptr[0] = 0;
	ptr[1] = (UINT8)pos;
	ptr[2] = (UINT8)m;
	ptr[3] = (UINT8)f;
}


static void storepos(UINT8 *ptr, UINT32 pos, BOOL msf) {

	if (msf) {
		storemsf(ptr, pos + 150);
	}
	else {
		ptr[0] = (UINT8)(pos >> 24);
		ptr[1] = (UINT8)(pos >> 16);
		ptr[2] = (UINT8)(pos >> 8);
		ptr[3] = (UINT8)pos;
	}
}

// 0x42: READ SUB CHANNEL
static void atapi_cmd_readsubch(IDEDRV drv) {

	SXSIDEV	sxsi;
	BOOL	msf;
	UINT	subq;
	UINT	cmd;
	UINT	leng;
	CDTRK	trk;
	UINT32	pos;
	UINT32	rel;

	sxsi = getdisc(drv);
	if (sxsi == NULL) {
		return;
	}
	msf = drv->buf[1] & 2;
	leng = (drv->buf[7] << 8) + drv->buf[8];
	subq = drv->buf[2] & 0x40;
	cmd = drv->buf[3];

	if (drv->daflag == 0x11) {
		sound_sync();					// brings the position up to date
	}
	ZeroMemory(drv->buf, 24);
	drv->buf[1] = (UINT8)drv->daflag;
	if ((drv->daflag == 0x13) || (drv->daflag == 0x14)) {
		drv->daflag = 0x15;				// these are reported once
	}
	if (!subq) {
		senddata(drv, 4, leng);
		return;
	}
	switch(cmd) {
		case 0x01:			// CD-ROM current pos
			drv->buf[3] = 12;
			drv->buf[4] = 0x01;
			pos = drv->dacurpos;
			if ((drv->dabufrem) && (pos)) {
				pos--;					// this one is being played
			}
			trk = sxsicd_findtrk(sxsi, pos);
			if (trk) {
				drv->buf[5] = trk->type;
				drv->buf[6] = trk->track;
				drv->buf[7] = (pos >= trk->pos)?1:0;
				storepos(drv->buf + 8, pos, msf);
				rel = (pos >= trk->pos)?(pos - trk->pos):(trk->pos - pos);
				if (msf) {
					storemsf(drv->buf + 12, rel);
				}
				else {
					if (pos < trk->pos) {
						rel = 0 - rel;
					}
					storepos(drv->buf + 12, rel, FALSE);
				}
			}
			senddata(drv, 16, leng);
			break;

		case 0x02:			// media catalogue number: none
		case 0x03:			// ISRC: none
			drv->buf[3] = 20;
			drv->buf[4] = (UINT8)cmd;
			senddata(drv, 24, leng);
			break;

		default:
			badfield(drv);
			break;
	}
}

// 0x43: READ TOC
static void atapi_cmd_readtoc(IDEDRV drv) {

	SXSIDEV	sxsi;
	BOOL	msf;
	UINT	leng;
	UINT	format;
	UINT	start;
	CDTRK	trk;
	UINT	tracks;
	UINT8	*ptr;
	UINT	i;
	UINT	size;

	sxsi = getdisc(drv);
	if (sxsi == NULL) {
		return;
	}
	trk = sxsicd_gettrk(sxsi, &tracks);

	msf = drv->buf[1] & 2;
	start = drv->buf[6];
	leng = (drv->buf[7] << 8) + drv->buf[8];
	format = drv->buf[2] & 0x0f;
	if (format == 0) {
		format = (drv->buf[9] >> 6);
	}
	TRACEOUT(("atapi_cmd_readtoc fmt=%d leng=%d", format, leng));

	switch (format) {
	case 0: // track info
		if ((start != 0xaa) && (start > trk[tracks - 1].track)) {
			badfield(drv);
			break;
		}
		ZeroMemory(drv->buf, 4 + ((tracks + 1) * 8));
		drv->buf[2] = trk[0].track;
		drv->buf[3] = trk[tracks - 1].track;
		ptr = drv->buf + 4;
		for (i=0; i<=tracks; i++) {
			if ((i < tracks) && (trk[i].track < start)) {
				continue;
			}
			ptr[1] = trk[i].type;
			ptr[2] = trk[i].track;
			storepos(ptr + 4, trk[i].pos, msf);
			ptr += 8;
		}
		size = (UINT)(ptr - drv->buf);
		drv->buf[0] = (UINT8)((size - 2) >> 8);
		drv->buf[1] = (UINT8)(size - 2);
		senddata(drv, size, leng);
		break;

	case 1:	// multi session
		ZeroMemory(drv->buf, 12);
		drv->buf[1] = 0x0a;
		drv->buf[2] = 0x01;
		drv->buf[3] = 0x01;
		drv->buf[5] = trk[0].type;
		drv->buf[6] = trk[0].track;
		storepos(drv->buf + 8, trk[0].pos, msf);
		senddata(drv, 12, leng);
		break;

	default:
		badfield(drv);
		break;
	}
}

// 0x45, 0x47, 0xa5: PLAY AUDIO (pos = 0xffffffff: from the current position)
static void atapi_cmd_playaudio(IDEDRV drv, UINT32 pos, UINT32 leng) {

	SXSIDEV	sxsi;
	CDTRK	trk;

	if (pos == 0xffffffff) {
		pos = drv->dacurpos;
	}
	if (checkrange(drv, pos, 0) != SUCCESS) {
		return;
	}
	sxsi = sxsi_getptr(drv->sxsidrv);
	trk = sxsicd_findtrk(sxsi, pos);
	if ((leng) && ((trk == NULL) || (trk->type != CDTRK_AUDIO))) {
		sendsense(drv, ATAPI_SK_ILLEGAL_REQUEST,
									ATAPI_ASC_ILLEGAL_MODE_FOR_THIS_TRACK);
		return;
	}
	sound_sync();
	SNDCSEC_ENTER;
	stopaudio(drv);
	drv->dacurpos = pos;
	drv->dalength = leng;
	drv->daacc = 0;
	if (leng) {
		drv->daflag = 0x11;
		ideio.daplaying |= 1 << (drv->sxsidrv & 3);
	}
	SNDCSEC_LEAVE;
	cmddone(drv);
}

// 0x4B: PAUSE RESUME
static void atapi_cmd_pauseresume(IDEDRV drv) {

	sound_sync();
	SNDCSEC_ENTER;
	if (drv->buf[8] & 1) {
		// resume
		if (drv->daflag == 0x12) {
			ideio.daplaying |= 1 << (drv->sxsidrv & 3);
			drv->daflag = 0x11;
		}
	}
	else {
		// pause
		if (drv->daflag == 0x11) {
			ideio.daplaying &= ~(1 << (drv->sxsidrv & 3));
			drv->daflag = 0x12;
		}
	}
	SNDCSEC_LEAVE;
	cmddone(drv);
}

#endif	/* SUPPORT_IDEIO */

