#pragma once
// Included from press.cpp. Only the two handles returned by spawnVehicle
// belong to this feature. Never manipulate the game's rail network.
namespace rail {
constexpr uint64_t freight=0x9C1EF98E53D915CFull; // Kerosene vehicles.txt, freight
constexpr float impact_speed=67.056f; // 150 mph for each approaching locomotive
constexpr ULONGLONG staging_ms=420, approach_ms=600;
constexpr ULONGLONG free_ms=160, close_begin_ms=1520, closed_ms=2200, squeeze_ms=2700;
constexpr ULONGLONG first_retry_ms=220, retry_interval_ms=225;
constexpr float run_up=impact_speed*0.001f*approach_ms;
constexpr char response[]="jamie.magneto.railstatus";

struct Run {
    Entity held{},requested{},target{};
    ULONGLONG beat=0,queued=0,started=0,cooldown=0;
    std::array<Vehicle,2> engines{};
    Vector3 centre{},side{},mid{};
    Bounds body{};
    std::array<float,2> nose{},panel{},closest{};
    float vertical=0,health=0,deform=0;
    ULONGLONG strike=0;
    bool measured=false,retry=false,met=false,rolling=false,parts=false;
    ULONGLONG last_pass=0;
    unsigned passes=0,kicks=0,braced=0;
    int fixed=-1;
    std::array<float,2> peak{};
    float minimum_gap=1000.0f;
    unsigned contacts=0,attempts=0;
    bool retiring=false;
} run;

void notify(const char* value) {
    char message[40];
    std::snprintf(message,sizeof(message),"\"%s\"",value);
    eventEmit(response,message);
}
bool read_key(const char* json,Entity& car) {
    if (!json || std::strlen(json)!=35 || json[0]!='"' || json[17]!=',' || json[34]!='"') return false;
    for (int i=1;i<34;++i) if (i!=17 && !std::strchr("0123456789abcdefABCDEF",json[i])) return false;
    return sscanf_s(json+1,"%16llx,%16llx",&car.a,&car.b)==2 && car.valid();
}
void on_held(const char*,const char* json,void*) {
    Entity car{};
    if (!read_key(json,car)) return;
    run.held=car;
    run.beat=GetTickCount64();
}
void on_request(const char*,const char* json,void*) {
    if (json && std::strcmp(json,"\"off\"")==0) {
        run.requested={};
        return;
    }
    Entity car{};
    if (!read_key(json,car) || run.target.valid() || run.requested.valid()) return;
    run.requested=car;
    run.queued=GetTickCount64();
}
bool still_held(ULONGLONG now) {
    const auto car=run.target;
    if (car!=run.requested || car!=run.held || !car.valid() ||
        now-run.beat>550 || now-run.queued>5500 || !exists(car) || !ENTITY::IS_ENTITY_A_VEHICLE(car))
        return false;
    const auto player=PLAYER::PLAYER_PED_ID();
    if (!exists(player) || PED::GET_VEHICLE_PED_IS_USING(player,FALSE)==car) return false;
    const auto p=ENTITY::GET_ENTITY_COORDS(player,TRUE);
    const auto v=ENTITY::GET_ENTITY_COORDS(car,TRUE);
    const float d2=(v.x-p.x)*(v.x-p.x)+(v.y-p.y)*(v.y-p.y);
    return d2>=6*6 && d2<80*80;
}

void remove_pair(bool unload=false) {
    bool waiting=false;
    for (auto& engine:run.engines) {
        if (!exists(engine)) { engine={}; continue; }
        ENTITY::SET_ENTITY_COLLISION(engine,FALSE,FALSE,FALSE);
        ENTITY::SET_ENTITY_VELOCITY(engine,{});
        ENTITY::SET_ENTITY_VISIBLE(engine,FALSE);
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(engine,TRUE,FALSE);
        Entity ref=engine;
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ref));
        if (!exists(engine)) { engine={}; continue; }
        if (unload || run.attempts>=7) {
            ref=engine;
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
            engine={};
            logLine("MagnetoPress: disabled locomotive released to game after deferred deletion");
        } else waiting=true;
    }
    ++run.attempts;
    run.retiring=waiting;
}
void finish(const char* outcome) {
    run.requested=run.target={};
    run.started=0;
    run.attempts=0;
    remove_pair();
    notify(outcome);
}
Vector3 heading_axis(Vector3 origin,Vector3 player) {
    const float dx=origin.x-player.x,dy=origin.y-player.y;
    const float r=std::hypot(dx,dy);
    return r>0.01f ? Vector3{dy/r,-dx/r,0} : Vector3{1,0,0};
}
float sign_for(int i) { return i ? -1.0f : 1.0f; }
Vector3 along(Vector3 origin,float offset) {
    return {origin.x+run.side.x*offset,origin.y+run.side.y*offset,origin.z};
}
float distance(Vector3 a,Vector3 b) {
    return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z);
}
Vector3 position(int i,float gap) {
    const float offset=sign_for(i)*(run.nose[i]+run.panel[i]+gap);
    return {run.centre.x+run.side.x*offset,run.centre.y+run.side.y*offset,run.centre.z-run.vertical};
}
float yaw(int i) {
    const float sign=i ? 1.0f : -1.0f;
    return std::atan2(-sign*run.side.x,sign*run.side.y);
}
void drive(int i,Entity player,float approach) {
    const auto engine=run.engines[i];
    const float speed=-sign_for(i)*approach;
    ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(engine,player,TRUE);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(engine,{});
    ENTITY::SET_ENTITY_VELOCITY(engine,{run.side.x*speed,run.side.y*speed,0});
}
void place(int i,float gap) {
    const auto engine=run.engines[i];
    ENTITY::SET_ENTITY_ROTATION(engine,{0,0,yaw(i)},2,TRUE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(engine,position(i,gap),TRUE,TRUE,FALSE,-1.0f);
}

// Measure only the requested collider. An obstruction, a failed probe or
// an unrelated vehicle can never substitute for the held vehicle's panel.
float probe_face(Entity wanted,Vector3 origin,float sign,float extent,float fallback) {
    const Vector3 from=along(origin,sign*(extent+0.8f));
    const int probe=SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(
        from,origin,-1,PLAYER::PLAYER_PED_ID(),7);
    if (probe<=0) return fallback;
    alignas(16) uint64_t hit[2]{},end[2]{},normal[2]{},entity[2]{};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull,probe,hit,end,normal,entity,FALSE)!=2 ||
        !(hit[0]&255) || Entity{entity[0],entity[1]}!=wanted) return fallback;
    Vector3 point{};
    std::memcpy(&point,end,sizeof(point));
    const float d=sign*((point.x-origin.x)*run.side.x+(point.y-origin.y)*run.side.y);
    if (!(d>=0.18f && d<=extent+0.6f) || distance(point,along(origin,sign*d))>0.2f)
        return fallback;
    return d;
}
void measure_faces() {
    // Fallback for an open window or unavailable ray. Intersect the line
    // through the body centre with its oriented box, including tilted cars.
    const auto& b=run.body;
    float span=22.0f;
    auto slab=[&](Vector3 local,float half) {
        const auto world=ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(run.target,local);
        const float proj=std::abs((world.x-run.centre.x)*run.side.x+(world.y-run.centre.y)*run.side.y);
        if (proj>0.001f) span=std::min(span,half/proj);
    };
    const auto m=run.mid;
    slab({m.x+1,m.y,m.z},(b.hi.x-b.lo.x)*0.5f);
    slab({m.x,m.y+1,m.z},(b.hi.y-b.lo.y)*0.5f);
    slab({m.x,m.y,m.z+1},(b.hi.z-b.lo.z)*0.5f);
    if (!(span>0.15f && span<21)) span=1;
    for (int i=0;i<2;++i) {
        run.panel[i]=probe_face(run.target,run.centre,sign_for(i),span,span);
        // The front of a locomotive's visual bounds can be well ahead
        // of the actual collider at the height of the car.
        auto origin=ENTITY::GET_ENTITY_COORDS(run.engines[i],TRUE);
        origin.z=run.centre.z;
        const float n=run.nose[i];
        const float measured=probe_face(run.engines[i],origin,-sign_for(i),n,n);
        if (measured>=n*0.55f) run.nose[i]=measured;
    }
    run.measured=true;
    char msg[180];
    std::snprintf(msg,sizeof(msg),
        "MagnetoPress: rail aim, nose %.2f/%.2f m, panels %.2f/%.2f m, centre (%.2f, %.2f, %.2f)",
        run.nose[0],run.nose[1],run.panel[0],run.panel[1],run.centre.x,run.centre.y,run.centre.z);
    logLine(msg);
}

void launch(ULONGLONG now) {
    if (now<run.cooldown) { run.requested={}; notify("busy"); return; }
    run.target=run.requested;
    if (!still_held(now)) { finish("cancelled"); return; }
    int count=0,limit=0;
    if (scriptSpawnCount(VH_WORLD_VEHICLES,&count,&limit) && count+2>limit) {
        logLine("MagnetoPress: two free vehicle slots needed for locomotives");
        finish("failed"); return;
    }
    run.cooldown=now+4000;
    run.contacts=0;
    run.met=false;
    run.minimum_gap=1000.0f;
    run.passes=run.kicks=run.braced=0;
    run.fixed=-1;
    run.last_pass=0;
    run.peak={};
    run.rolling=run.parts=false;
    run.strike=0;
    run.measured=run.retry=false;
    run.closest.fill(1000.0f);
    request={};
    if (rig.car.valid()) release_car(now);
    notify("loading");
    run.centre=ENTITY::GET_ENTITY_COORDS(run.target,TRUE);
    run.side=heading_axis(run.centre,ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(),TRUE));
    run.nose.fill(12.0f);
    run.panel.fill(0);
    run.vertical=0;
    for (int i=0;i<2;++i) {
        auto& engine=run.engines[i];
        // The helper yields during streaming. The target may have been
        // dropped or thrown while this script was waiting for the model.
        const bool made=spawnVehicle(freight,position(i,run_up),yaw(i),&engine)!=FALSE;
        if (engine==run.target || (i && engine==run.engines[0]) ||
            engine==PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(),FALSE)) engine={};
        if (!made || !exists(engine)) {
            logLine("MagnetoPress: freight locomotive spawn failed");
            finish("failed"); return;
        }
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(engine,TRUE,FALSE);
        ENTITY::SET_ENTITY_VISIBLE(engine,FALSE);
        ENTITY::SET_ENTITY_COLLISION(engine,FALSE,FALSE,FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(engine,TRUE);
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(engine,TRUE);
        if (!still_held(GetTickCount64())) { finish("cancelled"); return; }
    }
    if (!exists(run.engines[0])) { finish("failed"); return; }
    const Bounds loco=dimensions(run.engines[0]);
    run.body=dimensions(run.target);
    const auto& body=run.body;
    run.nose.fill(loco.hi.y>=3 && loco.hi.y<26 ? loco.hi.y : 10);
    run.vertical=loco.lo.z+(loco.hi.z-loco.lo.z)*0.33f;
    run.mid={(body.lo.x+body.hi.x)*0.5f,(body.lo.y+body.hi.y)*0.5f,(body.lo.z+body.hi.z)*0.5f};
    run.centre=ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(run.target,run.mid);
    if (!(distance(run.centre,ENTITY::GET_ENTITY_COORDS(run.target,TRUE))<22)) {
        finish("failed"); return;
    }
    const auto player=PLAYER::PLAYER_PED_ID();
    run.side=heading_axis(run.centre,ENTITY::GET_ENTITY_COORDS(player,TRUE));
    run.health=VEHICLE::GET_VEHICLE_BODY_HEALTH(run.target);
    run.deform=VEHICLE::_0x67DBA2EBEC606795(run.target);
    for (int i=0;i<2;++i) {
        const auto engine=run.engines[i];
        place(i,run_up);
        ENTITY::SET_ENTITY_VISIBLE(engine,TRUE);
        ENTITY::SET_ENTITY_DYNAMIC(engine,TRUE);
        VEHICLE::SET_VEHICLE_ACT_AS_IF_HIGH_SPEED_FOR_FRAG_SMASHING(engine,TRUE);
        ENTITY::SET_ENTITY_HAS_GRAVITY(engine,FALSE);
        ENTITY::SET_ENTITY_MAX_SPEED(engine,impact_speed+1.0f);
        ENTITY::FREEZE_ENTITY_POSITION(engine,TRUE);
        ENTITY::SET_ENTITY_COLLISION(engine,TRUE,TRUE,FALSE);
        drive(i,player,0);
    }
    run.started=GetTickCount64();
    notify("incoming");
    logLine("MagnetoPress: staged two freight locomotives for 150 mph approach");
}

float nose_depth(int i,Vector3 point) {
    return sign_for(i)*((point.x-run.centre.x)*run.side.x+(point.y-run.centre.y)*run.side.y);
}
Vector3 sample(int i) {
    const auto engine=run.engines[i];
    const auto point=ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(engine,{0,run.nose[i],run.vertical});
    const auto panel=along(run.centre,sign_for(i)*run.panel[i]);
    const float gap=distance(point,panel);
    const auto forward=ENTITY::GET_ENTITY_FORWARD_VECTOR(engine);
    const float facing=-sign_for(i)*(forward.x*run.side.x+forward.y*run.side.y);
    if (std::isfinite(gap)) run.closest[i]=std::min(run.closest[i],gap);
    const float depth=nose_depth(i,point);
    const float off_axis=distance(point,along(run.centre,sign_for(i)*depth));
    if (depth>=-0.05f && depth<=run.panel[i]+0.65f && off_axis<=0.65f && facing>0.95f) {
        if (gap<=0.60f) run.braced|=1u<<i;
        if (ENTITY::IS_ENTITY_TOUCHING_ENTITY(run.target,engine)) run.contacts|=1u<<i;
    }
    return point;
}
void sample_pair() {
    run.braced=0;
    const auto a=sample(0);
    const auto b=sample(1);
    const float gap=distance(a,b);
    const float order=(a.x-b.x)*run.side.x+(a.y-b.y)*run.side.y;
    if (!(order>=-0.05f && nose_depth(0,a)>=-0.05f && nose_depth(1,b)>=-0.05f && std::isfinite(gap))) return;
    run.minimum_gap=std::min(run.minimum_gap,gap);
    if (run.met || gap>0.18f || distance(a,run.centre)>0.32f || distance(b,run.centre)>0.32f) return;
    for (int i=0;i<2;++i) {
        const auto dir=ENTITY::GET_ENTITY_FORWARD_VECTOR(run.engines[i]);
        if (-sign_for(i)*(dir.x*run.side.x+dir.y*run.side.y)<0.98f) return;
    }
    if (ENTITY::IS_ENTITY_TOUCHING_ENTITY(run.engines[0],run.engines[1])) run.met=true;
}
float initial_depth(int i) {
    return std::min(0.36f,run.panel[i]*0.40f);
}
void close_press(ULONGLONG elapsed,Entity player) {
    // After the two high-speed impacts, close both jaws to exactly the
    // same world point. Measure each advance from its own panel so even
    // an asymmetric bus stays centred. Do not drive a nose past the car.
    const float t=std::min(1.0f,static_cast<float>(elapsed-close_begin_ms)/(closed_ms-close_begin_ms));
    const float remaining=(1-t)*(1-t)*(1+2*t);
    for (int i=0;i<2;++i) {
        const float room=(run.panel[i]-initial_depth(i))*remaining;
        const float gap=room-run.panel[i];
        const auto engine=run.engines[i];
        const auto actual=ENTITY::GET_ENTITY_COORDS(engine,TRUE);
        const auto forward=ENTITY::GET_ENTITY_FORWARD_VECTOR(engine);
        if (distance(actual,position(i,gap))>0.0005f ||
            -sign_for(i)*(forward.x*run.side.x+forward.y*run.side.y)<0.99999f)
            place(i,gap);
        drive(i,player,std::min(6.0f,room*6.0f));
    }
}
void ram(Entity player,float clearance) {
    for (int i=0;i<2;++i) {
        const auto engine=run.engines[i];
        place(i,clearance);
        ENTITY::FREEZE_ENTITY_POSITION(engine,FALSE);
        ENTITY::SET_ENTITY_COLLISION(engine,TRUE,TRUE,FALSE);
        PHYSICS::ACTIVATE_PHYSICS(engine);
        drive(i,player,impact_speed);
    }
}

// Record the game's actual motion before any corrections. A velocity request
// can be ignored on an off-track engine, even when its nose touches the car.
void measure_speed() {
    for (int i=0;i<2;++i) {
        const float speed=ENTITY::GET_ENTITY_SPEED(run.engines[i]);
        if (std::isfinite(speed)) run.peak[i]=std::max(run.peak[i],speed);
    }
}
void alternate_impact(Entity player) {
    // After a two-sided strike, brace one train and let the car itself
    // carry momentum into it. Lua owns car velocity, including the catch.
    const int hitter=(run.passes-2)%2;
    const int brace=1-hitter;
    const auto stop=run.engines[brace];
    place(brace,0.045f);
    drive(brace,player,0);
    ENTITY::FREEZE_ENTITY_POSITION(stop,TRUE);
    run.fixed=brace;
    place(hitter,1.0f);
    ENTITY::FREEZE_ENTITY_POSITION(run.engines[hitter],FALSE);
    PHYSICS::ACTIVATE_PHYSICS(run.engines[hitter]);
    drive(hitter,player,impact_speed);
    if (run.contacts!=3 || !(run.braced & (1u<<brace))) return;
    char packet[104];
    std::snprintf(packet,sizeof(packet),"\"%016llx,%016llx,%u,%.6f,%.6f\"",
                  run.target.a,run.target.b,run.passes,
                  sign_for(brace)*run.side.x,sign_for(brace)*run.side.y);
    if (eventEmit("jamie.magneto.railkick",packet)) ++run.kicks;
}
void release_brace() {
    if (run.fixed<0) return;
    const auto stop=run.engines[run.fixed];
    run.fixed=-1;
    ENTITY::FREEZE_ENTITY_POSITION(stop,FALSE);
    PHYSICS::ACTIVATE_PHYSICS(stop);
}
void crush_parts() {
    // Only the selected vehicle after two confirmed, aligned impacts.
    // Use real breakable components. No body-health or engine-health edits.
    if (run.parts || run.contacts!=3) return;
    run.parts=true;
    const auto car=run.target;
    if (VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS(car)<2) return;
    for (int i=0;i<2;++i) {
        if (VEHICLE::IS_VEHICLE_WINDOW_INTACT(car,i))
            vh::invoke<void>(0x6E20D1C36CF323AEull,car,i); // SMASH_VEHICLE_WINDOW
        if (!VEHICLE::_IS_VEHICLE_DOOR_BROKEN(car,i)) {
            VEHICLE::SET_DOOR_ALLOWED_TO_BE_BROKEN_OFF(car,i,TRUE);
            VEHICLE::SET_VEHICLE_DOOR_BROKEN(car,i,FALSE); // detach, keep debris
        }
    }
}
void tick(ULONGLONG now) {
    if (run.retiring) { remove_pair(); return; }
    if (!run.target.valid()) {
        if (run.requested.valid()) launch(now);
        return;
    }
    if (!still_held(now)) { finish("cancelled"); return; }
    const auto player=PLAYER::PLAYER_PED_ID();
    const ULONGLONG elapsed=now-run.started;
    if (!exists(run.engines[0]) || !exists(run.engines[1])) { finish("failed"); return; }
    const auto centre=ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(run.target,run.mid);
    if (!(distance(centre,run.centre)<5.0f)) { finish("cancelled"); return; }
    run.centre=centre;
    if (!run.measured && elapsed>=200) measure_faces();
    if (elapsed<staging_ms) {
        for (int i=0;i<2;++i) {
            place(i,run_up);
            drive(i,player,0);
        }
        return;
    }
    constexpr auto arrive=staging_ms+approach_ms;
    if (elapsed<arrive-free_ms) {
        const float gap=impact_speed*0.001f*static_cast<float>(arrive-elapsed);
        for (int i=0;i<2;++i) {
            ENTITY::SET_ENTITY_COLLISION(run.engines[i],FALSE,TRUE,FALSE);
            place(i,gap);
        }
        return;
    }
    // The last ~10.7 m are a physical run-up. Never teleport a moving
    // locomotive back to a nominal contact point after a real hit.
    if (!run.strike) {
        if (run.rolling) {
            measure_speed();
            sample_pair();
        }
        if (elapsed<arrive && !run.contacts) {
            if (!run.rolling) {
                run.rolling=true;
                ram(player,impact_speed*0.001f*static_cast<float>(arrive-elapsed));
            } else {
                for (int i=0;i<2;++i) drive(i,player,impact_speed);
            }
            return;
        }
        run.strike=now;
        notify("strike");
        // Low frame rates, a pole or an off-track constraint may have
        // prevented one or both engines reaching the target.
        if (!run.contacts) ram(player,0.18f);
        else for (int i=0;i<2;++i) drive(i,player,impact_speed);
        return;
    }
    const ULONGLONG contact_ms=now-run.strike;
    sample_pair();
    if (contact_ms>=squeeze_ms) {
        const float health=VEHICLE::GET_VEHICLE_BODY_HEALTH(run.target);
        const float deform=VEHICLE::_0x67DBA2EBEC606795(run.target);
        char message[340];
        std::snprintf(message,sizeof(message),
            "MagnetoPress: rail nose contacts %u/2, closest %.2f/%.2f m, nose gap %.3f m, trains touched %s, approach %.1f/%.1f m/s, retries %u, kicks %u, held body %.3f -> %.3f, deformation %.4f -> %.4f",
            (run.contacts&1u)+(run.contacts>>1),run.closest[0],run.closest[1],run.minimum_gap,
            run.met ? "yes" : "no",run.peak[0],run.peak[1],run.passes,run.kicks,
            run.health,health,run.deform,deform);
        logLine(message);
        finish(run.contacts==3 ? (run.met ? "closed" : "hit") : (run.contacts ? "partial" : "miss"));
        return;
    }
    if (contact_ms>=close_begin_ms) {
        release_brace();
        crush_parts();
        close_press(contact_ms,player);
        return;
    }
    // A two-sided touch is not a measurement of deformation. On the test
    // car the first hit only moved normalized body health from .995 to .994.
    // Space follow-ups from the last real pass so slow frames can't pile up
    // multiple launches or skip a narrow window. Leave time for the catch.
    if (run.passes<5 && contact_ms+130<close_begin_ms &&
        contact_ms>=(run.retry ? run.last_pass+retry_interval_ms : first_retry_ms)) {
        const auto health=VEHICLE::GET_VEHICLE_BODY_HEALTH(run.target);
        if (run.contacts!=3 || (run.health-health<0.55f && !(run.health>=0.15f && health<0.10f))) {
            release_brace();
            run.retry=true;
            ++run.passes;
            run.last_pass=contact_ms;
            if (run.passes==1) ram(player,0.85f);
            else alternate_impact(player);
            return;
        }
    }
    // Don't move a braced contact under the vehicle while Lua is giving
    // the target its one-frame impulse. Correct runaway engines promptly.
    const auto age=contact_ms-run.last_pass;
    if (run.passes>=2 && age<90 &&
        distance(ENTITY::GET_ENTITY_COORDS(run.engines[0],TRUE),position(0,0))<1.8f &&
        distance(ENTITY::GET_ENTITY_COORDS(run.engines[1],TRUE),position(1,0))<1.8f) return;
    release_brace();
    const float fraction=static_cast<float>(contact_ms)/close_begin_ms;
    for (int i=0;i<2;++i) {
        const float squeeze=initial_depth(i)*fraction;
        const auto engine=run.engines[i];
        const auto actual=ENTITY::GET_ENTITY_COORDS(engine,TRUE);
        const auto dir=ENTITY::GET_ENTITY_FORWARD_VECTOR(engine);
        if (distance(actual,position(i,-squeeze))>0.12f ||
            -sign_for(i)*(dir.x*run.side.x+dir.y*run.side.y)<0.99f)
            place(i,-squeeze);
        drive(i,player,run.contacts&(1u<<i) ? 3.0f : 8.0f);
    }
}
void shutdown() {
    remove_pair(true);
    run={};
}
} // namespace rail
