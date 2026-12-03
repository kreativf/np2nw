#include "kmsdisp.h"
int kmsdisp_open(int w,int h,int s){return 1;} void kmsdisp_close(void){} int kmsdisp_active(void){return 0;}
double kmsdisp_scale(void){return 1;} unsigned kmsdisp_flips(void){return 0;} void kmsdisp_dirty(int a,int b){}
void kmsdisp_dirtylines(const unsigned char*d,int l,int s){} void kmsdisp_present(const void*p,int q){}
void kmsdisp_setheight(int h){}
