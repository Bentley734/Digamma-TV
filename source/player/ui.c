// Digamma TV library and game tools. SPDX-License-Identifier: GPL-3.0-or-later
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <shlwapi.h>
#include <gdiplus.h>
#include <stdio.h>
#include <wchar.h>
#include <math.h>
#include "tv_ui.h"

enum { WIDTH_TV=960, HEIGHT_TV=540, TITLE_CHARS=320 };
typedef struct { int resource, left, top, right, bottom; } Layout;
// Label apertures in the provided 2688 x 1512 reference layouts.
static const Layout layouts[]={
    {102,1439,650,1744,953},
    {102,1439,650,1744,953},
    {102,1439,650,1744,953},
    {103,1398,781,1789,987},
    {104,1540,504,1779,808},
    {105,1444,579,1677,751},
    {106,1473,670,1769,987}
};
static const wchar_t *const systems[]={L"All systems",L"GB",L"GBC",L"GBA",L"NES",L"SNES",L"Genesis"};
static ULONG_PTR gdip;
static GpGraphics *g;
static GpFontFamily *sans;
static uint32_t *plates[7];
static wchar_t root[1024];
static const ARGB white=0xfffdfaf7, pink=0xffff5ca4, cyan=0xff6df5f3;
static int initialize(void)
{
    if(gdip) return 1;
    GdiplusStartupInput info={1,NULL,FALSE,FALSE};
    if(GdiplusStartup(&gdip,&info,NULL)!=Ok) return 0;
    if(GdipCreateFontFamilyFromName(L"Segoe UI",NULL,&sans)!=Ok) GdipGetGenericFontFamilySansSerif(&sans);
    DWORD n=GetModuleFileNameW(NULL,root,_countof(root));
    if(!n || n>=_countof(root) || !wcsrchr(root,L'\\')) root[0]=0;
    else *wcsrchr(root,L'\\')=0;
    return 1;
}
static GpBitmap *canvas(uint32_t *dst)
{
    GpBitmap *bmp=NULL;
    if(GdipCreateBitmapFromScan0(WIDTH_TV,HEIGHT_TV,WIDTH_TV*4,PixelFormat32bppARGB,(BYTE*)dst,&bmp)!=Ok) return NULL;
    if(GdipGetImageGraphicsContext(bmp,&g)!=Ok){GdipDisposeImage(bmp);return NULL;}
    GdipSetTextRenderingHint(g,TextRenderingHintAntiAliasGridFit);
    GdipSetSmoothingMode(g,SmoothingModeAntiAlias);
    GdipSetInterpolationMode(g,InterpolationModeHighQualityBicubic);
    GdipSetPixelOffsetMode(g,PixelOffsetModeHalf);
    return bmp;
}
static void finish(GpBitmap *bmp){GdipDeleteGraphics(g);g=NULL;GdipDisposeImage(bmp);}
static void rect(int x,int y,int w,int h,ARGB c)
{
    GpSolidFill *s=NULL;
    GdipCreateSolidFill(c,&s);GdipFillRectangleI(g,s,x,y,w,h);GdipDeleteBrush(s);
}
static void gradient(int x,int y,int w,int h,ARGB start,ARGB end,int horiz)
{
    GpLineGradient *s=NULL;
    GpRect r={x,y,w,h};
    if(GdipCreateLineBrushFromRectI(&r,start,end,horiz?LinearGradientModeHorizontal:LinearGradientModeVertical,WrapModeTileFlipXY,&s)==Ok){
        GdipFillRectangleI(g,s,x,y,w,h);GdipDeleteBrush(s);
    }
}
static void line(float x,float y,float x1,float y1,float width,ARGB c)
{
    GpPen *p=NULL;
    GdipCreatePen1(c,width,UnitPixel,&p);GdipDrawLine(g,p,x,y,x1,y1);GdipDeletePen(p);
}
static void disc(int x,int y,int d,ARGB c,int outline)
{
    if(outline){
        GpPen *p=NULL;GdipCreatePen1(c,1.65f,UnitPixel,&p);GdipDrawEllipseI(g,p,x,y,d,d);GdipDeletePen(p);
    }else{
        GpSolidFill *b=NULL;GdipCreateSolidFill(c,&b);GdipFillEllipseI(g,b,x,y,d,d);GdipDeleteBrush(b);
    }
}
static void label(const wchar_t *s,int x,int y,int w,int h,int size,int minimum,int bold,int centered,ARGB c)
{
    if(!s || !*s || !sans || w<1) return;
    GpStringFormat *fmt=NULL;
    GdipCreateStringFormat(StringFormatFlagsNoWrap,0,&fmt);
    GdipSetStringFormatLineAlign(fmt,StringAlignmentCenter);
    GdipSetStringFormatAlign(fmt,centered?StringAlignmentCenter:StringAlignmentNear);
    GdipSetStringFormatTrimming(fmt,StringTrimmingEllipsisCharacter);
    GpFont *f=NULL;
    for(;;){
        if(GdipCreateFont(sans,(float)size,bold?FontStyleBold:FontStyleRegular,UnitPixel,&f)!=Ok){GdipDeleteStringFormat(fmt);return;}
        RectF limit={0,0,4096,150},measured={0};
        GdipMeasureString(g,s,-1,f,&limit,fmt,&measured,NULL,NULL);
        if(measured.Width<=w || size<=minimum) break;
        GdipDeleteFont(f);
        size=max(minimum,min(size-1,(int)(size*(w-1)/measured.Width)));
    }
    RectF area={(REAL)x,(REAL)y,(REAL)w,(REAL)h};
    GpSolidFill *ink=NULL;
    GdipCreateSolidFill(c,&ink);
    GdipDrawString(g,s,-1,f,&area,fmt,ink);
    GdipDeleteBrush(ink);GdipDeleteFont(f);GdipDeleteStringFormat(fmt);
}
static void utf(const char *s,wchar_t *dst,int cap)
{
    if(!s || !MultiByteToWideChar(CP_UTF8,0,s,-1,dst,cap)) dst[0]=0;
}
static void game_title(const char *key,wchar_t *dst,int clean)
{
    const char *slash=key?strrchr(key,'/'):NULL;
    utf(slash?slash+1:key,dst,TITLE_CHARS);
    wchar_t *ext=wcsrchr(dst,L'.'); if(ext) *ext=0;
    if(!clean) return;
    for(wchar_t *p=dst;*p;p++) if(*p==L'_') *p=L' ';
    const wchar_t *remove[]={L" (USA)",L" (World)",L" (Europe)",L" (Japan)",L" (USA, Europe)",L" (Japan, USA)",L" [!]"};
    for(unsigned i=0;i<_countof(remove);++i){
        wchar_t *at=wcsstr(dst,remove[i]);
        if(at && at!=dst) memmove(at,at+wcslen(remove[i]),(wcslen(at+wcslen(remove[i]))+1)*sizeof *at);
    }
}
// The shop and wordmark stay fixed. Only the transparent console in the
// display case changes on a system switch. Keep the last composite for scrolling.
static uint32_t *shop,*showcase;
static int shown;
static GpImage *consoles;
static IStream *console_stream;
static uint32_t product[WIDTH_TV*HEIGHT_TV];
static GpImage *open_resource(int resource_id,IStream **source)
{
    HRSRC resource=FindResourceW(NULL,MAKEINTRESOURCEW(resource_id),MAKEINTRESOURCEW(10));
    if(!resource)return NULL;
    const BYTE *data=LockResource(LoadResource(NULL,resource));
    IStream *stream=data?SHCreateMemStream(data,SizeofResource(NULL,resource)):NULL;
    if(!stream)return NULL;
    GpImage *image=NULL;
    if(GdipLoadImageFromStream(stream,&image)!=Ok){IStream_Release(stream);return NULL;}
    *source=stream; // GDI+ needs the stream until the image is disposed.
    return image;
}
// Typeset the manufacturer's name once on the shared GB/GBC shell.
// Match the recessed plastic and the raised lettering beside it.
static void draw_gb_brand(void)
{
    gradient(537,145,92,23,0xff736869,0xff918687,0);
    const wchar_t *brand=L"Nintendo";
    label(brand,534,144,96,24,20,17,1,1,0xff403638);
    label(brand,534,141,96,24,20,17,1,1,0xffdfd6ce);
    label(brand,534,142,96,24,20,17,1,1,0xffa19695);
}
static uint32_t *load_plate(int resource_id)
{
    IStream *stream=NULL;
    GpImage *image=open_resource(resource_id,&stream);
    if(!image)return NULL;
    uint32_t *dst=calloc(WIDTH_TV*HEIGHT_TV,sizeof *dst);
    GpBitmap *bmp=dst?canvas(dst):NULL;
    if(bmp){
        if(resource_id==201){
            UINT w=0,h=0;GdipGetImageWidth(image,&w);GdipGetImageHeight(image,&h);
            int sw=min(w,h*16/9),sh=min(h,w*9/16);
            GdipDrawImageRectRectI(g,image,0,0,960,540,((int)w-sw)/2,((int)h-sh)/2,sw,sh,UnitPixel,NULL,NULL,NULL);
            gradient(0,0,530,540,0x9b0b0519,0x000b0519,1);
            gradient(0,407,960,133,0x000c0315,0x670c0315,0);
            // Keep the supplied PNG's alpha, palm detail and neon edge.
            // Draw it just once, independently of the selected cartridge.
            IStream *logo_stream=NULL;
            GpImage *logo=open_resource(203,&logo_stream);
            if(logo){
                GdipDrawImageRectI(g,logo,19,-15,222,125);
                GdipDisposeImage(logo);
                IStream_Release(logo_stream);
            }
        }else{
            GdipDrawImageRectRectI(g,image,0,0,960,540,643,369,1402,740,UnitPixel,NULL,NULL,NULL);
            if(resource_id==102)draw_gb_brand();
        }
        finish(bmp);
    }else{free(dst);dst=NULL;}
    GdipDisposeImage(image);IStream_Release(stream);
    return dst;
}
static uint32_t tint(uint32_t rgb,uint32_t color,int alpha)
{
    uint32_t mix=0xff000000;
    for(int shift=0;shift<24;shift+=8)
        mix|=((((rgb>>shift)&255)*(255-alpha)+((color>>shift)&255)*alpha+127)/255)<<shift;
    return mix;
}
static void draw_console(int sys)
{
    // Bounds in the 1536 x 1024 atlas include transparent gutters for
    // bicubic sampling. Each silhouette sits on the same glass shelf.
    static const struct { int l,t,r,b,width,cx; } sprites[]={
        {0},
        { 282, 33, 494,365, 95,824}, // GB
        {1045, 37,1257,364, 96,824}, // GBC
        { 167,415, 616,669,235,810}, // GBA
        { 795,428,1457,661,308,779}, // NES
        {  36,727, 708,985,308,779}, // SNES
        { 778,715,1495,996,308,779}  // Genesis
    };
    int l=sprites[sys].l,t=sprites[sys].t,sw=sprites[sys].r-l,sh=sprites[sys].b-t;
    int w=sprites[sys].width,h=min(149,(w*sh+sw/2)/sw);
    int x=sprites[sys].cx-w/2,y=333-h;
    GpSolidFill *shade=NULL;
    if(GdipCreateSolidFill(0x350d071a,&shade)==Ok){
        for(int i=0;i<4;i++)GdipFillEllipseI(g,shade,x+w/12+i*4,324+i,w-w/6-i*8,12-i*2);
        GdipDeleteBrush(shade);
    }
    GdipDrawImageRectRectI(g,consoles,x,y,w,h,l,t,sw,sh,UnitPixel,NULL,NULL,NULL);
}
static const uint32_t *cart_plate(int sys)
{
    if(sys==1)sys=2; // GB and GBC share the same cartridge resource.
    if(!plates[sys])plates[sys]=load_plate(layouts[sys].resource);
    return plates[sys];
}
static void compose_scene(uint32_t *dst,int sys)
{
    if(!shop){
        shop=load_plate(201);
        if(!shop){
            for(int i=0;i<WIDTH_TV*HEIGHT_TV;i++)dst[i]=0xff161225;
            return;
        }
    }
    if(!consoles)consoles=open_resource(202,&console_stream);
    if(!showcase)showcase=malloc(sizeof product);
    if(shown!=sys && showcase && consoles){
        shown=0;
        memcpy(showcase,shop,sizeof product);
        GpBitmap *bmp=canvas(showcase);
        if(bmp){
            draw_console(sys);
            finish(bmp);
            shown=sys;
        }
    }
    memcpy(dst,shown==sys?showcase:shop,sizeof product);
}
void tv_sample(uint8_t *rgba,int w,int h,int sys)
{
    if(!initialize())return;
    compose_scene(product,sys);
    // Sample the selected console and window at game resolution. A neutral
    // ramp and swatches make clipping and color changes easier to see.
    static const unsigned bars[]={0xffffff,0xffdf48,0x39e4ec,0x44d680,0xe546b8,0xfd5554,0x4568e2,0x13132c};
    int scene_h=h*5/6,crop=min(WIDTH_TV,360*w/scene_h);
    for(int y=0;y<h;y++) for(int x=0;x<w;x++){
        unsigned c;
        if(y<scene_h) c=product[(y*360/scene_h)*WIDTH_TV+WIDTH_TV-crop+x*crop/w];
        else if(y<(h+scene_h)/2) c=bars[8*x/w];
        else c=(x*16/w)*17u*0x10101u;
        *rgba++=(uint8_t)(c>>16);
        *rgba++=(uint8_t)(c>>8);
        *rgba++=(uint8_t)c;
        *rgba++=255;
    }
}
typedef struct { GpImage *image; int box; int x,y,w,h; } Print;
static int label_region(const wchar_t *path, Print *a)
{
    wchar_t sidecar[1550];
    if(swprintf(sidecar,_countof(sidecar),L"%ls.rect",path)<=0)return 0;
    DWORD attrs=GetFileAttributesW(sidecar);
    if(attrs==INVALID_FILE_ATTRIBUTES)return 1;
    if(attrs&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return 0;
    FILE *f=_wfopen(sidecar,L"rb");
    if(!f)return 0;
    int x=0,y=0,w=0,h=0;
    int valid=fscanf(f,"%5d %5d %5d %5d",&x,&y,&w,&h)==4;
    fclose(f);
    if(!valid||x<0||y<0||w<1||h<1||x+w>a->w||y+h>a->h)return 0;
    a->x=x;a->y=y;a->w=w;a->h=h;
    return 1;
}
static Print locate_art(const struct tv_ui *u,int sys,int box)
{
    wchar_t base[TITLE_CHARS],path[1536];
    Print none={0};
    if(!root[0]||!u->count)return none;
    game_title(u->games[u->index],base,0);
    if(!*base||wcspbrk(base,L"/\\:")||!wcscmp(base,L".."))return none;
    static const wchar_t *exts[]={L"png",L"jpg",L"jpeg"};
    for(int sub=0;sub<2;sub++)for(unsigned e=0;e<_countof(exts);e++){
        int n=swprintf(path,_countof(path),L"%ls\\%ls\\%ls%ls%ls.%ls",root,box?L"covers":L"labels",sub?L"":systems[sys],sub?L"":L"\\",base,exts[e]);
        WIN32_FILE_ATTRIBUTE_DATA attr;
        if(n<=0||!GetFileAttributesExW(path,GetFileExInfoStandard,&attr)||attr.nFileSizeHigh||
            !attr.nFileSizeLow||attr.nFileSizeLow>8*1024*1024||(attr.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))continue;
        GpImage *image=NULL;
        if(GdipLoadImageFromFile(path,&image)!=Ok)continue;
        UINT w=0,h=0;GdipGetImageWidth(image,&w);GdipGetImageHeight(image,&h);
        if(w>0 && h>0 && w<=8192 && h<=8192 && (uint64_t)w*h<=16777216){
            Print p={image,box,0,0,(int)w,(int)h};
            if(box||label_region(path,&p))return p;
        }
        GdipDisposeImage(image);
    }
    return none;
}
static Print choose_art(const struct tv_ui *u,int sys)
{
    Print result=locate_art(u,sys,u->boxart);
    if(!result.image)result=locate_art(u,sys,!u->boxart);
    return result;
}
static unsigned next_rand(unsigned *s){*s=*s*1664525u+1013904223u;return *s;}
static void original_label(int x,int y,int w,int h,int sys,const wchar_t *title)
{
    const ARGB skies[]={0xff5c2591,0xff004563,0xff102f80,0xff4f147a,0xff682b62,0xff282669};
    const ARGB dusk[]={0xfffe568e,0xff26d7de,0xfffc9658,0xffeb48b8,0xffff725e,0xffa087ff};
    unsigned seed=5;for(const wchar_t *s=title;*s;s++)seed=seed*31+*s;
    unsigned tone=seed%_countof(skies);
    int horiz=y+h*51/100;
    gradient(x,y,w,horiz-y+1,skies[tone],dusk[tone],0);
    gradient(x,horiz,w,y+h-horiz,dusk[tone],0xff221642,0);
    int d=h*43/100;
    disc(x+(w-d)/2,y+h/8,d,0xffffe2a3,0);
    for(int i=0;i<5;i++)rect(x+(w-d)/2,y+h/3+i*h/24,d,1+i/2,0xaaf16b86);
    for(int i=0;i<19;i++)disc(x+next_rand(&seed)%w,y+next_rand(&seed)%(h/4),1,0xb3fff5fb,0);
    for(int i=0;i<60;i++)rect(x+(int)(next_rand(&seed)%w),horiz+next_rand(&seed)%(h/4),w/8,1,0x6cfbdbbc);
    for(int i=0; i<w;){
        unsigned width=3+next_rand(&seed)%max(4,w/16);
        int height=2+(int)(next_rand(&seed)%(h/4));
        if(i>w*3/8 && i<w*5/8)height/=4;
        rect(x+i,horiz-height,width,height+2,0xff28173f);
        if(width>7)for(int row=4;row<height;row+=5)rect(x+i+2,horiz-row,3,2,0xfffc9f95);
        i+=(int)width+1;
    }
    gradient(x,horiz+1,w,y+h-horiz,0x00251936,0xff110c2e,0);
    for(int i=-5;i<=5;i++)line(x+w/2+i*w/10,horiz+1,x+w/2+i*w/4,y+h,0.8f,0x60fd7bce);
    rect(x,y+h*60/100,w,h,0xc21e1233);
    label(title,x+3,y+h*60/100,w-6,h*25/100,min(26,h/7),12,1,1,white);
    label(systems[sys],x,y+h*83/100,w,h*14/100,max(11,h/15),10,1,1,cyan);
}
static void bitmap_fit(const Print *p,int x,int y,int w,int h)
{
    double k=min(w/(double)p->w,h/(double)p->h);
    int aw=max(1,(int)lround(p->w*k)),ah=max(1,(int)lround(p->h*k));
    // Preserve the full print. Mismatched ratios receive a dark inset instead of cropping.
    if(aw<w-3 || ah<h-3){
        GdipDrawImageRectRectI(g,p->image,x-2,y-2,w+4,h+4,p->x,p->y,p->w,p->h,UnitPixel,NULL,NULL,NULL);
        rect(x-1,y-1,w+2,h+2,0xd9161022);
    }else{aw=w;ah=h;}
    GdipDrawImageRectRectI(g,p->image,x+(w-aw)/2,y+(h-ah)/2,aw,ah,p->x,p->y,p->w,p->h,UnitPixel,NULL,NULL,NULL);
}
static void draw_insert(const struct tv_ui *u,int sys,const Print *p)
{
    Layout a=layouts[sys];
    if(p->image){
        // Printed stock labels replace the whole sticker including its original platform strip.
        static const int windows[7][4]={
            {0},{1408,650,1775,952},{1408,650,1775,952},{1398,781,1789,987},
            {1540,482,1779,847},{1372,571,1813,782},{1419,660,1769,987}};
        a.left=windows[sys][0];a.top=windows[sys][1];a.right=windows[sys][2];a.bottom=windows[sys][3];
    }
    int x=(a.left-643)*960/1402,y=(a.top-369)*540/740;
    int w=(a.right-643)*960/1402-x+1,h=(a.bottom-369)*540/740-y+1;
    GdipSetClipRectI(g,x,y,w,h,CombineModeReplace);
    rect(x-1,y-1,w+2,h+2,0xff1a1420);
    if(p->image)bitmap_fit(p,x,y,w,h);
    else{
        wchar_t name[TITLE_CHARS]=L"Digamma";
        if(u->count)game_title(u->games[u->index],name,1);
        original_label(x,y,w,h,sys,name);
    }
    gradient(x,y,w,h/6,0x38fff3e5,0x00ffffff,0);
    gradient(x,y+h-6,w,6,0x00000000,0x43000000,0);
    GdipResetClip(g);
}
static void draw_case(const Print *p,int sys)
{
    // Retail packaging has its own beveled spine and glass base.
    int maxh=sys==5?344:390,maxw=sys==5?458:382;
    double k=min(maxw/(double)p->w,maxh/(double)p->h);
    int w=max(194,(int)lround(p->w*k)),h=max(248,(int)lround(p->h*k));
    int x=652-w/2,y=475-h;
    int l=x-18;
    for(int i=15;i>0;i--)rect(l-i/2,y+6-i/2,w+21+i,h-5+i,0x08000000);
    rect(l-2,y-4,w+25,h+8,0xff0c0914);
    gradient(l,y-3,17,h+3,0xff454355,0xff181620,1);
    gradient(l,y-2,6,h+2,0xff323344,0xff696270,1);
    rect(l+1,y,1,h,0x9be5bfd4);
    rect(l+15,y,2,h,0xff06070e);
    for(int i=0;i<12;i++)rect(l+4,y+10+i*3,8,1,0xb5141121);
    rect(l+4,446,8,18,pink);
    rect(l+4,433,8,10,cyan);
    rect(x-1,y-1,w+2,h+2,0xff0b0810);
    bitmap_fit(p,x,y,w,h);
    gradient(x,y,8,h,0x7d100e16,0x00000000,1);
    gradient(x,y,w,24,0x43fff0f7,0x00ffffff,0);
    gradient(x+w-7,y,7,h,0x00000000,0x5f140e21,1);
    line(l,y-3,x+w+4,y-3,1.4f,0xbaf7d9f3);
    line(x+w+3,y-1,x+w+3,474,1.7f,0xaaff93e6);
    line(x-3,y,x-3,474,1.2f,0x6bffffff);
    gradient(l,470,w+22,6,0x00000000,0x84150b1b,0);
    // Two metal supports overlap the box on the original base.
    for(int j=0;j<2;j++){
        int d=550+j*161;
        rect(d-1,461,40,28,0xff100e16);
        gradient(d,462,38,26,0xff4c4952,0xff17161b,0);
        rect(d,462,38,1,0xffb5abb9);
    }
}
// Matte for the five physical templates. Each run has a top, left, right
// (exclusive) and edge radius. The GB and GBC use the same grey shell.
typedef struct { int y, l, r, radius; } Edge;
static const Edge masks[][6]={
    {{0}},
    {{93,483,788,7},{111,483,816,4},{255,483,815,0},{477,0,0,0}},
    {{93,483,788,7},{111,483,816,4},{255,483,815,0},{477,0,0,0}},
    {{249,470,832,15},{293,478,823,0},{477,0,0,0}},
    {{83,478,822,2},{403,496,803,0},{477,0,0,0}},
    {{145,483,817,8},{158,407,892,5},{477,0,0,0}},
    {{212,476,820,13},{359,491,820,0},{378,476,820,0},{477,0,0,0}}
};
static int rounded(int y,int radius)
{
    if(y>=radius)return 0;
    return radius-(int)lround(sqrt((double)y*(2*radius-y)));
}
static void isolate_cart(int sys)
{
    const Edge *e=masks[sys];
    for(int y=0;y<540;y++){
        int left=0,right=0,top=e->y;
        if(y>=top && y<477){
            while(y>=e[1].y) e++;
            int cut=rounded(y-e->y,e->radius)+rounded(476-y,sys==6?11:4);
            left=e->l+cut;right=e->r-cut;
            if(sys==1||sys==2){
                if(y<111)right=788;
                if(y>=111&&y<115)left=483;
                if(y>121&&y<182&&(y-123+12)%12<4){left+=2;right-=2;}
            }
        }else if(y>=477&&y<504){
            left=525;right=774;
            if(y<487){left=550;right=751;}
        }
        uint32_t *row=product+y*960;
        memset(row,0,left*4);
        memset(row+right,0,(960-right)*4);
        if(!right)continue;
        if(y>=477 && y<487)memset(row+589,0,(711-589)*4);
        // Narrow reflected light along the molded outer edges.
        for(int j=0;j<8;j++){
            row[left+j]=tint(row[left+j],0xff87e4ff,75/(j+1));
            row[right-1-j]=tint(row[right-1-j],0xffff6bc0,121/(j+1));
        }
        if(y==masks[sys][0].y)
            for(int x=left;x<right;x++)row[x]=tint(row[x],0xffffc5ee,110);
    }
}
static int prepare_product(const struct tv_ui *u,int sys,const Print *p)
{
    if(p->box)memset(product,0,sizeof product);
    else{
        const uint32_t *plate=cart_plate(sys);
        if(!plate)return 0;
        memcpy(product,plate,sizeof product);
    }
    GpBitmap *bmp=canvas(product);
    if(!bmp)return 0;
    if(p->box){
        gradient(525,487,249,17,0xff43404d,0xff110e18,0);
        rect(526,487,247,2,0xff878494);
        rect(527,501,245,3,0xff0a0811);
        draw_case(p,sys);
    }else draw_insert(u,sys,p);
    finish(bmp);
    if(!p->box)isolate_cart(sys);
    return 1;
}
static int place_product(int sys,int box)
{
    // Anchor both versions to the same counter and leave the console visible.
    static const int centers[]={0,566,566,547,559,547,549};
    static const int scales[]={0,91,91,89,89,75,90};
    int center=centers[sys],scale=scales[sys];
    if(box)scale=min(scale,sys==3?81:85);
    int w=500*scale/100,h=435*scale/100;
    int x=center-w/2,y=468-h;
    GpBitmap *item=NULL;
    if(GdipCreateBitmapFromScan0(960,540,960*4,PixelFormat32bppARGB,(BYTE*)product,&item)!=Ok)return 405;
    GpSolidFill *shade=NULL;
    GdipCreateSolidFill(0x28070011,&shade);
    for(int i=0;i<9;i++)GdipFillEllipseI(g,shade,center-105-i*7,464-i,210+14*i,7+2*i);
    GdipDeleteBrush(shade);
    GdipDrawImageRectRectI(g,item,x,y,w,h,400,69,500,435,UnitPixel,NULL,NULL,NULL);
    GdipDisposeImage(item);
    return center-(box?(sys==5?249:214):(sys==5?245:184))*scale/100-12;
}
static void reflection(uint32_t *dst)
{
    for(int y=469;y<502;y++){
        int d=y-469;
        int sy=467-d;
        for(int x=376;x<726;x++){
            uint32_t *c=dst+960*y+x;
            int a=(33-d)*max(0,min(48,175-abs(x-551)))/27;
            *c=tint(*c,dst[960*sy+x],a);
        }
    }
}
static void keycap(int x,int y,const wchar_t *key,const wchar_t *action)
{
    disc(x,y,24,0xeaffffff,1);
    label(key,x,y-1,24,25,15,13,1,1,white);
    label(action,x+31,y-3,97,30,18,15,0,0,white);
}
static void shoulder(int x,int y,const wchar_t *key)
{
    const ARGB ink=0xb7ede4eb;
    line(x,y,x+30,y,1.4f,ink);line(x,y+20,x+30,y+20,1.4f,ink);
    line(x,y,x,y+20,1.4f,ink);line(x+30,y,x+30,y+20,1.4f,ink);
    label(key,x,y-2,30,23,13,12,1,1,white);
}
static void system_picker(int section)
{
    int x=267;
    shoulder(x,46,L"LB");shoulder(x+155,46,L"RB");
    label(systems[section],x+33,39,118,32,18,15,1,1,cyan);
}
static void status_text(const char *message)
{
    if(!message || !*message)return;
    wchar_t txt[512];utf(message,txt,_countof(txt));
    rect(33,425,550,45,0xf2110d19);
    rect(33,425,3,45,pink);
    label(txt,47,425,529,45,18,14,1,0,white);
}
// Keep edition names readable when a long ROM filename is selected.
static void game_row(wchar_t *title,int y,int end,int selected)
{
    int width=end-57;
    size_t len=wcslen(title);
    if(selected && len*10>(unsigned)width){
        wchar_t *split=NULL;
        int closest=(int)len;
        for(wchar_t *p=title+1;*p;p++)if(*p==L' '){
            int distance=abs((int)(p-title)-(int)len/2);
            if(distance<closest){closest=distance;split=p;}
        }
        if(split){
            *split=0;
            label(title,57,y,width,26,20,15,1,0,white);
            label(split+1,57,y+24,width,26,20,15,1,0,white);
            return;
        }
    }
    label(title,57,y-2,width,54,selected?30:24,selected?18:17,selected,0,selected?white:0xffdbd4d5);
}
static void library_menu(const struct tv_ui *u,int sys,const Print *p,int end)
{
    system_picker(u->section);
    int count=u->count,idx=u->index;
    int first=max(0,min(count-5,idx-2));
    int n=min(count,5);
    if(!count){
        label(L"No cartridges",40,108,340,48,30,20,1,0,white);
        label(L"Add games to Digamma-Desktop",40,170,340,34,20,15,0,0,white);
        label(L"in the roms folder, then press Y.",40,201,340,34,20,15,0,0,white);
    }else{
        line(43,110,43,110+n*53,2.1f,0x80ff579c);
        for(int j=0;j<n;j++){
            int i=j+first,sel=i==idx,y=110+j*53;
            wchar_t title[TITLE_CHARS];
            game_title(u->games[i],title,1);
            if(sel){
                gradient(43,y+1,end-43,51,0x31f84088,0x00f84088,1);
                rect(41,y,4,53,pink);
            }
            game_row(title,y,end,sel);
        }
        wchar_t meta[96];
        const wchar_t *view=!p->image?L"Custom label":p->box?L"Box art":L"Cartridge";
        swprintf(meta,_countof(meta),L"%ls   /   %02d of %02d   /   %ls%ls",systems[sys],idx+1,count,view,
                 p->image && p->box!=u->boxart?L" (auto)":L"");
        label(meta,42,380,end-42,36,16,14,1,0,0xffe3c5d1);
        if(u->resume[idx])label(L"START   Restart game",42,427,315,42,16,14,1,0,cyan);
    }
    status_text(u->message);
    gradient(0,465,960,25,0x00090012,0xcd090612,0);
    gradient(0,490,960,50,0xcd090612,0xe6080510,0);
    int pos=44;
    if(count){
        int resume=u->resume[idx];
        keycap(pos,489,L"A",resume?L"Resume":L"Play");
        pos+=resume?112:87;
    }
    keycap(pos,489,L"B",L"Exit");
    keycap(pos+80,489,L"X",u->boxart?L"Cartridge":L"Box art");
    keycap(pos+202,489,L"Y",L"Refresh");
    shoulder(807,491,L"LT");label(L"Settings",844,486,94,30,18,15,0,0,white);
}
static void tools_menu(const struct tv_ui *u)
{
    rect(0,0,960,540,0x7405020e);
    gradient(0,0,590,540,0xff100d19,0x00090512,1);
    rect(0,0,410,540,0xec110e19);
    rect(408,0,2,540,0x73ff65b3);
    wchar_t name[TITLE_CHARS],core[100],vol[36],slot[16];
    game_title(u->games[u->index],name,1);utf(u->core,core,_countof(core));
    label(L"GAME TOOLS",38,23,340,32,17,15,1,0,pink);
    label(name,36,51,348,48,29,19,1,0,white);
    label(core,38,95,340,26,16,14,0,0,cyan);
    swprintf(vol,_countof(vol),L"‹   %d%%   ›",u->volume);
    swprintf(slot,_countof(slot),L"Slot %d",u->save_slot>=1 && u->save_slot<=3?u->save_slot:1);
    const wchar_t *actions[]={L"Resume",L"Save state",L"Load state",L"Volume",L"Settings",L"Game library",L"Exit Digamma"};
    for(int i=0;i<(int)_countof(actions);i++){
        int y=130+i*41;
        int current=i==u->tool;
        if(current){
            gradient(39,y,330,40,0x57fe4b92,0x00fe4b92,1);rect(38,y,4,40,pink);
        }
        int empty=i==2&&!u->has_save;
        label(actions[i],54,y-1,216,40,22,17,current,0,empty?0xff9996a8:white);
        if(i>=1&&i<=3)label(i==3?vol:slot,251,y,120,40,18,16,1,1,empty?0xff9996a8:cyan);
        if(i==4)label(L"›",337,y-3,31,40,30,24,1,1,cyan);
    }
    keycap(39,485,L"A",L"Select");keycap(157,485,L"B",L"Resume");
    status_text(u->message);
}

// Reuse the library's idle cartridge scratch space for the current game.
// The full adjusted frame stays visible while the user changes its geometry.
static void settings_preview(const struct tv_ui *u,int sys)
{
    GpBitmap *frame=NULL;
    if(GdipCreateBitmapFromScan0(WIDTH_TV,HEIGHT_TV,WIDTH_TV*4,
       PixelFormat32bppARGB,(BYTE*)product,&frame)!=Ok)return;
    gradient(426,0,534,128,0xd8090616,0x62090616,0);
    wchar_t name[TITLE_CHARS],core[96],source[128];
    if(u->settings_game) {
        game_title(u->games[u->index],name,1);
        utf(u->core,core,_countof(core));
    } else {
        wcscpy(name,L"Picture preview");
        wcscpy(core,L"Sample");
    }
    swprintf(source,_countof(source),L"%ls   /   %ls",systems[sys],core);
    label(source,444,24,484,26,16,14,1,0,cyan);
    label(name,443,48,486,44,26,17,1,0,white);
    rect(441,94,494,284,0xc30d0919);
    gradient(447,100,482,272,0xffff69aa,0xff7affe8,1);
    GdipSetInterpolationMode(g,InterpolationModeHighQualityBilinear);
    GdipDrawImageRectI(g,frame,448,101,480,270);
    GdipDisposeImage(frame);
}
static void settings_hint(const struct tv_ui *u)
{
    wchar_t text[512];
    int error=u->message && *u->message;
    if(error)utf(u->message,text,_countof(text));
    else wcscpy(text,u->settings_hint);
    size_t n=wcslen(text);
    if(!n)return;
    rect(442,391,491,73,0xee100c1d);
    rect(442,391,4,73,error?pink:cyan);
    // Balance the two lines, keeping short instructions on a single line.
    wchar_t *split=NULL;
    if(n>43){
        for(wchar_t *p=text+1;*p;p++)if(*p==L' ' && p[1]){
            if(!split || abs((int)(p-text)-(int)n/2)<abs((int)(split-text)-(int)n/2))split=p;
        }
    }
    if(split){
        *split=0;
        label(text,459,399,462,28,18,15,0,0,white);
        label(split+1,459,426,462,28,18,15,0,0,white);
    }else label(text,459,391,462,73,18,15,0,0,white);
}
static void settings_menu(const struct tv_ui *u,int sys)
{
    // Leave the signature and console art from the selected system in view.
    gradient(229,0,197,92,0x00100d19,0x70100d19,1);
    label(L"SETTINGS",265,26,147,58,22,19,1,1,white);
    gradient(0,90,426,5,0x00100d19,0xf5100d19,0);
    rect(0,95,426,382,0xf5100d19);
    gradient(426,95,54,382,0x71100d19,0x00100d19,1);
    shoulder(38,97,L"LB");shoulder(366,97,L"RB");
    static const wchar_t *tabs[]={L"Emulation",L"Picture",L"Shared TV"};
    int tab_count=u->shared_available?3:2,tab_width=294/tab_count;
    for(int i=0;i<tab_count;i++){
        label(tabs[i],70+i*tab_width,86,tab_width,40,19,15,1,1,i==u->settings_tab?cyan:0xffafaaba);
    }
    rect(38,128,358,1,0x46c3b0ce);
    rect(78+u->settings_tab*tab_width,126,tab_width-16,3,cyan);
    int shared=u->settings_tab==TAB_SHARED;
    int count=min(VISIBLE_ROWS,u->settings_count);
    int first=max(0,u->settings_row-count+1);
    int step=count>6?41:52;
    for(int i=0;i<count;i++){
        int row=first+i;
        int y=136+i*step,selected=row==u->settings_row,reset=!shared && row==count-1;
        if(selected){
            gradient(38,y,363,step-1,0x78cd206b,0x29582a70,1);
            rect(37,y,4,step-1,pink);
        }
        if(reset)rect(38,y-1,358,1,0x52c3b0ce);
        label(u->settings_labels[row],49,y-1,186,step,20,16,selected,0,
              selected?white:reset?0xffff96c2:0xffe6dfe8);
        label(u->settings_values[row],250,y-1,130,step,19,14,1,1,selected?cyan:white);
        if(selected&&!reset){
            label(L"‹",231,y-3,21,step,27,24,1,1,cyan);
            label(L"›",378,y-3,21,step,27,24,1,1,cyan);
        }
    }
    if(shared){
        int thumb=count*step*count/u->settings_count;
        rect(410,136,3,count*step,0x404d456e);
        rect(410,136+first*step*count/u->settings_count,3,thumb,cyan);
    }
    if(u->settings_game || u->settings_tab==TAB_PICTURE || shared)settings_preview(u,sys);
    settings_hint(u);
    gradient(0,464,960,13,0x00090612,0xee090612,0);
    rect(0,477,960,63,0xee090612);
    int reset=!shared && count>0 && u->settings_row==count-1;
    keycap(40,489,L"A",reset?u->settings_values[count-1]:L"Change");
    keycap(164,489,L"B",L"Back");
    label(L"D-pad",278,485,70,31,17,15,1,0,cyan);
    label(reset?L"Navigate":L"Navigate and adjust",347,485,217,31,18,15,0,0,white);
    if(shared){
        wchar_t pos[32];
        swprintf(pos,_countof(pos),L"%d / %d",u->settings_row+1,u->settings_count);
        label(L"All TV apps",701,485,127,31,17,15,1,1,pink);
        label(pos,837,485,88,31,17,15,1,1,white);
    } else if(u->settings_tab==TAB_PICTURE) {
        label(L"Digamma only",772,485,164,31,17,15,1,1,cyan);
    }
}
void tv_render(uint32_t *bgra,const struct tv_ui *u)
{
    if(!bgra||!u||!initialize()) return;
    int sys=u->count?u->systems[u->index]:u->section;
    if(sys<1||sys>6)sys=3;
    Print p={0};
    int end=395;
    if(u->page==2){
        if(u->settings_game || u->settings_tab!=TAB_EMULATION)memcpy(product,bgra,sizeof product);
        compose_scene(bgra,sys);
    }else if(!u->page){
        p=choose_art(u,sys);
        compose_scene(bgra,sys);
        if(prepare_product(u,sys,&p)){
            GpBitmap *base=canvas(bgra);
            if(base){
                end=place_product(sys,p.box);
                finish(base);
                reflection(bgra);
            }
        }
    }
    GpBitmap *bmp=canvas(bgra);
    if(!bmp){if(p.image)GdipDisposeImage(p.image);return;}
    if(u->page==2)settings_menu(u,sys);
    else if(u->page==1)tools_menu(u);
    else library_menu(u,sys,&p,end);
    finish(bmp);
    if(p.image)GdipDisposeImage(p.image);
    for(int i=0;i<WIDTH_TV*HEIGHT_TV;i++)bgra[i]|=0xff000000;
}
void tv_shutdown_ui(void)
{
    for(unsigned i=0;i<_countof(plates);i++){free(plates[i]);plates[i]=NULL;}
    free(shop);shop=NULL;
    free(showcase);showcase=NULL;shown=0;
    if(consoles){GdipDisposeImage(consoles);consoles=NULL;}
    if(console_stream){IStream_Release(console_stream);console_stream=NULL;}
    if(sans){GdipDeleteFontFamily(sans);sans=NULL;}
    if(gdip){GdiplusShutdown(gdip);gdip=0;}
}
