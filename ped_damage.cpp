// Targeted story-mode integration with WinterMeat's OverkillVI 1.3.0.
// GPL-3.0. See vendor/OverkillVI/LICENSE and CREDITS.md.
// Keep the C++20 library isolated from the rest of the ViceHook plugin.
#include "main.h"
// The vendored Kerosene ABI declares its own version of the gamepad
// structure. Keep its type and macros separate from the ViceHook SDK.
#undef VH_BLOCK_KEYBOARD
#undef VH_BLOCK_PAD_NAV
#define VhPad OverkillPad
#include "overkill_core.hpp"
#undef VhPad

namespace ped_damage {
namespace {
bool live = false;
ULONGLONG previous = 0;
void VISE_CALL report(void*, vise_log_level_t, vise_str_view_t msg) {
    if (msg.data && msg.len) logLine(std::string(msg.data,msg.len).c_str());
}
// NativeInvoker::ready checks this before every call, including entity
// validation and bone lookup. Only native invocation is implemented here.
vise_status_t VISE_CALL capability(void*, vise_str_view_t name, int32_t* present) {
    if (!present || !name.data) return VISE_ERR_INVALID_ARG;
    *present=std::string_view(name.data,name.len)=="natives" ? 1 : 0;
    return VISE_OK;
}
vise_status_t VISE_CALL invoke(void*, uint64_t id, vise_native_ctx_v1* call) {
    if (!call || call->arg_count>VISE_NATIVE_MAX_ARGS) return VISE_ERR_INVALID_ARG;
    if (!nativeExists(id)) return VISE_ERR_NOT_FOUND;
    nativeInit(id);
    for (uint32_t i=0; i<call->arg_count; ++i) nativePush64(call->args[i]);
    const auto* result=nativeCall();
    if (!result) return VISE_ERR_NOT_SUPPORTED;
    std::memcpy(call->returns,result,sizeof(call->returns));
    call->return_count=VISE_NATIVE_MAX_RETURNS;
    return VISE_OK;
}
const vise_host_api_v1 host=[]{
    vise_host_api_v1 h{};
    h.size=sizeof(h);
    h.abi_major=VISE_ABI_MAJOR;
    h.abi_minor=VISE_ABI_MINOR;
    h.log=report;
    h.query_capability=capability;
    h.invoke_native=invoke;
    return h;
}();
}
bool start(HMODULE module) {
    char path[MAX_PATH*2]{};
    // The ASI can be a reloadable copy in TEMP. The host DLL stays beside
    // scripts, including during Insert reloads.
    const auto host_module=GetModuleHandleW(L"ViceHook.dll");
    const auto size=GetModuleFileNameA(host_module ? host_module : module,path,sizeof(path));
    if (!size || size>=sizeof(path)) return false;
    std::string file(path);
    const auto slash=file.find_last_of("\\/");
    if (slash==std::string::npos) return false;
    file.resize(slash+1);
    file+="scripts\\magneto\\ped_effects.ini";
    if (GetFileAttributesA(file.c_str())==INVALID_FILE_ATTRIBUTES) {
        logLine("MagnetoPress: missing ped_effects.ini, using particle effects only");
        return false;
    }
    // Bundled mode keeps Overkill's compatibility check. No timer install,
    // game-wide damage processing, camera changes or settings menu.
    live=overkill::start(&host,reinterpret_cast<uintptr_t>(getGameBase()),file.c_str(),true,true);
    if (live && !overkill::g_inv.ready()) {
        logLine("MagnetoPress: Overkill native calls unavailable");
        overkill::stop();
        live=false;
    }
    if (live) logLine("MagnetoPress: ped native calls ready");
    previous=GetTickCount64();
    return live;
}
void update(ULONGLONG now) {
    if (!live) return;
    if (now>previous) overkill::g_time+=std::min(0.25,(now-previous)*0.001);
    previous=now;
    // Only advance effects queued by our explicit, validated target call.
    // The general Overkill tick also processes global combat. Never run it.
    if (!overkill::g_falls.empty()) overkill::aftermath_tick();
}
bool protected_ped(Entity ped) {
    return live && overkill::spared({ped.a,ped.b});
}
bool point(Entity ped,const char* name, Vector3& out) {
    if (!live) return false;
    vise::Vec3 p{};
    if (!overkill::bone_position({ped.a,ped.b},vise::game::joaat32(name),p)) return false;
    out={p.x,p.y,p.z};
    return true;
}
int64_t cut_leg(Entity ped,Entity player,bool left,Vector3 centre) {
    const auto* api=live ? overkill::gore_table() : nullptr;
    if (!api || !api->bite || api->version!=1) return -1;
    const OverkillHandle subject{ped.a,ped.b}, source{player.a,player.b};
    // Start with the calf: it is far enough from the pelvis to avoid
    // accidentally selecting Overkill's whole-body torso mask.
    const char* bones[2]={left ? "SKEL_L_Calf" : "SKEL_R_Calf",
                          left ? "SKEL_L_Thigh" : "SKEL_R_Thigh"};
    for (unsigned i=0;i<2;++i) {
        Vector3 site{};
        if (!point(ped,bones[i],site)) continue;
        const float dx=site.x-centre.x,dy=site.y-centre.y,dz=site.z-centre.z;
        if (dx*dx+dy*dy+dz*dz>2.2f*2.2f) continue;
        const OverkillVec3 target{site.x,site.y,site.z};
        // No kill flag: the ped remains alive until the finish delay in Lua.
        const auto result=api->bite(&subject,&source,&target,i ? 0.12f : 0.20f,0);
        if (result>0)
            overkill::g_inv.invoke_void(vise::natives::GRAPHICS::_ADD_BLOOD_POOLS_FOR_PED,
                                        vise::NativeHandle{ped.a,ped.b});
        if (result!=0) return result;
    }
    return 0;
}
int64_t finish(Entity ped,Entity player,Vector3 at) {
    const auto* api=live ? overkill::gore_table() : nullptr;
    if (!api || !api->bite || api->version!=1) return -1;
    const OverkillHandle subject{ped.a,ped.b}, source{player.a,player.b};
    if (!overkill::drop_limp({ped.a,ped.b},3500))
        logLine("MagnetoPress: ped ragdoll request declined");
    // Legs were requested at earlier pressure stages. Add arm cuts now,
    // while the ped is still alive; Lua delivers the final damage later.
    constexpr const char* limbs[]={"SKEL_L_Forearm","SKEL_R_Forearm"};
    int64_t removed=0;
    unsigned cuts=0;
    for (const char* bone:limbs) {
        Vector3 site{};
        if (!point(ped,bone,site)) continue;
        const float dx=site.x-at.x,dy=site.y-at.y,dz=site.z-at.z;
        if (dx*dx+dy*dy+dz*dz>2.2f*2.2f) continue;
        const OverkillVec3 target{site.x,site.y,site.z};
        const auto result=api->bite(&subject,&source,&target,0.20f,0);
        if (result<0) return removed ? removed : result;
        if (result>0) {
            removed|=result;
            if (++cuts==2) break;
        }
    }
    return removed;
}
void shutdown() {
    if (live) overkill::stop();
    live=false;
}
} // namespace ped_damage
