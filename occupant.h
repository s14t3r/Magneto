#pragma once
#include "natives.h"
#include <cmath>

// Only inspect the vehicle the camera ray actually hit. Return a ped handle
// without changing tasks or seats here. Lua rechecks it before requesting exit.
namespace seat_aim {
inline Entity select(Entity vehicle, Vector3 from, Vector3 dir, Ped player) {
    if (!player.valid() || !ENTITY::DOES_ENTITY_EXIST(player) ||
        !vehicle.valid() || !ENTITY::DOES_ENTITY_EXIST(vehicle) ||
        !ENTITY::IS_ENTITY_A_VEHICLE(vehicle) || ENTITY::IS_ENTITY_A_MISSION_ENTITY(vehicle) ||
        vehicle==PED::GET_VEHICLE_PED_IS_USING(player,FALSE)) return {};

    // GET_ENTITY_MODEL's 32-bit SDK wrapper would truncate the model key.
    const auto model=vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull,vehicle);
    if (!model || vh::invoke<BOOL>(0x3E120E8B03F73707ull,model)) return {}; // train

    const auto partner=PLAYER::VI_GET_SECONDARY_PLAYER_PED();
    const auto group=PED::GET_PED_GROUP_INDEX(player);
    const int seats=VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(vehicle);
    // Allow bus-sized seat lists but bound the work on a bad native result.
    if (seats<0 || seats>64) return {};
    Entity best{};
    float best_score=0, best_depth=0;
    // The driver's index is -1. The passenger count excludes that seat.
    for (int seat=-1;seat<seats;++seat) {
        auto ped=VEHICLE::GET_PED_IN_VEHICLE_SEAT(vehicle,seat);
        if (seat==-1 && !ped.valid()) ped=VEHICLE::GET_DRIVER_OF_VEHICLE(vehicle);
        if (!ped.valid() || ped==player || ped==partner || !ENTITY::DOES_ENTITY_EXIST(ped) ||
            !ENTITY::IS_ENTITY_A_PED(ped) || PED::IS_PED_A_PLAYER(ped) ||
            !PED::IS_PED_HUMAN(ped) || ENTITY::IS_ENTITY_A_MISSION_ENTITY(ped) ||
            ENTITY::IS_ENTITY_DEAD(ped) || PED::IS_PED_DEAD_OR_DYING(ped,TRUE) ||
            PED::IS_PED_GETTING_INTO_A_VEHICLE(ped) ||
            PED::GET_VEHICLE_PED_IS_USING(ped,FALSE)!=vehicle) continue;
        if (ENTITY::IS_ENTITY_ATTACHED(ped) &&
            !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(ped,vehicle)) continue;
        if (!ENTITY::GET_ENTITY_CAN_BE_DAMAGED(ped) ||
            PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(ped).valid() ||
            (group.valid() && PED::GET_PED_GROUP_INDEX(ped)==group)) continue;

        // tan(angle)^2 ranks the seats independently of distance. Using the
        // cross product avoids cancellation for distant points near the ray.
        const auto p=ENTITY::GET_ENTITY_COORDS(ped,TRUE);
        const float x=p.x-from.x, y=p.y-from.y, z=p.z-from.z;
        const float depth=x*dir.x+y*dir.y+z*dir.z;
        if (!(depth>0) || !std::isfinite(depth)) continue;
        const float a=y*dir.z-z*dir.y, b=z*dir.x-x*dir.z, c=x*dir.y-y*dir.x;
        const float score=(a*a+b*b+c*c)/(depth*depth);
        if (!std::isfinite(score)) continue;
        if (!best.valid() || score<best_score || (score==best_score && depth<best_depth)) {
            best=ped;
            best_score=score;
            best_depth=depth;
        }
    }
    return best;
}
} // namespace seat_aim
