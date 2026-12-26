// SPDX-License-Identifier: GPL-3.0-or-later
// Digamma TV 0.1.5. Adapted from the Plex6TV 0.2.10 prompt.
// Only VISE's script tick touches the game's prompt manager.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <Xinput.h>
#include <game_ui.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string_view>

namespace {
constexpr uint32_t contextA = 0x5181713D; // VISE game_ui_runtime.hpp, INPUT_CONTEXT_A
constexpr uint64_t expiry = 800;
constexpr auto required = offsetof(vise_gameui_api_v1, prompt_shown) + sizeof(void*);
static_assert(required == 704 && sizeof(void*) == 8);
struct alignas(8) Mail {
    volatile LONG64 enabledAt, pressedAt, busyUntil;
};
static_assert(sizeof(Mail) == 24 && offsetof(Mail,busyUntil) == 16);
// Keep the original mailbox prefix for receivers with separate native prompts.
constexpr LONG promptMagic = 0x31504744; // DGP1
struct PromptMail {
    Mail base;
    volatile LONG magic, receiverOwnsX;
};
static_assert(sizeof(PromptMail)==32 && offsetof(PromptMail,magic)==24 &&
              offsetof(PromptMail,receiverOwnsX)==28);

#if defined(DIGAMMA_TEST_PAD)
// The isolated test build replaces only the OS queries. Never shipped.
DWORD testSlot = XUSER_MAX_COUNT;
XINPUT_GAMEPAD testPad{};
bool testForeground{};
extern "C" __declspec(dllexport) void __stdcall fixtureController(
    DWORD slot, WORD buttons, SHORT leftX, BYTE lt, BYTE rt, int foreground) {
    testSlot = slot;
    testPad = {buttons, lt, rt, leftX, 0, 0, 0};
    testForeground = foreground != 0;
}
bool foreground() { return testForeground; }
bool readPad(DWORD slot, XINPUT_GAMEPAD& pad) {
    pad = testPad;
    return slot == testSlot;
}
#else
bool foreground() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
bool readPad(DWORD slot, XINPUT_GAMEPAD& pad) {
    XINPUT_STATE state{};
    if (XInputGetState(slot, &state) != ERROR_SUCCESS) return false;
    pad = state.Gamepad;
    return true;
}
#endif

// The receiver decides whether the TV is unobstructed and fully on screen.
// The script only presents a currently leased image. Never wait on VIper or
// let it replace our pixels while VISE is registering a picture.
struct Placement {
    uint64_t sequence;
    uint32_t width, height;
    float x, y, w, h;
    bool valid(uint64_t lease,uint64_t now) const {
        return lease && now >= lease && now-lease <= 125 && sequence &&
            width && width <= 960 && height && height <= 540 &&
            std::isfinite(x) && std::isfinite(y) && std::isfinite(w) && std::isfinite(h) &&
            w > 0 && h > 0 && w <= 1 && h <= 1 &&
            x >= w*.5f && y >= h*.5f && x <= 1-w*.5f && y <= 1-h*.5f;
    }
};
struct MotionSurface {
    volatile LONG lock;
    uint32_t reserved;
    // The receiver may revoke the lease even while we copy a frame.
    volatile LONG64 lease;
    Placement frame;
    uint8_t padding[16];
    uint8_t rgba[960*540*4];
};
static_assert(offsetof(MotionSurface,lease)==8 && offsetof(MotionSurface,frame)==16 &&
              offsetof(Placement,width)==8 && offsetof(Placement,x)==16 &&
              offsetof(MotionSurface,rgba)==64 && sizeof(MotionSurface)==64+960*540*4);
// Outside Runtime so resetting the plugin never constructs a 2 MiB temporary.
uint8_t staging[960*540*4];
uint32_t spriteHash(const char* name) {
    uint32_t h = 0;
    while (*name) { h += *name++; h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11;
    return h + (h << 15);
}
uint32_t bits(float v) {
    uint32_t b;
    std::memcpy(&b,&v,sizeof b);
    return b;
}
struct Motion {
    struct Image { uint64_t key; uint32_t sprite; };
    Image images[8]{};
    uint32_t cursor{}, width{}, height{};
    uint64_t sequence{}, lastLease{};
    HANDLE mapping{};
    MotionSurface* surface{};
    bool logged{};

    bool start(const vise_host_api_v1* host, const vise_gameui_api_v1& ui) {
        if (!host->invoke_native || !host->is_menu_open || !ui.picture_rgba ||
            !ui.picture_release || !ui.phone_screen_state || !ui.phone_is_open) return false;
        wchar_t name[64];
        if (swprintf_s(name,L"Local\\Digamma.Motion.1.%lu",GetCurrentProcessId()) < 0) return false;
        auto h = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(MotionSurface),name);
        if (!h) return false;
        if (GetLastError()==ERROR_ALREADY_EXISTS) { CloseHandle(h); return false; }
        surface = static_cast<MotionSurface*>(MapViewOfFile(h,FILE_MAP_READ|FILE_MAP_WRITE,0,0,sizeof(MotionSurface)));
        if (!surface) { CloseHandle(h); return false; }
        mapping = h;
        return true;
    }
    void stop(const vise_gameui_api_v1& ui) {
        if (!surface) return;
        UnmapViewOfFile(surface);
        CloseHandle(mapping);
        for (const auto& image : images) if (image.key) ui.picture_release(ui.ctx,image.key);
        *this = Motion{};
    }
    static bool invoke(const vise_host_api_v1* host, uint64_t id,
                       std::initializer_list<uint64_t> args, uint64_t* out=nullptr) {
        vise_native_ctx_v1 c{};
        c.size = sizeof c;
        c.arg_count = static_cast<uint32_t>(args.size());
        if (c.arg_count) std::memcpy(c.args,args.begin(),args.size()*sizeof(uint64_t));
        if (host->invoke_native(host->ctx,id,&c)!=VISE_OK) return false;
        if (out) *out=c.returns[0];
        return true;
    }
    bool draw(const vise_host_api_v1* host, const vise_gameui_api_v1& ui) {
        if (!surface || InterlockedCompareExchange(&surface->lock,1,0)) return false;
        const auto f = surface->frame;
        const auto lease=static_cast<uint64_t>(InterlockedCompareExchange64(&surface->lease,0,0));
        const auto now=GetTickCount64();
        const bool active = f.valid(lease,now);
        const bool changed = active && (f.sequence!=sequence || width!=f.width || height!=f.height);
        const size_t bytes = active ? 4ull*f.width*f.height : 0;
        if (changed) std::memcpy(staging,surface->rgba,bytes);
        InterlockedExchange(&surface->lock,0);
        if (!active || !foreground()) { sequence=0; return false; }

        // Prime each new picture for one script tick. Already queued draws
        // keep their own names while newer frames advance around the ring.
        const bool primed = sequence && f.sequence>=sequence && width==f.width && height==f.height &&
                            now-lastLease<=125;
        lastLease=lease;
        const Image ready = images[cursor];
        if (changed) {
            const uint32_t next=(cursor+1u)%_countof(images);
            char name[16];
            sprintf_s(name,"dg_tv_%u",next);
            uint64_t key=0;
            if (ui.picture_rgba(ui.ctx,name,f.width,f.height,staging,bytes,&key)!=VISE_OK || !key) {
                sequence=0;
                return false;
            }
            images[next]={key,spriteHash(name)};
            width=f.width; height=f.height;
            cursor=next;
            sequence=f.sequence;
        }
        if (!primed) return false;
        uint64_t hud=0;
        if (!invoke(host,0x92C93F43E72CA7D7ULL,{},&hud) ||
            !invoke(host,0xD72A98A81AAF321EULL,{hud})) return false;
        // Uploading can take long enough for the receiver to withdraw or
        // move the picture. Never submit stale/hidden geometry in that case.
        if (InterlockedCompareExchange(&surface->lock,1,0)) return false;
        const auto current=surface->frame;
        InterlockedExchange(&surface->lock,0);
        const auto latest=static_cast<uint64_t>(InterlockedCompareExchange64(&surface->lease,0,0));
        if (!current.valid(latest,GetTickCount64()) || current.sequence<f.sequence ||
            current.width!=width || current.height!=height || !foreground()) {
            sequence=0;
            return false;
        }
        return invoke(host,0x9F47B86CD5A28148ULL,
            {ready.key,ready.sprite,bits(current.x),bits(current.y),bits(current.w),bits(current.h),
             0,255,255,255,255,0,0,bits(1.f),bits(1.f)});
    }
};

// The couch can own the game's context action even while Play Digamma
// remains registered. Sample the same controller as the Digamma player
// on each VISE tick, only while this prompt has a live receiver lease.
struct PromptPad {
    DWORD slot{XUSER_MAX_COUNT};
    uint64_t nextScan{};
    bool armed{};

    bool sample(uint64_t now) {
        if (!foreground()) { armed = false; return false; }
        XINPUT_GAMEPAD pad{};
        if (slot < XUSER_MAX_COUNT && !readPad(slot, pad)) {
            slot = XUSER_MAX_COUNT;
            armed = false;
        }
        if (slot == XUSER_MAX_COUNT) {
            if (now < nextScan) return false;
            nextScan = now + 500;
            for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
                if (readPad(i, pad)) { slot = i; break; }
            }
            if (slot == XUSER_MAX_COUNT) return false;
        }
        const bool still = std::abs(int(pad.sThumbLX)) <= XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE &&
                           std::abs(int(pad.sThumbLY)) <= XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE &&
                           pad.bLeftTrigger <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD &&
                           pad.bRightTrigger <= XINPUT_GAMEPAD_TRIGGER_THRESHOLD;
        const bool edge = armed && still && pad.wButtons == XINPUT_GAMEPAD_A;
        armed = still && pad.wButtons == 0;
        return edge;
    }
};

struct Runtime {
    const vise_host_api_v1* host{};
    vise_gameui_api_v1 ui{};
    vise_handle_t tickId{};
    Mail* mail{};
    PromptMail* extended{};
    HANDLE mapping{};
    uint32_t id{};
    uint64_t retry{}, shownAt{};
    bool reported{}, withdrawing{}, loggedFailure{}, combined{};
    PromptPad controller{};
    Motion motion{};
    void log(const char* s) const {
        if (host->log) host->log(host->ctx, VISE_LOG_INFO, {s, std::strlen(s)});
    }
    bool bind() {
        vise_target_image_info_v1 image{};
        image.size = sizeof image;
        if (host->target_image(host->ctx, &image) != VISE_OK || !image.build.data ||
            std::string_view(image.build.data, image.build.len) != "1.0.2.1") return false;
        auto core = GetModuleHandleW(L"vise_core.dll");
        if (!core) return false;
        using Fetch = int(VISE_CALL*)(void*, uint32_t);
        auto fetch = reinterpret_cast<Fetch>(GetProcAddress(core, "vise_core_get_gameui_api"));
        vise_gameui_api_v1 copy{};
        if (!fetch || !fetch(&copy, sizeof copy) || !copy.available || !copy.ctx ||
            copy.version != VISE_GAMEUI_API_VERSION || copy.size < required ||
            !copy.prompt_show_for || !copy.prompt_pressed || !copy.prompt_hide || !copy.prompt_shown)
            return false;
        wchar_t name[64];
        if (swprintf_s(name,L"Local\\Digamma.TV.2.%lu",GetCurrentProcessId()) < 0) return false;
        auto h = CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(PromptMail),name);
        if (!h) return false;
        // A receiver may still hold an older plugin's 24-byte mapping. A
        // page-rounded view alone cannot tell us whether the tail exists.
        const bool fresh = GetLastError()!=ERROR_ALREADY_EXISTS;
        auto view = MapViewOfFile(h,FILE_MAP_READ|FILE_MAP_WRITE,0,0,fresh ? sizeof(PromptMail) : sizeof(Mail));
        mail = static_cast<Mail*>(view);
        if (!mail) { CloseHandle(h); return false; }
        mapping = h;
        InterlockedExchange64(&mail->enabledAt,0);
        InterlockedExchange64(&mail->pressedAt,0);
        ui = copy;
        if (!motion.start(host,ui)) log("Digamma motion layer unavailable, using the TV material");
        if (fresh) {
            extended = static_cast<PromptMail*>(view);
            InterlockedExchange(&extended->receiverOwnsX,0);
            InterlockedExchange(&extended->magic,promptMagic);
        }
        log("Digamma 0.1.5 ready (Play Digamma, context A + controller)");
        return true;
    }
    void hide() {
        controller.armed = false;
        if (!id) return;
        withdrawing = true;
        const auto rc = ui.prompt_hide(ui.ctx,id);
        if (rc == VISE_OK || rc == VISE_ERR_NOT_FOUND) {
            id = 0;
            withdrawing = false;
        }
    }
    bool occupied(bool& clearForMotion) const {
        int32_t open = 0;
        if (host->is_menu_open &&
            (host->is_menu_open(host->ctx,&open) != VISE_OK || open)) return true;
        const bool phoneKnown=ui.phone_is_open && ui.phone_is_open(ui.ctx,&open)==VISE_OK;
        if (phoneKnown && open) return true;
        vise_gameui_phone_state_v1 phone{};
        phone.size = sizeof phone;
        const bool stateKnown=ui.phone_screen_state && ui.phone_screen_state(ui.ctx,&phone)==VISE_OK;
        clearForMotion=phoneKnown && stateKnown;
        return stateKnown && phone.native_overlay_busy;
    }
    bool allowed(uint64_t now) const {
        const auto last = static_cast<uint64_t>(InterlockedCompareExchange64(&mail->enabledAt,0,0));
        return last && now>=last && now-last<=expiry;
    }
    void step(uint64_t now) {
        if (!mail) {
            if (now < retry) return;
            if (!bind()) {
                if (!loggedFailure) log("Native prompt waiting for a compatible VISE game UI");
                loggedFailure = true;
                retry = now+3000;
                return;
            }
            retry = 0;
        }
        // Publish this even when the native option is hidden. Controller
        // ownership must yield to GameDeVIce and to other handset apps too.
        bool clearForMotion=false;
        if (occupied(clearForMotion)) {
            motion.sequence=0;
            InterlockedExchange64(&mail->busyUntil,static_cast<LONG64>(now+300));
            InterlockedExchange64(&mail->pressedAt,0);
            hide();
            return;
        }
        if (!clearForMotion) motion.sequence=0;
        else if (motion.draw(host,ui) && !motion.logged) {
            log("Digamma TV motion layer active on the game HUD");
            motion.logged=true;
        }
        if (withdrawing || !allowed(now)) { hide(); return; }
        if (now < retry) return;
        // The couch may show only one context action. Change its label only
        // when the receiver handles X and withdraws the separate Plex6 row.
        const bool shared = extended && InterlockedCompareExchange(&extended->receiverOwnsX,0,0)==1;
        if (id && combined!=shared) {
            hide();
            if (id) return;
        }
        if (!id) {
            uint32_t prompt = 0;
            const char* label = shared ? "[X] Watch Plex6  /  Play Digamma" : "Play Digamma";
            if (ui.prompt_show_for(ui.ctx,label,contextA,&prompt) != VISE_OK || !prompt) {
                if (!loggedFailure) log("Play Digamma unavailable on this tick, retrying");
                loggedFailure = true;
                retry = now+500;
                return;
            }
            id = prompt;
            shownAt = now;
            controller.sample(now); // establish neutral, never activate on entry
            if (!reported || combined!=shared)
                log(shared ? "Registered combined Watch Plex6 / Play Digamma prompt" :
                             "Registered Play Digamma with the game prompt manager");
            combined = shared;
            reported = true;
            return;
        }
        int32_t valid = 0, pressed = 0;
        if (ui.prompt_shown(ui.ctx,id,&valid) != VISE_OK || !valid ||
            ui.prompt_pressed(ui.ctx,id,&pressed) != VISE_OK) {
            // A prompt can disappear with the script owning it.
            hide();
            retry = now+200;
            return;
        }
        // Sample during the initial grace period too, so holding A through
        // the prompt appearing cannot turn into a new press later.
        const bool tap = controller.sample(now);
        if ((pressed || tap) && now-shownAt >= 120 && allowed(now)) {
            hide();
            InterlockedExchange64(&mail->pressedAt,static_cast<LONG64>(now));
            retry = now+1000;
            log(pressed ? "Play Digamma selected (native)" : "Play Digamma selected (controller A)");
        }
    }
    void stop() {
        if (!mail) return;
        if (extended) {
            InterlockedExchange(&extended->magic,0);
            InterlockedExchange(&extended->receiverOwnsX,0);
            extended=nullptr;
        }
        InterlockedExchange64(&mail->enabledAt,0);
        InterlockedExchange64(&mail->pressedAt,0);
        hide();
        motion.stop(ui);
        UnmapViewOfFile(mail);
        CloseHandle(mapping);
        mail = nullptr;
    }
};
Runtime state;
void VISE_CALL tick(void* user,double) noexcept {
    static_cast<Runtime*>(user)->step(GetTickCount64());
}
}

#define VIEW(s) {s,sizeof(s)-1}
VISE_PLUGIN_ENTRY(const vise_host_api_v1* api, vise_plugin_info_v1* info) {
    if (!info || !vise_host_compatible(api) || !api->register_tick ||
        !api->unregister_tick || !api->target_image) return VISE_ERR_ABI_MISMATCH;
    if (state.host) return VISE_ERR_ALREADY_REGISTERED;
    *info = {sizeof(*info),VISE_ABI_MAJOR,VISE_ABI_MINOR,VIEW("DigammaTV"),VIEW("0.1.5"),VIEW("Bentley734")};
    state.host = api;
    const auto rc = api->register_tick(api->ctx,tick,&state,&state.tickId);
    if (rc != VISE_OK) state = Runtime{};
    return rc;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* api) {
    if (!api || state.host != api) return;
    api->unregister_tick(api->ctx,state.tickId);
    state.stop();
    state = Runtime{};
}
