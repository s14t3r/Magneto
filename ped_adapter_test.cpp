// Exercise the production VISE adapter with only the ViceHook native calls
// simulated. PressTest stubs the entire adapter and cannot detect a missing
// host capability or incorrect handle / vector packing.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "main.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace simulated {
uint64_t hash, args[8], result[16];
unsigned count, calls;
BOOL exists(uint64_t) { return TRUE; }
void init(uint64_t id) { hash=id; count=0; }
void push(uint64_t cell) { assert(count<8); args[count++]=cell; }
uint64_t* call();
}
namespace ped_damage {
BOOL nativeExists(uint64_t id) { return simulated::exists(id); }
void nativeInit(uint64_t id) { simulated::init(id); }
void nativePush64(uint64_t cell) { simulated::push(cell); }
uint64_t* nativeCall() { return simulated::call(); }
}
#include "ped_damage.cpp"

uint64_t* simulated::call() {
    ++calls;
    assert(args[0]==21 && args[1]==37);
    std::memset(result,0,sizeof(result));
    if (hash==vise::natives::ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME) {
        assert(count==3 && args[2]==vise::game::joaat32("SKEL_Spine2"));
        result[0]=11;
    } else if (hash==vise::natives::ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE) {
        assert(count==3 && args[2]==11);
        const Vector3 point{8.25f,-2.5f,4.75f};
        std::memcpy(result,&point,sizeof(point));
    } else {
        assert(hash==vise::natives::ENTITY::DOES_ENTITY_EXIST && count==2);
        result[0]=1;
    }
    return result;
}

int main() {
    auto missing=ped_damage::host;
    missing.query_capability=nullptr;
    assert(!vise::game::NativeInvoker(&missing).ready());
    overkill::g_inv.bind(&ped_damage::host);
    assert(overkill::g_inv.ready());
    assert(!overkill::g_inv.host().has_capability("script_tick"));
    assert(overkill::g_inv.call<bool>(vise::natives::ENTITY::DOES_ENTITY_EXIST, vise::NativeHandle{21,37}));
    ped_damage::live=true;
    Vector3 p{};
    assert(ped_damage::point({21,37},"SKEL_Spine2",p));
    assert(p.x==8.25f && p.y==-2.5f && p.z==4.75f && simulated::calls==3);
    std::puts("Overkill capability, entity lookup, two-cell handle and bone position passed");
}
