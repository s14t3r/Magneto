// A pair of reusable physics objects applies short opposing impacts to the car.
// The optional train attack creates two temporary freight locomotives.
#include "natives.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include "occupant.h"
#include "ram_carrier.h"

namespace ped_damage {
bool start(HMODULE module);
bool protected_ped(Entity ped);
void update(ULONGLONG now);
bool point(Entity ped,const char* name,Vector3& out);
int64_t cut_leg(Entity ped,Entity player,bool left,Vector3 centre);
int64_t finish(Entity ped,Entity player,Vector3 at);
void shutdown();
}

namespace {
HMODULE module = nullptr;
constexpr uint64_t safe_key = 0x2801CE58677FBCA4ull;  // prop_am_rob_safe_reinforced_medium_01a
constexpr uint64_t model_native = 0x6DEF2C9A2589560Cull;
constexpr uint64_t dimensions_native = 0x2FAB58182347222Aull;
constexpr const char* channel = "jamie.magneto.press";
constexpr const char* status = "jamie.magneto.status";
constexpr const char* aim_channel = "jamie.magneto.aim";
constexpr const char* aim_hit_channel = "jamie.magneto.aimhit";

struct AimRequest {
    unsigned long long nonce = 0;
    bool pending = false;
    ULONGLONG next_probe = 0;
    bool ped = false;
} aim_request;

struct Request {
    Entity car{};
    float amount = 0;
    ULONGLONG stamp = 0;
} request;
struct Bounds {
    Vector3 lo{-0.97f, -2.15f, -0.65f}, hi{0.97f, 2.15f, 0.85f};
};
struct Strike {
    Vector3 start, center;
    float speed;
};
// The hover controller briefly releases the jaws while the vehicle recenters.
// Retain only the next impact index through that pause, never an active hit.
struct StrikePattern {
    Entity car{};
    ULONGLONG previous = 0;
    unsigned next = 0;
    unsigned advance(Entity target, ULONGLONG now) {
        if (target != car || now - previous > 1600) next = 0;
        car = target;
        previous = now;
        const unsigned current = next;
        next = (next + 1) % 48; // 12 panel positions, two opposing pairs each.
        return current;
    }
} pattern;
Entity last_size_target{};
struct Rig {
    Entity car{};
    std::array<Object, 2> blocks{};
    Bounds bounds{}, block_bounds{};
    unsigned frames = 0;
    ULONGLONG retire = 0, next = 0;
    unsigned hits = 0, contacts = 0;
    unsigned specific = 0, adjusted = 0;
    bool touching = false;
    float start_health = 0, end_health = 0;
    bool failed = false;
    ULONGLONG park_until = 0, next_delete = 0;
    unsigned delete_attempts = 0;
    bool deleting = false;
} rig;

void on_press(const char*, const char* json, void*) {
    if (!json) return;
    if (std::strcmp(json, "\"off\"") == 0) {
        request = {};
        return;
    }
    // Exactly two 64-bit cells, supplied by ViceLua's free-aim result buffer.
    Entity car{};
    float amount = 0;
    char end = 0;
    if (sscanf_s(json, "\"%16llx,%16llx,%f%c", &car.a, &car.b, &amount, &end, 1u) != 4 ||
        end != '"' || !car.valid() || !std::isfinite(amount) ||
        amount <= 0 || amount > 1) return;
    request = {car, amount, GetTickCount64()};
}

void on_aim(const char*, const char* json, void*) {
    if (!json || *json != '"' || json[1]<'0' || json[1]>'9') return;
    char* end = nullptr;
    const auto nonce = std::strtoull(json + 1, &end, 10);
    if (!end || end==json+1 || end-json>21) return;
    const bool ped = std::strcmp(end,",ped\"")==0;
    if (!ped && std::strcmp(end,"\"")!=0) return;
    aim_request.ped = ped;
    aim_request.nonce = nonce;
    aim_request.pending = true;
}

bool exists(Entity e) {
    return e.valid() && ENTITY::DOES_ENTITY_EXIST(e);
}

bool squeezing(Entity car, ULONGLONG now) {
    if (!car.valid() || request.car != car || now - request.stamp > 450 ||
        !exists(car) || !ENTITY::IS_ENTITY_A_VEHICLE(car))
        return false;
    const auto player = PLAYER::PLAYER_PED_ID();
    if (!exists(player) || car == PED::GET_VEHICLE_PED_IS_USING(player, FALSE)) return false;
    const auto a = ENTITY::GET_ENTITY_COORDS(car, TRUE);
    const auto b = ENTITY::GET_ENTITY_COORDS(player, TRUE);
    const float d2 = (a.x-b.x)*(a.x-b.x) + (a.y-b.y)*(a.y-b.y) + (a.z-b.z)*(a.z-b.z);
    return d2 > 3.0f * 3.0f && d2 < 80.0f * 80.0f;
}

namespace sky {
constexpr float reach=2500.0f;
constexpr float boat_reach=500.0f;
constexpr float near_reach=65.0f;
constexpr float cone_slope=0.06116f; // tan(3.5 degrees)
struct Ray { bool complete=false, blocked=false; Entity entity{}; };
Ray trace(Vector3 from,Vector3 to,Entity player) {
    const int probe = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(
        from,to,-1,player,7);
    if (probe<=0) return {};
    alignas(16) uint64_t hit[2]{}, end[2]{}, normal[2]{}, entity[2]{};
    const auto result = vh::invoke<uint32_t>(0xAEF704E212175383ull, probe,
        hit, end, normal, entity, FALSE);
    return {result==2,(hit[0]&0xff)!=0,{entity[0],entity[1]}};
}
float length2(Vector3 d) { return d.x*d.x+d.y*d.y+d.z*d.z; }
Vector3 difference(Vector3 p,Vector3 origin) {
    return {p.x-origin.x,p.y-origin.y,p.z-origin.z};
}
bool plane_model(uint64_t key) {
    if (vh::invoke<BOOL>(0x535078529427C5E3ull,key)) return true; // IS_THIS_MODEL_A_PLANE
    // Stock fixed-wing keys, including distant jet variants. A car in
    // mid-jump, a helicopter and scenery with no handle are ineligible.
    switch (key) {
    case 0x6C0088BE0B1440A1ull: // lazer
    case 0xA10BB1F7EDA7D841ull: case 0xAFBE251620DAF34Dull: // 216cstreamer, dodo
    case 0xA44599A225B944EEull: case 0x01707A893E970344ull: // duster, duster2
    case 0xA63BAA8E11CBBCFFull: case 0x82626DC593D0A997ull: // dzy200, dzy80
    case 0x719E595BD68E4625ull: case 0xC4B9356855245200ull: // jet, jet2
    case 0xF9C61F0E90752BEDull: case 0x67A1CBFE0ADDFD54ull: // mallard, mammatus
    case 0xE083106878133705ull: case 0xA12D0ADFB58E0BC1ull: // nimbus, shamal
        return true;
    default: return false;
    }
}
const char* craft(Entity car,Vector3 delta) {
    if (!ENTITY::IS_ENTITY_A_VEHICLE(car) || ENTITY::IS_ENTITY_A_MISSION_ENTITY(car) ||
        ENTITY::IS_ENTITY_ATTACHED(car)) return nullptr;
    // Both GET_ENTITY_MODEL and the SDK boat predicate truncate model keys.
    const uint64_t key=vh::invoke<uint64_t>(model_native,car);
    if (!key) return nullptr;
    if (length2(delta)<=boat_reach*boat_reach && vh::invoke<BOOL>(0xA48BC4EA86630383ull,key))
        return ",boat";
    if (!(ENTITY::IS_ENTITY_IN_AIR(car) || ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(car,TRUE)>5.0f ||
          delta.z>35.0f)) return nullptr;
    if (plane_model(key)) return ",plane";
    return vh::invoke<BOOL>(0xB9874E62FB539C94ull,key) ? ",heli" : nullptr;
}
void reply(Entity candidate,const char* kind,float d2) {
    char message[96];
    std::snprintf(message,sizeof(message),"\"%llu,%016llx,%016llx%s\"",
        aim_request.nonce,candidate.a,candidate.b,kind ? kind : "");
    eventEmit(aim_hit_channel, message);
    if (kind) {
        char line[96];
        std::snprintf(line,sizeof(line),"MagnetoPress: %s acquired at %.0f m",kind+1,std::sqrt(d2));
        logLine(line);
    }
}
void assist(ULONGLONG now,Vector3 from,Vector3 dir,Entity player,Entity own) {
    // Only reached on a clear long-range miss in vehicle mode, at most 5 Hz.
    // Use a capped, reusable buffer and filter by angle before model calls.
    static std::array<Entity,1024> pool{};
    const auto count=worldGetAll(VH_WORLD_VEHICLES,pool.data(),static_cast<int>(pool.size()));
    if (count<=0) return;
    Entity best{};
    const char* selected=nullptr;
    Vector3 point{};
    float slope2=cone_slope*cone_slope, best_dist2=reach*reach;
    for (int i=0;i<std::min(count,static_cast<int>(pool.size()));++i) {
        const auto car=pool[i];
        if (car==own || car==player || !exists(car)) continue;
        const auto p=ENTITY::GET_ENTITY_COORDS(car,TRUE);
        const auto d=difference(p,from);
        const float depth=d.x*dir.x+d.y*dir.y+d.z*dir.z;
        const float d2=length2(d);
        if (!(depth>6.0f && d2<=reach*reach)) continue;
        const float score=std::max(0.0f,d2-depth*depth)/(depth*depth);
        if (score>slope2 || (score==slope2 && d2>=best_dist2)) continue;
        const auto kind=craft(car,d);
        if (!kind || !ENTITY::IS_ENTITY_VISIBLE(car)) continue;
        selected=kind;
        slope2=score;
        best_dist2=d2;
        best=car;
        point=p;
    }
    if (best.valid()) {
        const auto path=trace(from,point,player);
        if (path.complete && (!path.blocked || path.entity==best)) reply(best,selected,best_dist2);
        return;
    }
    static ULONGLONG next_log=0;
    if (now>=next_log) {
        next_log=now+6000;
        logLine("MagnetoPress: no loaded aircraft or boat in the aim cone");
    }
}
} // namespace sky

void process_aim(ULONGLONG now) {
    if (!aim_request.pending || now<aim_request.next_probe) return;
    aim_request.pending=false;
    aim_request.next_probe=now+200;
    const auto player=PLAYER::PLAYER_PED_ID();
    if (!exists(player)) return;
    const auto from=CAM::GET_GAMEPLAY_CAM_COORD();
    const auto rot=CAM::GET_GAMEPLAY_CAM_ROT(2); // 1.0.2.1 radians.
    const float cp=std::cos(rot.x);
    const Vector3 dir{-std::sin(rot.z)*cp,std::cos(rot.z)*cp,std::sin(rot.x)};
    if (!std::isfinite(sky::length2(dir)) || !std::isfinite(sky::length2(from))) return;
    const auto endpoint=[&](float range) {
        return Vector3{from.x+dir.x*range,from.y+dir.y*range,from.z+dir.z*range};
    };
    const auto own=PED::GET_VEHICLE_PED_IS_USING(player,FALSE);
    const bool long_aim=!aim_request.ped && dir.z>=-0.65f;
    auto ray=sky::trace(from,endpoint(sky::near_reach),player);
    if (!ray.complete) return;
    if (!ray.blocked) {
        if (!long_aim) return;
        ray=sky::trace(from,endpoint(sky::reach),player);
        if (!ray.complete) return;
        if (!ray.blocked) {
            sky::assist(now,from,dir,player,own);
            return;
        }
    }
    // A wall or a nearer entity ends the search, even for an airborne target.
    const auto candidate=ray.entity;
    if (candidate==player || candidate==own || !exists(candidate)) return;
    const auto delta=sky::difference(ENTITY::GET_ENTITY_COORDS(candidate,TRUE),from);
    const auto d2=sky::length2(delta);
    if (!(d2<=sky::reach*sky::reach)) return;
    const bool near_hit=d2<=sky::near_reach*sky::near_reach;
    if (aim_request.ped) {
        if (!near_hit) return;
        if (ENTITY::IS_ENTITY_A_VEHICLE(candidate)) {
            const auto person=seat_aim::select(candidate,from,dir,player);
            if (person.valid()) sky::reply(person,nullptr,d2);
        } else if (ENTITY::IS_ENTITY_A_PED(candidate)) sky::reply(candidate,nullptr,d2);
        return;
    }
    if (long_aim) {
        if (const auto kind=sky::craft(candidate,delta)) {
            sky::reply(candidate,kind,d2);
            return;
        }
    }
    if (near_hit && (ENTITY::IS_ENTITY_A_VEHICLE(candidate) || ENTITY::IS_ENTITY_A_PED(candidate)))
        sky::reply(candidate,nullptr,d2);
}

Bounds dimensions(Entity car, bool block = false) {
    // The SDK's 32-bit Hash wrapper truncates model keys on this build.
    const auto key = vh::invoke<uint64_t>(model_native, car);
    alignas(16) float lo[8]{}, hi[8]{};
    if (key) vh::invoke<void>(dimensions_native, key,
        reinterpret_cast<Any>(lo), reinterpret_cast<Any>(hi));
    // The local Y span of buses and rail vehicles can exceed 9 m. Validate
    // axes independently so a bad width cannot discard a valid body length.
    Bounds out = block ? Bounds{{-0.32f,-0.32f,0.0f},{0.32f,0.32f,0.8f}} : Bounds{};
    auto read_axis = [&](int i, float& lower, float& upper) {
        const float limit = block ? 2.8f : (i == 1 ? 40.0f : 10.0f);
        if (!std::isfinite(lo[i]) || !std::isfinite(hi[i]) ||
            std::abs(lo[i]) > limit || std::abs(hi[i]) > limit ||
            hi[i] - lo[i] < 0.15f || hi[i] - lo[i] > limit) return;
        lower = lo[i];
        upper = hi[i];
    };
    read_axis(0, out.lo.x, out.hi.x);
    read_axis(1, out.lo.y, out.hi.y);
    read_axis(2, out.lo.z, out.hi.z);
    return out;
}

Strike strike_at(const Bounds& b, const Bounds& tool, unsigned hit, bool positive, float pressure) {
    // Alternate front/rear, door pairs and roof/floor. Both sides aim along
    // the same axis to minimise net translation. Offsets rotate with the car.
    const auto gap = [positive, pressure](float lo, float hi) {
        const float half = (hi - lo) * 0.5f;
        // Keep a positive gap so the blocks do not begin inside the car.
        return (positive ? 1.0f : -1.0f) *
            (half + std::max(0.025f, 0.10f - 0.24f * pressure));
    };
    const float x = (b.hi.x - b.lo.x) * 0.5f, y = (b.hi.y - b.lo.y) * 0.5f;
    const float z = (b.hi.z - b.lo.z) * 0.5f;
    Vector3 center{b.lo.x + x, b.lo.y + y, b.lo.z + z};
    const float side = (hit / 6) % 2 ? -1.0f : 1.0f;
    Vector3 start = center;
    switch (hit % 6) {
    case 0: case 3:
        start.x = center.x += x * (hit % 6 == 0 ? 0.34f : -0.34f) * side;
        start.z = center.z -= 0.20f * z;
        start.y = (positive ? b.hi.y : b.lo.y) + gap(tool.lo.y, tool.hi.y);
        break;
    case 1: case 4:
        start.y = center.y += y * (hit % 6 == 1 ? 0.32f : -0.32f);
        start.x = (positive ? b.hi.x : b.lo.x) + gap(tool.lo.x, tool.hi.x);
        break;
    default:
        start.y = center.y += y * (hit % 6 == 2 ? 0.40f : -0.15f);
        start.z = (positive ? b.hi.z : b.lo.z) + gap(tool.lo.z, tool.hi.z);
        break;
    }
    return {start, center, 16.0f + 22.0f * pressure};
}

Vector3 toward(Vector3 from, Vector3 to, float speed) {
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    const float d = std::sqrt(x*x + y*y + z*z);
    // Half of a long vehicle plus one tool's half extent and clearance.
    if (!(d > 0.1f) || d > 22.0f) return {};
    return {x * speed / d, y * speed / d, z * speed / d};
}

void park(Object block) {
    ENTITY::SET_ENTITY_COLLISION(block, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(block, Vector3{});
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(block, Vector3{});
    ENTITY::FREEZE_ENTITY_POSITION(block, TRUE);
}

void report_hits() {
    if (rig.hits) {
        char message[240];
        std::snprintf(message, sizeof(message),
            "MagnetoPress: %u attempts, %u collisions, %u direct contacts sampled, %u panel adjustments, body %.3f -> %.3f",
            rig.hits, rig.contacts, rig.specific, rig.adjusted, rig.start_health, rig.end_health);
        logLine(message);
    }
}

void begin_delete(ULONGLONG now) {
    rig.park_until = 0;
    rig.deleting = true;
    rig.delete_attempts = 0;
    rig.next_delete = now;
    for (Object block : rig.blocks) if (exists(block)) park(block);
}

void delete_step(ULONGLONG now, bool unloading = false) {
    if (!rig.deleting || (!unloading && now < rig.next_delete)) return;
    bool retained = false;
    for (Object& block : rig.blocks) {
        if (!exists(block)) { block = {}; continue; }
        park(block);
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(block, TRUE, TRUE);
        Entity ref = block;
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
        // Deletion may complete on a later engine frame. Preserve our handle
        // so subsequent ticks can verify and retry without spawning more.
        if (exists(block)) retained = true;
        else block = {};
    }
    ++rig.delete_attempts;
    if (!retained) {
        rig.deleting = false;
        rig.delete_attempts = 0;
        return;
    }
    if (unloading || rig.delete_attempts >= 8) {
        for (Object& block : rig.blocks) if (exists(block)) {
            Entity ref = block;
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
            block = {};
            logLine("MagnetoPress: retained disabled block released to engine after deletion attempts");
        }
        rig.deleting = false;
        rig.delete_attempts = 0;
        return;
    }
    rig.next_delete = now + 75;
}

void release_car(ULONGLONG now) {
    for (Object block : rig.blocks) if (exists(block)) park(block);
    report_hits();
    rig.car = {};
    rig.frames = rig.hits = rig.contacts = 0;
    rig.specific = rig.adjusted = 0;
    rig.touching = false;
    rig.retire = rig.next = 0;
    rig.failed = false;
    if (!rig.deleting && (rig.blocks[0].valid() || rig.blocks[1].valid()))
        rig.park_until = now + 3000;
}

void cleanup() {
    release_car(GetTickCount64());
    begin_delete(GetTickCount64());
    delete_step(GetTickCount64(), true); // Unload cannot wait for more frames.
    rig = {};
    pattern = {};
    last_size_target = {};
}

bool prepare(Entity car) {
    rig.car = car;
    rig.start_health = rig.end_health = VEHICLE::GET_VEHICLE_BODY_HEALTH(car);
    rig.bounds = dimensions(car);
    if (car != last_size_target) {
        const auto& b = rig.bounds;
        char message[164];
        std::snprintf(message, sizeof(message),
            "MagnetoPress: target model %016llx, width %.2f m, length %.2f m, height %.2f m",
            vh::invoke<uint64_t>(model_native, car),
            b.hi.x - b.lo.x, b.hi.y - b.lo.y, b.hi.z - b.lo.z);
        logLine(message);
        last_size_target = car;
    }
    if (exists(rig.blocks[0]) && exists(rig.blocks[1])) {
        rig.park_until = 0;
        return true;
    }
    if (rig.blocks[0].valid() || rig.blocks[1].valid()) {
        begin_delete(GetTickCount64());
        return false;
    }
    for (size_t i = 0; i < rig.blocks.size(); ++i) {
        // spawnObject yields. Never move the new block toward a car until we
        // have rechecked the aim, heartbeat, vehicle and both block handles.
        auto pos = ENTITY::GET_ENTITY_COORDS(car, TRUE);
        pos.z += 4.0f + static_cast<float>(i) * 1.5f;
        Object& block = rig.blocks[i];
        if (!spawnObject(safe_key, pos, &block) || !exists(block)) {
            begin_delete(GetTickCount64());
            return false;
        }
        ENTITY::SET_ENTITY_VISIBLE(block, FALSE);
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(block, TRUE);
        park(block);
        if (!squeezing(car, GetTickCount64())) {
            release_car(GetTickCount64());
            return false;
        }
    }
    rig.block_bounds = dimensions(rig.blocks[0], true);
    return true;
}

// Model bounds include trim and wheels. Measure the actual contact surface
// instead of always striking the undamaged car's outer bounding box.
float panel_shift(Vector3 center, Vector3 face, Vector3 point, float half_tool) {
    const auto dir=toward(center,face,1.0f);
    const float depth=(face.x-point.x)*dir.x+(face.y-point.y)*dir.y+(face.z-point.z)*dir.z;
    if (!std::isfinite(depth) || depth<0.0f || depth>half_tool+0.85f) return 0;
    // Leave clearance to avoid an overlapping spawn that ejects the car.
    return std::clamp(depth-half_tool-0.065f,-0.12f,0.32f);
}

Vector3 fit_panel(Vector3 start,Vector3 center,Vector3 face,float half_tool,Entity player) {
    const auto dir=toward(center,face,1.0f);
    const Vector3 from{face.x+dir.x*0.65f,face.y+dir.y*0.65f,face.z+dir.z*0.65f};
    const int h=SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(
        from,center,-1,player,7);
    if (h<=0) return start;
    alignas(16) uint64_t hit[2]{}, end[2]{}, normal[2]{}, entity[2]{};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull,h,hit,end,normal,entity,FALSE)!=2 ||
        !(hit[0]&255) || Entity{entity[0],entity[1]}!=rig.car) return start;
    Vector3 point{};
    std::memcpy(&point,end,sizeof(point));
    const float shift=panel_shift(center,face,point,half_tool);
    if (std::abs(shift)>0.01f) ++rig.adjusted;
    return {start.x-dir.x*shift,start.y-dir.y*shift,start.z-dir.z*shift};
}

void pulse(ULONGLONG now) {
    const auto player = PLAYER::PLAYER_PED_ID();
    const auto rotation = ENTITY::GET_ENTITY_ROTATION(rig.car, 2);
    const auto& tool = rig.block_bounds;
    const unsigned step = pattern.advance(rig.car, now);
    Vector3 velocity{};
    for (size_t i = 0; i < rig.blocks.size(); ++i) {
        const auto block = rig.blocks[i];
        // Two opposing pairs per contact location before changing axes.
        const auto strike = strike_at(rig.bounds, tool, step / 4, i != 0, request.amount);
        const Vector3 origin{strike.start.x - (tool.hi.x + tool.lo.x) * 0.5f,
                             strike.start.y - (tool.hi.y + tool.lo.y) * 0.5f,
                             strike.start.z - (tool.hi.z + tool.lo.z) * 0.5f};
        auto start = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(rig.car, origin);
        if (i == (step % 2)) {
            const auto center = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(rig.car, strike.center);
            const auto face = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(rig.car, strike.start);
            velocity = toward(center, face, strike.speed);
            const unsigned axis = (step / 4) % 3;
            const float half = (axis==0 ? tool.hi.y-tool.lo.y :
                                axis==1 ? tool.hi.x-tool.lo.x : tool.hi.z-tool.lo.z)*0.5f;
            start=fit_panel(start,center,face,half,player);
        }
        ENTITY::SET_ENTITY_ROTATION(block, rotation, 2, TRUE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(block, start, TRUE, TRUE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_COLLISION(block, TRUE, TRUE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(block, TRUE);
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(block, player, TRUE);
    }
    // This build can spawn fixed objects even when asked to wake them.
    // Use both as stationary jaws. Lua owns vehicle velocity and applies a
    // short impact toward one jaw, then resumes its usual hover controller.
    char message[128];
    std::snprintf(message, sizeof(message), "\"%016llx,%016llx,%.3f,%.3f,%.3f\"",
                  rig.car.a, rig.car.b, velocity.x, velocity.y, velocity.z);
    eventEmit("jamie.magneto.impact", message);
    ++rig.hits;
    rig.touching = false;
    rig.frames = 0;
    rig.retire = now + 85;
    rig.next = now + static_cast<ULONGLONG>(360.0f - 145.0f * request.amount);
}

void process(ULONGLONG now) {
    const auto car = request.car;
    if (rig.deleting) {
        delete_step(now);
        if (rig.deleting) return;
    }
    if (rig.car.valid() && rig.car != car) release_car(now);
    if (!squeezing(car, now)) {
        if (rig.car.valid()) release_car(now);
        if (rig.park_until && now >= rig.park_until) {
            begin_delete(now);
            delete_step(now);
        }
        return;
    }
    if (rig.failed) return;
    if (!rig.car.valid()) {
        if (!prepare(car)) {
            if (!rig.deleting) release_car(GetTickCount64());
            if (squeezing(car, GetTickCount64())) {
                rig.car = car;
                rig.failed = true;
                logLine("MagnetoPress: impact object unavailable");
                eventEmit(status, "\"unavailable\"");
            }
            return;
        }
        now = GetTickCount64();
        eventEmit(status, "\"armed\"");
        logLine("MagnetoPress: paired impact objects ready");
    }
    if (!exists(rig.blocks[0]) || !exists(rig.blocks[1])) {
        release_car(now);
        begin_delete(now);
        rig.car = car;
        rig.failed = true;
        eventEmit(status, "\"unavailable\"");
        return;
    }
    if (rig.retire && !rig.touching) {
        rig.touching = ENTITY::IS_ENTITY_TOUCHING_ENTITY(car,rig.blocks[0]) ||
                       ENTITY::IS_ENTITY_TOUCHING_ENTITY(car,rig.blocks[1]);
        if (rig.touching) ++rig.specific;
    }
    if (rig.retire && ++rig.frames >= 2 && now >= rig.retire) {
        rig.end_health=VEHICLE::GET_VEHICLE_BODY_HEALTH(car);
        if (ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(car) ||
            ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(rig.blocks[0]) ||
            ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(rig.blocks[1])) ++rig.contacts;
        for (auto block : rig.blocks) park(block);
        rig.retire = 0;
    }
    if (!rig.retire && now >= rig.next) pulse(now);
}

#include "rail.h"
#include "group.h"
#include "ped_fx.h"
#include "ped_impact.h"

void script_main() {
    if (!eventSubscribe(module, channel, on_press, nullptr) ||
        !eventSubscribe(module, aim_channel, on_aim, nullptr)) {
        logLine("MagnetoPress: event subscription failed");
        return;
    }
    const bool trains=eventSubscribe(module,"jamie.magneto.held",rail::on_held,nullptr) &&
                      eventSubscribe(module,"jamie.magneto.train",rail::on_request,nullptr);
    if (!trains) logLine("MagnetoPress: train controls unavailable");
    const bool groups=eventSubscribe(module,"jamie.magneto.group",group::on_request,nullptr)!=FALSE;
    if (!groups) logLine("MagnetoPress: group control unavailable");
    const bool peds=trains && eventSubscribe(module,"jamie.magneto.pedfx",ped_impact::on_request,nullptr);
    unloadHandlerRegister(module, [] { ped_damage::shutdown(); group::shutdown(); rail::shutdown(); cleanup(); });
    if (!peds || !ped_damage::start(module)) logLine("MagnetoPress: ped finish unavailable on this build");
    logLine("MagnetoPress 0.2.15 started");
    ULONGLONG last_status = 0;
    for (;;) {
        const auto now = GetTickCount64();
        if (now - last_status >= 1000) {
            eventEmit(status, "\"ready\"");
            if (trains) rail::notify("ready");
            if (groups) eventEmit("jamie.magneto.groupstatus","\"ready\"");
            last_status = now;
        }
        if (trains) rail::tick(now);
        if (peds) ped_impact::tick(GetTickCount64());
        if (groups) group::tick(GetTickCount64());
        if (group::active()) request={};
        if (!rail::run.target.valid() && (request.car.valid() || rig.car.valid() || rig.park_until || rig.deleting))
            process(GetTickCount64());
        if (aim_request.pending) process_aim(now);
        WAIT(0);
    }
}
} // namespace

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        module = h;
        scriptRegister(h, script_main);
    } else if (reason == DLL_PROCESS_DETACH) scriptUnregister(h);
    return TRUE;
}
