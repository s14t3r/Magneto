#pragma once
// One pending update for one held NPC. Call game natives on the script
// thread only, never in an event callback or a background worker.
namespace ped_impact {
struct Request {
    Entity ped{};
    unsigned stage=0;
    ULONGLONG sent=0;
} pending;
Entity last{};
unsigned progress=0,bursts=0;
int64_t cuts=0;
void on_request(const char*,const char* json,void*) {
    if (!json) return;
    if (!std::strcmp(json,"\"off\"")) {
        pending={};
        last={};
        progress=bursts=0;
        cuts=0;
        return;
    }
    if (std::strlen(json)!=37 || json[34]!=',' || json[35]<'0' || json[35]>'8' || json[36]!='"') return;
    char key[36]{};
    std::memcpy(key,json,34);
    key[34]='"';
    Entity ped{};
    if (!rail::read_key(key,ped)) return;
    pending={ped,static_cast<unsigned>(json[35]-'0'),GetTickCount64()};
}
void tick(ULONGLONG now) {
    ped_damage::update(now);
    if (!pending.ped.valid()) return;
    const auto job=pending;
    pending={};
    const auto ped=job.ped;
    const auto player=PLAYER::PLAYER_PED_ID();
    if (now-job.sent>350 || ped!=rail::run.held || now-rail::run.beat>550 ||
        !exists(player) || player==ped || !exists(ped) || !ENTITY::IS_ENTITY_A_PED(ped) ||
        ENTITY::IS_ENTITY_A_MISSION_ENTITY(ped) || ENTITY::IS_ENTITY_DEAD(ped) ||
        ENTITY::IS_ENTITY_ATTACHED(ped) || !PED::IS_PED_HUMAN(ped) || PED::IS_PED_A_PLAYER(ped) ||
        PED::IS_PED_IN_ANY_VEHICLE(ped,TRUE,TRUE,TRUE)) return;
    const auto origin=ENTITY::GET_ENTITY_COORDS(ped,TRUE);
    if (!(rail::distance(origin,ENTITY::GET_ENTITY_COORDS(player,TRUE))<=75.0f)) return;
    if (ped_damage::protected_ped(ped)) {
        eventEmit("jamie.magneto.pedresult","\"protected\"");
        return;
    }
    if (ped!=last || !job.stage) {
        last=ped;
        progress=bursts=0;
        cuts=0;
        ped_fx::warmup();
    }
    if (job.stage<=progress) return;
    const unsigned prior=progress;
    progress=job.stage;
    // Stage events may skip under load. Catch up each leg once before the
    // finishing stage, and never ask the game to kill during these cuts.
    for (unsigned threshold : {4u,6u}) {
        if (prior>=threshold || progress<threshold) continue;
        const bool left=threshold==4;
        const auto result=ped_damage::cut_leg(ped,player,left,origin);
        if (result>0) cuts|=result;
        char line[128];
        std::snprintf(line,sizeof(line),"MagnetoPress: %s leg cut at stage %u, result %lld",
                      left ? "left" : "right",threshold,static_cast<long long>(result));
        logLine(line);
    }
    constexpr const char* points[]={"SKEL_L_Forearm","SKEL_R_Forearm","SKEL_Spine2","SKEL_L_Calf",
                                    "SKEL_R_UpperArm","SKEL_R_Calf","SKEL_Head","SKEL_Spine2"};
    Vector3 at{};
    const bool located=ped_damage::point(ped,points[progress-1],at) && rail::distance(at,origin)<2.2f;
    if (!located) at=origin;
    bursts+=ped_fx::burst(at,progress);
    if (progress!=8) return;
    const auto finish_mask=ped_damage::finish(ped,player,at);
    const auto mask=finish_mask>0 ? (cuts|finish_mask) : (cuts ? cuts : finish_mask);
    char line[160];
    std::snprintf(line,sizeof(line),
        "MagnetoPress: ped finish, %u blood effects accepted, %s, dismemberment result %lld",
        bursts,located ? "bone located" : "used entity centre",static_cast<long long>(mask));
    logLine(line);
    eventEmit("jamie.magneto.pedresult",mask>0 ? "\"accepted\"" : (mask<0 ? "\"unavailable\"" : "\"declined\""));
}
}
