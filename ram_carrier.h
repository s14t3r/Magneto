#pragma once
#include "natives.h"
#include <cmath>

// Off-track trains can ignore velocity. Only the two trucks returned by
// spawnVehicle are ever moved here. rail.h owns the visible locomotives.
namespace ram_carrier {
namespace detail {
constexpr uint64_t hauler=0xA2D98D0BFF75BABBull;
struct Truck {
    Vehicle id{};
    bool weighted=false;
};
struct Pair {
    Truck trucks[2]{};
    Entity target{};
    Vector3 side{};
    float front=3.43f, height=0.0f;
    bool moving=false;
};
inline Pair pair{};

inline bool exists(Entity e) {
    return e.valid() && ENTITY::DOES_ENTITY_EXIST(e);
}
inline bool owned(Vehicle v) {
    // Do not let a stale/reassigned handle select another model. The
    // generated GET_ENTITY_MODEL wrapper truncates the 64-bit asset key.
    return v!=pair.target && exists(v) &&
           vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull,v)==hauler;
}
inline bool layout(Vector3 center,Vector3 side,float panel0,float panel1,float clearance) {
    const float len=std::hypot(side.x,side.y);
    if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(center.z) ||
        !std::isfinite(len) || !(len>0.01f) || !(panel0>=0 && panel0<40) ||
        !(panel1>=0 && panel1<40) || !(clearance>=0 && clearance<200)) return false;
    pair.side={side.x/len,side.y/len,0};
    return true;
}
inline void measure() {
    alignas(16) float lo[8]{},hi[8]{};
    vh::invoke<void>(0x2FAB58182347222Aull,hauler,
                     reinterpret_cast<Any>(lo),reinterpret_cast<Any>(hi));
    // Aim the cab's lower third, above the tyres, at the panel centre.
    const float length=hi[1]-lo[1], height=hi[2]-lo[2];
    if (length>4 && length<10 && hi[1]>1 && hi[1]<6) pair.front=hi[1];
    if (height>2 && height<6 && std::abs(lo[2])<5) pair.height=lo[2]+height*0.30f;
}
inline float sign(int i) { return i==0 ? 1.0f : -1.0f; }
inline float heading(int i) {
    return std::atan2(sign(i)*pair.side.x,-sign(i)*pair.side.y);
}
inline Vector3 position(int i,Vector3 center,float panel,float clearance) {
    const float offset=sign(i)*(pair.front+panel+clearance);
    return {center.x+pair.side.x*offset,center.y+pair.side.y*offset,center.z-pair.height};
}
inline void place(int i,Vector3 center,float panel,float clearance) {
    const auto v=pair.trucks[i].id;
    ENTITY::SET_ENTITY_ROTATION(v,{0,0,heading(i)},2,TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(v,position(i,center,panel,clearance),TRUE,TRUE,FALSE,-1.0f);
}
} // namespace detail

inline void stop() {
    using namespace detail;
    for (const auto& truck:pair.trucks) {
        const auto v=truck.id;
        if (!owned(v)) continue;
        ENTITY::SET_ENTITY_COLLISION(v,FALSE,FALSE,FALSE);
        ENTITY::SET_ENTITY_VELOCITY(v,{});
        ENTITY::FREEZE_ENTITY_POSITION(v,TRUE);
        if (truck.weighted) vehicleHandlingReset(v); // Never reset a null (all vehicles).
        Entity ref=v;
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
        if (owned(v)) {
            ref=v;
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
        }
    }
    pair={};
}
inline bool ready() {
    using namespace detail;
    return owned(pair.trucks[0].id) && owned(pair.trucks[1].id);
}
inline bool active() { return detail::pair.moving && ready(); }

inline bool prepare(Entity target,Vector3 center,Vector3 side,float panel0,float panel1,
                    float clearance,bool (*valid)()) {
    using namespace detail;
    stop();
    int count=0,limit=0;
    if (!valid || !layout(center,side,panel0,panel1,clearance) ||
        !scriptSpawnCount(VH_WORLD_VEHICLES,&count,&limit) ||
        count<0 || limit<2 || count>limit-2 || !exists(target)) return false;
    pair.target=target;
    for (int i=0;i<2;++i) {
        if (!valid()) { stop(); return false; }
        const float panel=i ? panel1 : panel0;
        Vehicle v{};
        const bool made=spawnVehicle(hauler,position(i,center,panel,clearance),heading(i),&v)!=FALSE;
        const bool held=valid(); // Streaming may have yielded even on failure.
        const auto player=PLAYER::PLAYER_PED_ID();
        if (!made || v==player || v==pair.trucks[0].id ||
            (exists(player) && v==PED::GET_VEHICLE_PED_IS_USING(player,FALSE)) || !owned(v)) {
            stop();
            return false;
        }
        pair.trucks[i].id=v;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v,TRUE,FALSE);
        ENTITY::SET_ENTITY_VISIBLE(v,FALSE);
        ENTITY::SET_ENTITY_COLLISION(v,FALSE,FALSE,FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(v,TRUE);
        if (!held || !exists(player) || (i && !owned(pair.trucks[0].id))) {
            stop();
            return false;
        }
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(v,TRUE);
        if (!i) measure();
        place(i,center,panel,clearance);
    }
    return true;
}

inline void drive(float first,float second) {
    using namespace detail;
    if (!pair.moving) return;
    const auto player=PLAYER::PLAYER_PED_ID();
    if (!ready() || !exists(player) || !exists(pair.target) ||
        !(first>=0 && first<=150 && second>=0 && second<=150)) { stop(); return; }
    for (int i=0;i<2;++i) {
        const auto v=pair.trucks[i].id;
        const float speed=i ? second : first;
        const float along=-sign(i)*speed;
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(v,player,TRUE);
        ENTITY::SET_ENTITY_ANGULAR_VELOCITY(v,{});
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(v,speed,FALSE);
        ENTITY::SET_ENTITY_VELOCITY(v,{pair.side.x*along,pair.side.y*along,0});
    }
}
inline void drive(float speed) { drive(speed,speed); }
inline bool launch(Vector3 center,Vector3 side,float panel0,float panel1,float clearance,float speed) {
    using namespace detail;
    if (!ready() || !layout(center,side,panel0,panel1,clearance) ||
        !(speed>0 && speed<=150) || !exists(pair.target) || !exists(PLAYER::PLAYER_PED_ID())) {
        stop();
        return false;
    }
    // On a second pass, withdraw both colliders before moving either one.
    // Keep the same handles and mass settings through the whole attack.
    for (const auto& truck:pair.trucks) {
        ENTITY::SET_ENTITY_COLLISION(truck.id,FALSE,FALSE,FALSE);
        ENTITY::SET_ENTITY_VELOCITY(truck.id,{});
        ENTITY::SET_ENTITY_ANGULAR_VELOCITY(truck.id,{});
        ENTITY::FREEZE_ENTITY_POSITION(truck.id,TRUE);
    }
    for (int i=0;i<2;++i) {
        auto& truck=pair.trucks[i];
        const auto v=truck.id;
        place(i,center,i ? panel1 : panel0,clearance);
        ENTITY::SET_ENTITY_DYNAMIC(v,TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(v,FALSE);
        ENTITY::SET_ENTITY_COLLISION(v,TRUE,TRUE,FALSE);
        PHYSICS::ACTIVATE_PHYSICS(v);
        ENTITY::SET_ENTITY_HAS_GRAVITY(v,FALSE);
        ENTITY::SET_ENTITY_MAX_SPEED(v,speed+1.0f);
        VEHICLE::SET_VEHICLE_ACT_AS_IF_HIGH_SPEED_FOR_FRAG_SMASHING(v,TRUE);
        if (!truck.weighted) truck.weighted=vehicleHandlingSet(v,VH_HANDLING_MASS,18000.0f)!=FALSE;
    }
    pair.moving=true;
    drive(speed);
    return pair.moving;
}
inline bool physics(int i) {
    using namespace detail;
    if (i<0 || i>1 || !pair.moving) return false;
    const auto v=pair.trucks[i].id;
    return owned(v) && ENTITY::DOES_ENTITY_HAVE_PHYSICS(v) && !ENTITY::GET_ENTITY_COLLISION_DISABLED(v);
}
inline Vector3 nose(int i) {
    using namespace detail;
    if (i<0 || i>1 || !owned(pair.trucks[i].id)) return {};
    return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(pair.trucks[i].id,{0,pair.front,pair.height});
}
inline bool touching(int i,Entity target) {
    using namespace detail;
    return i>=0 && i<2 && pair.moving && target==pair.target && exists(target) &&
           owned(pair.trucks[i].id) && ENTITY::IS_ENTITY_TOUCHING_ENTITY(target,pair.trucks[i].id);
}
inline float speed(int i) {
    using namespace detail;
    if (i<0 || i>1 || !pair.moving || !owned(pair.trucks[i].id)) return 0;
    const float measured=ENTITY::GET_ENTITY_SPEED(pair.trucks[i].id);
    return std::isfinite(measured) && measured>0 ? measured : 0;
}
} // namespace ram_carrier
