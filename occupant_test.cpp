// Standalone native-call simulation. No live game or ViceHook.dll required.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "main.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace mock {
// Sharing the low cell catches accidental truncation of entity handles.
constexpr Entity player{0x100000001ull,1}, partner{player.a,2}, car{player.a,3},
    driver{player.a,4}, front{player.a,5}, rear{player.a,6}, other{player.a,7};
constexpr uint64_t train=0x9C1EF98E53D915CFull;
struct Body {
    Vector3 pos{};
    Entity vehicle{}, attached{}, group{};
    bool exists=true, mission=false, dead=false, dying=false, entering=false;
    bool human=true, user=false, story=false, protected_body=false;
};
struct Scene {
    Body bodies[8]{};
    Entity seats[65]{}, driver_lookup{};
    uint64_t model=0x1111111153D915CFull; // Same low 32 bits as the train.
    int passengers=3, inspected=0;
} scene;

Body& body(Entity e) {
    assert(e.a==player.a && e.b>0 && e.b<8);
    return scene.bodies[e.b];
}
void seat(int i,Entity ped,Vector3 p) {
    scene.seats[i+1]=ped;
    body(ped).pos=p;
    body(ped).vehicle=car;
}
void reset() {
    scene={};
    body(player).group={19,2};
    seat(-1,driver,{-1,10,0});
}

uint64_t id, args[8], result[2];
int count;
void init(uint64_t hash) { id=hash; count=0; }
void push(uint64_t cell) { assert(count<8); args[count++]=cell; }
template<typename T> uint64_t* reply(T value) {
    static_assert(sizeof(T)<=sizeof(result));
    std::memset(result,0,sizeof(result));
    std::memcpy(result,&value,sizeof(value));
    return result;
}
uint64_t* call() {
    if (id==0xDA47D31E9BE29968ull) { assert(!count); return reply(partner); }
    if (id==0x3E120E8B03F73707ull) {
        assert(count==1 && args[0]==scene.model);
        return reply(args[0]==train);
    }
    assert(count>=2);
    const Entity e{args[0],args[1]};
    const auto& b=body(e);
    if (id==0xD1F0E9882BD42914ull) return reply(b.exists);
    assert(b.exists);
    switch (id) {
    case 0xA03313B33C26950Bull: return reply(e==car);
    case 0xD225B15A307E896Eull: return reply(e!=car);
    case 0xB24B442EEC7E6F09ull: return reply(b.mission);
    case 0xE5D157829F6B52FEull: assert(count==3 && !args[2]); return reply(b.vehicle);
    case 0x6DEF2C9A2589560Cull: assert(e==car); return reply(scene.model);
    case 0xEA19D1F9563AA0E3ull: assert(e==car); return reply(scene.passengers);
    case 0x8F49AC9944BF22DDull: {
        int i=0;
        std::memcpy(&i,args+2,sizeof(i));
        assert(count==3 && e==car && i>=-1 && i<scene.passengers && i<64);
        ++scene.inspected;
        return reply(scene.seats[i+1]);
    }
    case 0x9C8175D8D69C4A3Eull: assert(e==car); return reply(scene.driver_lookup);
    case 0x73934974EDACB3CBull: return reply(b.user);
    case 0x566D8862467FF9E2ull: return reply(b.human);
    case 0x18AFB44582A4E077ull: return reply(b.dead);
    case 0x7736AFC7CCE82124ull: assert(count==3 && args[2]); return reply(b.dying);
    case 0xA8DDB87144F9D4D4ull: return reply(b.entering);
    case 0x40A63F48119529C5ull: return reply(b.attached.valid());
    case 0x6B68FAC1EAB5C3ADull:
        assert(count==4 && args[2]==car.a && args[3]==car.b);
        return reply(b.attached==car);
    case 0x0D0FFA028A20618Cull: return reply(!b.protected_body);
    case 0xC2AFEF69CD5E1C47ull: return reply(b.story ? other : Entity{});
    case 0x4B18598A0E9D1ECCull: return reply(b.group);
    case 0x6C660BB25792A0F9ull: return reply(b.pos);
    default: assert(false && "unexpected native in seat selection"); return reply(0);
    }
}
} // namespace mock

#define nativeInit mock::init
#define nativePush64 mock::push
#define nativeCall mock::call
#include "occupant.h"
#undef nativeCall
#undef nativePush64
#undef nativeInit

int main() {
    using namespace mock;
    auto aimed=[]() { return seat_aim::select(car,{},{0,1,0},player); };
    reset();
    scene.passengers=0;
    assert(aimed()==driver && scene.inspected==1);
    scene.seats[0]={};
    assert(!aimed().valid());
    scene.driver_lookup=driver;
    assert(aimed()==driver);

    reset();
    seat(0,front,{0.8f,10,0});
    seat(2,rear,{1,15,0});
    assert(aimed()==rear); // Greater lateral offset but smaller angle.
    assert(seat_aim::select(car,{-1,2,0},{0,1,0},player)==driver);
    body(front).pos={0.5f,10,0};
    body(rear).pos={1,20,0};
    assert(aimed()==front); // Equal angles favour the nearer person.
    body(front).pos={0,-5,0};
    body(rear).pos.z=std::numeric_limits<float>::quiet_NaN();
    assert(aimed()==driver);
    assert(!seat_aim::select(car,{},{},player).valid());

    reset();
    scene.passengers=48;
    seat(47,rear,{0,12,0});
    body(rear).attached=car; // Seated attachment, not a different object.
    assert(aimed()==rear && scene.inspected==49);
    body(rear).attached=other;
    assert(aimed()==driver);
    body(rear).attached={};
    body(rear).vehicle=other;
    assert(aimed()==driver); // Stale seat occupant.

    for (auto flag : {&Body::mission,&Body::dead,&Body::dying,&Body::entering,
                      &Body::story,&Body::protected_body,&Body::user,&Body::human,&Body::exists}) {
        reset();
        auto& b=body(driver);
        b.*flag=!(b.*flag);
        assert(!aimed().valid());
        seat(0,front,{3,10,0});
        assert(aimed()==front);
    }
    reset();
    body(driver).group=body(player).group;
    assert(!aimed().valid());
    seat(-1,partner,{0,11,0});
    assert(!aimed().valid());
    seat(-1,player,{0,11,0});
    assert(!aimed().valid());

    for (int n : {-1,65,100000}) {
        reset();
        scene.passengers=n;
        assert(!aimed().valid() && scene.inspected==0);
    }
    reset();
    body(player).vehicle=car;
    assert(!aimed().valid() && scene.inspected==0);
    body(player).vehicle={};
    body(car).mission=true;
    assert(!aimed().valid() && scene.inspected==0);
    body(car).mission=false;
    scene.model=train;
    assert(!aimed().valid() && scene.inspected==0);
    body(car).exists=false;
    assert(!aimed().valid());
    std::puts("Driver, passenger, large vehicle, aim angle, stale seat and protection tests passed");
}
