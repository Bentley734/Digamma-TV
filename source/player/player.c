// SPDX-License-Identifier: GPL-3.0-or-later
// Digamma TV. The player owns emulation, audio and a single VSRF producer.
// All front-end and core calls run serially on the same thread.
#define _WIN32_WINNT 0x0a00
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <xinput.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include <wchar.h>
#include "digamma_controls.h"
#include "emulation.h"
#include "rom_library.h"
#include "save_file.h"
#include "retro.h"
#include "sound.h"
#include "states.h"
#include "tv_ui.h"
#include "vsrf.h"

enum { W=960, H=540, LT=1<<16, PAD_A=XINPUT_GAMEPAD_A, PAD_B=XINPUT_GAMEPAD_B,
       PAD_X=XINPUT_GAMEPAD_X, PAD_Y=XINPUT_GAMEPAD_Y,
       UP=XINPUT_GAMEPAD_DPAD_UP, DOWN=XINPUT_GAMEPAD_DPAD_DOWN,
       LEFT=XINPUT_GAMEPAD_DPAD_LEFT, RIGHT=XINPUT_GAMEPAD_DPAD_RIGHT,
       LB=XINPUT_GAMEPAD_LEFT_SHOULDER, RB=XINPUT_GAMEPAD_RIGHT_SHOULDER };
static struct tv_ui ui;
static struct digamma_rom_library library;
static const char *keys[DIGAMMA_ROM_LIMIT]; /* paths in Windows' native encoding */
static char labels[DIGAMMA_ROM_LIMIT][(DIGAMMA_ROM_KEY_MAX+1)*3];
static char root[DIGAMMA_PATH_CAP], store[DIGAMMA_PATH_CAP], roms[DIGAMMA_PATH_CAP];
static char saves[DIGAMMA_PATH_CAP], volume_path[DIGAMMA_PATH_CAP], recent[DIGAMMA_ROM_KEY_MAX+1];
static char boxart_path[DIGAMMA_PATH_CAP];
static char settings_path[DIGAMMA_PATH_CAP];
static int recent_retro, loaded, retro, running, audio, changed, dirty, quit, focused, armed;
static unsigned previous, repeat_key;
static uint64_t repeat_at, notice_until, confirm_until;
static int confirm=-1;
static char message[192];
static uint32_t picture[W*H];
static double next_frame, next_battery, next_quick;
static const char *builtin[]={"", "binjgb","binjgb","mGBA","FCEUmm","LakeSnes","ClownMDEmu"};

// All stored values are one byte. Volume and artwork retain their original
// files so profiles created by older players can be opened unchanged.
struct options {
    uint8_t version, speed, swap, autosave, builtin_only;
    uint8_t scale, lines, brightness, contrast, saturation, gamma, warmth;
    uint8_t anti_ghost, save_slot;
};
static const struct options defaults={3,2,0,2,0, 0,0,100,100,100,100,10,1,1};
static struct options opt;
static const unsigned speeds[]={50,75,100,125,150,200};
static const unsigned intervals[]={0,10,30,60,120};
// Keep the existing saved index for aspect-preserving Fit. Native is 1:1.
enum { SCALE_AUTO, SCALE_FIT, SCALE_INTEGER, SCALE_STRETCH, SCALE_NATIVE, SCALE_COUNT };
static uint8_t palette[2][3][256];
static int filtered;

static int valid_options(const struct options *p)
{
    return p->version==defaults.version && p->anti_ghost<=1 && p->speed<_countof(speeds) && p->swap<=1 &&
        p->save_slot>=1 && p->save_slot<=3 &&
        p->autosave<_countof(intervals) && p->builtin_only<=1 && p->scale<SCALE_COUNT && p->lines<=4 &&
        p->brightness>=25 && p->brightness<=200 && p->contrast>=50 && p->contrast<=200 &&
        p->saturation<=200 && p->gamma>=50 && p->gamma<=200 && p->warmth<=20;
}

// Rebuild only on a settings change. Game frames use integer saturation
// and channel lookups, with no dependency on the previous displayed frame.
static void update_palette(void)
{
    filtered=opt.lines || opt.brightness!=100 || opt.contrast!=100 ||
             opt.saturation!=100 || opt.gamma!=100 || opt.warmth!=10;
    if (!filtered) return;
    for (int i=0;i<256;i++) {
        double level=0.5+(i/255.0-0.5)*(opt.contrast/100.0);
        double value=pow(max(0.0,level),100.0/opt.gamma)*opt.brightness*2.55;
        for (int c=0;c<3;c++) {
            double corrected=value*(1.0+(1-c)*(opt.warmth-10)*0.025);
            int channel=(int)min(255.0,corrected+0.5);
            palette[0][c][i]=(uint8_t)channel;
            palette[1][c][i]=(uint8_t)((channel*(10-opt.lines)+5)/10);
        }
    }
}

static void notice(const char *text)
{
    snprintf(message,sizeof message,"%s",text);
    ui.message=message;
    notice_until=GetTickCount64()+3700;
    dirty=1;
}

static void refresh_slot(void)
{
    ui.save_slot=opt.save_slot;
    ui.has_save=loaded && pc_state_exists(opt.save_slot);
}

static void slot_notice(const char *action)
{
    char text[96];
    snprintf(text,sizeof text,"%s slot %d.",action,opt.save_slot);
    notice(text);
}

static void clear_message(void)
{
    confirm=-1;
    if (ui.message) { ui.message=NULL; dirty=1; }
}

static int regular_dir(const char *path,int create)
{
    if (create && !CreateDirectoryA(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS) return 0;
    DWORD f=GetFileAttributesA(path);
    return f!=INVALID_FILE_ATTRIBUTES && (f&FILE_ATTRIBUTE_DIRECTORY) && !(f&FILE_ATTRIBUTE_REPARSE_POINT);
}

static int paths(const char *base)
{
    if (!*base || strlen(base)>DIGAMMA_PATH_CAP-70 || !regular_dir(base,0)) return 0;
    strcpy(root,base);
    snprintf(roms,sizeof roms,"%s\\roms",root);
    snprintf(store,sizeof store,"%s\\TV",root);
    snprintf(saves,sizeof saves,"%s\\saves",store);
    snprintf(volume_path,sizeof volume_path,"%s\\volume.bin",store);
    snprintf(boxart_path,sizeof boxart_path,"%s\\boxart.bin",store);
    snprintf(settings_path,sizeof settings_path,"%s\\settings.bin",store);
    if (!regular_dir(store,1) || !regular_dir(saves,1)) return 0;
    uint8_t volume=PC_DEFAULT_VOLUME_PERCENT,boxart=0;
    ui.volume=!digamma_read_save(volume_path,&volume,1) && volume<=100 ? volume : PC_DEFAULT_VOLUME_PERCENT;
    ui.boxart=!digamma_read_save(boxart_path,&boxart,1) && boxart==1;
    struct options disk={0};
    int read_error=digamma_read_save(settings_path,(uint8_t *)&disk,sizeof disk);
    // Only migrate exact legacy lengths. v1 predates anti-ghosting and
    // both v1 and v2 always saved manually to slot 1.
    if (read_error && (disk.version==1 || disk.version==2) &&
        !digamma_read_save(settings_path,(uint8_t *)&disk,disk.version==1 ? 12 : 13)) {
        if (disk.version==1) disk.anti_ghost=defaults.anti_ghost;
        disk.version=defaults.version;
        disk.save_slot=defaults.save_slot;
        read_error=0;
    }
    opt=!read_error && valid_options(&disk) ? disk : defaults;
    refresh_slot();
    update_palette();
    pc_sound_volume(ui.volume);
    return 1;
}

static void select_section(int section,const char *select)
{
    ui.index=ui.count=0;
    ui.section=section;
    memset(ui.counts,0,sizeof ui.counts);
    memset(ui.games,0,sizeof ui.games);
    for (size_t i=0;i<library.count;++i) {
        const char *key=library.names[i];
        int system=(int)digamma_rom_section(key)+1;
        if (system<1 || system>6) continue;
        ++ui.counts[0];
        ++ui.counts[system];
        if (section && section!=system) continue;
        int slot=ui.count++;
        ui.systems[slot]=system;
        ui.resume[slot]=!strcmp(key,recent);
        keys[slot]=key;
        wchar_t wide[DIGAMMA_ROM_KEY_MAX+1];
        int len=MultiByteToWideChar(CP_ACP,0,key,-1,wide,_countof(wide));
        if (!len || !WideCharToMultiByte(CP_UTF8,0,wide,len,labels[slot],sizeof labels[slot],NULL,NULL))
            strcpy(labels[slot],key);
        ui.games[slot]=labels[slot];
        if (select && !strcmp(select,key)) ui.index=slot;
    }
    dirty=1;
}

static void scan(int initial)
{
    char selected[DIGAMMA_ROM_KEY_MAX+1]={0};
    if (!initial && ui.count) strcpy(selected,keys[ui.index]);
    if (pc_state_recent(store,recent,sizeof recent,&recent_retro)) recent[0]=0;
    if (!regular_dir(roms,0) || digamma_rom_scan(&library,roms)) {
        library.count=0;
        notice("Check the Digamma-Desktop roms folder.");
    } else if (library.omitted) notice("Showing the first 256 cartridges.");
    select_section(ui.section,initial ? recent : selected);
}

static void silence(void)
{
    if (!audio) return;
    if (retro) pc_retro_set_audio(NULL); else digamma_set_audio_sink(NULL);
    pc_sound_stop();
    audio=0;
}

static void start_audio(void)
{
    if (audio || !ui.volume || speeds[opt.speed]!=100) return;
    if (!pc_sound_start()) return;
    audio=1;
    if (retro) pc_retro_set_audio(pc_sound_feed); else digamma_set_audio_sink(pc_sound_feed);
}

static int checkpoint(void)
{
    if (!loaded || !changed || !pc_state_available()) return 1;
    if (pc_state_save(0)) { notice(pc_state_error()); return 0; }
    changed=0;
    return 1;
}

static int persist(int suspend)
{
    if (!loaded) return 1;
    int failure=retro ? (suspend ? pc_retro_suspend() : pc_retro_save()) : digamma_save();
    if (failure) notice("Could not write battery data. Check TV\\saves.");
    return !failure;
}

static int freeze(void)
{
    silence();
    int ok=checkpoint();
    return persist(1) && ok;
}

static void unload(void)
{
    silence();
    pc_state_close();
    if (retro) pc_retro_close(); else digamma_close();
    loaded=running=changed=retro=0;
    ui.core=NULL;
    ui.page=ui.tool=ui.has_save=0;
}

static void release_gate(void)
{
    previous=repeat_key=0;
    armed=0;
}

static void begin_play(void)
{
    ui.page=0;
    running=1;
    clear_message();
    release_gate();
    dirty=0;
    next_frame=next_battery=next_quick=0;
}

static int launch_game(int resume)
{
    const char *key=keys[ui.index];
    const char *name=digamma_rom_basename(key);
    char rom[DIGAMMA_PATH_CAP], battery[DIGAMMA_PATH_CAP];
    if (digamma_rom_path(rom,roms,key,"") || digamma_rom_path(battery,saves,name,".srm")) {
        notice("Cartridge path too long.");
        return 0;
    }
    int code=-1;
    // Resume always uses the same core family as the saved state.
    if (resume ? recent_retro : !opt.builtin_only)
        code=pc_retro_load(root,rom,battery,digamma_rom_section(key));
    if (code>0) { notice(pc_retro_error()); return 0; }
    if (code<0 && resume && recent_retro) {
        notice("Resume needs the original core. Press Start to restart.");
        return 0;
    }
    retro=code==0;
    if (!retro) {
        if (digamma_rom_path(battery,saves,name,".sav")) { notice("Save path too long."); return 0; }
        enum digamma_system system=digamma_rom_system(key);
        int result=digamma_load(system,rom,battery);
        if (result) { notice(digamma_load_message(system,result)); return 0; }
    }
    loaded=1;
    ui.core=retro ? pc_retro_name(digamma_rom_section(key)) : builtin[ui.systems[ui.index]];
    int status=pc_state_open(store,key,rom,retro);
    if (resume && (status || pc_state_load(0))) {
        notice(pc_state_error());
        unload();
        return 0;
    }
    begin_play();
    return 1;
}

// Handheld LCDs use native geometry. Home consoles target a 4:3 TV even when
// the core changes its internal mode (for example, hi-res SNES). Fit the full
// original frame inside the panel without clipping a row or column.
// Map destination pixel centers to source pixels and convert RGBA to BGRA once.
static void video(struct digamma_video v)
{
    if (!v.rgba || !v.width || !v.height || v.width>4096 || v.height>4096 ||
        v.pitch<4*v.width) return;
    unsigned w=W,h=H;
    unsigned integer=min(W/v.width,H/v.height);
    int system=ui.count ? ui.systems[ui.index] : ui.section;
    if (opt.scale==SCALE_AUTO && system>=4) w=H*4/3;
    else if (opt.scale==SCALE_NATIVE && integer) { w=v.width; h=v.height; }
    else if (opt.scale==SCALE_INTEGER && integer) { w=integer*v.width; h=integer*v.height; }
    else if (opt.scale!=SCALE_STRETCH) {
        if (W*v.height>H*v.width) w=(H*v.width+v.height/2)/v.height;
        else h=(W*v.height+v.width/2)/v.width;
    }
    if (!w || !h) return;
    unsigned x0=(W-w)/2,y0=(H-h)/2;
    unsigned columns[W];
    for (unsigned x=0;x<w;x++) columns[x]=4*((2*x+1)*v.width/(2*w));
    unsigned prior[2]={UINT32_MAX,UINT32_MAX};
    for (unsigned y=0;y<H;++y) {
        uint32_t *dst=picture+y*W;
        if (y<y0 || y>=y0+h) {
            for (unsigned x=0;x<W;++x) dst[x]=0xff000000;
            continue;
        }
        unsigned row=(2*(y-y0)+1)*v.height/(2*h);
        unsigned shade=opt.lines ? ((y-y0)&1) : 0;
        if (row==prior[shade]) { memcpy(dst,dst-(opt.lines?2:1)*W,W*4); continue; }
        prior[shade]=row;
        const uint8_t *src=v.rgba+row*v.pitch;
        for (unsigned x=0;x<x0;x++) dst[x]=0xff000000;
        if (!filtered) for (unsigned x=0;x<w;x++) {
            const uint8_t *p=src+columns[x];
            dst[x0+x]=0xff000000u | ((uint32_t)p[0]<<16) | ((uint32_t)p[1]<<8) | p[2];
        } else for (unsigned x=0;x<w;x++) {
            const uint8_t *p=src+columns[x];
            int r=p[0],g=p[1],b=p[2];
            if (opt.saturation!=100) {
                int luma=(54*r+183*g+19*b+128)>>8;
                r=luma+(r-luma)*opt.saturation/100;
                g=luma+(g-luma)*opt.saturation/100;
                b=luma+(b-luma)*opt.saturation/100;
                r=max(0,min(255,r)); g=max(0,min(255,g)); b=max(0,min(255,b));
            }
            dst[x0+x]=0xff000000u | (palette[shade][0][r]<<16) |
                      (palette[shade][1][g]<<8) | palette[shade][2][b];
        }
        for (unsigned x=x0+w;x<W;x++) dst[x]=0xff000000;
    }
}

static struct digamma_video current_video(void)
{
    return retro ? pc_retro_pixels() : digamma_pixels();
}

static int render(void)
{
    if (loaded) video(current_video());
    else if (ui.page==2 && ui.settings_tab!=TAB_EMULATION) {
        // Feed the same scaler and color pipeline as a cartridge without
        // loading a core or reading any game, save or cover art files.
        static uint8_t sample[320*240*4];
        static int cached;
        int sys=ui.count?ui.systems[ui.index]:ui.section;
        if (sys<1 || sys>6) sys=3;
        unsigned w=sys<3?160:sys==3?240:sys==6?320:256;
        unsigned h=sys<3?144:sys==3?160:sys==4?240:224;
        if (cached!=sys) { tv_sample(sample,w,h,sys); cached=sys; }
        video((struct digamma_video){sample,w,h,w*4});
    }
    if (!running) {
        tv_render(picture,&ui);
        // Text drawn via a GDI DIB can leave zero alpha on an otherwise
        // completely opaque pixel.
        for (int i=0;i<W*H;++i) picture[i]|=0xff000000u;
    }
    dirty=0;
    tv_motion_mode(running && focused && opt.anti_ghost);
    return tv_publish((const uint8_t *)picture);
}

static void tools(void)
{
    running=0;
    ui.page=1;
    ui.tool=0;
    clear_message();
    freeze();
    refresh_slot();
    if (!pc_state_available()) notice("This core does not support save states.");
    release_gate();
    dirty=1;
}

static void leave_game(int close_tv)
{
    if (!checkpoint() || !persist(0)) return;
    unload();
    if (close_tv) quit=1;
    else { scan(0); release_gate(); }
}

static void set_volume(uint8_t level)
{
    ui.volume=level;
    pc_sound_volume(level);
    if (digamma_replace_save(volume_path,&level,1)) notice("Could not save volume.");
    dirty=1;
}

static void change_volume(int step)
{
    set_volume((uint8_t)max(0,min(100,ui.volume+step*5)));
}

enum { RESET_TAB=7 };
// The receiver owns the shared values. Never serialize them to settings.bin.
static int refresh_shared(void)
{
    int values[TV_OPTION_COUNT];
    int available=focused && tv_read_options(values);
    int different=available!=ui.shared_available;
    if (available && memcmp(values,ui.shared,sizeof values)) {
        memcpy(ui.shared,values,sizeof values);
        different|=ui.settings_tab==TAB_SHARED;
    }
    ui.shared_available=available;
    if (!available && ui.settings_tab==TAB_SHARED) {
        ui.settings_tab=TAB_PICTURE;
        ui.settings_row=0;
        different=1;
    }
    return different;
}

static void describe_shared(void)
{
    static const wchar_t *names[TV_OPTION_COUNT]={
        L"Exposure",L"Glow",L"TV brightness",L"Texture resolution",L"Target FPS",
        L"Picture in picture",L"PiP focus zoom",L"PiP behind menus",L"Hide back of TV",
        L"Lock nearest TV",L"Power on at launch",L"TV aspect ratio",L"CRT scanlines"
    };
    static const wchar_t *tips[TV_OPTION_COUNT]={
        L"Set exposure on the native TV. Anti-ghosting bypasses HDR in close-up.",
        L"Set the native TV glow. Anti-ghosting bypasses HDR in close-up.",
        L"Adjust the whole TV. For game colors only, use the Picture tab.",
        L"Choose the texture size of the in-world TV.",
        L"Set the TV frame rate target. Game speed stays the same.",
        L"Show a second picture and choose its position.",
        L"Enlarge picture in picture while watching the TV.",
        L"Set how picture in picture appears behind menus.",
        L"Show the screen only from the front of the TV.",
        L"Automatically lock onto the nearest TV.",
        L"Turn on the TV when the game starts.",
        L"Change the aspect ratio of the whole TV.",
        L"Add scanlines across the TV, including its menus."
    };
    static const wchar_t *glow[]={L"Off",L"Soft",L"Vivid",L"High"};
    static const wchar_t *res[]={L"360p",L"540p",L"720p"};
    static const wchar_t *pip[]={L"Off",L"Top left",L"Top right",L"Bottom left",L"Bottom right",L"Center"};
    static const wchar_t *menus[]={L"Dim",L"Full",L"Hide"};
    static const wchar_t *aspect[]={L"Auto",L"16:9",L"4:3",L"21:9",L"Fill"};
    ui.settings_count=TV_OPTION_COUNT;
    for(int i=0;i<TV_OPTION_COUNT;i++){
        ui.settings_labels[i]=names[i];
        wchar_t *dst=ui.settings_values[i];
        int v=ui.shared[i];
        switch(i) {
        case TV_EV: swprintf(dst,40,L"+%d EV",v); break;
        case TV_GLOW: wcscpy(dst,glow[v]); break;
        case TV_BRIGHT: swprintf(dst,40,L"%d%%",v); break;
        case TV_RES: wcscpy(dst,res[v]); break;
        case TV_FPS: swprintf(dst,40,L"%d fps",v); break;
        case TV_PIP: wcscpy(dst,pip[v]); break;
        case TV_MENUS: wcscpy(dst,menus[v]); break;
        case TV_ASPECT: wcscpy(dst,aspect[v]); break;
        default: wcscpy(dst,v?L"On":L"Off"); break;
        }
    }
    wcscpy(ui.settings_hint,ui.settings_row==TV_EV && !ui.shared[TV_GLOW] ?
           L"Enable Glow below to see exposure changes." : tips[ui.settings_row]);
    dirty=1;
}

static void adjust_shared(int row,int dir)
{
    static const int fps[]={15,24,30,45,60};
    static const int counts[TV_OPTION_COUNT]={0,4,0,3,0,6,2,3,2,2,2,5,2};
    int v=ui.shared[row];
    if (row==TV_EV) v=max(0,min(5,v+dir));
    else if (row==TV_BRIGHT) v=max(50,min(300,v+10*dir));
    else if (row==TV_FPS) {
        int i=0;
        while (i<4 && fps[i]<v) ++i;
        v=fps[(i+dir+5)%5];
    } else v=(v+dir+counts[row])%counts[row];
    if (v!=ui.shared[row] && tv_set_option(row,v)) ui.shared[row]=v;
}

static void describe_settings(void)
{
    ui.settings_game=loaded;
    if (ui.settings_tab==TAB_SHARED) { describe_shared(); return; }
    static const wchar_t *names[2][8]={
        {L"Volume",L"Speed",L"Swap A / B",L"Auto-save",L"Core",L"Anti-ghosting",L"Save slot",L"Reset emulation"},
        {L"Scaling",L"Scanlines",L"Brightness",L"Contrast",L"Saturation",L"Gamma",L"Temperature",L"Reset picture"}
    };
    static const wchar_t *help[2][8]={
        {L"Set game audio volume. The speaker is muted at zero.",
         L"Game audio plays at 100% speed. Other speeds are muted.",
         L"Switch the two buttons in games. Menu controls stay the same.",
         L"Quick Resume interval. Pausing still saves, even when set to Off.",
         L"Applies on a fresh start. Resume keeps the saved core. Saves may differ.",
         L"Sharpen motion in clear close-ups. Off uses just the native TV screen.",
         L"Save state and Load state use this slot. Quick Resume stays separate.",
         L"Restore emulation defaults and select slot 1. Keeps all saves."},
        {L"Auto fits handhelds and shows home consoles at 4:3.",
         L"Darken alternating lines on the game picture.",
         L"Adjust the light level of the game. Black borders stay black.",
         L"Increase or decrease the difference between shadows and highlights.",
         L"Adjust color intensity. Set to zero for grayscale.",
         L"Raise gamma to brighten midtones or lower it to deepen them.",
         L"Move left for cooler blues and right for warmer reds.",
         L"Restore the original game colors, automatic scaling and no scanlines."}
    };
    static const wchar_t *scale_names[]={L"Auto",L"Fit",L"Integer",L"Stretch",L"Native"};
    static const wchar_t *scale_help[]={
        L"Auto fits handhelds and shows home consoles at 4:3.",
        L"Fit the original pixel proportions to the TV.",
        L"Use whole pixel multiples. Large frames shrink to fit.",
        L"Fill the entire TV. The original proportions may change.",
        L"Show one TV pixel per game pixel. Large frames shrink to fit."
    };
    int tab=ui.settings_tab,row=ui.settings_row;
    ui.settings_count=8;
    for (int i=0;i<ui.settings_count;i++) ui.settings_labels[i]=names[tab][i];
    wchar_t (*v)[40]=ui.settings_values;
    if (tab) {
        wcscpy(v[0],scale_names[opt.scale]);
        if (opt.lines) swprintf(v[1],40,L"%d%%",10*opt.lines);
        else wcscpy(v[1],L"Off");
        swprintf(v[2],40,L"%d%%",opt.brightness);
        swprintf(v[3],40,L"%d%%",opt.contrast);
        swprintf(v[4],40,L"%d%%",opt.saturation);
        swprintf(v[5],40,L"%.2f",opt.gamma/100.0);
        if (opt.warmth==10) wcscpy(v[6],L"Neutral");
        else swprintf(v[6],40,L"%+d",opt.warmth-10);
    } else {
        swprintf(v[0],40,L"%d%%",ui.volume);
        swprintf(v[1],40,L"%u%%",speeds[opt.speed]);
        wcscpy(v[2],opt.swap?L"On":L"Off");
        if (opt.autosave) swprintf(v[3],40,L"%u sec",intervals[opt.autosave]);
        else wcscpy(v[3],L"Off");
        wcscpy(v[4],opt.builtin_only?L"Built-in":L"Auto");
        wcscpy(v[5],opt.anti_ghost?L"On":L"Off");
        swprintf(v[6],40,L"Slot %d",opt.save_slot);
    }
    wcscpy(v[ui.settings_count-1],confirm==RESET_TAB?L"Confirm":L"Reset");
    wcscpy(ui.settings_hint,confirm==RESET_TAB?L"Press A again to reset just this tab.":
           tab && !row ? scale_help[opt.scale] : help[tab][row]);
    dirty=1;
}

static void open_settings(void)
{
    clear_message();
    ui.page=2;
    ui.settings_tab=ui.settings_row=0;
    refresh_shared();
    describe_settings();
    release_gate();
}

static void settings_action(unsigned press,uint64_t now)
{
    int confirmed=confirm==RESET_TAB && now<confirm_until;
    clear_message();
    if (press&(PAD_B|LT)) {
        ui.page=loaded?1:0;
        dirty=1;
        release_gate();
        return;
    }
    int n=ui.settings_count,row=ui.settings_row,tab=ui.settings_tab;
    if (press&(LB|RB)) {
        int tabs=ui.shared_available?3:2;
        ui.settings_tab=(tab+tabs+(press&LB?-1:1))%tabs;
        ui.settings_row=0;
    } else if (press&(UP|DOWN)) {
        ui.settings_row=(row+(press&UP ? n-1 : 1))%n;
    } else if (press&(LEFT|RIGHT|PAD_A)) {
        int d=(press&LEFT)?-1:1;
        struct options before=opt;
        if (tab==TAB_SHARED) {
            adjust_shared(row,d);
        } else if (row==n-1) {
            if (press&PAD_A) {
                if (!confirmed) { confirm=RESET_TAB; confirm_until=now+3600; }
                else if (tab) {
                    opt.scale=defaults.scale; opt.lines=defaults.lines;
                    opt.brightness=defaults.brightness; opt.contrast=defaults.contrast;
                    opt.saturation=defaults.saturation; opt.gamma=defaults.gamma; opt.warmth=defaults.warmth;
                } else {
                    opt.speed=defaults.speed; opt.swap=defaults.swap;
                    opt.autosave=defaults.autosave; opt.builtin_only=defaults.builtin_only;
                    opt.anti_ghost=defaults.anti_ghost;
                    opt.save_slot=defaults.save_slot;
                    set_volume(PC_DEFAULT_VOLUME_PERCENT);
                }
            }
        } else if (tab) {
            uint8_t *fields[]={&opt.scale,&opt.lines,&opt.brightness,&opt.contrast,&opt.saturation,&opt.gamma,&opt.warmth};
            const int low[]={0,0,25,50,0,50,0},high[]={SCALE_COUNT-1,4,200,200,200,200,20};
            int value=*fields[row]+d*(row>=2 && row<=5 ? 5 : 1);
            if (!row) value=(value+SCALE_COUNT)%SCALE_COUNT;
            *fields[row]=(uint8_t)min(high[row],max(low[row],value));
        } else {
            switch (row) {
            case 0: change_volume(d); break;
            case 1: opt.speed=(opt.speed+d+6)%6; break;
            case 2: opt.swap=!opt.swap; break;
            case 3: opt.autosave=(opt.autosave+d+5)%5; break;
            case 4: opt.builtin_only=!opt.builtin_only; break;
            case 5: opt.anti_ghost=!opt.anti_ghost; break;
            case 6: opt.save_slot=1+(opt.save_slot-1+d+3)%3; break;
            }
        }
        if (memcmp(&opt,&before,sizeof opt)) {
            if (opt.save_slot!=before.save_slot) refresh_slot();
            if (tab) update_palette();
            if (digamma_replace_save(settings_path,(const uint8_t *)&opt,sizeof opt))
                notice("Could not save TV settings.");
        }
    }
    describe_settings();
}

static void tools_action(unsigned press,uint64_t now)
{
    if (press&(PAD_B|LT)) { begin_play(); return; }
    if (press&(UP|DOWN)) {
        clear_message();
        ui.tool=(ui.tool+(press&UP ? 6 : 1))%7;
        dirty=1;
        return;
    }
    if (ui.tool==3 && (press&(LEFT|RIGHT))) { change_volume(press&LEFT ? -1 : 1); return; }
    if (!(press&PAD_A)) return;
    if (ui.tool==0) { begin_play(); return; }
    if (ui.tool==4) { open_settings(); return; }
    if (ui.tool==5 || ui.tool==6) { leave_game(ui.tool==6); return; }
    if (ui.tool!=1 && ui.tool!=2) return;
    if (!pc_state_available()) { notice("Save states unavailable."); return; }
    if (ui.tool==2 && !ui.has_save) { slot_notice("No save in"); return; }
    if (ui.has_save && (confirm!=ui.tool || now>=confirm_until)) {
        confirm=ui.tool;
        confirm_until=now+3600;
        slot_notice(ui.tool==1 ? "Press A again to replace" : "Press A again to load");
        return;
    }
    clear_message();
    if (ui.tool==1) {
        if (pc_state_save(opt.save_slot)) notice(pc_state_error());
        else { ui.has_save=1; slot_notice("Game saved to"); }
    } else if (pc_state_load(opt.save_slot)) notice(pc_state_error());
    else { changed=1; begin_play(); }
}

static uint16_t cartridge_keys(unsigned pad)
{
    uint16_t k=0;
    if (pad&UP) k|=DIGAMMA_UP;
    if (pad&DOWN) k|=DIGAMMA_DOWN;
    if (pad&LEFT) k|=DIGAMMA_LEFT;
    if (pad&RIGHT) k|=DIGAMMA_RIGHT;
    if (pad&PAD_A) k|=opt.swap?DIGAMMA_B:DIGAMMA_A;
    if (pad&PAD_B) k|=opt.swap?DIGAMMA_A:DIGAMMA_B;
    if (pad&PAD_X) k|=FB_DIGAMMA_TRIANGLE; /* SNES X / Genesis C */
    if (pad&PAD_Y) k|=FB_DIGAMMA_L3; /* SNES Y / Genesis Z */
    if (pad&LB) k|=FB_DIGAMMA_L2;
    if (pad&RB) k|=FB_DIGAMMA_R2;
    if (pad&XINPUT_GAMEPAD_START) k|=DIGAMMA_START;
    if (pad&XINPUT_GAMEPAD_BACK) k|=DIGAMMA_SELECT;
    return k;
}

static void browse(unsigned press)
{
    if (press&PAD_B) { quit=1; return; }
    if (press&LT) { open_settings(); return; }
    if (press&PAD_Y) { scan(0); return; }
    if (press&PAD_X) {
        uint8_t choice=(uint8_t)!ui.boxart;
        ui.boxart=choice;
        if (digamma_replace_save(boxart_path,&choice,1)) notice("Could not save the artwork setting.");
        dirty=1;
        return;
    }
    if (press&(LB|RB)) {
        select_section((ui.section+(press&LB?6:1))%7,NULL);
        return;
    }
    if (!ui.count) return;
    if ((press&PAD_A) || ((press&XINPUT_GAMEPAD_START) && ui.resume[ui.index])) {
        launch_game(!(press&XINPUT_GAMEPAD_START) && ui.resume[ui.index]);
        return;
    }
    if (press&UP) ui.index=(ui.index+ui.count-1)%ui.count;
    else if (press&DOWN) ui.index=(ui.index+1)%ui.count;
    else if (press&LEFT) ui.index=max(0,ui.index-5);
    else if (press&RIGHT) ui.index=min(ui.count-1,ui.index+5);
    dirty=1;
}

static unsigned map_pad(const XINPUT_GAMEPAD *p)
{
    unsigned buttons=p->wButtons;
    if (p->sThumbLX<-16500) buttons|=LEFT;
    if (p->sThumbLX>16500) buttons|=RIGHT;
    if (p->sThumbLY<-16500) buttons|=DOWN;
    if (p->sThumbLY>16500) buttons|=UP;
    if (p->bLeftTrigger>95) buttons|=LT;
    return buttons;
}

static void set_focus(int value)
{
    if (focused==value) return;
    focused=value;
    release_gate();
    if (!value) {
        clear_message();
        if (running) dirty=1; // Publish one final native-only paused frame.
        if (ui.page==2) { refresh_shared(); describe_settings(); }
    }
    else if (ui.message) notice_until=GetTickCount64()+3700;
    if (!value && running && !freeze()) {
        // Keep the cartridge open if the disk is unavailable. Leave the
        // tools on screen, so the user can retry instead of losing progress.
        running=0;
        ui.page=1;
        ui.tool=0;
        refresh_slot();
        dirty=1;
    }
    if (value) {
        if (running) next_frame=next_battery=next_quick=0;
        else dirty=1;
    }
}

// On every ownership change and every transition into a cartridge, ignore
// the entire held input sequence until a neutral report is seen.
static unsigned controller(unsigned raw,uint64_t now)
{
    if (!focused) return 0;
    if (!armed) {
        if (!raw) armed=1;
        return 0;
    }
    if (raw&XINPUT_GAMEPAD_LEFT_THUMB) { release_gate(); return 0; }
    unsigned press=raw&~previous;
    previous=raw;
    if (running) {
        if (press&LT) { tools(); return 0; }
        return raw;
    }
    if (ui.message && now>=notice_until) clear_message();
    if (ui.page==2 && refresh_shared()) {
        describe_settings();
        // Do not apply an input intended for a revoked tab to a local control.
        if (!ui.shared_available) { release_gate(); return 0; }
    }
    if (ui.page==2 && confirm==RESET_TAB && now>=confirm_until) {
        clear_message();
        describe_settings();
    }
    unsigned arrows=raw&(LEFT|RIGHT|UP|DOWN);
    if (arrows && arrows==raw && !(arrows&(arrows-1))) {
        if (arrows!=repeat_key) { repeat_key=arrows; repeat_at=now+360; }
        else if (now>=repeat_at) { press|=arrows; repeat_at=now+108; }
    } else repeat_key=0;
    if (press) {
        if (ui.page==2) settings_action(press,now);
        else if (ui.page==1) tools_action(press,now);
        else { clear_message(); browse(press); }
    }
    return 0;
}

static void core_frame(unsigned buttons)
{
    uint16_t keys_now=cartridge_keys(buttons);
    if (retro) pc_retro_frame(keys_now); else digamma_frame(keys_now);
    changed=1;
}

// Emulation follows cartridge timing. Only publish the latest complete frame
// when catching up, never burst a queue of old pictures at the receiver.
static void advance(double now,unsigned buttons)
{
    if (!running || !focused || !armed || now<next_frame) return;
    if (!next_frame) {
        start_audio();
        next_frame=now;
        next_battery=now+5;
        next_quick=now+intervals[opt.autosave];
    }
    double interval=retro ? pc_retro_frame_seconds() : digamma_frame_seconds();
    interval*=100.0/speeds[opt.speed];
    if (now-next_frame>interval*3) next_frame=now;
    for (int i=0;i<3 && now>=next_frame;++i) {
        core_frame(buttons);
        next_frame+=interval;
    }
    dirty=1;
    int ok=1;
    if (now>=next_battery) { ok=persist(0); next_battery=now+5; }
    if (opt.autosave && now>=next_quick) { ok=checkpoint()&&ok; next_quick=now+intervals[opt.autosave]; }
    if (!ok) {
        silence();
        running=0;
        ui.page=1;
        ui.tool=0;
        refresh_slot();
        release_gate();
    }
}

#ifndef DIGAMMA_TV_TEST
static int poll_pad(unsigned *pad,uint64_t now)
{
    static DWORD slot=XUSER_MAX_COUNT;
    static uint64_t retry;
    XINPUT_STATE state;
    *pad=0;
    if (slot<XUSER_MAX_COUNT) {
        if (XInputGetState(slot,&state)==ERROR_SUCCESS) {
            *pad=map_pad(&state.Gamepad);
            return 1;
        }
        slot=XUSER_MAX_COUNT;
        release_gate();
    }
    if (now>=retry) {
        retry=now+500;
        for (DWORD i=0;i<XUSER_MAX_COUNT;++i) {
            if (XInputGetState(i,&state)!=ERROR_SUCCESS) continue;
            slot=i;
            *pad=map_pad(&state.Gamepad);
            release_gate();
            return 1;
        }
    }
    return 0;
}

static int strip(wchar_t *path)
{
    wchar_t *slash=wcsrchr(path,L'\\');
    if (!slash || slash-path<3) return 0;
    *slash=0;
    return 1;
}

static int run(HANDLE host,DWORD host_id)
{
    LARGE_INTEGER rate,t;
    QueryPerformanceFrequency(&rate);
    uint64_t start=GetTickCount64(),hidden_at=0;
    int attached=0;
    scan(1);
    if (!render()) return 5;
    while (WaitForSingleObject(host,0)==WAIT_TIMEOUT) {
        uint64_t now=GetTickCount64();
        int remote=tv_focused();
        int visible=tv_visible();
        if (visible) { attached=1; hidden_at=0; }
        if ((!attached && now-start>20000) || tv_lost_reader()) break;
        if (attached && !visible) {
            if (!hidden_at) hidden_at=now;
            if (now-hidden_at>=100) break;
        }
        DWORD foreground=0;
        if (remote) GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
        set_focus(remote && visible && foreground==host_id);
        unsigned held=0;
        if (focused) {
            unsigned pad=0;
            if (poll_pad(&pad,now)) held=controller(pad,now);
            else if (running) {
                tools();
                notice("Reconnect the controller to resume.");
            }
            if (quit) {
                if (tv_request_exit()) {
                    uint64_t until=GetTickCount64()+1200;
                    while (GetTickCount64()<until && tv_visible() &&
                           WaitForSingleObject(host,10)==WAIT_TIMEOUT) (void)tv_connected();
                }
                break;
            }
            QueryPerformanceCounter(&t);
            advance((double)t.QuadPart/rate.QuadPart,held);
        }
        if (dirty && !render()) return 6;
        DWORD delay=!focused ? 16 : running ? 2 : 8;
        if (WaitForSingleObject(host,delay)!=WAIT_TIMEOUT) break;
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous_instance,LPWSTR args,int show)
{
    (void)instance; (void)previous_instance; (void)show;
    wchar_t *end;
    if (wcsncmp(args,L"--tv ",5)!=0 || args[5]<L'1' || args[5]>L'9') return 1;
    unsigned long pid=wcstoul(args+5,&end,10);
    if (*end || !pid || pid==GetCurrentProcessId()) return 1;
    HANDLE host=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if (!host) return 2;
    wchar_t runner[DIGAMMA_PATH_CAP];
    char base[DIGAMMA_PATH_CAP];
    DWORD size=GetModuleFileNameW(NULL,runner,_countof(runner));
    BOOL replaced=FALSE;
    BOOL *used=GetACP()==CP_UTF8 ? NULL : &replaced;
    if (!size || size>=_countof(runner) || !strip(runner) ||
        !WideCharToMultiByte(CP_ACP,used?WC_NO_BEST_FIT_CHARS:0,runner,-1,base,sizeof base,NULL,used) ||
        replaced || !strip(runner) || !strip(runner) || !paths(base)) {
        CloseHandle(host);
        return 3;
    }
    if (!tv_open(runner)) { CloseHandle(host); return 4; }
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    int timer=timeBeginPeriod(1)==TIMERR_NOERROR;
    int code=run(host,pid);
    if (loaded) { freeze(); unload(); }
    tv_close();
    tv_shutdown_ui();
    if (timer) timeEndPeriod(1);
    CloseHandle(host);
    return code;
}
#endif
