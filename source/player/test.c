// SPDX-License-Identifier: GPL-3.0-or-later
// Offline, original Digamma demos only. No controller, game or audio device needed.
#define DIGAMMA_TV_TEST
#include "player.c"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"line %d failed: %s (%s)\n",__LINE__,#c,ui.message?ui.message:"");exit(2); } } while(0)
static uint64_t clock_ms;
static unsigned chunks;
static uint8_t *reader;

static void pcm(const int16_t *samples,size_t frames,unsigned hz,unsigned channels)
{
    CHECK(samples && frames && hz>=8000 && hz<=192000 && channels>0 && channels<=2);
    ++chunks;
}

static void tap(unsigned key)
{
    controller(0,++clock_ms);
    controller(key,++clock_ms);
    controller(0,++clock_ms);
}

static unsigned color(unsigned key)
{
    for (int i=0;i<4;i++) core_frame(key);
    video(current_video());
    uint32_t pixel=picture[W*H/2+W/2];
    return !!(pixel&0x800000)*4+!!(pixel&0x8000)*2+!!(pixel&0x80);
}

static void capture(const char *name)
{
    // Mirror the TV reader. Release its old front only when taking a new one.
    volatile LONG *middle=(volatile LONG *)(reader+128);
    volatile LONG *front=(volatile LONG *)(reader+136);
    LONG old=*front;
    uint64_t next=*(volatile uint64_t *)(reader+184)+1;
    CHECK(old>=0 && old<3 && *middle>=0 && *middle<3);
    CHECK(render() && !dirty);
    unsigned index=InterlockedExchange(middle,old);
    CHECK(index>=4 && index<=6);
    LONG current=index&3;
    CHECK(current!=old);
    InterlockedExchange(front,current);
    CHECK(*(volatile LONG *)(reader+224+4*current)==!!(running && focused && opt.anti_ghost));
    CHECK(*(volatile uint64_t *)(reader+32+32*current+24)==next);
    CHECK(*(volatile uint64_t *)(reader+184)==next);
    int slot=(W*H*4+4095)&~4095;
    CHECK(!memcmp(reader+4096+current*slot,picture,sizeof picture));
    for (int i=0;i<W*H;i++) CHECK((picture[i]>>24)==255);
    if (!name) return;
    FILE *file=fopen(name,"wb");
    CHECK(file && fwrite(picture,1,sizeof picture,file)==sizeof picture);
    CHECK(!fclose(file));
}

static void check_single_steps(void)
{
    // One complete lap each way, starting at the current (possibly resumed)
    // selection. Every demo must have a distinct picture, identical on return.
    static uint32_t frames[6][W*H];
    int seen[6]={0};
    int expected=ui.index;
    CHECK(ui.count==6 && armed && !loaded);
    capture(NULL);
    for (int pass=0;pass<2;pass++) {
        for (int step=0;step<6;step++) {
            CHECK(!dirty);
            tap(pass ? UP : DOWN);
            expected=(expected+(pass ? 5 : 1))%6;
            CHECK(dirty && ui.index==expected);
            capture(NULL);
            if (!pass) {
                for (int i=0;i<6;i++) if (seen[i]) CHECK(memcmp(frames[i],picture,sizeof picture));
                memcpy(frames[expected],picture,sizeof picture);
                seen[expected]=1;
            } else {
                CHECK(seen[expected] && !memcmp(frames[expected],picture,sizeof picture));
            }
        }
    }
    puts("PASS six Down and six Up taps, distinct menu frames and VSRF front swaps");
}

static void check_geometry(int system)
{
    // Solid RGB data with a different last pixel catches crop and channel errors.
    uint8_t test_pixels[16]={0x11,0x22,0x33,0,0x44,0x55,0x66,0,0x77,0x88,0x99,0,0xAA,0xBB,0xCC,0};
    video((struct digamma_video){test_pixels,2,2,8});
    int left=system>=4 ? 120 : 210;
    CHECK(picture[left-1]==0xff000000 && picture[left]==0xff112233);
    CHECK(picture[W*H-left-1]==0xffaabbcc && picture[W*H-left]==0xff000000);
}

// The receiver normally publishes these 13 values and consumes pending
// requests. Drive the actual controls against a disposable mapped header.
static void check_shared_tv(void)
{
    volatile uint32_t *header=(volatile uint32_t *)reader;
    volatile uint32_t *actual=header+244/4,*request=header+300/4;
    const unsigned before[]={0,1,100,1,24,0,0,0,0,0,0,0,0};
    const unsigned after[]={1,2,110,2,30,1,1,1,1,1,1,1,1};
    struct options saved=opt;
    CHECK(!loaded && !ui.page && !quit);
    tap(LT);
    CHECK(!ui.shared_available && ui.settings_tab==TAB_EMULATION);
    tap(LB); CHECK(ui.settings_tab==TAB_PICTURE);
    for(int i=0;i<TV_OPTION_COUNT;i++) actual[i]=before[i];
    ++*(volatile uint64_t *)(reader+160);
    header[240/4]=0x31565450;
    tap(RB);
    CHECK(ui.shared_available && ui.settings_tab==TAB_SHARED && ui.settings_count==13);
    CHECK(!wcscmp(ui.settings_values[TV_FPS],L"24 fps"));
    for(int i=0;i<TV_OPTION_COUNT;i++){
        ++*(volatile uint64_t *)(reader+160);
        CHECK(ui.settings_row==i);
        if(i==TV_BRIGHT)capture("shared-tv.bgra");
        if(i==TV_CRT)capture("shared-end.bgra");
        tap(PAD_A);
        CHECK(request[i]==after[i]+1 && ui.shared[i]==(int)after[i]);
        CHECK(!memcmp(&opt,&saved,sizeof opt) && confirm<0 && !header[220/4]);
        actual[i]=after[i]; request[i]=0;
        tap(DOWN);
    }
    CHECK(ui.settings_row==0);
    tap(LEFT);tap(LEFT);
    CHECK(ui.shared[0]==0 && request[0]==1);
    tap(RB); CHECK(ui.settings_tab==TAB_EMULATION);
    tap(RB); CHECK(ui.settings_tab==TAB_PICTURE);
    capture("picture-library.bgra");
    tap(LEFT); CHECK(opt.scale==SCALE_NATIVE);
    uint8_t rgba[4]={55,66,77,255};
    video((struct digamma_video){rgba,1,1,4});
    int center=(H-1)/2*W+(W-1)/2;
    CHECK(picture[center]==0xff37424d && picture[center-1]==0xff000000 && picture[center+1]==0xff000000);
    tap(RIGHT); CHECK(!memcmp(&opt,&saved,sizeof opt));
    ++*(volatile uint64_t *)(reader+160);
    tap(RB); CHECK(ui.settings_tab==TAB_SHARED);
    header[240/4]=0;
    tap(RIGHT);
    CHECK(!ui.shared_available && ui.settings_tab==TAB_PICTURE && !request[0]);
    CHECK(!memcmp(&opt,&saved,sizeof opt));
    tap(PAD_B);
    CHECK(!ui.page && !quit);
    puts("PASS native pixels, live Shared TV tab, all 13 options, local isolation, focus revocation and stale input");
}

#include "tv_core_options.h"
static void check_settings(const char *base)
{
    CHECK(!strcmp(tv_core_choice("mgba_interframe_blending","blend|disabled|ghost"),"disabled|ghost"));
    CHECK(!strcmp(tv_core_choice("bsnes_blur_emulation","ON|OFF"),"OFF"));
    CHECK(!strcmp(tv_core_choice("genesis_plus_gx_lcd_filter","1|0"),"0"));
    CHECK(!strcmp(tv_core_choice("unknown","blend|off"),"blend|off"));
    CHECK(!strcmp(tv_core_choice("mgba_interframe_blending","mix|ghost"),"mix|ghost"));
    int keep_index=ui.index;
    CHECK(!memcmp(&opt,&defaults,sizeof opt));
    tap(LT);
    CHECK(ui.page==2 && !ui.settings_game && ui.settings_count==8 && !ui.settings_row);
    CHECK(ui.save_slot==1 && !wcscmp(ui.settings_values[6],L"Slot 1"));
    CHECK(opt.anti_ghost && !wcscmp(ui.settings_values[5],L"On"));
    capture("emulation.bgra");
    // Settings has no cartridge or changing system title. Only the hardware
    // and its shadow may move when switching the selected system.
    int original=ui.systems[ui.index];
    static uint32_t comparison[W*H];
    for (int sys=1;sys<=6;sys++) {
        ui.systems[ui.index]=sys;
        tv_render(comparison,&ui);
        int changed=0;
        for (int i=0;i<W*H;i++) if (picture[i]!=comparison[i]) {
            CHECK(i%W>=620 && i%W<940 && i/W>=180 && i/W<340);
            changed++;
        }
        CHECK(sys==original ? !changed : changed>1000);
    }
    ui.systems[ui.index]=original;
    puts("PASS shared window, case, shelf and counter across all six systems");
    tap(DOWN);tap(RIGHT);
    CHECK(speeds[opt.speed]==125);
    tap(DOWN);tap(PAD_A);
    CHECK(cartridge_keys(PAD_A)==DIGAMMA_B && cartridge_keys(PAD_B)==DIGAMMA_A);
    tap(DOWN);tap(LEFT);
    CHECK(intervals[opt.autosave]==10);
    tap(DOWN);tap(LEFT);
    CHECK(opt.builtin_only);
    tap(DOWN);tap(PAD_A);
    CHECK(!opt.anti_ghost && !wcscmp(ui.settings_values[5],L"Off"));
    CHECK(paths(base) && !opt.anti_ghost);
    tap(DOWN);tap(LEFT);
    CHECK(ui.save_slot==3 && !wcscmp(ui.settings_values[6],L"Slot 3"));
    CHECK(paths(base) && opt.save_slot==3);
    tap(RB);
    CHECK(ui.page==2 && ui.settings_tab==1 && ui.settings_count==8 && !ui.settings_row);
    uint8_t px[4*9*4];
    memset(px,120,sizeof px);
    px[0]=200;
    struct digamma_video test={px,9,4,36};
    tap(RIGHT);video(test);
    CHECK(opt.scale==1 && picture[55*W]==0xff000000 && picture[56*W]==0xffc87878);
    tap(RIGHT);video(test);
    CHECK(opt.scale==2 && picture[57*W+3]==0xff000000 && picture[58*W+2]==0xff000000 && picture[58*W+3]==0xffc87878);
    tap(RIGHT);video(test);
    CHECK(opt.scale==3 && picture[0]==0xffc87878);
    // Move a single pixel across the frame. The vacated position must go
    // straight back to the background, with no history from the first frame.
    px[0]=120; px[4]=200;
    video(test);
    CHECK(picture[0]==0xff787878 && picture[120]==0xffc87878);
    px[0]=200; px[4]=120;
    tap(DOWN);tap(RIGHT);
    video(test);
    CHECK(opt.lines==1 && picture[0]==picture[2*W] && picture[W]!=picture[0]);
    for (int i=2;i<=6;i++) {
        tap(DOWN);
        uint32_t last=picture[0];
        tap(RIGHT);video(test);
        CHECK(ui.settings_row==i && filtered && picture[0]!=last);
    }
    capture("picture.bgra");
    struct options edited=opt;
    opt=defaults;
    CHECK(paths(base) && !memcmp(&opt,&edited,sizeof opt));
    tap(DOWN);tap(PAD_A);
    CHECK(confirm==RESET_TAB && filtered);
    tap(PAD_A);
    CHECK(!filtered && opt.swap && opt.scale==0 && !opt.anti_ghost && ui.save_slot==3);
    tap(LB);tap(UP);tap(PAD_A);tap(PAD_A);
    CHECK(!memcmp(&opt,&defaults,sizeof opt) && ui.volume==PC_DEFAULT_VOLUME_PERCENT && ui.save_slot==1);
    tap(PAD_B);
    CHECK(!ui.page && ui.index==keep_index && !loaded && !quit);
    edited.version=1;
    CHECK(!digamma_replace_save(settings_path,(const uint8_t *)&edited,12));
    CHECK(paths(base) && opt.swap && opt.anti_ghost && opt.version==defaults.version && opt.save_slot==1);
    edited.version=2;
    CHECK(!digamma_replace_save(settings_path,(const uint8_t *)&edited,sizeof edited-1));
    CHECK(paths(base) && opt.swap && !opt.anti_ghost && opt.version==defaults.version && opt.save_slot==1);
    edited.version=defaults.version;
    for (int slot=0;slot<=4;slot+=4) {
        edited.save_slot=slot;
        CHECK(!digamma_replace_save(settings_path,(const uint8_t *)&edited,sizeof edited));
        CHECK(paths(base) && !memcmp(&opt,&defaults,sizeof opt));
    }
    edited.save_slot=1;
    edited.anti_ghost=2;
    CHECK(!digamma_replace_save(settings_path,(const uint8_t *)&edited,sizeof edited));
    CHECK(paths(base) && !memcmp(&opt,&defaults,sizeof opt));
    edited.anti_ghost=0;
    edited.speed=255;
    CHECK(!digamma_replace_save(settings_path,(const uint8_t *)&edited,sizeof edited));
    CHECK(paths(base) && !memcmp(&opt,&defaults,sizeof opt) && !filtered);
    puts("PASS settings navigation, tab resets, speed, swap A/B, auto-save, core, anti-ghosting, scaling, filters, migration and bad data");
}

static void systems(int prefer,const char *base)
{
    ui.volume=0;
    ui.section=0;
    scan(1);
    CHECK(ui.count==6 && ui.counts[0]==6);
    for (int i=0;i<6;i++) CHECK(strstr(keys[i],"Digamma-") && strstr(keys[i],"-demo."));
    capture("library.bgra");
    set_focus(1);
    CHECK(!controller(PAD_A,++clock_ms) && !armed && !loaded);
    CHECK(!ui.boxart);
    controller(0,++clock_ms);
    check_single_steps();
    int chosen=ui.index;
    controller(PAD_X,++clock_ms);
    controller(PAD_X,clock_ms+=500);
    CHECK(ui.boxart && !loaded && ui.index==chosen);
    ui.boxart=0;
    CHECK(paths(base) && ui.boxart==1);
    capture("boxart.bgra");
    tap(PAD_X);
    CHECK(!ui.boxart && !loaded);
    ui.boxart=1;
    CHECK(paths(base) && !ui.boxart);
    uint8_t invalid=0x99;
    CHECK(!digamma_replace_save(boxart_path,&invalid,1));
    CHECK(paths(base) && !ui.boxart);
    tap(PAD_X);tap(PAD_X);
    check_settings(base);
    check_shared_tv();
    ui.volume=0;
    puts("PASS library-only artwork toggle, debounce, persistence, invalid choice fallback");
    tap(UP);
    tap(DOWN);
    tap(PAD_Y);
    for (int sys=1;sys<=6;sys++) {
        tap(RB);
        CHECK(ui.section==sys && ui.counts[sys]==1 && ui.count==1 && ui.index==0);
        char shelf[32];
        snprintf(shelf,sizeof shelf,"%s.bgra",digamma_section_folder((enum digamma_section)(sys-1)));
        capture(shelf);
        tap(PAD_A);
        CHECK(running && loaded && retro==prefer && armed);
        CHECK(controller(PAD_X,++clock_ms)==PAD_X && running && !ui.boxart);
        controller(0,++clock_ms);
        check_geometry(sys);
        chunks=0;
        if (retro) pc_retro_set_audio(pcm); else digamma_set_audio_sink(pcm);
        audio=1;
        for (int i=0;i<110;i++) core_frame(0);
        struct digamma_video v=current_video();
        CHECK(chunks && v.width && v.height && v.rgba && v.pitch>=v.width*4);
        CHECK(pc_state_available());
        printf("%d %s %u x %u, %u audio calls\n",sys,ui.core,v.width,v.height,chunks);
        fflush(stdout);
        if (sys==3) {
            CHECK(color(XINPUT_GAMEPAD_START)==6);
            CHECK(color(XINPUT_GAMEPAD_BACK)==1);
            CHECK(color(LB)==7);
            CHECK(color(RB)==2);
            CHECK(color(0)==4);
            CHECK(picture[W*H/2+74]==0xff000000 && picture[W*H/2+75]!=0xff000000 &&
                  picture[W*H/2+884]!=0xff000000 && picture[W*H/2+885]==0xff000000);
        }
        capture(sys==3 ? "game.bgra" : NULL);
        set_focus(0);
        CHECK(!audio && !changed && !armed && pc_state_exists(0));
        unsigned before=chunks;
        advance(1.0,PAD_A);
        CHECK(!changed && before==chunks);
        set_focus(1);
        CHECK(!controller(PAD_B,++clock_ms) && !armed);
        controller(0,++clock_ms);
        advance(2.0,0);
        CHECK(changed && !audio);
        tap(LT);
        CHECK(!running && ui.page==1 && loaded && !audio && !changed);
        tap(PAD_X);
        CHECK(!ui.boxart && ui.page==1 && !running);
        if (sys==3) capture("tools.bgra");
        tap(DOWN);
        CHECK(ui.tool==1);
        tap(PAD_A);
        CHECK(ui.has_save && pc_state_exists(1));
        if (sys==3) {
            tap(DOWN);tap(DOWN);tap(DOWN);tap(PAD_A);
            tap(UP);tap(UP);tap(RIGHT);
            CHECK(ui.settings_row==6 && ui.save_slot==2 && !ui.has_save);
            tap(PAD_B);tap(UP);tap(UP);tap(PAD_A);
            CHECK(ui.tool==2 && !running && ui.message && strstr(ui.message,"slot 2"));
            tap(UP);tap(PAD_A);
            CHECK(ui.has_save && pc_state_exists(0) && pc_state_exists(1) && pc_state_exists(2));
            tap(DOWN);tap(PAD_A);
            CHECK(confirm==2 && ui.message && strstr(ui.message,"slot 2"));
            tap(PAD_A);
            CHECK(running && loaded && changed);
            tap(LT);tap(DOWN);tap(DOWN);tap(DOWN);tap(DOWN);tap(PAD_A);
            tap(UP);tap(UP);tap(LEFT);tap(PAD_B);
            CHECK(ui.tool==4 && ui.save_slot==1 && ui.has_save);
            tap(UP);tap(UP);tap(UP);
            puts("PASS manual slot switching, empty slots, save/load and separate Quick Resume");
        }
        tap(PAD_A);
        CHECK(confirm==1);
        tap(DOWN);
        CHECK(confirm<0 && ui.tool==2);
        tap(PAD_A);
        CHECK(confirm==2 && !running);
        tap(PAD_A);
        CHECK(running && loaded && changed);
        core_frame(0);
        tap(LT);
        tap(DOWN);tap(DOWN);tap(DOWN);
        CHECK(ui.tool==3);
        tap(RIGHT);
        CHECK(ui.volume==5);
        tap(LEFT);
        CHECK(!ui.volume);
        tap(DOWN);
        CHECK(ui.tool==4);
        tap(PAD_A);
        CHECK(ui.page==2 && ui.settings_game && !running && loaded);
        tap(RB);tap(DOWN);tap(DOWN);
        tap(LEFT);
        CHECK(opt.brightness==95 && filtered);
        capture(sys==3 ? "paused-picture.bgra" : NULL);
        tap(RIGHT);
        CHECK(opt.brightness==100 && !filtered);
        tap(PAD_B);
        CHECK(ui.page==1 && ui.tool==4 && loaded && !running);
        tap(DOWN);
        tap(PAD_A);
        CHECK(!loaded && !ui.page && ui.count==1 && ui.resume[0]);
        tap(PAD_X);
        CHECK(!loaded && ui.boxart==1 && ui.resume[0]);
        tap(PAD_X);
        if (sys==3) capture("resume.bgra");
        tap(PAD_A);
        CHECK(loaded && running && retro==prefer);
        core_frame(0);
        tap(LT);
        tap(PAD_B);
        CHECK(running && !quit);
        tap(LT);
        tap(UP);tap(UP);
        CHECK(ui.tool==5);
        tap(PAD_A);
        CHECK(!loaded && !ui.page);
        if (sys==3) {
            CHECK(ui.resume[0] && !ui.boxart);
            tap(XINPUT_GAMEPAD_START);
            CHECK(loaded && running && retro==prefer && !ui.boxart);
            core_frame(0);
            tap(LT);tap(UP);tap(UP);tap(PAD_A);
            CHECK(!loaded && !ui.page);
        }
    }
    tap(RB);
    CHECK(ui.section==0 && ui.count==6);
    tap(PAD_B);
    CHECK(quit);
}

static DWORD spawn(const char *app,const char *arguments,HANDLE *handle)
{
    STARTUPINFOA si={.cb=sizeof si,.dwFlags=STARTF_USESHOWWINDOW,.wShowWindow=SW_HIDE};
    PROCESS_INFORMATION pi;
    char cmd[DIGAMMA_PATH_CAP+100];
    int n=snprintf(cmd,sizeof cmd,"\"%s\" %s",app,arguments);
    CHECK(n>0 && (size_t)n<sizeof cmd);
    CHECK(CreateProcessA(app,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi));
    CloseHandle(pi.hThread);
    *handle=pi.hProcess;
    return pi.dwProcessId;
}

static void exited(HANDLE child,DWORD code)
{
    DWORD result;
    CHECK(WaitForSingleObject(child,5000)==WAIT_OBJECT_0);
    CHECK(GetExitCodeProcess(child,&result) && result==code);
    CloseHandle(child);
}

static void process_checks(int terminate_host)
{
    char parent[DIGAMMA_PATH_CAP],args[80];
    DWORD len=GetModuleFileNameA(NULL,parent,sizeof parent);
    CHECK(len && len<sizeof parent);
    char event[64];
    snprintf(event,sizeof event,"Local\\DigammaTV-Test-%lu",GetCurrentProcessId());
    HANDLE done=CreateEventA(NULL,TRUE,FALSE,event);
    CHECK(done && GetLastError()!=ERROR_ALREADY_EXISTS);
    HANDLE host,child,duplicate;
    snprintf(args,sizeof args,"--dummy-host %s",event);
    DWORD pid=spawn(parent,args,&host);
    snprintf(args,sizeof args,"--tv %lu",pid);
    const char *exe="host\\mods\\Digamma-Desktop\\DigammaTV.exe";
    DWORD player_id=spawn(exe,args,&child);
    HANDLE file=INVALID_HANDLE_VALUE;
    const char *shm="host\\digamma_tv.shm";
    for (int i=0;i<600 && file==INVALID_HANDLE_VALUE;i++) {
        Sleep(10);
        file=CreateFileA(shm,GENERIC_READ|GENERIC_WRITE,
                FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
        LARGE_INTEGER size;
        if (file!=INVALID_HANDLE_VALUE && (!GetFileSizeEx(file,&size) || size.QuadPart<4096)) {
            CloseHandle(file);
            file=INVALID_HANDLE_VALUE;
        }
    }
    CHECK(file!=INVALID_HANDLE_VALUE);
    HANDLE map=CreateFileMappingA(file,NULL,PAGE_READWRITE,0,0,NULL);
    CHECK(map);
    uint8_t *addr=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,0);
    CHECK(addr);
    for (int i=0;i<600 && !*(volatile uint64_t *)(addr+184);i++) Sleep(10);
    CHECK(!memcmp(addr,"VSRF",4) && !memcmp(addr+192,"DGTV",4));
    CHECK(*(DWORD *)(addr+144)==player_id && *(volatile uint64_t *)(addr+184)==1);
    uint64_t stamp=*(volatile uint64_t *)(addr+152);
    CHECK(stamp);
    for (int i=1;i<=16;++i) {
        InterlockedExchange64((volatile LONG64 *)(addr+160),i);
        InterlockedExchange((volatile LONG *)(addr+176),1);
        Sleep(10);
    }
    CHECK(*(volatile uint64_t *)(addr+152)>stamp && *(volatile uint64_t *)(addr+184)==1);
    spawn(exe,args,&duplicate);
    exited(duplicate,4);
    if (terminate_host) CHECK(SetEvent(done));
    else InterlockedExchange((volatile LONG *)(addr+176),0);
    exited(child,0);
    CHECK(!*(volatile DWORD *)(addr+140));
    if (!terminate_host) CHECK(SetEvent(done));
    exited(host,0);
    CloseHandle(done);
    UnmapViewOfFile(addr);
    CloseHandle(map);
    CloseHandle(file);
    CHECK(GetFileAttributesA(shm)==INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesA("host\\tv_surface.shm")==INVALID_FILE_ATTRIBUTES);
    printf("PASS real player, first frame, idle heartbeat, exclusive writer, %s, surface cleanup\n",
           terminate_host?"host shutdown":"receiver disconnect");
}

int main(int argc,char **argv)
{
    if (argc==3 && !strcmp(argv[1],"--dummy-host")) {
        HANDLE done=OpenEventA(SYNCHRONIZE,FALSE,argv[2]);
        CHECK(done && WaitForSingleObject(done,18000)==WAIT_OBJECT_0);
        CloseHandle(done);
        return 0;
    }
    CHECK(argc==2 || argc==3);
    const char *leaf=strrchr(argv[1],'\\');
    CHECK(leaf && !strncmp(leaf,"\\test-",6) && SetCurrentDirectoryA(argv[1]));
    if (argc==3 && !strcmp(argv[2],"process")) {
        process_checks(0);
        process_checks(1);
        return 0;
    }
    CHECK(paths(argv[1]));
    CHECK(cartridge_keys(PAD_X|PAD_Y|LB|RB)==(FB_DIGAMMA_TRIANGLE|FB_DIGAMMA_L3|FB_DIGAMMA_L2|FB_DIGAMMA_R2));
    CHECK(map_pad(&(XINPUT_GAMEPAD){.bLeftTrigger=150,.sThumbLX=-20000,.sThumbLY=18500})==(LT|LEFT|UP));
    CHECK(!cartridge_keys(XINPUT_GAMEPAD_LEFT_THUMB|XINPUT_GAMEPAD_RIGHT_THUMB));
    wchar_t dir[DIGAMMA_PATH_CAP];
    CHECK(GetCurrentDirectoryW(_countof(dir),dir) && tv_open(dir));
    HANDLE file=CreateFileW(L"digamma_tv.shm",GENERIC_READ|GENERIC_WRITE,
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    CHECK(file!=INVALID_HANDLE_VALUE);
    HANDLE map=CreateFileMappingW(file,NULL,PAGE_READWRITE,0,0,NULL);
    CHECK(map);
    reader=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,0);
    CHECK(reader && !memcmp(reader,"VSRF",4) && !memcmp(reader+192,"DGTV",4));
    CHECK(*(DWORD *)(reader+216)==0 && !tv_focused() && !tv_request_exit());
    *(uint64_t *)(reader+160)=1;
    *(DWORD *)(reader+176)=1;
    CHECK(tv_connected() && !tv_focused());
    *(DWORD *)(reader+180)=1;
    CHECK(tv_focused());
    Sleep(515);
    CHECK(!tv_focused() && tv_connected());
    *(uint64_t *)(reader+160)=3;
    CHECK(tv_focused());
    clock_ms=GetTickCount64();
    systems(argc==3,argv[1]);
    CHECK(GetFileAttributesA("saves")==INVALID_FILE_ATTRIBUTES && GetFileAttributesA("states")==INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesA("TV\\volume.bin")!=INVALID_FILE_ATTRIBUTES);
    *(uint64_t *)(reader+160)=2;
    CHECK(tv_request_exit() && *(DWORD *)(reader+220)==2);
    tv_close();
    CHECK(!*(DWORD *)(reader+140));
    UnmapViewOfFile(reader);
    CloseHandle(map);CloseHandle(file);
    tv_shutdown_ui();
    printf("PASS %s cores, audio callback, save, load, quick resume, focus and VSRF\n",argc==3?"preferred":"built-in");
    return 0;
}
