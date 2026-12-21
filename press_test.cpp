#ifdef NDEBUG
#undef NDEBUG
#endif
#include "main.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>

// Stock vhsim stubs eventSubscribe and spawnObject to zero. Supply just the
// events, object lifetimes and positions required to exercise the press cycle.
namespace test {
uint64_t id, args[16], result[8];
size_t count;
bool alive[16]{false, true, true};
bool collision[16]{};
int created = 0, deleted = 0, fail_at = 0, ray_calls = 0;
uint64_t model_key = 0;
Vector3 model_lo{}, model_hi{};
std::string impact, aimhit;
std::string railstatus, railkick;
std::string groupstatus, groupholds, pedresult;
ULONGLONG simulated_ms=0;
ULONGLONG ticks() { return simulated_ms ? simulated_ms : GetTickCount64(); }
bool group_scene=false, itemset_open=false, high_speed[16]{};
int scans=0, velocity_writes[16]{};
float scales[16]{};
// The spatial query is deliberately overinclusive. Include an owned vehicle,
// attached and mission vehicles, an outlier, a non-vehicle and a duplicate.
constexpr uint64_t nearby[]={2,3,4,5,6,7,8,9,10,11,2};
constexpr size_t nearby_count=sizeof(nearby)/sizeof(nearby[0]);
enum class PedGuard { none, not_ped, dead, mission, animal, player, occupant, attached };
PedGuard rejected=PedGuard::none;
bool fx_loaded=false, alternate_loaded=false;
int warmups=0, fx_calls=0, fx_fails=0, finishes=0, leg_cuts=0;
bool leg_order[2]{};
int alternate_warmups=0, attached_calls=0;
uint64_t fx_selected=0, fx_ids[64]{};
Vector3 fx_location{}, finish_location{};
float fx_scale=0;
int locomotives=0, refuse_engine=0;
unsigned train_touches=0;
constexpr uint64_t hauler_key=0xA2D98D0BFF75BABBull;
struct CarrierScene {
    bool enabled=false;
    unsigned spawned=0, touches=0, weighted=0, restored=0, excluded=0, approaches=0;
    float deformation=0;
} carriers;
float body_health=1.0f;
int door_count=4;
unsigned windows=0, broken_doors=0, allowed_doors=0, door_queries=0, kick_events=0;
unsigned missing_windows=0, missing_doors=0;
bool noses_touch=false;
unsigned player_exclusions=0;
bool frozen[16]{}, visible[16]{}, delay_delete=false;
Vector3 positions[16]{{},{},{12,0,0}}, velocity[16]{};
float heading[16]{};
Vector3 spawn_points[2]{};
Vector3 vector_arg() {
    Vector3 value{};
    std::memcpy(&value,&args[2],sizeof(value));
    return value;
}
Vector3 forward(uint64_t handle) {
    return {-std::sin(heading[handle]),std::cos(heading[handle]),0};
}
Vector3 offset(uint64_t handle,Vector3 local) {
    const auto p=positions[handle], f=forward(handle);
    return {p.x+local.x*f.y+local.y*f.x,p.y-local.x*f.x+local.y*f.y,p.z+local.z};
}
void init(uint64_t native) { id = native; count = 0; }
void push(uint64_t arg) { assert(count < 16); args[count++] = arg; }

// A separate aiming scene keeps the short-range and rail probes unchanged.
// The car and plane model keys deliberately share the same low 32 bits.
namespace sky {
constexpr uint64_t plane_model=0xFEDC123489ABCDEFULL, car_model=0xABCD123489ABCDEFULL;
constexpr uint64_t jet_model=0x719E595BD68E4625ULL;
constexpr uint64_t heli_model=0xBBCDEF0189ABCDEFULL, boat_model=0x9876543289ABCDEFULL;
struct Target {
    Entity handle{};
    Vector3 position{};
    uint64_t model=plane_model;
    bool vehicle=true, attached=false, mission=false, visible=true, airborne=true;
    float height=0;
};
struct Ray {
    bool hit=false;
    Entity entity{};
    unsigned state=2; // Synchronous probe completed.
    Vector3 from{}, to{};
};
struct Scene {
    bool active=false;
    Vector3 eye{8,-5,3}, rotation{0.30f,0,0.45f};
    Entity own{};
    Target targets[8]{};
    int size=0, scans=0, probes=0, classes=0;
    Ray rays[3]{};
    Vector3 point(float range,float lateral=0) const {
        const float sx=std::sin(rotation.z), cy=std::cos(rotation.z);
        const float horizontal=range*std::cos(rotation.x);
        return {eye.x-sx*horizontal+cy*lateral,eye.y+cy*horizontal+sx*lateral,
                eye.z+range*std::sin(rotation.x)};
    }
    Target& add(Entity handle,float range,float lateral=0) {
        assert(size<8);
        auto& t=targets[size++];
        t.handle=handle;
        t.position=point(range,lateral);
        return t;
    }
} scene;

int all(int kind,Entity* out,int cap) {
    assert(scene.active && kind==VH_WORLD_VEHICLES && out && cap>=scene.size);
    ++scene.scans;
    for (int i=0;i<scene.size;++i) out[i]=scene.targets[i].handle;
    return scene.size;
}

bool native() {
    switch (id) {
    case 0xF467A691A6ACDFDFull: std::memcpy(result,&scene.eye,sizeof(Vector3)); return true;
    case 0xA7D6A859FDAD2D4Aull: std::memcpy(result,&scene.rotation,sizeof(Vector3)); return true;
    case 0x5CE1AA79C886F927ull: {
        assert(scene.probes<3 && count==8 && args[5]==1 && !args[6]);
        auto& ray=scene.rays[scene.probes++];
        std::memcpy(&ray.from,args,sizeof(Vector3));
        std::memcpy(&ray.to,args+2,sizeof(Vector3));
        result[0]=static_cast<uint64_t>(scene.probes);
        return true;
    }
    case 0xAEF704E212175383ull: {
        assert(scene.probes>0 && args[0]==static_cast<uint64_t>(scene.probes));
        const auto& ray=scene.rays[scene.probes-1];
        *reinterpret_cast<uint64_t*>(args[1])=ray.hit ? 1u : 0u;
        std::memcpy(reinterpret_cast<void*>(args[4]),&ray.entity,sizeof(Entity));
        result[0]=ray.state;
        return true;
    }
    case 0xE5D157829F6B52FEull:
        assert(args[0]==1);
        std::memcpy(result,&scene.own,sizeof(Entity));
        return true;
    case 0xA48BC4EA86630383ull: result[0]=args[0]==boat_model; return true;
    case 0xB9874E62FB539C94ull: result[0]=args[0]==heli_model; return true;
    case 0x535078529427C5E3ull: // IS_THIS_MODEL_A_PLANE
        assert(count==1 && (args[0]==plane_model || args[0]==car_model || args[0]==jet_model ||
            args[0]==heli_model || args[0]==boat_model));
        ++scene.classes;
        result[0]=args[0]==plane_model; // Jet requires the explicit model list.
        return true;
    }
    if (count<2) return false;
    for (int i=0;i<scene.size;++i) {
        const auto& t=scene.targets[i];
        if (t.handle!=Entity{args[0],args[1]}) continue;
        switch (id) {
        case 0xD1F0E9882BD42914ull: result[0]=1; break;
        case 0xA03313B33C26950Bull: result[0]=t.vehicle; break;
        case 0xD225B15A307E896Eull: result[0]=!t.vehicle; break;
        case 0x40A63F48119529C5ull: result[0]=t.attached; break;
        case 0xB24B442EEC7E6F09ull: result[0]=t.mission; break;
        case 0x805BFB3500369134ull: result[0]=t.visible; break;
        case 0xB68DFF497791C813ull: result[0]=t.airborne; break;
        case 0x5F709C16F2C4A451ull: std::memcpy(result,&t.height,sizeof(float)); break;
        case 0x6DEF2C9A2589560Cull: result[0]=t.model; break;
        case 0x6C660BB25792A0F9ull: std::memcpy(result,&t.position,sizeof(Vector3)); break;
        default: return false;
        }
        return true;
    }
    return false;
}
} // namespace sky

uint64_t* call() {
    std::memset(result, 0, sizeof(result));
    if (sky::scene.active && sky::native()) return result;
    switch (id) {
    case 0xD225B15A307E896Eull: result[0]=args[0]==1 || (args[0]==3 && rejected!=PedGuard::not_ped); break;
    case 0x566D8862467FF9E2ull: result[0]=args[0]==1 || (args[0]==3 && rejected!=PedGuard::animal); break;
    case 0x73934974EDACB3CBull: result[0]=args[0]==1 || (args[0]==3 && rejected==PedGuard::player); break;
    case 0xE2DA35F466854298ull: result[0]=args[0]==3 && rejected==PedGuard::occupant; break;
    case 0x6EC70A299A448D0Dull: // HAS_NAMED_PTFX_ASSET_LOADED
        assert(args[0]==0xC27BFEA1u || args[0]==0xC0FE6B9Au);
        result[0]=args[0]==0xC27BFEA1u ? fx_loaded : alternate_loaded;
        break;
    case 0x43F2B1700D4DCAC4ull: // REQUEST_NAMED_PTFX_ASSET
        if (args[0]==0xC0FE6B9Au) {
            assert(!alternate_loaded);
            ++alternate_warmups;
            break;
        }
        assert(args[0]==0xC27BFEA1u && !fx_loaded);
        ++warmups;
        break;
    case 0x3DCB22ED5EF24F80ull: // USE_PARTICLE_FX_ASSET
        assert(!fx_selected && (args[0]==0xC27BFEA1u ||
               (args[0]==0xC0FE6B9Au && alternate_loaded)));
        fx_selected=args[0];
        break;
    case 0xD3651963B68394E5ull: { // GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS
        assert(count==4 && args[0]==3 && args[1]==0);
        const auto p=vector_arg(), origin=positions[3], f=forward(3);
        const float dx=p.x-origin.x, dy=p.y-origin.y;
        const Vector3 local{dx*f.y-dy*f.x, dx*f.x+dy*f.y, p.z-origin.z};
        std::memcpy(result,&local,sizeof(local));
        break;
    }
    case 0xECCBF9DEA3198DF7ull: // Non-looped effect on an entity
    case 0xAEF262DAD70A4BA1ull: { // Non-looped effect at a point
        const bool attached=id==0xECCBF9DEA3198DF7ull;
        assert(fx_calls<64 && count==(attached ? 13u : 11u));
        if (attached) {
            assert(args[1]==3 && args[2]==0);
            assert((fx_selected==0xC27BFEA1u && args[0]==0x47D128E9u) ||
                   (fx_selected==0xC0FE6B9Au && args[0]==0x807EBB7Bu));
            ++attached_calls;
        } else assert(fx_selected==0xC27BFEA1u);
        fx_selected=0;
        fx_ids[fx_calls++]=args[0];
        std::memcpy(&fx_location,&args[attached ? 3 : 1],sizeof(Vector3));
        std::memcpy(&fx_scale,&args[attached ? 7 : 5],sizeof(float));
        if (fx_fails) --fx_fails;
        else result[0]=1;
        break;
    }
    case 0xCCDFF9A55E50E9F7ull: // CREATE_ITEMSET
        assert(group_scene && !itemset_open);
        itemset_open=true;
        result[0]=91;
        break;
    case 0xAC10A3892CF89A2Eull: result[0]=itemset_open && args[0]==91; break;
    case 0xF9ACE1E1A64A83B4ull: // _GET_ENTITIES_NEAR_POINT
        assert(itemset_open && args[3]==91 && args[4]==VH_WORLD_VEHICLES+1);
        ++scans;
        result[0]=nearby_count;
        break;
    case 0x539FE756AA0D1C8Aull: assert(itemset_open && args[0]==91); result[0]=nearby_count; break;
    case 0xF05489EDD8A5D1D3ull:
        assert(itemset_open && args[0]<nearby_count && args[1]==91);
        result[0]=100+nearby[args[0]];
        break;
    case 0x2B1050F111FB3F50ull: result[0]=args[0]-100; break;
    case 0xEFAB646D8ED43960ull:
        assert(itemset_open && args[0]==91);
        itemset_open=false;
        break;
    case 0xE5D157829F6B52FEull: if (group_scene && args[0]==1) result[0]=4; break;
    case 0x40A63F48119529C5ull:
        result[0]=(group_scene && args[0]==5) || (args[0]==3 && rejected==PedGuard::attached);
        break;
    case 0xB24B442EEC7E6F09ull:
        result[0]=(group_scene && args[0]==6) || (args[0]==3 && rejected==PedGuard::mission);
        break;
    case 0xF0BA562555D0522Cull:
        result[0]=carriers.enabled && args[0]>=14 ? !collision[args[0]] : (group_scene && args[0]==10);
        break;
    case 0x4D5F4AE35AED4C0Eull: result[0]=args[0]<16 && alive[args[0]]; break;
    case 0x67DBA2EBEC606795ull:
        assert(args[0]==2);
        std::memcpy(result,&carriers.deformation,sizeof(float));
        break;
    case 0x900563B76B45FEF7ull:
        assert(args[0]<16);
        std::memcpy(&scales[args[0]],&args[2],sizeof(float));
        break;
    case 0x17DF6BE4854EEE0Aull: high_speed[args[0]]=args[2]!=0; break;
    case 0x5EF7C058F31248D7ull: assert(!group_scene || args[2]); break;
    case 0x7DDC3C721FC840F9ull: // No group member may phase through another.
        if (group_scene) assert((args[2]==1 || args[2]==4) && args[4]);
        if (args[0]==12 || args[0]==13) {
            assert(args[2]==1 && args[4]); // Never disable train-to-train or train-to-car collisions.
            player_exclusions|=1u<<(args[0]-12);
        }
        if (args[0]==14 || args[0]==15) {
            assert(carriers.enabled && args[2]==1 && args[4]);
            carriers.excluded|=1u<<(args[0]-14);
        }
        break;
    case 0x5ACC207E04945AEFull: { // GET_ENTITY_SPEED
        assert(args[0]>=12 && args[0]<(carriers.enabled ? 16u : 14u));
        const auto v=velocity[args[0]];
        const float speed=frozen[args[0]] ? 0.0f : std::hypot(v.x,v.y,v.z);
        std::memcpy(result,&speed,sizeof(speed));
        break;
    }
    case 0x81CC3E91BDEEC47Aull: // GET_VEHICLE_BODY_HEALTH
        std::memcpy(result,&body_health,sizeof(body_health));
        break;
    case 0x0D73985FAA33551Bull: // SET_VEHICLE_BODY_HEALTH
    case 0x74B9AB107423A466ull: // SET_VEHICLE_ENGINE_HEALTH
        assert(false && "Train impacts must not force vehicle health");
        break;
    case 0x187C68171888220Cull: // GET_NUMBER_OF_VEHICLE_DOORS
        assert(args[0]==2 && args[1]==0);
        ++door_queries;
        result[0]=static_cast<uint64_t>(door_count);
        break;
    case 0xC1FA4ED3F186EF59ull: // IS_VEHICLE_WINDOW_INTACT
        assert(args[0]==2 && args[1]==0 && door_count>=2 && args[2]<2);
        result[0]=((windows|missing_windows)&(1u<<args[2]))==0;
        break;
    case 0x6E20D1C36CF323AEull: // SMASH_VEHICLE_WINDOW
        assert(args[0]==2 && args[1]==0 && door_count>=2 && args[2]<2);
        assert(!((windows|missing_windows)&(1u<<args[2])));
        windows|=1u<<args[2];
        break;
    case 0xFD52CBFD168644A9ull: // _IS_VEHICLE_DOOR_BROKEN
        assert(args[0]==2 && args[1]==0 && door_count>=2 && args[2]<2);
        result[0]=((broken_doors|missing_doors)&(1u<<args[2]))!=0;
        break;
    case 0xBDD07FB3F7E04629ull: // SET_DOOR_ALLOWED_TO_BE_BROKEN_OFF
        assert(args[0]==2 && args[1]==0 && door_count>=2 && args[2]<2 && args[3]);
        assert(!((allowed_doors|missing_doors)&(1u<<args[2])));
        allowed_doors|=1u<<args[2];
        break;
    case 0x5E39287F699930DFull: // SET_VEHICLE_DOOR_BROKEN
        assert(args[0]==2 && args[1]==0 && door_count>=2 && args[2]<2 && !args[3]);
        assert((allowed_doors&(1u<<args[2])) && !(broken_doors&(1u<<args[2])));
        broken_doors|=1u<<args[2];
        break;
    case 0x3E120E8B03F73707ull: result[0]=group_scene && args[0]==0x9C1EF98E53D915CFull; break;
    case 0xB3C37BDC65DCFB59ull:
        if (args[0]==2 && (args[2]==12 || args[2]==13))
            result[0]=(train_touches>>(args[2]-12))&1u;
        if (args[0]==2 && (args[2]==14 || args[2]==15)) {
            assert(carriers.enabled && collision[args[2]] && !visible[args[2]]);
            result[0]=(carriers.touches>>(args[2]-14))&1u;
        }
        if ((args[0]==12 && args[2]==13) || (args[0]==13 && args[2]==12))
            result[0]=noses_touch;
        break;
    case 0x6DEF2C9A2589560Cull:
        if (carriers.enabled && (args[0]==14 || args[0]==15)) {
            result[0]=hauler_key;
            break;
        }
        result[0]=group_scene && args[0]==11 ? 0x9C1EF98E53D915CFull : model_key;
        break;
    case 0x2FAB58182347222Aull:
        if (args[0]==hauler_key) {
            assert(carriers.enabled);
            const Vector3 lo{-1.6f,-4,-1},hi{1.6f,2.8f,3};
            std::memcpy(reinterpret_cast<void*>(args[1]),&lo,sizeof(lo));
            std::memcpy(reinterpret_cast<void*>(args[2]),&hi,sizeof(hi));
            break;
        }
        assert(args[0] == model_key && args[1] && args[2]);
        std::memcpy(reinterpret_cast<void*>(args[1]), &model_lo, sizeof(Vector3));
        std::memcpy(reinterpret_cast<void*>(args[2]), &model_hi, sizeof(Vector3));
        break;
    case 0x6471F11FF69D8A77ull: result[0] = 1; break;
    case 0xD1F0E9882BD42914ull: result[0] = args[0] < 16 && alive[args[0]]; break;
    case 0xA03313B33C26950Bull:
        result[0]=group_scene ? (args[0]>=2 && args[0]<=11 && args[0]!=9) : args[0]==2;
        break;
    case 0x18AFB44582A4E077ull: // Car 2 is always a wreck.
        result[0]=args[0]==2 || (args[0]==3 && rejected==PedGuard::dead);
        break;
    case 0xF467A691A6ACDFDFull: break; // camera at origin
    case 0xA7D6A859FDAD2D4Aull: break; // camera looks along +Y, radians
    case 0x5CE1AA79C886F927ull: result[0] = 41; ++ray_calls; break;
    case 0xAEF704E212175383ull: {
        assert(args[0] == 41);
        auto hit = reinterpret_cast<uint64_t*>(args[1]);
        auto entity = reinterpret_cast<uint64_t*>(args[4]);
        hit[0] = 1;
        entity[0] = 2;
        entity[1] = 0;
        result[0] = 2;
        break;
    }
    case 0x6C660BB25792A0F9ull:
    case 0xA44F6468DBED263Full:
    case 0x4F1ED7B7E7660CD7ull: {
        assert(args[0]<16);
        const Vector3 p=id==0x6C660BB25792A0F9ull ? positions[args[0]] :
            id==0xA44F6468DBED263Full ? forward(args[0]) : offset(args[0],vector_arg());
        std::memcpy(result, &p, sizeof(p));
        break;
    }
    case 0x0121BBE16337CEB2ull: heading[args[0]]=vector_arg().z; break;
    case 0x53E25C7ADC65CCAEull: positions[args[0]]=vector_arg(); break;
    case 0x60ED09180606D50Bull: {
        assert(args[0]>=12 && args[0]<(carriers.enabled ? 16u : 14u));
        float speed{};
        std::memcpy(&speed,args+2,sizeof(speed));
        assert(count==4 && !args[3]);
        if (args[0]>=14) assert(speed>=0 && speed<=134.112f);
        else assert(speed==134.112f);
        break;
    }
    case 0x91692E90E3664484ull:
        assert(args[0]<16);
        ++velocity_writes[args[0]];
        velocity[args[0]]=vector_arg();
        break;
    case 0x294E68AB82610485ull: frozen[args[0]]=args[2]!=0; break;
    case 0x37B27ED0E86B4B03ull: visible[args[0]]=args[2]!=0; break;
    case 0xF6BAC47309907DF6ull:
        assert(args[0] >= 3 && args[0] < 16);
        collision[args[0]] = args[2] != 0;
        break;
    case 0x42E65B68B32C7387ull: {
        auto block = reinterpret_cast<Entity*>(args[0]);
        assert(block->a >= 3 && block->a < 16);
        assert(!collision[block->a]);
        if (delay_delete) break;
        alive[block->a] = false;
        *block = {};
        ++deleted;
        break;
    }
    }
    return result;
}
BOOL spawn(uint64_t, Vector3, Object* out) {
    ++created;
    if (created == fail_at) return FALSE;
    out->a = 2 + static_cast<uint64_t>(created);
    assert(out->a < 16);
    alive[out->a] = true;
    return TRUE;
}
BOOL spawn_loco(uint64_t key, Vector3 pos, float yaw, Vehicle* out) {
    if (key==hauler_key) {
        assert(carriers.enabled && carriers.spawned<2 && alive[12] && alive[13]);
        out->a=14u+carriers.spawned++;
        visible[out->a]=collision[out->a]=true;
    } else {
        assert(key==0x9C1EF98E53D915CFull);
        if (++locomotives==refuse_engine) return FALSE;
        const auto which=(locomotives-1)%2;
        spawn_points[which]=pos;
        out->a=static_cast<uint64_t>(12+which);
    }
    assert(!alive[out->a]);
    positions[out->a]=pos;
    heading[out->a]=yaw;
    alive[out->a]=true;
    return TRUE;
}
BOOL slots(int kind,int* used,int* limit) {
    assert(kind==VH_WORLD_VEHICLES);
    *used=0;
    for (int h=12;h<=15;++h) if (alive[h]) ++*used;
    *limit=carriers.enabled ? 4 : 2; // Baseline rail cases use the locomotive fallback.
    return TRUE;
}
BOOL weight(Vehicle v,uint32_t field,float value) {
    assert(carriers.enabled && (v.a==14 || v.a==15) && !v.b && alive[v.a]);
    assert(field==VH_HANDLING_MASS && value>0);
    carriers.weighted|=1u<<(v.a-14);
    return TRUE;
}
void restore_weight(Vehicle v) {
    assert(carriers.enabled && (v.a==14 || v.a==15) && !v.b && alive[v.a] && !collision[v.a]);
    const unsigned bit=1u<<(v.a-14);
    assert((carriers.weighted&bit) && !(carriers.restored&bit));
    carriers.restored|=bit;
}
BOOL emit(const char* name, const char* json) {
    if (!std::strcmp(name,"jamie.magneto.railkick")) {
        railkick=json;
        ++kick_events;
    }
    if (!std::strcmp(name,"jamie.magneto.pedresult")) pedresult=json;
    if (!std::strcmp(name,"jamie.magneto.groupstatus")) groupstatus=json;
    if (!std::strcmp(name,"jamie.magneto.groupholds")) groupholds=json;
    if (!std::strcmp(name,"jamie.magneto.railstatus")) {
        railstatus=json;
        if (railstatus=="\"approach\"") {
            assert(carriers.enabled && !carriers.approaches);
            ++carriers.approaches;
        }
    }
    if (!std::strcmp(name, "jamie.magneto.impact")) impact = json;
    if (!std::strcmp(name, "jamie.magneto.aimhit")) aimhit = json;
    return TRUE;
}
} // namespace test

// PressTest exercises the event and effect logic without loading the live
// game's damage backend or requiring a running title.
namespace ped_damage {
bool protected_target=false;
bool protected_ped(Entity) { return protected_target; }
bool start(HMODULE) { return true; }
void update(ULONGLONG) {}
void shutdown() {}
bool point(Entity ped,const char*,Vector3& out) {
    assert(ped.a==3 && !ped.b);
    out=test::positions[ped.a];
    out.z+=0.3f;
    return true;
}
int64_t cut_leg(Entity ped,Entity player,bool left,Vector3 centre) {
    assert(ped.a==3 && !ped.b && player.a==1 && !player.b);
    assert(std::abs(centre.x-test::positions[3].x)<0.001f &&
           std::abs(centre.y-test::positions[3].y)<0.001f &&
           std::abs(centre.z-test::positions[3].z)<0.001f);
    assert(!test::finishes && test::leg_cuts<2);
    test::leg_order[test::leg_cuts++]=left;
    return left ? 1ll<<10 : 1ll<<13;
}
int64_t finish(Entity ped,Entity player,Vector3 at) {
    assert(ped.a==3 && !ped.b && player.a==1 && !player.b);
    assert(test::leg_cuts==2 && test::leg_order[0] && !test::leg_order[1]);
    ++test::finishes;
    test::finish_location=at;
    return 1;
}
} // namespace ped_damage

#define nativeInit test::init
#define nativePush64 test::push
#define nativeCall test::call
#define spawnObject test::spawn
#define spawnVehicle test::spawn_loco
#define scriptSpawnCount test::slots
#define vehicleHandlingSet test::weight
#define vehicleHandlingReset test::restore_weight
#define eventEmit test::emit
#define worldGetAll test::sky::all
#define GetTickCount64 test::ticks
#include "press.cpp"
#undef vehicleHandlingReset
#undef vehicleHandlingSet
#undef scriptSpawnCount
#undef GetTickCount64
#undef worldGetAll

void check_plane_aim() {
    using test::sky::scene;
    constexpr Entity plane{0x8000000000000009ull,0xfedcba9876543210ull};
    constexpr Entity nearer{7,0x1122334455667788ull};
    constexpr auto hit="\"7389,8000000000000009,fedcba9876543210,plane\"";
    const auto reset=[] {
        scene={};
        scene.active=true;
        test::aimhit.clear();
        test::simulated_ms+=1000;
    };
    const auto aim=[](int probes,int scans,bool ped=false) {
        on_aim(aim_channel,ped ? "\"7389,ped\"" : "\"7389\"",nullptr);
        assert(aim_request.pending);
        process_aim(test::simulated_ms);
        assert(!aim_request.pending && scene.probes==probes && scene.scans==scans);
        for (int i=0;i<probes;++i)
            assert(rail::distance(scene.rays[i].from,scene.eye)<0.01f);
        assert(rail::distance(scene.rays[0].to,scene.point(65))<0.01f);
        if (probes>1) assert(rail::distance(scene.rays[1].to,scene.point(2500))<0.01f);
    };
    const auto direct=[&](float range=900.0f) -> test::sky::Target& {
        reset();
        scene.rays[1]={true,plane};
        return scene.add(plane,range);
    };
    aim_request={};
    test::simulated_ms=40000;
    for (auto invalid : {"\"7389,other\"","\"7389,ped,plane\"","\"-7389,ped\"","\"7389,ped\"!"}) {
        on_aim(aim_channel,invalid,nullptr);
        assert(!aim_request.pending);
    }
    direct();
    aim(2,0);
    assert(test::aimhit==hit && scene.classes==1);
    direct().model=test::sky::jet_model;
    aim(2,0);
    assert(test::aimhit==hit); // Native returns false for this known jet.
    direct().model=test::sky::car_model;
    aim(2,0);
    assert(test::aimhit.empty()); // Low 32 bits match the valid plane model.
    direct().vehicle=false;
    aim(2,0);
    assert(test::aimhit.empty());
    direct();
    scene.own=plane;
    aim(2,0);
    assert(test::aimhit.empty());
    direct().mission=true;
    aim(2,0);
    assert(test::aimhit.empty());
    direct().attached=true;
    aim(2,0);
    assert(test::aimhit.empty());
    direct(2505.0f);
    aim(2,0);
    assert(test::aimhit.empty());

    // Below the altitude threshold, require either air state or ground clearance.
    for (int source=0;source<4;++source) {
        auto& t=direct(650);
        scene.rotation.x=source==3 ? 0.12f : 0.04f;
        t.position=scene.point(650);
        t.airborne=source==1;
        t.height=source==2 ? 12.0f : 0.0f;
        aim(2,0);
        assert(test::aimhit==(source ? hit : ""));
    }
    // A valid near target keeps the original reply shape. An obstructed
    // or incomplete near trace must never fall through to sky targeting.
    direct();
    scene.add(nearer,30).model=test::sky::car_model;
    scene.rays[0]={true,nearer};
    aim(1,0);
    assert(test::aimhit=="\"7389,0000000000000007,1122334455667788\"");
    direct();
    scene.rays[0].hit=true; // Wall with no entity handle.
    aim(1,0);
    assert(test::aimhit.empty());
    direct();
    scene.rays[0].state=1;
    aim(1,0);
    assert(test::aimhit.empty());
    direct();
    aim(1,0,true);
    assert(test::aimhit.empty());
    direct();
    scene.add(nearer,19).vehicle=false;
    scene.rays[0]={true,nearer};
    aim(1,0,true);
    assert(test::aimhit=="\"7389,0000000000000007,1122334455667788\"");
    direct();
    scene.rotation.x=-0.90f;
    aim(1,0);
    assert(test::aimhit.empty());
    direct().model=test::sky::heli_model;
    aim(2,0);
    assert(test::aimhit=="\"7389,8000000000000009,fedcba9876543210,heli\"");
    auto& boat=direct(240);
    scene.rotation.x=-0.085f;
    boat.position=scene.point(240);
    boat.model=test::sky::boat_model;
    boat.airborne=false;
    aim(2,0);
    assert(test::aimhit=="\"7389,8000000000000009,fedcba9876543210,boat\"");
    direct(501).model=test::sky::boat_model;
    aim(2,0);
    assert(test::aimhit.empty());
    reset();
    scene.rotation.x=0;
    auto& water=scene.add(plane,215,4);
    water.model=test::sky::boat_model;
    water.airborne=false;
    aim(3,1);
    assert(test::aimhit=="\"7389,8000000000000009,fedcba9876543210,boat\"");
    direct();
    scene.rays[1].entity={}; // Distant obstruction prevents cone fallback.
    aim(2,0);
    assert(test::aimhit.empty());
    reset();
    scene.rays[1].state=1;
    aim(2,0);
    assert(test::aimhit.empty());
    reset();
    aim(2,1);
    assert(test::aimhit.empty());

    // Rank by angle, not absolute offset or range. The closer aircraft is
    // 9 m off axis at 300 m (1.72 degrees), the other 12 m at 1200 m (0.57).
    for (int los=0;los<5;++los) {
        reset();
        scene.add(nearer,300,9);
        const auto expected=scene.add(plane,1200,-12).position;
        scene.add({8,1},800).visible=false;
        scene.add({9,2},850).mission=true;
        scene.add({10,3},900).attached=true;
        scene.add({11,4},950).model=test::sky::car_model;
        scene.add({12,5},2600);
        scene.own=scene.add({13,6},1000).handle;
        if (los==1) scene.rays[2]={true,plane};
        if (los==2) scene.rays[2].hit=true; // Scenery on the line to the selected plane.
        if (los==3) scene.rays[2]={true,{plane.a,plane.b+1}};
        if (los==4) scene.rays[2].state=1;
        aim(3,1);
        assert(rail::distance(scene.rays[2].to,expected)<0.01f);
        assert(test::aimhit==(los<2 ? hit : ""));
    }
    reset();
    scene.add(plane,800,65); // 4.65 degrees off axis.
    scene.add(nearer,-800);  // Behind the camera.
    aim(2,1);
    assert(test::aimhit.empty());
    scene={};
    aim_request={};
    test::simulated_ms=0;
    std::puts("Long-range aircraft classification, angular selection, visibility and aim mode checks passed");
}

void check_ped_impact() {
    using test::PedGuard;
    test::simulated_ms=20000;
    test::alive[1]=test::alive[3]=true;
    test::positions[1]={};
    test::positions[3]={9,-2,4};
    const char* held="\"0000000000000003,0000000000000000\"";
    const char* final_stage="\"0000000000000003,0000000000000000,8\"";
    auto send=[](const char* json) {
        ped_impact::on_request("",json,nullptr);
        ped_impact::tick(test::simulated_ms);
    };
    auto hold=[&]() {
        test::simulated_ms+=320;
        rail::on_held("",held,nullptr);
    };
    // A well-formed event must still match the entire live hold and heartbeat.
    rail::run={};
    send(final_stage);
    hold();
    test::simulated_ms+=1000;
    send(final_stage);
    hold();
    ped_impact::on_request("",final_stage,nullptr);
    test::simulated_ms+=351; // Event expired while the hold is still valid.
    ped_impact::tick(test::simulated_ms);
    hold();
    ped_impact::on_request("",final_stage,nullptr);
    send("\"off\""); // A queued finish cannot survive release.
    test::positions[3].x=76;
    send(final_stage);
    test::positions[3].x=9;
    for (auto bad : {"\"invalid\"", "\"0000000000000003,0000000000000000,9\"",
                     "\"0000000000000003,0000000000000000,1garbage\"",
                     "\"0000000000000003,0000000000000001,8\"",
                     "\"0000000000000004,0000000000000000,8\""}) send(bad);
    for (int h : {1,3}) {
        hold();
        test::alive[h]=false;
        send(final_stage);
        test::alive[h]=true;
    }
    for (auto guard : {PedGuard::not_ped,PedGuard::dead,PedGuard::mission,PedGuard::animal,
                       PedGuard::player,PedGuard::occupant,PedGuard::attached}) {
        hold();
        test::rejected=guard;
        send(final_stage);
    }
    test::rejected=PedGuard::none;
    assert(!test::finishes && !test::fx_calls && test::pedresult.empty());
    hold();
    ped_damage::protected_target=true;
    send(final_stage);
    assert(!test::finishes && !test::fx_calls && test::pedresult=="\"protected\"");
    ped_damage::protected_target=false;
    test::pedresult.clear();

    hold();
    send("\"0000000000000003,0000000000000000,0\"");
    assert(test::warmups==1 && !test::fx_calls && !test::finishes);
    test::fx_loaded=true;
    ped_fx::warmup();
    assert(test::warmups==1);
    // Simulate an emitter unavailable by name, then an unavailable parent.
    // Keep the first successful wound effect and add an attached blood hit.
    const Vector3 at{9,-2,4.3f};
    test::fx_fails=1;
    assert(ped_fx::burst(at,1)==2);
    assert(test::fx_calls==3 && test::fx_ids[0]==ped_fx::trail.detail &&
           test::fx_ids[1]==ped_fx::sharp && test::fx_ids[2]==ped_fx::car_hit);
    test::fx_fails=2;
    assert(ped_fx::burst(at,2)==2);
    assert(test::fx_calls==7 && test::fx_ids[3]==ped_fx::squirt.detail &&
           test::fx_ids[4]==ped_fx::bladed && test::fx_ids[5]==ped_fx::entry &&
           test::fx_ids[6]==ped_fx::car_hit);
    assert(!ped_fx::burst(at,0) && !ped_fx::burst(at,9));
    assert(!ped_fx::burst({0,0,std::numeric_limits<float>::quiet_NaN()},3));
    assert(test::fx_calls==7 && !test::fx_selected);

    for (int stage=1;stage<=8;++stage) {
        hold();
        const auto json=std::string("\"0000000000000003,0000000000000000,")+std::to_string(stage)+"\"";
        send(json.c_str());
        assert(test::fx_calls==7+2*stage &&
               test::fx_ids[test::fx_calls-2]==ped_fx::stages[stage-1].detail &&
               test::fx_ids[test::fx_calls-1]==ped_fx::car_hit);
        assert(rail::distance(test::fx_location,{0,0,0.3f})<0.001f);
        assert(std::abs(test::fx_scale-(1.10f+0.14f*static_cast<float>(stage)))<0.001f);
        assert(test::leg_cuts==(stage<4 ? 0 : stage<6 ? 1 : 2));
        assert(test::finishes==(stage==8 ? 1 : 0));
    }
    assert(rail::distance(test::finish_location,at)<0.001f && test::pedresult=="\"accepted\"");
    test::simulated_ms+=16;
    send(final_stage);
    assert(test::finishes==1 && test::fx_calls==23 && test::attached_calls==10);

    // The first three coordinate starts failed in the field. Verify the
    // alternate native uses the held NPC and a body-local offset.
    hold();
    int before=test::fx_calls;
    test::fx_fails=3;
    assert(ped_fx::burst(at,4));
    assert(test::fx_calls==before+4 && test::fx_ids[before+3]==ped_fx::car_hit);
    assert(test::attached_calls==11 && !test::alternate_warmups && !test::fx_selected);
    assert(rail::distance(test::fx_location,{0,0,0.3f})<0.001f);
    assert(std::abs(test::fx_scale-1.66f)<0.001f);

    // A missing alternate dictionary is requested without blocking. The
    // last splash is at the skin surface even if the bone lookup failed.
    const Vector3 centre=test::positions[3], surface{0,0.18f,0.30f};
    before=test::fx_calls;
    test::fx_fails=4;
    assert(ped_fx::burst(centre,3));
    assert(test::fx_calls==before+5 && test::fx_ids[before+4]==ped_fx::splash_hit);
    assert(test::attached_calls==12 && test::alternate_warmups==1 && !test::fx_selected);
    assert(rail::distance(test::fx_location,test::offset(3,surface))<0.001f);

    test::alternate_loaded=true;
    before=test::fx_calls;
    test::fx_fails=4;
    assert(ped_fx::burst(centre,3));
    assert(test::fx_calls==before+5 && test::fx_ids[before+4]==ped_fx::ped_hit);
    assert(test::attached_calls==14 && test::alternate_warmups==1 && !test::fx_selected);
    assert(rail::distance(test::fx_location,surface)<0.001f);

    // All six calls rejected. No false success, extra starts or stale asset.
    before=test::fx_calls;
    test::fx_fails=6;
    assert(!ped_fx::burst(at,8));
    assert(test::fx_calls==before+6 && !test::fx_fails && !test::fx_selected);
    assert(test::fx_ids[before+3]==ped_fx::car_hit && test::fx_ids[before+4]==ped_fx::ped_hit);
    assert(test::fx_ids[before+5]==ped_fx::splash_hit && test::attached_calls==16);
    assert(test::finishes==1 && test::alternate_warmups==1);

    test::simulated_ms+=551;
    before=test::fx_calls;
    test::fx_fails=3;
    assert(!ped_fx::burst(at,1));
    assert(test::fx_calls==before+3 && test::attached_calls==16 && !test::fx_selected);
    send("\"off\"");
    rail::run={};
    test::simulated_ms=0;
    std::puts("Ped event guards, heartbeat, particle warmup, fallbacks and single finish checks passed");
}

void check_group() {
    test::group_scene=true;
    test::simulated_ms=10000;
    for (int h=1;h<=11;++h) {
        test::alive[h]=h!=8;
        test::positions[h]={};
        test::velocity_writes[h]=0;
        test::high_speed[h]=false;
        test::scales[h]=1;
    }
    test::positions[2]={12,-4,0}; // A wreck and an intact car form a pair.
    test::positions[3]={12,4,0};
    test::positions[7]={36,0,0};
    test::positions[8]={18,0,0};
    const char* lift="\"lift,5,35,53\"";
    const char* crush="\"crush,5,35,53\"";
    auto frame=[](ULONGLONG elapsed,const char* json=nullptr) {
        test::simulated_ms+=elapsed;
        if (json) group::on_request("",json,nullptr);
        group::tick(test::simulated_ms);
        assert(!test::itemset_open);
    };
    auto normal=[](int h) {
        assert(test::scales[h]==1.0f && !test::high_speed[h]);
    };
    auto released=[&]() {
        assert(!group::active() && group::run.count==0 && !test::itemset_open);
        assert(test::groupstatus=="\"0\"" && test::groupholds=="\"\"");
        for (int h : {2,3,8}) {
            normal(h);
            assert(rail::distance(test::velocity[h],{})==0);
        }
    };
    for (auto bad : {"\"lift,5,35\"", "\"crush,5,35,-1\"", "\"crush,5,35,65\"",
                     "\"lift,5,35,53junk\"", "\"lift,5,9999,53\"", "\"bogus,5,35,53\""}) {
        frame(0,bad);
        assert(!group::active() && test::scans==0);
    }
    group::on_request("",lift,nullptr);
    assert(group::active());
    frame(0);
    assert(test::scans==1 && group::run.count==2 && test::groupstatus=="\"2\"");
    assert(test::groupholds.size()==66);
    assert(test::groupholds.find("00000000000000020000000000000000")!=std::string::npos);
    assert(test::groupholds.find("00000000000000030000000000000000")!=std::string::npos);
    for (int h : {2,3}) {
        normal(h);
        assert(test::velocity[h].z>0 && test::velocity[h].y==0);
    }
    test::positions[2].z=5;
    frame(100,crush);
    for (int h : {2,3}) {
        assert(test::high_speed[h] && test::scales[h]==53);
        assert(test::velocity[h].y==0); // Wait for both before ramming.
    }
    test::positions[3].z=5;
    frame(16);
    assert(test::velocity[2].y>31.9f && test::velocity[3].y<-31.9f);
    test::positions[2].y=-1;
    test::positions[3].y=1;
    frame(100,crush);
    assert(test::scans==1);
    frame(100,crush);
    assert(test::scans==2 && test::velocity[2].y>0 && test::velocity[3].y<0);
    frame(100,crush);
    assert(test::velocity[2].y<0 && test::velocity[3].y>0); // Separate to ram again.
    frame(100,lift);
    normal(2);
    normal(3);

    // A new arrival at the next scan forms a triple. Simulate each vehicle
    // reaching its commanded staging point before checking the inward drive.
    test::alive[8]=true;
    frame(100,crush);
    assert(group::run.count==3 && test::groupstatus=="\"3\"" && test::groupholds.size()==98);
    for (int i=0;i<3;++i) {
        const auto& c=group::run.cars[i];
        assert(c.scale==53 && test::scales[c.car.a]==53);
        assert(std::abs(c.centre.x-14)<0.001f && std::abs(c.centre.y)<0.001f);
        test::positions[c.car.a]={c.centre.x+4*c.axis.x,c.centre.y+4*c.axis.y,5};
    }
    frame(16);
    for (int i=0;i<3;++i) {
        const auto& c=group::run.cars[i];
        const auto v=test::velocity[c.car.a];
        assert(v.x*c.axis.x+v.y*c.axis.y<-31.9f);
    }
    test::positions[8].x=55;
    frame(16);
    assert(group::run.count==2 && test::groupstatus=="\"2\"");
    normal(8);
    frame(16,"\"off\"");
    released();
    frame(10,crush);
    frame(450);
    assert(group::active() && test::scales[2]==53);
    frame(1);
    released();
    frame(10,crush);
    assert(test::scales[3]==53);
    group::shutdown();
    released();
    for (int h : {1,4,5,6,7,9,10,11}) {
        assert(test::velocity_writes[h]==0);
        normal(h);
    }
    test::group_scene=false;
    test::simulated_ms=0;
    std::puts("Group eligibility, lift, pair and triple impacts, heartbeat and cleanup checks passed");
}

int main() {
    on_press(channel, "\"c900111122223333,0000444455556666,0.375\"", nullptr);
    assert(request.car.a == 0xc900111122223333ull && request.car.b == 0x444455556666ull);
    assert(request.amount == 0.375f);
    for (auto bad : {"\"1,2,nan\"", "\"0,0,0.7\"", "\"1,2,3\"", "\"1,2,-2\"", "\"1,2,1"}) {
        on_press(channel, bad, nullptr);
        assert(request.amount == 0.375f);
    }
    on_press(channel, "\"off\"", nullptr);
    assert(!request.car.valid());
    on_aim(aim_channel, "\"984128\"", nullptr);
    const auto ray_time = GetTickCount64();
    process_aim(ray_time);
    assert(test::aimhit == "\"984128,0000000000000002,0000000000000000\"");
    assert(test::ray_calls == 1);
    on_aim(aim_channel, "\"984129\"", nullptr);
    process_aim(ray_time + 50);
    assert(test::ray_calls == 1 && aim_request.pending);
    process_aim(ray_time + 200);
    assert(test::ray_calls == 2 && !aim_request.pending);
    assert(test::aimhit == "\"984129,0000000000000002,0000000000000000\"");
    on_aim(aim_channel, "\"bad\"", nullptr);
    assert(!aim_request.pending);
    check_plane_aim();
    assert(std::abs(panel_shift({0,0,0},{0,1.3f,0},{0,0.7f,0},0.3f)-0.235f)<0.001f);
    assert(panel_shift({0,0,0},{0,1.3f,0},{0,1.04f,0},0.3f)<0);
    assert(panel_shift({0,0,0},{0,1.3f,0},{0,-2,0},0.3f)==0);
    Bounds car{{-1,-2.2f,-0.5f},{1,2.4f,1}}, tool{{-0.34f,-0.3f,0},{0.34f,0.3f,0.8f}};
    {
        const Entity bus{2, 0}, another{9, 0};
        test::model_key = 0x8234000045678901ull;
        test::model_lo = {-1.35f,-4.7f,-1.2f};
        test::model_hi = {1.35f,7.6f,2.0f};
        const auto large = dimensions(bus);
        assert(large.lo.y == -4.7f && large.hi.y == 7.6f && large.hi.z == 2.0f);
        const auto forward = strike_at(large, tool, 0, true, 1);
        const auto rear = strike_at(large, tool, 0, false, 1);
        assert(forward.start.y > 7.6f + 0.30f && rear.start.y < -4.7f - 0.30f);
        assert(dimensions(bus, true).hi.y == 0.32f);
        test::model_lo.x = std::numeric_limits<float>::quiet_NaN();
        test::model_lo.y = -15;
        test::model_hi.y = 16;
        test::model_hi.z = 900;
        const auto rail = dimensions(bus);
        assert(rail.lo.x == Bounds{}.lo.x && rail.hi.z == Bounds{}.hi.z);
        const auto end = strike_at(rail, tool, 0, true, 1);
        assert(end.start.y > 16 && toward(end.center,end.start,end.speed).y > 37.99f);
        test::model_hi.y = 30;
        assert(dimensions(bus).hi.y == Bounds{}.hi.y);
        test::model_key = 0;
        StrikePattern cursor;
        for (unsigned step = 0; step < 52; ++step)
            assert(cursor.advance(bus, 410ull*step) == step % 48);
        assert(cursor.advance(bus, 410ull*51+1601) == 0);
        assert(cursor.advance(another, 410ull*51+1650) == 0);
    }
    for (unsigned i = 0; i < 12; ++i) {
        auto a = strike_at(car, tool, i, true, 0.5f);
        auto b = strike_at(car, tool, i, false, 0.5f);
        auto av = toward(a.center, a.start, a.speed), bv = toward(b.center, b.start, b.speed);
        assert(std::abs(av.x + bv.x) + std::abs(av.y + bv.y) + std::abs(av.z + bv.z) < 0.001f);
        assert(std::abs(std::hypot(av.x, av.y, av.z) - 27.0f) < 0.001f);
        if (i % 3 == 0) assert(a.start.y > car.hi.y && b.start.y < car.lo.y);
        if (i % 3 == 1) assert(a.start.x > car.hi.x && b.start.x < car.lo.x);
        if (i % 3 == 2) assert(a.start.z > car.hi.z && b.start.z < car.lo.z);
        const auto full = strike_at(car, tool, i, true, 1);
        assert(full.speed == 38.0f);
        const auto open = strike_at(car, tool, i, true, 0);
        assert(std::abs(std::hypot(full.start.x - open.start.x, full.start.y - open.start.y,
                                  full.start.z - open.start.z) - 0.075f) < 0.001f);
    }
    on_press(channel, "\"2,0,0.5\"", nullptr);
    process(GetTickCount64());
    assert(rig.hits == 1 && test::created == 2 && test::collision[3] && test::collision[4]);
    assert(test::impact.find("0000000000000002,0000000000000000,0.000,-27.000,0.000") != std::string::npos);
    process(request.stamp + 60);
    process(request.stamp + 130);
    assert(!test::collision[3] && !test::collision[4]);
    process(request.stamp + 420);
    assert(rig.hits == 2 && test::impact.find(",27.000,") != std::string::npos);
    process(request.stamp + 451);
    assert(test::deleted == 0 && !rig.car.valid() && rig.park_until);
    assert(!test::collision[3] && !test::collision[4]);
    pattern = {}; // End the synthetic future timeline before using live ticks.
    on_press(channel, "\"2,0,0.6\"", nullptr);
    process(GetTickCount64());
    assert(test::created == 2 && rig.hits == 1); // both parked objects reused
    // Simulate a pause after every strike with R1 still held. The reporting
    // counters restart, but a quick re-grab must reach doors and roof too.
    for (unsigned i = 1; i <= 8; ++i) {
        on_press(channel, "\"off\"", nullptr);
        process(GetTickCount64());
        assert(!test::collision[3] && !test::collision[4]);
        on_press(channel, "\"2,0,0.6\"", nullptr);
        process(GetTickCount64());
        assert(rig.hits == 1 && pattern.next == i + 1);
        if (i == 4) assert(test::impact.find(",-29.200,0.000,0.000") != std::string::npos);
        if (i == 8) assert(test::impact.find(",0.000,0.000,-29.200") != std::string::npos);
    }
    on_press(channel, "\"off\"", nullptr);
    process(GetTickCount64());
    const auto expiry = rig.park_until;
    process(expiry + 1);
    assert(test::deleted == 2 && !rig.blocks[0].valid() && !rig.blocks[1].valid());
    test::fail_at = 4;
    on_press(channel, "\"2,0,0.8\"", nullptr);
    process(GetTickCount64());
    assert(rig.failed && rig.deleting && test::created == 4);
    process(GetTickCount64() + 75);
    assert(test::deleted == 3 && !test::alive[5]);
    on_press(channel, "\"off\"", nullptr);
    process(GetTickCount64());
    assert(!rig.car.valid() && !rig.failed);
    std::puts("MagnetoPress pressure, impacts, parked reuse, deferred deletion and partial-spawn cleanup checks passed");
    const auto key="\"0000000000000002,0000000000000000\"";
    auto call_pair=[&]() {
        test::body_health=1.0f;
        test::windows=test::broken_doors=test::allowed_doors=test::door_queries=test::kick_events=0;
        test::missing_windows=test::missing_doors=0;
        test::door_count=4;
        test::railkick.clear();
        rail::on_held("",key,nullptr);
        rail::on_request("",key,nullptr);
        rail::tick(GetTickCount64());
    };
    const auto impact_at=rail::staging_ms+rail::approach_ms;
    const auto end_at=impact_at+rail::squeeze_ms;
    constexpr auto closing=rail::close_begin_ms, closed=rail::closed_ms;
    constexpr auto first_retry=rail::first_retry_ms, interval=rail::retry_interval_ms;
    static_assert(closing==1680 && closed==2360 && rail::squeeze_ms==closed+500);
    static_assert(rail::free_ms==160 && first_retry==220 && interval==250);
    auto tick_at=[](ULONGLONG elapsed) {
        assert(rail::run.target.valid());
        rail::run.beat=rail::run.started+elapsed;
        rail::tick(rail::run.beat);
    };
    auto cleaned=[]() {
        assert(!rail::run.target.valid() && !rail::run.requested.valid() && !rail::run.retiring);
        assert(test::alive[1] && test::alive[2]);
        for (int h : {12,13}) {
            assert(!test::alive[h] && !test::collision[h] && !test::visible[h]);
            assert(rail::distance(test::velocity[h],{})==0);
        }
    };
    auto no_breakage=[]() {
        assert(!test::windows && !test::broken_doors && !test::allowed_doors);
    };
    auto no_kicks=[]() {
        assert(!rail::run.kicks && !test::kick_events && test::railkick.empty());
    };
    auto check_ram=[](float clearance) {
        for (int i=0;i<2;++i) {
            const int h=12+i;
            assert(test::collision[h] && !test::frozen[h] && test::visible[h]);
            const auto front=test::offset(h,{0,rail::run.nose[i],rail::run.vertical});
            const auto panel=rail::along(rail::run.centre,rail::sign_for(i)*rail::run.panel[i]);
            assert(std::abs(rail::distance(front,panel)-clearance)<0.001f);
            const auto v=test::velocity[h];
            const auto f=test::forward(h);
            assert(std::abs(rail::distance(v,{})-134.112f)<0.001f);
            assert(v.x*f.x+v.y*f.y>134.111f);
            assert((panel.x-front.x)*v.x+(panel.y-front.y)*v.y>0);
        }
    };
    auto check_alternate=[](unsigned pass) {
        assert(pass>=2 && rail::run.passes==pass);
        const int hitter=static_cast<int>((pass-2)%2);
        for (int i=0;i<2;++i) {
            const int h=12+i;
            const bool moving=i==hitter;
            assert(test::collision[h] && test::visible[h] && test::frozen[h]==!moving);
            const auto front=test::offset(h,{0,rail::run.nose[i],rail::run.vertical});
            const auto panel=rail::along(rail::run.centre,rail::sign_for(i)*rail::run.panel[i]);
            const auto gap=rail::distance(front,panel);
            assert(std::abs(gap-(moving ? 1.0f : 0.045f))<0.001f);
            const auto f=test::forward(h), v=test::velocity[h];
            assert((panel.x-front.x)*f.x+(panel.y-front.y)*f.y>gap-0.001f);
            assert(std::abs(rail::distance(v,{})-(moving ? 134.112f : 0.0f))<0.001f);
            if (moving) assert(v.x*f.x+v.y*f.y>134.111f);
        }
    };
    auto check_kick=[](unsigned pass,unsigned expected) {
        assert(test::kick_events==expected && rail::run.kicks==expected);
        assert(rail::run.contacts==3 && pass>=2);
        const int brace=1-static_cast<int>((pass-2)%2);
        assert((rail::run.braced&(1u<<brace)) && test::frozen[12+brace]);
        Entity target{};
        unsigned number=0;
        float x=0,y=0;
        char quote=0;
        assert(sscanf_s(test::railkick.c_str(),"\"%16llx,%16llx,%u,%f,%f%c",
                        &target.a,&target.b,&number,&x,&y,&quote,1u)==6);
        assert(quote=='"' && target==rail::run.target && number==pass);
        const auto f=test::forward(12+brace);
        assert(std::abs(x+f.x)<0.00001f && std::abs(y+f.y)<0.00001f);
    };
    // Measure from the actual body centre and each engine's world transform,
    // independent of the code that calculates its commanded position.
    auto check_noses=[](bool clamped) {
        const auto centre=test::offset(2,rail::run.mid);
        const auto axis=rail::run.side;
        Vector3 fronts[2]{};
        for (int i=0;i<2;++i) {
            const int h=12+i;
            assert(test::alive[h] && test::collision[h] && test::visible[h]);
            const auto f=test::forward(h);
            const float sign=i ? -1.0f : 1.0f;
            assert(sign*(f.x*axis.x+f.y*axis.y)<-0.999f);
            const auto p=test::offset(h,{0,rail::run.nose[i],rail::run.vertical});
            fronts[i]=p;
            const float remaining=sign*((p.x-centre.x)*axis.x+(p.y-centre.y)*axis.y);
            assert(remaining>=-0.001f); // Neither nose may pass through the centre.
            if (clamped) {
                assert(rail::distance(p,centre)<0.001f);
                assert(rail::distance(test::velocity[h],{})==0);
            }
        }
        const float gap=rail::distance(fronts[0],fronts[1]);
        if (rail::run.panel[0]==rail::run.panel[1] && rail::run.contacts==3)
            assert(std::abs(rail::distance(fronts[0],centre)-rail::distance(fronts[1],centre))<0.001f);
        if (clamped) assert(gap<0.001f);
        return gap;
    };
    rail::on_request("","\"invalid\"",nullptr);
    assert(!rail::run.requested.valid());
    call_pair();
    assert(test::locomotives==2 && test::railstatus=="\"incoming\"");
    assert(test::spawn_points[0].y<0 && test::spawn_points[1].y>0);
    assert(test::collision[12] && test::collision[13]);
    assert(std::abs(rail::impact_speed-134.112f)<0.001f);
    assert(std::abs(std::abs(rail::yaw(0)-rail::yaw(1))-3.14159f)<0.0001f);
    test::train_touches=3;
    tick_at(240);
    assert(rail::run.measured && rail::run.contacts==0 && test::frozen[12] && test::frozen[13]);
    assert(std::abs(rail::run.panel[0]-2.15f)<0.001f && std::abs(rail::run.panel[1]-2.15f)<0.001f);
    tick_at(impact_at-300);
    assert(!test::collision[12] && !test::collision[13] && test::visible[12] && test::visible[13]);
    assert(rail::distance(test::positions[12],rail::position(0,40.2336f))<0.001f);
    assert(test::railstatus=="\"incoming\"" && rail::run.contacts==0);
    tick_at(impact_at);
    assert(test::railstatus=="\"strike\"" && rail::run.contacts==0);
    check_ram(0.18f);
    assert(test::player_exclusions==3);
    test::noses_touch=true; // An early native touch far from the centre is insufficient.
    tick_at(impact_at+16);
    assert(rail::run.contacts==3 && !rail::run.met);
    assert(rail::run.health==1.0f);
    test::body_health=0.35f; // Both noses connected and the body took a severe hit.
    test::noses_touch=false;
    test::train_touches=0; // A transient solver contact still counts after a bounce.
    tick_at(impact_at+first_retry);
    assert(!rail::run.retry && !rail::run.passes);
    tick_at(impact_at+closing-1);
    no_breakage();
    tick_at(impact_at+closing);
    assert(test::door_queries==1 && test::broken_doors==3 && test::windows==3);
    float last_gap=check_noses(false);
    assert(last_gap>0.1f);
    for (ULONGLONG dt=closing+20;dt<closed;dt+=20) {
        tick_at(impact_at+dt);
        const float gap=check_noses(false);
        assert(gap<=last_gap+0.001f && !rail::run.met);
        if (dt==(closing+closed)/2) assert(gap>0.1f && gap<3.5f);
        last_gap=gap;
    }
    tick_at(impact_at+closed);
    check_noses(true);
    tick_at(impact_at+closed+250);
    check_noses(true);
    tick_at(end_at-1);
    assert(test::railstatus=="\"strike\"" && !rail::run.retry);
    no_kicks();
    assert(!rail::run.passes && test::door_queries==1);
    check_noses(true);
    assert(!rail::run.met && rail::run.minimum_gap<0.001f); // Zero gap alone is not a native contact.
    tick_at(end_at);
    assert(test::railstatus=="\"hit\"");
    cleaned();
    call_pair();
    assert(test::railstatus=="\"busy\"" && test::locomotives==2);
    rail::run={};
    test::refuse_engine=4;
    call_pair();
    assert(test::railstatus=="\"failed\"" && !test::alive[12] && !test::alive[13]);
    cleaned();
    rail::run={};
    call_pair();
    rail::on_request("","\"off\"",nullptr);
    rail::tick(GetTickCount64());
    assert(test::railstatus=="\"cancelled\"" && !test::alive[12] && !test::alive[13]);
    no_breakage();
    no_kicks();
    rail::run={};
    call_pair();
    rail::tick(rail::run.beat+600);
    assert(test::railstatus=="\"cancelled\"" && !test::alive[12] && !test::alive[13]);
    no_breakage();
    no_kicks();
    rail::run={};
    call_pair();
    tick_at(impact_at);
    test::train_touches=1;
    tick_at(impact_at+20);
    assert(rail::run.contacts==1);
    test::body_health=0.35f; // A missing contact still warrants a retry.
    tick_at(impact_at+first_retry);
    assert(rail::run.retry && rail::run.passes==1);
    check_ram(0.85f);
    tick_at(impact_at+closing);
    no_breakage();
    no_kicks();
    assert(!test::door_queries);
    tick_at(end_at);
    assert(test::railstatus=="\"partial\"");
    cleaned();

    // A sideways engine whose nose overlaps the panel and a stalled engine
    // metres away must both be rejected even if the game reports touching.
    rail::run={};
    call_pair();
    tick_at(impact_at);
    test::train_touches=3;
    const auto nose=test::offset(12,{0,rail::run.nose[0],rail::run.vertical});
    test::heading[12]+=1.57079633f;
    const auto side=test::forward(12);
    test::positions[12]={nose.x-side.x*rail::run.nose[0],nose.y-side.y*rail::run.nose[0],
                         nose.z-rail::run.vertical};
    test::positions[13]=test::spawn_points[1];
    tick_at(impact_at+16);
    assert(rail::run.contacts==0 && rail::run.closest[0]<0.2f && rail::run.closest[1]>20);
    assert(rail::distance(test::positions[13],rail::position(1,0))<0.05f);
    assert(test::forward(12).y>0.99f);
    test::train_touches=0;
    tick_at(impact_at+first_retry-1);
    assert(!rail::run.retry);
    tick_at(impact_at+first_retry);
    assert(rail::run.retry && rail::run.passes==1);
    check_ram(0.85f);
    for (unsigned pass=2;pass<=5;++pass) {
        const auto when=impact_at+first_retry+(pass-1)*interval;
        tick_at(when-1);
        assert(rail::run.passes==pass-1);
        tick_at(when);
        check_alternate(pass);
        no_kicks();
        tick_at(when+154);
        check_alternate(pass);
        tick_at(when+155);
        assert(!test::frozen[12] && !test::frozen[13]);
        assert(std::abs(rail::distance(test::velocity[13],{})-8.0f)<0.001f);
    }
    tick_at(impact_at+first_retry+5*interval);
    assert(rail::run.passes==5);
    assert(check_noses(false)>0.1f);
    tick_at(impact_at+closed);
    check_noses(true);
    test::noses_touch=true;
    tick_at(impact_at+closed+16);
    assert(rail::run.contacts==0);
    tick_at(end_at);
    assert(test::railstatus=="\"miss\"");
    no_kicks();
    no_breakage();
    assert(!test::door_queries);
    test::noses_touch=false;
    cleaned();

    // At 21 FPS each locomotive moves over six metres per frame. Advance
    // the actual transforms from the commanded velocities during the free
    // run and simulate both front colliders being stopped by the target.
    rail::run={};
    call_pair();
    const auto frame_ms=[](unsigned frame_index) { return (1000ull*frame_index+10)/21; };
    unsigned frame=1;
    for (;frame_ms(frame)<impact_at-rail::free_ms;++frame) {
        tick_at(frame_ms(frame));
        assert(!rail::run.rolling && test::frozen[12] && test::frozen[13]);
    }
    tick_at(frame_ms(frame));
    assert(rail::run.rolling && !rail::run.strike);
    check_ram(0.134112f*static_cast<float>(impact_at-frame_ms(frame)));
    assert(test::high_speed[12] && test::high_speed[13]);
    for (++frame;frame_ms(frame-1)<impact_at;++frame) {
        const float dt=0.001f*static_cast<float>(frame_ms(frame)-frame_ms(frame-1));
        for (int i=0;i<2;++i) {
            const int h=12+i;
            const auto front=test::offset(h,{0,rail::run.nose[i],rail::run.vertical});
            const auto panel=rail::along(rail::run.centre,rail::sign_for(i)*rail::run.panel[i]);
            const float room=rail::distance(front,panel)-0.02f;
            const auto v=test::velocity[h];
            const float speed=rail::distance(v,{});
            assert(room>0 && std::abs(speed-134.112f)<0.001f);
            if (speed*dt>=room) test::train_touches|=1u<<i;
            const float travel_time=std::min(dt,room/speed);
            test::positions[h].x+=v.x*travel_time;
            test::positions[h].y+=v.y*travel_time;
        }
        tick_at(frame_ms(frame));
        for (const float peak:rail::run.peak) assert(std::abs(peak-134.112f)<0.001f);
    }
    const auto first_hit=frame_ms(frame-1);
    assert(rail::run.strike==rail::run.started+first_hit && rail::run.contacts==3);
    assert(test::railstatus=="\"strike\"");
    check_ram(0.02f); // Do not reset measured nose hits to the 0.18 m fallback.
    test::train_touches=0;
    test::body_health=0.99f; // Weak damage despite both engine contacts.
    unsigned retries=0;
    ULONGLONG last_retry=0;
    for (;frame_ms(frame)<first_hit+rail::squeeze_ms;++frame) {
        const auto age=frame_ms(frame)-first_hit;
        tick_at(frame_ms(frame));
        if (age<closing) no_breakage();
        if (rail::run.passes!=retries) {
            assert(rail::run.passes==retries+1 && age<closing);
            assert(age>=last_retry+(retries ? interval : first_retry));
            assert(rail::run.last_pass==age);
            last_retry=age;
            if (++retries==1) {
                check_ram(0.85f);
                no_kicks();
            } else {
                check_alternate(retries);
                check_kick(retries,retries-1);
            }
        }
        if (age>=closed) check_noses(true);
    }
    assert(retries==5 && rail::run.retry && rail::run.kicks==4 && test::kick_events==4);
    assert(test::door_queries==1 && test::windows==3 && test::broken_doors==3);
    tick_at(frame_ms(frame));
    assert(test::railstatus=="\"hit\"");
    cleaned();

    // A previously confirmed brace is aligned again if it has since
    // drifted from the panel or turned sideways before repositioning.
    rail::run={};
    call_pair();
    tick_at(impact_at);
    test::train_touches=3;
    tick_at(impact_at+16);
    assert(rail::run.contacts==3);
    test::train_touches=0;
    tick_at(impact_at+first_retry);
    check_ram(0.85f);
    const auto second=impact_at+first_retry+interval;
    tick_at(second-1);
    test::positions[13]=rail::position(1,0.61f);
    tick_at(second);
    check_alternate(2);
    check_kick(2,1);
    tick_at(second+interval-1);
    const auto aligned=test::offset(12,{0,rail::run.nose[0],rail::run.vertical});
    test::heading[12]+=1.57079633f;
    const auto wrong_direction=test::forward(12);
    test::positions[12]={aligned.x-wrong_direction.x*rail::run.nose[0],
                         aligned.y-wrong_direction.y*rail::run.nose[0],
                         aligned.z-rail::run.vertical};
    tick_at(second+interval);
    check_alternate(3);
    check_kick(3,2);
    rail::tick(rail::run.beat+551);
    assert(test::railstatus=="\"cancelled\"");
    no_breakage();
    assert(test::kick_events==2);
    cleaned();

    // A rotated, asymmetric body has an off-origin centre and exposes its
    // narrow side. Simulate a second nose reaching it only on the retry.
    rail::run={};
    test::model_key=0x8234000045678901ull;
    test::model_lo={-1.35f,-4.7f,-1.2f};
    test::model_hi={1.35f,7.6f,2.0f};
    test::heading[2]=1.57079633f;
    call_pair();
    tick_at(240);
    assert(rail::distance(rail::run.centre,{10.55f,0,0.4f})<0.001f);
    assert(std::abs(rail::run.panel[0]-1.35f)<0.001f && std::abs(rail::run.panel[1]-1.35f)<0.001f);
    tick_at(impact_at);
    check_ram(0.18f);
    test::train_touches=2;
    tick_at(impact_at+400);
    assert(rail::run.contacts==2 && rail::run.retry);
    check_ram(0.85f);
    // Move the first nose 0.75 m under the commanded velocity to reach its panel.
    test::positions[12].x+=0.75f*test::forward(12).x;
    test::positions[12].y+=0.75f*test::forward(12).y;
    test::train_touches=1;
    tick_at(impact_at+420);
    assert(rail::run.contacts==3);
    test::delay_delete=true;
    tick_at(end_at);
    assert(test::railstatus=="\"hit\"" && rail::run.retiring);
    assert(!test::collision[12] && !test::collision[13] && !test::visible[12] && !test::visible[13]);
    test::delay_delete=false;
    rail::tick(GetTickCount64());
    cleaned();

    // Uneven panel depths and different measured noses must still meet at
    // the rotated body's centre, not halfway between the two panel hits.
    rail::run={};
    call_pair();
    tick_at(240);
    rail::run.panel={0.70f,1.28f};
    rail::run.nose={6.30f,7.25f};
    tick_at(impact_at);
    check_ram(0.18f);
    test::train_touches=3;
    tick_at(impact_at+16);
    assert(rail::run.contacts==3 && !rail::run.met);
    test::train_touches=0;
    test::body_health=0.35f;
    test::door_count=2;
    test::missing_windows=1; // Left glass and right door are already gone.
    test::missing_doors=2;
    for (ULONGLONG dt=closing;dt<closed;dt+=50) {
        tick_at(impact_at+dt);
        check_noses(false);
    }
    assert(test::door_queries==1 && test::windows==2 && test::broken_doors==1);
    tick_at(impact_at+closed);
    check_noses(true);
    test::noses_touch=true;
    tick_at(impact_at+closed+16);
    assert(rail::run.met && rail::run.minimum_gap<0.001f);
    test::noses_touch=false;
    tick_at(end_at-1);
    check_noses(true);
    tick_at(end_at);
    assert(test::railstatus=="\"closed\"");
    cleaned();
    test::heading[2]=0;
    test::model_key=0;
    test::train_touches=0;
    rail::run={};
    call_pair();
    tick_at(impact_at);
    test::train_touches=3;
    tick_at(impact_at+16);
    test::train_touches=0;
    test::door_count=1;
    tick_at(impact_at+closed);
    assert(rail::run.contacts==3 && test::door_queries==1);
    no_breakage();
    check_noses(true);
    rail::on_request("","\"off\"",nullptr);
    tick_at(impact_at+closed+16);
    assert(test::railstatus=="\"cancelled\"");
    cleaned();
    rail::run={};
    call_pair();
    tick_at(impact_at);
    test::positions[2].x+=6;
    tick_at(impact_at+16);
    assert(test::railstatus=="\"cancelled\"");
    cleaned();
    test::positions[2].x-=6;
    rail::run={};
    call_pair();
    tick_at(impact_at);
    // Inside the panel radius, but a metre sideways from the line of impact.
    test::positions[12]=rail::position(0,0.50f-rail::run.panel[0]);
    test::positions[12].x+=1.0f;
    test::train_touches=1;
    rail::sample_pair();
    assert(rail::run.contacts==0);
    test::train_touches=0;
    // Both noses on the positive side, in order and only 10 cm apart.
    test::positions[12]=rail::position(0,0.25f-rail::run.panel[0]);
    test::positions[13]=rail::position(1,-0.15f-rail::run.panel[1]);
    test::noses_touch=true;
    rail::sample_pair();
    assert(!rail::run.met);
    test::noses_touch=false;
    rail::shutdown();
    cleaned();
    std::puts("Train staging, 21 FPS approach, 300 mph alignment, retries, kicks, parts, centre clamp and cleanup passed");

    // Delay simulated physics relative to wall time. A missed or weak pass
    // gets one alignment correction; only the game can confirm a contact.
    enum class Approach { solid,weak,recovered,miss };
    for (const auto scenario : {Approach::solid,Approach::weak,Approach::recovered,Approach::miss}) {
        const bool late_hit=scenario==Approach::solid || scenario==Approach::weak;
        test::carriers={};
        test::carriers.enabled=true;
        test::train_touches=0;
        const int before=test::deleted;
        rail::run={};
        call_pair();
        assert(test::carriers.spawned==2 && ram_carrier::ready() && !ram_carrier::active());
        for (int h : {14,15}) assert(test::frozen[h] && !test::visible[h] && !test::collision[h]);
        tick_at(240);
        tick_at(impact_at-rail::free_ms);
        assert(rail::run.carriers && ram_carrier::active() && test::carriers.weighted==3);
        assert(test::carriers.excluded==3 && !rail::run.strike);
        assert(test::carriers.approaches==1 && rail::run.pass.number==1);
        auto advance=[&](ULONGLONG elapsed,float dt) {
            for (int i=0;i<2;++i) {
                const int h=14+i;
                assert(!test::collision[12+i] && test::visible[12+i]);
                assert(test::collision[h] && !test::visible[h] && !test::frozen[h]);
                const auto v=test::velocity[h], f=test::forward(h);
                if (rail::run.pass.number==1) assert(v.x*f.x+v.y*f.y>134.111f);
                else assert(v.x*f.x+v.y*f.y>0 && rail::distance(v,{})<=134.113f);
                auto& p=test::positions[h];
                p.x+=v.x*dt;
                p.y+=v.y*dt;
                const auto front=test::offset(h,{0,2.8f,0.2f});
                if (rail::nose_depth(i,front)<=rail::run.panel[i]+0.001f)
                    test::carriers.touches|=1u<<i;
            }
            tick_at(elapsed);
            if (ram_carrier::active()) {
                for (int i=0;i<2;++i) {
                    const auto visual=test::offset(12+i,{0,rail::run.nose[i],rail::run.vertical});
                    assert(rail::distance(visual,ram_carrier::nose(i))<0.001f);
                }
            }
        };
        for (ULONGLONG n=1;n<=4;++n)
            advance(impact_at-rail::free_ms+40*n,late_hit ? 0.035f : 0.01f);
        assert(!rail::run.strike && !rail::run.ram_contacts && ram_carrier::active());
        assert(test::railstatus=="\"approach\"");
        if (late_hit) {
            test::carriers.deformation=scenario==Approach::solid ? 0.20f : 0.01f;
            advance(impact_at+48,0.020f);
        }
        else {
            advance(impact_at+52,0.01f);
            assert(!rail::run.strike && ram_carrier::active());
            advance(impact_at+100,0.001f);
        }
        auto strike_at_ms=impact_at+(late_hit ? 48u : 100u);
        if (scenario!=Approach::solid) {
            assert(rail::run.pass.number==2 && !rail::run.pass.contacts && !rail::run.strike);
            assert(rail::run.ram_contacts==(late_hit ? 3u : 0u));
            assert(test::carriers.approaches==1 && test::carriers.spawned==2);
            assert(!test::carriers.restored && test::deleted==before && ram_carrier::active());
            test::carriers.touches=0; // Stale first-pass contact is not a new hit.
            for (int i=0;i<2;++i) {
                assert(rail::run.measured_speed[i]==0);
                const auto gap=rail::nose_depth(i,ram_carrier::nose(i))-rail::run.panel[i];
                assert(std::abs(gap-(134.112f*0.048f-0.12f))<0.001f);
                assert(std::abs(rail::distance(test::velocity[14+i],{})-134.112f)<0.001f);
            }
            if (scenario==Approach::miss) {
                advance(strike_at_ms+rail::carrier_retry_ms-1,0.005f);
                assert(!rail::run.strike && ram_carrier::active());
                assert(rail::distance(test::velocity[14],{})<134.11f);
                strike_at_ms+=rail::carrier_retry_ms;
                advance(strike_at_ms,0.001f);
                assert(!rail::run.pass.contacts);
            } else {
                strike_at_ms+=48;
                advance(strike_at_ms,0.048f); // One real simulation step at ~21 FPS.
                assert(rail::run.pass.contacts==3);
                assert(std::abs(rail::run.pass.gap[0]+0.12f)<0.001f && rail::run.pass.offset[0]<0.001f);
            }
        } else assert(rail::run.pass.number==1);
        assert(rail::run.strike==rail::run.started+strike_at_ms && test::railstatus=="\"strike\"");
        const bool hit=scenario!=Approach::miss;
        assert(rail::run.ram_contacts==(hit ? 3u : 0u) && !rail::run.contacts);
        for (int i=0;i<2;++i) {
            assert(std::abs(rail::run.launch_peak[i]-134.112f)<0.001f);
            assert(rail::run.measured_speed[i]>0);
            assert(!test::alive[14+i] && !test::collision[14+i]);
        }
        assert(!ram_carrier::ready() && test::carriers.restored==3 && test::deleted==before+2);
        check_ram(0.18f);
        tick_at(strike_at_ms+rail::squeeze_ms);
        assert(test::railstatus==(hit ? "\"hit\"" : "\"miss\""));
        assert(test::deleted==before+4);
        cleaned();
    }
    test::carriers={};
    rail::shutdown();
    std::puts("Hidden carrier timing, visual alignment, two-sided contact and timeout cleanup passed");
    check_group();
    check_ped_impact();
}
