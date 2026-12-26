// Developer fixture, run from a scratch folder. SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.c"
#include <assert.h>
static uint32_t pixels[960*540];
static void save_png(const wchar_t *path,int x,int y,int w,int h)
{
    GpBitmap *b=NULL;
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    assert(GdipCreateBitmapFromScan0(w,h,960*4,PixelFormat32bppARGB,(BYTE *)(pixels+y*960+x),&b)==Ok);
    assert(GdipSaveImageToFile(b,path,&png,NULL)==Ok);
    GdipDisposeImage(b);
}
static void screenshot(struct tv_ui *u,const wchar_t *path)
{
    tv_render(pixels,u);
    if(u->count&&!u->page)assert(scenes[u->systems[u->index]] && plates[u->systems[u->index]]);
    for(int i=0;i<960*540;i++) assert(pixels[i]>>24==255);
    save_png(path,0,0,960,540);
}
static void check_choice(struct tv_ui *u,const char *game,int preferred,int expected)
{
    u->games[0]=game;
    u->boxart=preferred;
    Print p=choose_art(u,1);
    assert((p.image?p.box:-1)==expected && u->boxart==preferred);
    if(p.image)GdipDisposeImage(p.image);
}
static void test_art(struct tv_ui *u)
{
    // Sandbox fixture under a fresh generated subdirectory. No ROMs needed.
    wchar_t original[_countof(root)];
    wcscpy(original,root);
    assert(swprintf(root,_countof(root),L"%ls\\art-test-%lu-%llu",original,GetCurrentProcessId(),GetTickCount64())>0);
    assert(CreateDirectoryW(root,NULL) && SetCurrentDirectoryW(root));
    assert(CreateDirectoryW(L"labels",NULL) && CreateDirectoryW(L"covers",NULL));
    assert(CreateDirectoryW(L"labels\\GB",NULL) && CreateDirectoryW(L"covers\\GB",NULL));
    save_png(L"labels\\GB\\Single.png",0,0,80,80);
    save_png(L"covers\\GB\\Box.png",0,0,80,80);
    save_png(L"labels\\GB\\Pair.png",0,0,80,80);
    save_png(L"covers\\GB\\Pair.png",0,0,80,80);
    save_png(L"covers\\Wrong.png",0,0,80,80);
    save_png(L"labels\\Wrong.png",0,0,80,80);
    FILE *f=_wfopen(L"labels\\Wrong.png.rect",L"wb");
    assert(f);fputs("40 0 80 80\n",f);fclose(f);
    for(int i=0;i<=1;i++){
        check_choice(u,"GB/Single.gb",i,0);
        check_choice(u,"GB/Box.gb",i,1);
        check_choice(u,"GB/Pair.gb",i,i);
        check_choice(u,"GB/Missing.gb",i,-1);
        check_choice(u,"GB/Wrong.gb",i,1);
    }
    puts("Artwork checks passed for both preferences, single formats, pairs, missing images and invalid label regions.");
    wcscpy(root,original);assert(SetCurrentDirectoryW(original));
}
int main(void)
{
    struct tv_ui u={.count=6,.index=0,.games={"Neon Harbor.gbc","Coastline Rally.gbc","Pocket Waves.gbc","Harbor Lights.gbc","Moon Arcade.gbc","Seaside.gbc"}};
    for(int i=1;i<=6;i++){
        u.section=i;
        for(int j=0;j<u.count;j++)u.systems[j]=i;
        wchar_t buf[64];swprintf(buf,64,L"menu-%d.png",i);
        screenshot(&u,buf);
        for(int j=1;j<i;j++)assert(memcmp(scenes[i],scenes[j],sizeof pixels));
    }
    test_art(&u);
    u.games[0]="Sample";
    for(int i=3;i<=5;i++){
        wchar_t buf[64];
        u.section=i;
        u.systems[0]=i;
        for(int b=0;b<2;b++){
            u.boxart=b;
            swprintf(buf,_countof(buf),L"example-%d-%d.png",i,b);
            screenshot(&u,buf);
        }
    }
    u.games[0]="Neon Harbor.gba";
    u.section=3;u.index=3;u.systems[3]=3;u.resume[3]=1;
    u.games[3]="GBA/This is an unusually long game title with more than sixty characters (Europe).gba";
    screenshot(&u,L"long.png");
    u.page=1;u.core="mGBA";u.tool=3;u.volume=60;
    screenshot(&u,L"pause.png");
    u.count=0;u.page=0;u.index=0;
    screenshot(&u,L"empty.png");
    tv_shutdown_ui();
    return 0;
}
