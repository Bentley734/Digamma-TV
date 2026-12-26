// SPDX-License-Identifier: GPL-3.0-or-later
// Offline VISE stub. No game files. Never install this DLL.
// Based on Plex6TV 0.2.10's fixture, with two independent owners.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <game_ui.hpp>
#include <cstring>

namespace {
struct Owner {
    const wchar_t* module;
    const char *name, *label;
    uint32_t action;
    vise_host_api_v1 host{};
    vise_tick_fn tick{};
    vise_plugin_shutdown_fn shutdown{};
    void* user{};
    uint32_t id{}, presses{}, hides{}, registrations{};
    bool edge{}, lost{}, error{}, shortTable{}, unsupported{}, combined{};
};
Owner digamma{L"DigammaTV.asi", "DigammaTV", "Play Digamma", 0x5181713D};
Owner plex{L"Plex6TV.asi", "Plex6TV", "Watch Plex6", 0xE3BF959B};
Owner* ticking{};
uint32_t nextId{100};
bool menu{}, phone{}, overlay{};
struct SpriteTest {
    uint32_t uploads{}, draws{}, releases{}, live{}, red[8]{}, shown{}, sets{};
    uint32_t rect[4]{};
    bool failUpload{}, failTarget{}, targetSet{};
} sprites;
constexpr uint64_t firstKey=0x1234567800000000ULL;
Owner& owner(void* ctx) {
    auto& o = *static_cast<Owner*>(ctx);
    if (&o!=ticking) o.error=true;
    return o;
}
vise_status_t VISE_CALL target(void* ctx,vise_target_image_info_v1* info) {
    info->build={owner(ctx).unsupported ? "0.0.0.0" : "1.0.2.1",7};
    return VISE_OK;
}
vise_status_t VISE_CALL attach(void* ctx,vise_tick_fn fn,void* value,vise_handle_t* handle) {
    auto& o=owner(ctx);
    o.tick=fn; o.user=value; *handle={42,1};
    return VISE_OK;
}
vise_status_t VISE_CALL detach(void* ctx,vise_handle_t handle) {
    auto& o=owner(ctx);
    if (handle.id!=42 || handle.generation!=1) o.error=true;
    o.tick=nullptr;
    return VISE_OK;
}
vise_status_t VISE_CALL menuOpen(void*,int32_t* p) { *p=menu; return VISE_OK; }
vise_status_t VISE_CALL phoneOpen(void*,int32_t* p) { *p=phone; return VISE_OK; }
vise_status_t VISE_CALL phoneState(void* ctx,vise_gameui_phone_state_v1* p) {
    if (p->size!=sizeof(*p)) owner(ctx).error=true;
    p->native_overlay_busy=overlay; return VISE_OK;
}
vise_status_t VISE_CALL show(void* ctx,const char* label,uint32_t button,uint32_t* out) {
    auto& o=owner(ctx);
    o.combined=&o==&digamma && !strcmp(label,"[X] Watch Plex6  /  Play Digamma");
    if (o.id || (!o.combined && strcmp(label,o.label)) || button!=o.action) o.error=true;
    *out=o.id=nextId++; ++o.registrations; return VISE_OK;
}
vise_status_t VISE_CALL valid(void* ctx,uint32_t id,int32_t* p) {
    auto& o=owner(ctx);
    if (id!=o.id || !id) o.error=true;
    *p=!o.lost; return VISE_OK;
}
vise_status_t VISE_CALL pressed(void* ctx,uint32_t id,int32_t* p) {
    auto& o=owner(ctx);
    if (id!=o.id || !id || o.lost) o.error=true;
    *p=o.edge; ++o.presses; return VISE_OK;
}
vise_status_t VISE_CALL hide(void* ctx,uint32_t id) {
    auto& o=owner(ctx);
    if (id!=o.id || !id) o.error=true;
    o.id=0; ++o.hides; return VISE_OK;
}
vise_status_t VISE_CALL upload(void* ctx,const char* name,uint32_t w,uint32_t h,
    const uint8_t* p,size_t n,uint64_t* key) {
    auto& o=owner(ctx);
    if (&o!=&digamma || std::strlen(name)!=7 || std::strncmp(name,"dg_tv_",6) ||
        name[6]<'0' || name[6]>'7' || !w || !h || w>960 || h>540 || n!=4ull*w*h ||
        !p || p[1]!=41 || p[2]!=97 || p[3]!=255 || p[n-1]!=255 || menu || phone || overlay) {
        o.error=true;
        return VISE_ERR_INVALID_ARG;
    }
    if (sprites.failUpload) return VISE_ERR_NOT_SUPPORTED;
    auto index=name[6]-'0';
    *key=firstKey+index;
    sprites.red[index]=p[0];
    sprites.live|=1u<<index;
    ++sprites.uploads;
    return VISE_OK;
}
vise_status_t VISE_CALL release(void* ctx,uint64_t key) {
    auto& o=owner(ctx);
    if (&o!=&digamma || key-firstKey>=8 || !(sprites.live&(1u<<(key-firstKey)))) {
        o.error=true;
        return VISE_ERR_INVALID_ARG;
    }
    sprites.live&=~(1u<<(key-firstKey));
    ++sprites.releases;
    return VISE_OK;
}
vise_status_t VISE_CALL native(void* ctx,uint64_t hash,vise_native_ctx_v1* c) {
    auto& o=owner(ctx);
    if (&o!=&digamma || !c || c->size!=sizeof(*c) || menu || phone || overlay) {
        o.error=true;
        return VISE_ERR_INVALID_ARG;
    }
    auto a=c->args;
    if (hash==0x92C93F43E72CA7D7ULL && c->arg_count==0) {
        c->returns[0]=329;
        c->return_count=1;
        return VISE_OK;
    }
    if (hash==0xD72A98A81AAF321EULL && c->arg_count==1 && a[0]==329) {
        if (sprites.failTarget) return VISE_ERR_NOT_SUPPORTED;
        ++sprites.sets;
        sprites.targetSet=true;
        return VISE_OK;
    }
    constexpr uint32_t hashes[]={0xbd2cf5b9,0x9774aa49,0xe9becedc,0xf3f3e346,
                                 0xc3f20343,0xd64ea7fc,0x30765c4a,0x3ab570c8};
    const auto idx=a[0]-firstKey;
    if (hash!=0x9F47B86CD5A28148ULL || !sprites.targetSet || c->arg_count!=15 ||
        idx>=8 || !(sprites.live&(1u<<idx)) || a[1]!=hashes[idx] || a[6] ||
        a[7]!=255 || a[8]!=255 || a[9]!=255 || a[10]!=255 ||
        a[11] || a[12] || a[13]!=0x3f800000 || a[14]!=0x3f800000) {
        o.error=true;
        return VISE_ERR_INVALID_ARG;
    }
    sprites.shown=sprites.red[idx];
    for (int i=0;i<4;i++) sprites.rect[i]=static_cast<uint32_t>(a[i+2]);
    ++sprites.draws;
    sprites.targetSet=false;
    return VISE_OK;
}
int run(Owner& o,int action) {
    ticking=&o;
    if (action>=100 && action<=102) {
        o.shortTable=action==101;
        o.unsupported=action==102;
        auto plugin=GetModuleHandleW(o.module);
        if (!plugin) return -1;
        auto init=reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(plugin,"vise_plugin_init"));
        o.shutdown=reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(plugin,"vise_plugin_shutdown"));
        if (!init || !o.shutdown) return -2;
        auto& host=o.host;
        host.ctx=&o; host.size=sizeof host; host.abi_major=VISE_ABI_MAJOR; host.abi_minor=VISE_ABI_MINOR;
        host.register_tick=attach; host.unregister_tick=detach; host.target_image=target; host.is_menu_open=menuOpen;
        host.invoke_native=native;
        vise_plugin_info_v1 info{};
        if (init(&host,&info)!=VISE_OK || !o.tick || !info.name.data || strcmp(info.name.data,o.name)) return -3;
        if (&o==&digamma && (!info.version.data || strcmp(info.version.data,"0.1.5"))) return -3;
        action=0;
    }
    if (!o.tick || !o.shutdown) return -6;
    if (action==200) {
        o.shutdown(&o.host);
        return (o.tick || o.id || o.error || o.hides!=o.registrations) ? -4 : int(o.presses);
    }
    o.edge=(action&1)!=0; menu=(action&2)!=0; phone=(action&4)!=0;
    o.lost=(action&8)!=0; overlay=(action&16)!=0;
    sprites.failUpload=(action&32)!=0;
    sprites.failTarget=(action&64)!=0;
    sprites.targetSet=false;
    o.tick(o.user,0.016);
    return o.error?-5:int(o.id!=0);
}
}
extern "C" __declspec(dllexport) int VISE_CALL vise_core_get_gameui_api(void* out,uint32_t size) {
    if (!ticking || size!=sizeof(vise_gameui_api_v1)) return 0;
    vise_gameui_api_v1 ui{};
    ui.size=ticking->shortTable?688:sizeof(ui); ui.version=1; ui.ctx=ticking; ui.available=1;
    ui.prompt_show_for=show; ui.prompt_pressed=pressed; ui.prompt_hide=hide;
    ui.prompt_shown=valid; ui.phone_is_open=phoneOpen; ui.phone_screen_state=phoneState;
    ui.picture_rgba=upload; ui.picture_release=release;
    memcpy(out,&ui,sizeof(ui)); return 1;
}
extern "C" __declspec(dllexport) int __stdcall fixture(int action) { return run(digamma,action); }
extern "C" __declspec(dllexport) int __stdcall fixturePlex(int action) { return run(plex,action); }
extern "C" __declspec(dllexport) int __stdcall fixtureLabel() {
    return !digamma.id ? 0 : digamma.combined ? 2 : 1;
}
extern "C" __declspec(dllexport) uint32_t __stdcall fixtureRegistrations() {
    return digamma.registrations;
}
extern "C" __declspec(dllexport) uint32_t __stdcall fixtureMotion(unsigned field) {
    const uint32_t data[]={sprites.uploads,sprites.draws,sprites.releases,sprites.live,
                           sprites.shown,sprites.sets,sprites.rect[0],sprites.rect[1],
                           sprites.rect[2],sprites.rect[3]};
    return field<sizeof(data)/sizeof(data[0])?data[field]:0;
}
