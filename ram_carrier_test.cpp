// Standalone native simulation. The two carriers, target and player share
// their first handle cell so a truncated handle cannot pass these tests.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "main.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace mock {
constexpr Entity player{1,1},target{1,2},own_car{1,3},left{1,4},right{1,5};
constexpr uint64_t key=0xA2D98D0BFF75BABBull;
struct Truck {
    Vector3 pos{},velocity{};
    float yaw=0,forward=0,measured=0;
    int protected_frames=0;
    bool alive=false,frozen=false,visible=true,collision=true,gravity=true;
    bool dynamic=false,awake=false,heavy=false,touch=false;
    uint64_t model=key;
};
struct Scene {
    Truck a{},b{};
    int free_slots=2,spawns=0,checks=0,cancel=0,deletes=0,releases=0,resets=0;
    bool counted=true,loaded=true,handling=true,deferred=false,fail_second=false;
    Entity second=right;
} scene;
Truck& get(Entity e) {
    // Any attempt to write to a non-carrier, even during teardown, fails.
    assert(e==left || e==right);
    return e==left ? scene.a : scene.b;
}
bool valid() { return ++scene.checks!=scene.cancel; }
BOOL slots(int kind,int* n,int* limit) {
    assert(kind==VH_WORLD_VEHICLES);
    *n=98-scene.free_slots;
    *limit=98;
    return scene.counted;
}
BOOL spawn(uint64_t model,Vector3 p,float yaw,Vehicle* out) {
    assert(model==key && ++scene.spawns<=2 && scene.checks==2*scene.spawns-1);
    if (scene.spawns==2) {
        assert(scene.a.alive && scene.a.frozen && !scene.a.visible && !scene.a.collision);
        if (scene.fail_second) return FALSE;
    }
    *out=scene.spawns==1 ? left : scene.second;
    if (scene.spawns==2 && *out!=right) return TRUE;
    auto& t=get(*out);
    t.pos=p;
    t.yaw=yaw;
    t.alive=true;
    return TRUE;
}
BOOL mass(Vehicle v,uint32_t field,float value) {
    auto& t=get(v);
    assert(t.alive && !t.heavy && field==VH_HANDLING_MASS && value>0);
    t.heavy=scene.handling;
    return scene.handling;
}
void restore(Vehicle v) {
    auto& t=get(v);
    assert(t.heavy && t.alive && !t.collision);
    t.heavy=false;
    ++scene.resets;
}
uint64_t id,args[12],result[2];
int count;
void init(uint64_t hash) { id=hash; count=0; }
void push(uint64_t cell) { assert(count<12); args[count++]=cell; }
template<class T> uint64_t* reply(T value) {
    static_assert(sizeof(T)<=sizeof(result));
    std::memset(result,0,sizeof(result));
    std::memcpy(result,&value,sizeof(value));
    return result;
}
template<class T> T value() {
    T out{};
    std::memcpy(&out,args+2,sizeof(out));
    return out;
}
uint64_t* call() {
    if (id==0x6471F11FF69D8A77ull) return reply(player);
    if (id==0x2FAB58182347222Aull) {
        assert(count==3 && args[0]==key);
        if (scene.loaded) {
            const Vector3 lo{-1.6f,-4,-1},hi{1.6f,2.8f,3};
            std::memcpy(reinterpret_cast<void*>(args[1]),&lo,sizeof(lo));
            std::memcpy(reinterpret_cast<void*>(args[2]),&hi,sizeof(hi));
        }
        return reply(0);
    }
    if (id==0x42E65B68B32C7387ull || id==0xE9D4698BB68E2D07ull) {
        auto& ref=*reinterpret_cast<Entity*>(args[0]);
        auto& t=get(ref);
        assert(t.alive && !t.heavy && !t.collision && !t.visible && t.frozen);
        if (id==0x42E65B68B32C7387ull) {
            ++scene.deletes;
            t.alive=scene.deferred;
        } else {
            assert(scene.deferred);
            ++scene.releases;
        }
        ref={};
        return reply(0);
    }
    assert(count>=2);
    const Entity e{args[0],args[1]};
    if (id==0xD1F0E9882BD42914ull)
        return reply(e==player || e==target || e==own_car || get(e).alive);
    if (id==0xE5D157829F6B52FEull) { assert(e==player); return reply(own_car); }
    if (id==0xB3C37BDC65DCFB59ull) {
        assert(e==target && count==4);
        return reply(get({args[2],args[3]}).touch);
    }
    auto& t=get(e);
    assert(t.alive);
    if (id==0x6DEF2C9A2589560Cull) return reply(t.model);
    assert(t.model==key);
    switch (id) {
    case 0xF7D1A79123E63D77ull: assert(args[2] && !args[3]); break;
    case 0x12B7F8D164611CE5ull:
    case 0x17DF6BE4854EEE0Aull: assert(args[2]); break;
    case 0x92685101D5F8B3BFull: assert(value<float>()>0); break;
    case 0x37B27ED0E86B4B03ull: t.visible=args[2]!=0; break;
    case 0xF6BAC47309907DF6ull: t.collision=args[2]!=0; break;
    case 0x294E68AB82610485ull: t.frozen=args[2]!=0; break;
    case 0x5EF7C058F31248D7ull: t.gravity=args[2]!=0; break;
    case 0x09931CBB0403BB8Cull: t.dynamic=args[2]!=0; break;
    case 0x0F1DF8CF8EFCEE52ull: t.awake=true; break;
    case 0x0121BBE16337CEB2ull: t.yaw=value<Vector3>().z; break;
    case 0x53E25C7ADC65CCAEull: assert(!t.collision); t.pos=value<Vector3>(); break;
    case 0x6C024422F1CAC1EAull: assert(value<Vector3>().z==0); break;
    case 0x91692E90E3664484ull: t.velocity=value<Vector3>(); break;
    case 0x60ED09180606D50Bull:
        assert(count==4 && !args[3] && t.dynamic && t.awake && t.collision && !t.frozen);
        t.forward=value<float>(); break;
    case 0x7DDC3C721FC840F9ull:
        assert(count==5 && args[2]==player.a && args[3]==player.b && args[4]);
        ++t.protected_frames; break;
    case 0x5ACC207E04945AEFull: return reply(t.measured);
    case 0x4D5F4AE35AED4C0Eull: return reply(t.dynamic && t.awake);
    case 0xF0BA562555D0522Cull: return reply(!t.collision);
    case 0x4F1ED7B7E7660CD7ull: {
        const auto local=value<Vector3>();
        assert(local.x==0);
        return reply(Vector3{t.pos.x-local.y*std::sin(t.yaw),t.pos.y+local.y*std::cos(t.yaw),
                             t.pos.z+local.z});
    }
    default: assert(false && "unexpected carrier native");
    }
    return reply(0);
}
} // namespace mock

#define nativeInit mock::init
#define nativePush64 mock::push
#define nativeCall mock::call
#define scriptSpawnCount mock::slots
#define spawnVehicle mock::spawn
#define vehicleHandlingSet mock::mass
#define vehicleHandlingReset mock::restore
#include "ram_carrier.h"
#undef vehicleHandlingReset
#undef vehicleHandlingSet
#undef spawnVehicle
#undef scriptSpawnCount
#undef nativeCall
#undef nativePush64
#undef nativeInit

int main() {
    using namespace mock;
    namespace rc=ram_carrier;
    auto prepare=[]() { return rc::prepare(target,{10,4,3},{1,0,0},1,2,20,valid); };
    auto launch=[]() { return rc::launch({7,9,5},{0,1,0},2,3,4,134.112f); };
    auto close=[](float a,float b) { return std::abs(a-b)<0.0001f; };
    assert(prepare() && scene.checks==4 && rc::ready() && !rc::active());
    assert(close(rc::nose(0).x,31) && close(rc::nose(1).x,-12));
    assert(close(scene.a.pos.x,33.8f) && close(scene.a.pos.z,2.8f));
    assert(launch() && rc::active() && rc::ready());
    assert(close(rc::nose(0).y,15) && close(rc::nose(1).y,2) && close(rc::nose(1).z,5));
    assert(scene.a.velocity.y==-134.112f && scene.b.velocity.y==134.112f);
    assert(scene.a.heavy && scene.b.heavy && !scene.a.gravity && !scene.b.gravity);
    assert(!scene.a.visible && !scene.b.visible && scene.a.protected_frames==1);
    scene.a.pos.y-=2;
    scene.b.touch=true;
    scene.a.measured=41;
    scene.b.measured=std::numeric_limits<float>::quiet_NaN();
    assert(rc::speed(0)==41 && rc::speed(1)==0 && close(rc::nose(0).y,13));
    assert(!rc::touching(0,target) && rc::touching(1,target) && !rc::touching(1,own_car));
    rc::drive(52);
    assert(scene.a.forward==52 && scene.b.forward==52 && scene.b.protected_frames==2);
    assert(rc::physics(0) && rc::physics(1));
    rc::drive(0,32);
    assert(scene.a.velocity.y==0 && scene.b.velocity.y==32);
    scene.b.collision=false;
    assert(!rc::physics(1));
    // The second pass reuses both bodies, even after a rotation and drift.
    scene.a.yaw=0.6f;
    scene.a.pos.z+=2;
    assert(rc::launch({4,2,7},{3,4,0},1,2,5,134.112f));
    assert(scene.spawns==2 && scene.resets==0 && rc::physics(0) && rc::physics(1));
    assert(close(rc::nose(0).x,7.6f) && close(rc::nose(0).y,6.8f) && close(rc::nose(0).z,7));
    assert(close(rc::nose(1).x,-0.2f) && close(rc::nose(1).y,-3.6f));
    assert(close(scene.a.velocity.x,-134.112f*0.6f) && close(scene.b.velocity.y,134.112f*0.8f));
    rc::stop();
    rc::stop();
    assert(scene.deletes==2 && scene.resets==2 && !rc::ready() && !rc::active());

    scene={};
    scene.free_slots=1;
    assert(!prepare() && !scene.spawns);
    scene={};
    scene.counted=false;
    assert(!prepare() && !scene.spawns);
    for (int n=1;n<=4;++n) {
        scene={};
        scene.cancel=n;
        assert(!prepare() && !rc::ready() && scene.checks==n);
        assert(scene.deletes==n/2 && !scene.a.alive && !scene.b.alive);
    }
    scene={};
    scene.fail_second=true;
    assert(!prepare() && scene.deletes==1 && scene.checks==4);
    const Entity unsuitable[]={target,player,own_car,left,{}};
    for (const auto e:unsuitable) {
        scene={};
        scene.second=e;
        assert(!prepare() && scene.deletes==1);
    }
    scene={};
    scene.loaded=false;
    scene.handling=false;
    scene.deferred=true;
    assert(prepare() && close(rc::nose(0).x,31) && launch());
    rc::stop();
    assert(scene.deletes==2 && scene.releases==2 && scene.resets==0 && !rc::ready());
    scene={};
    assert(prepare() && launch());
    scene.a.model^=1ull<<48;
    rc::drive(20);
    assert(!rc::active() && scene.deletes==1 && scene.resets==1);
    scene={};
    assert(prepare());
    scene.b.alive=false;
    assert(!launch() && scene.deletes==1 && !rc::ready());
    std::puts("Carrier staging, approach, measurements, ownership and cleanup tests passed");
}
