#pragma once

// Included inside press.cpp's private namespace. Stock VFX dictionary and effect IDs.
namespace ped_fx {
constexpr Hash core = 0xC27BFEA1u;
constexpr Hash code_core = 0xC0FE6B9Au;
constexpr Hash car_hit = 0x47D128E9u; // core / col_bang_ped_blood_carmetal
constexpr Hash ped_hit = 0x807EBB7Bu; // code_core / col_bang_ped_blood
constexpr Hash splash_hit = 0x4E246FDCu; // core / liquid_splash_blood
constexpr Hash entry = 0xA37A457Au; // blood_entry
constexpr Hash fracture = 0x56DB4A62u; // blood_compound_fracture
constexpr Hash bladed = 0x9D2C8208u; // blood_impact_entry_bladed_weapon
constexpr Hash sharp = 0x2485DCC0u; // blood_entry_melee_sharp
constexpr Hash blunt = 0xE626A5E9u; // blood_impact_melee_blunt_head

// Some game builds expose individual emitters only through the parent effect.
struct Effect { Hash detail, parent; };
constexpr Effect spurt  {0x2B77EDD1u, fracture}; // blood_compound_fracture_arterial_spurt
constexpr Effect spray  {0xA7BE8195u, bladed};   // blood_impact_entry_bladed_weapon_blood_spray
constexpr Effect squirt {0x155159A2u, bladed};   // blood_impact_entry_bladed_weapon_squirt_01
constexpr Effect splash {0x7906E8E8u, bladed};   // blood_impact_entry_bladed_weapon_splash
constexpr Effect trail  {0x22EF4E41u, sharp};    // blood_entry_melee_sharp_weapon_spurt_trail
constexpr Effect impact {0x0271D6B1u, blunt};    // blood_impact_melee_blunt_head_burst
constexpr Effect stages[] = {trail, squirt, splash, spray, spurt, splash, spurt, impact};

inline void warmup() {
    if (!STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(core))
        STREAMING::REQUEST_NAMED_PTFX_ASSET(core);
}

inline bool once(Hash effect, Vector3 location, float scale) {
    GRAPHICS::USE_PARTICLE_FX_ASSET(static_cast<int>(core));
    return vh::invoke<int>(0xAEF262DAD70A4BA1ull, static_cast<int>(effect),
        location, Vector3{}, scale, FALSE, FALSE, FALSE, FALSE, 0) != 0;
}

inline bool on_ped(Hash dictionary, Hash effect, Entity ped, Vector3 offset, float scale) {
    GRAPHICS::USE_PARTICLE_FX_ASSET(static_cast<int>(dictionary));
    return vh::invoke<int>(0xECCBF9DEA3198DF7ull, static_cast<int>(effect),
        ped, offset, Vector3{}, scale, FALSE, FALSE, FALSE, FALSE, 0) != 0;
}

inline bool collision_burst(Vector3 location, unsigned stage, float scale) {
    // ped_impact::tick validates the held NPC on the script thread before
    // calling burst. Attached starts need a local offset, not a world point.
    const Entity ped = rail::run.held;
    if (!ped.valid() || GetTickCount64() - rail::run.beat > 550) return false;
    auto offset = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(ped, location);
    const float r2 = offset.x*offset.x + offset.y*offset.y + offset.z*offset.z;
    if (!(r2 > 0.0025f && r2 <= 2.2f*2.2f)) {
        // Bone lookup sometimes returns the body origin. Keep the effect
        // near the surface instead of burying it inside the model.
        constexpr Vector3 surface[] = {
            {-0.31f,0.10f,0.12f}, {0.31f,0.10f,0.12f}, {0,0.18f,0.30f},
            {-0.24f,0.08f,0.38f}, {0.24f,0.08f,0.38f}, {0,0.18f,0.16f},
            {0,0.12f,0.65f}, {0,0.20f,0.30f}
        };
        offset = surface[stage-1];
    }
    if (on_ped(core, car_hit, ped, offset, scale)) return true;
    if (STREAMING::HAS_NAMED_PTFX_ASSET_LOADED(code_core)) {
        if (on_ped(code_core, ped_hit, ped, offset, scale)) return true;
    } else {
        STREAMING::REQUEST_NAMED_PTFX_ASSET(code_core);
    }
    // Use the surface point for the final world-space splash too.
    const auto point = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(ped, offset);
    return rail::distance(point, location) < 2.5f && once(splash_hit, point, scale);
}

inline unsigned burst(Vector3 location, unsigned stage) {
    if (stage < 1 || stage > 8 || !std::isfinite(location.x) ||
        !std::isfinite(location.y) || !std::isfinite(location.z)) return 0;
    const Effect fx = stages[stage-1];
    const float scale = 1.10f + 0.14f * static_cast<float>(stage);
    // Pair the wound effect with a body-attached collision effect. The latter
    // follows the ragdoll and remains visible when the bone point is inside it.
    unsigned accepted = (once(fx.detail, location, scale) ||
                         once(fx.parent, location, scale) ||
                         once(entry, location, scale)) ? 1u : 0u;
    if (collision_burst(location, stage, scale)) ++accepted;
    return accepted;
}
} // namespace ped_fx
