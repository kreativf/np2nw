
#ifdef __cplusplus
extern "C" {
#endif

enum {
	SXSIMEDIA_DATA = 0x10,
	SXSIMEDIA_AUDIO = 0x20
};

enum {
	CDTRK_AUDIO		= 0x10,		/* ADR 1, control 0 */
	CDTRK_DATA		= 0x14		/* ADR 1, control 4 */
};

/* one track; after the last one follows the lead-out (track = 0xaa) */
typedef struct {
	UINT8	type;			/* CDTRK_xxx */
	UINT8	track;
	UINT32	pos;			/* INDEX 01 (LBA) */

	UINT32	start;			/* first sector: start of the PREGAP / INDEX 00 */
	UINT32	filepos;		/* first sector that is stored in the file */
	UINT32	filelen;		/* sectors stored in the file */
	UINT32	offset;			/* where they start in the file (bytes) */
	UINT16	secsize;		/* bytes per sector in the file */
	UINT8	file;			/* file number */
	UINT8	xa;				/* 2336: mode 2 data without header */
} _CDTRK, *CDTRK;

BRESULT sxsicd_open(SXSIDEV sxsi, const OEMCHAR *fname);

CDTRK sxsicd_gettrk(SXSIDEV sxsi, UINT *tracks);
CDTRK sxsicd_findtrk(SXSIDEV sxsi, UINT32 pos);
BRESULT sxsicd_readraw(SXSIDEV sxsi, long pos, void *buf);

#ifdef __cplusplus
}
#endif

