
#ifdef __cplusplus
extern "C" {
#endif

void filesel_fdd(REG8 drv);
void filesel_hdd(REG8 drv);
#if defined(SUPPORT_IDEIO)
BOOL filesel_cd(void);
#endif

#ifdef __cplusplus
}
#endif

