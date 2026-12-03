#include <SDL.h>
typedef void TTF_Font;
#define TTF_STYLE_BOLD 1
#define TTF_STYLE_NORMAL 0
static int TTF_Init(void){return 0;} static void TTF_Quit(void){} static TTF_Font*TTF_OpenFont(const char*f,int s){return 0;}
static void TTF_CloseFont(TTF_Font*f){} static void TTF_SetFontStyle(TTF_Font*f,int s){} static int TTF_FontAscent(TTF_Font*f){return 0;}
static int TTF_FontHeight(TTF_Font*f){return 0;} static const char*TTF_GetError(void){return "";}
static int TTF_GlyphMetrics(TTF_Font*f,int c,int*a,int*b,int*d,int*e,int*g){return -1;}
static SDL_Surface*TTF_RenderUNICODE_Solid(TTF_Font*f,const Uint16*t,SDL_Color c){return 0;}
static SDL_Surface*TTF_RenderUTF8_Solid(TTF_Font*f,const char*t,SDL_Color c){return 0;}
static SDL_Surface*TTF_RenderGlyph_Solid(TTF_Font*f,Uint16 t,SDL_Color c){return 0;}
static int TTF_SizeUNICODE(TTF_Font*f,const Uint16*t,int*w,int*h){return -1;}
