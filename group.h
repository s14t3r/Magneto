#pragma once
// Included after rail.h in press.cpp. Group mode only drives ambient vehicles.
// The game retains ownership, gravity, collision and responsibility for damage.
namespace group {
constexpr int limit=32;
constexpr float staging=4.0f;
constexpr ULONGLONG heartbeat_ms=450, interval_ms=250;

struct Command {
    bool enabled=false, crush=false;
    int height=5, radius=30, deform=1;
    ULONGLONG beat=0;
} command;
struct Car {
    Entity car{};
    Vector3 anchor{}, centre{}, axis{}, pos{};
    float scale=1, stand_off=staging;
    bool boosted=false;
};
struct Cluster {
    int members[3]{}, size=0;
    ULONGLONG ram_until=0, next_ram=0;
};
struct State {
    std::array<Car,limit> cars{};
    std::array<Cluster,limit/2> clusters{};
    int count=0, pairs=0, cursor=0, radius=0, height=0;
    unsigned pulses=0;
    ULONGLONG next_scan=0, next_status=0;
    bool running=false, crushing=false;
} run;

bool active() { return command.enabled || run.running; }
void on_request(const char*,const char* json,void*) {
    if (!json) return;
    if (!std::strcmp(json,"\"off\"")) { command={}; return; }
    const bool crush=!std::strncmp(json,"\"crush,",7);
    if (!crush && std::strncmp(json,"\"lift,",6)) return;
    const char* p=json+(crush ? 7 : 6);
    // Only decimal fields. Reject partial, oversized and trailing values.
    auto field=[&](char delimiter) {
        int n=0;
        if (*p<'0' || *p>'9') return -1;
        do {
            n=n*10+(*p++-'0');
            if (n>64) return -1;
        } while (*p>='0' && *p<='9');
        if (*p!=delimiter) return -1;
        ++p;
        return n;
    };
    const int h=field(',');
    if (h!=3 && h!=5 && h!=8) return;
    const int r=field(',');
    if (r<15 || r>60) return;
    const int d=field('"');
    if (d<1 || *p) return;
    command={true,crush,h,r,d,GetTickCount64()};
}
void publish() {
    char handles[limit*32+3]={'"'}, count[8];
    for (int i=0;i<run.count;++i) {
        const auto car=run.cars[i].car;
        std::snprintf(handles+1+32*i,33,"%016llx%016llx",car.a,car.b);
    }
    handles[1+32*run.count]='"';
    std::snprintf(count,sizeof(count),"\"%d\"",run.count);
    eventEmit("jamie.magneto.groupholds",handles);
    eventEmit("jamie.magneto.groupstatus",count);
}
void pressure(Car& c,bool on) {
    const float scale=on ? static_cast<float>(command.deform) : 1.0f;
    if (c.boosted!=on) {
        if (on) {
            VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(c.car,TRUE);
            VEHICLE::_0xDD0FC4180A6C4582(c.car,FALSE);
            VEHICLE::SET_VEHICLE_CAN_BREAK(c.car,TRUE);
            PHYSICS::SET_DISABLE_FRAG_DAMAGE(c.car,FALSE);
        }
        VEHICLE::SET_VEHICLE_ACT_AS_IF_HIGH_SPEED_FOR_FRAG_SMASHING(c.car,on);
        c.boosted=on;
    }
    if (scale!=c.scale) {
        VEHICLE::_0x900563B76B45FEF7(c.car,scale);
        c.scale=scale;
    }
}
void release(Car& c,bool brake) {
    if (!exists(c.car) || !ENTITY::IS_ENTITY_A_VEHICLE(c.car)) return;
    pressure(c,false);
    if (brake) ENTITY::SET_ENTITY_VELOCITY(c.car,{});
}
void shutdown() {
    const bool report=active();
    if (run.running) {
        char msg[116];
        std::snprintf(msg,sizeof(msg),"MagnetoPress: group released %d vehicles after %u collision passes",run.count,run.pulses);
        logLine(msg);
    }
    for (int i=0;i<run.count;++i) release(run.cars[i],true);
    run={};
    command={};
    if (report) publish();
}
float planar2(Vector3 a,Vector3 b) {
    const float x=a.x-b.x,y=a.y-b.y;
    return x*x+y*y;
}
bool eligible(Entity car,Entity player,Entity own) {
    // Deliberately don't test IS_ENTITY_DEAD or driveability on wrecks.
    return car!=player && car!=own && exists(car) && ENTITY::IS_ENTITY_A_VEHICLE(car) &&
        !ENTITY::IS_ENTITY_A_MISSION_ENTITY(car) && !ENTITY::IS_ENTITY_ATTACHED(car) &&
        !ENTITY::GET_ENTITY_COLLISION_DISABLED(car);
}
int index_of(Entity car) {
    for (int i=0;i<run.count;++i) if (run.cars[i].car==car) return i;
    return -1;
}
void remove(int i,bool brake) {
    release(run.cars[i],brake);
    for (int j=i+1;j<run.count;++j) run.cars[j-1]=run.cars[j];
    run.cars[--run.count]={};
}

// Retain the lifted set between scans. A temporary failed or incomplete
// spatial query must not release a car in midair or reset an impact cycle.
bool scan(Entity player,Entity own,Vector3 origin,float radius) {
    const int set=ITEMSET::CREATE_ITEMSET(TRUE);
    if (!set) return false;
    bool changed=false;
    if (ITEMSET::IS_ITEMSET_VALID(set) &&
        ENTITY::_GET_ENTITIES_NEAR_POINT(origin,std::hypot(radius,10.0f),set,VH_WORLD_VEHICLES+1)>=0) {
        // Select before waking anything. A busy street can contain many more
        // cars than the cap, and a displaced candidate must not be braked.
        struct Pick { Entity car; Vector3 pos; float score; };
        std::array<Pick,limit> picks{};
        int count=run.count;
        for (int i=0;i<count;++i) {
            const auto& c=run.cars[i];
            picks[i]={c.car,c.anchor,planar2(c.anchor,origin)};
        }
        auto selected=[&](Entity car) {
            for (int j=0;j<count;++j) if (picks[j].car==car) return true;
            return false;
        };
        const int items=ITEMSET::GET_ITEMSET_SIZE(set);
        const int n=items>0 && items<=4096 ? std::min(items,384) : 0;
        const int start=items>n && n ? run.cursor%items : 0;
        for (int i=0;i<n;++i) {
            const int item=ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET((start+i)%items,set);
            const auto car=MISC::_GET_ENTITY_FROM_ITEM(item);
            if (!car.valid() || selected(car) || index_of(car)>=0 || !eligible(car,player,own)) continue;
            const auto p=ENTITY::GET_ENTITY_COORDS(car,TRUE);
            const float d2=planar2(p,origin);
            if (!(d2<=radius*radius && std::abs(p.z-origin.z)<=10)) continue;
            const auto model=vh::invoke<uint64_t>(model_native,car);
            if (model && vh::invoke<BOOL>(0x3E120E8B03F73707ull,model)) continue; // train
            int slot=count;
            if (count==limit) {
                slot=0;
                for (int j=1;j<count;++j)
                    if (picks[j].score>picks[slot].score) slot=j;
                if (d2>=picks[slot].score) continue;
            } else ++count;
            picks[slot]={car,p,d2};
        }
        for (int i=run.count-1;i>=0;--i) {
            if (!selected(run.cars[i].car)) {
                remove(i,true);
                changed=true;
            }
        }
        for (int i=0;i<count;++i) {
            const auto car=picks[i].car;
            if (index_of(car)>=0) continue;
            auto& c=run.cars[run.count++];
            c.car=car;
            c.anchor=c.centre=c.pos=picks[i].pos;
            // Long buses have to separate farther than sedans to build
            // speed on the next pass. Read dimensions once on admission.
            const auto body=dimensions(car);
            c.stand_off=std::clamp(std::max(body.hi.y,-body.lo.y)+1.1f,staging,9.5f);
            PHYSICS::ACTIVATE_PHYSICS(car);
            // A tornado may have previously boosted this car's scale.
            VEHICLE::_0x900563B76B45FEF7(car,1.0f);
            changed=true;
        }
        run.cursor=items>n && n ? (start+n)%items : 0;
    }
    ITEMSET::DESTROY_ITEMSET(set);
    return changed;
}

// Group by pickup positions, never by live positions during the collision.
// Multiple identical scans and R1 heartbeats leave the pairings untouched.
void arrange() {
    run.pairs=0;
    bool taken[limit]{};
    for (int i=0;i<run.count;++i) {
        if (taken[i]) continue;
        int mate=-1;
        float best=1e9f;
        const auto a=run.cars[i].anchor;
        for (int j=i+1;j<run.count;++j) {
            if (taken[j]) continue;
            const float d2=planar2(a,run.cars[j].anchor);
            if (d2<best) { best=d2; mate=j; }
        }
        if (mate<0) {
            if (!run.pairs) return;
            int closest=0;
            for (int j=0;j<run.pairs;++j) {
                const float d2=planar2(a,run.cars[run.clusters[j].members[0]].centre);
                if (d2<best) { best=d2; closest=j; }
            }
            auto& triple=run.clusters[closest];
            triple.members[2]=i;
            triple.size=3;
            auto& first=run.cars[triple.members[0]];
            auto& second=run.cars[triple.members[1]];
            auto& third=run.cars[i];
            const auto m=first.centre;
            first.centre=second.centre=third.centre=
                {(2*m.x+a.x)/3,(2*m.y+a.y)/3,std::max(m.z,a.z)};
            // Three directions 120 degrees apart, with the third car on
            // whichever side of the original pair it was picked up.
            const auto u=first.axis;
            const float sign=(a.y-m.y)*u.x-(a.x-m.x)*u.y<0 ? -1.0f : 1.0f;
            const Vector3 v{-sign*u.y,sign*u.x,0};
            first.axis={0.8660254f*u.x-0.5f*v.x,0.8660254f*u.y-0.5f*v.y,0};
            second.axis={-0.8660254f*u.x-0.5f*v.x,-0.8660254f*u.y-0.5f*v.y,0};
            third.axis=v;
            return;
        }
        taken[mate]=true;
        run.clusters[run.pairs++]={{i,mate,0},2};
        auto& first=run.cars[i];
        auto& second=run.cars[mate];
        const auto b=second.anchor;
        first.centre=second.centre={(a.x+b.x)*0.5f,(a.y+b.y)*0.5f,std::max(a.z,b.z)};
        const float d=std::sqrt(best);
        first.axis=d>0.01f ? Vector3{(a.x-b.x)/d,(a.y-b.y)/d,0} : Vector3{1,0,0};
        second.axis={-first.axis.x,-first.axis.y,0};
    }
}

Vector3 staging_point(const Car& c) {
    return {c.centre.x+c.axis.x*c.stand_off,c.centre.y+c.axis.y*c.stand_off,
            c.centre.z+static_cast<float>(command.height)};
}
void move(const Car& c,Vector3 target,bool ram) {
    const float dx=target.x-c.pos.x,dy=target.y-c.pos.y,dz=target.z-c.pos.z;
    // Leave gravity enabled throughout. Use a bounded velocity controller
    // with a small upward bias for a stable hover between physics steps.
    const float vz=std::clamp(dz*7.0f+0.12f,-12.0f,16.0f);
    const float gain=std::min(ram ? 12.0f : 8.0f,
        (ram ? 32.0f : 15.0f)/std::max(0.01f,std::hypot(dx,dy)));
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(c.car,{});
    ENTITY::SET_ENTITY_VELOCITY(c.car,{dx*gain,dy*gain,vz});
}
void press(Cluster& set,ULONGLONG now) {
    bool airborne=true,ready=true;
    for (int i=0;i<set.size;++i) {
        const auto& c=run.cars[set.members[i]];
        const auto goal=staging_point(c);
        if (std::abs(c.pos.z-goal.z)>0.8f) airborne=false;
        if (planar2(c.pos,goal)>0.8f*0.8f) ready=false;
    }
    if (!airborne) set.ram_until=0;
    if (airborne && ready && now>=set.next_ram) {
        ++run.pulses;
        float longest=staging;
        for (int i=0;i<set.size;++i) longest=std::max(longest,run.cars[set.members[i]].stand_off);
        set.ram_until=now+280+static_cast<ULONGLONG>((longest-staging)*1000/32);
        set.next_ram=set.ram_until+360;
    }
    const bool ram=now<set.ram_until;
    for (int i=0;i<set.size;++i) {
        const auto& c=run.cars[set.members[i]];
        auto goal=staging_point(c);
        if (!airborne) { goal.x=c.pos.x; goal.y=c.pos.y; }
        if (ram) {
            // Drive slightly beyond the midpoint. Collision response stays
            // enabled and the vehicle bodies themselves absorb the impact.
            goal.x=c.centre.x-c.axis.x*0.65f;
            goal.y=c.centre.y-c.axis.y*0.65f;
        }
        move(c,goal,ram);
    }
}
void tick(ULONGLONG now) {
    if (!active()) return;
    if (!command.enabled || now-command.beat>heartbeat_ms) { shutdown(); return; }
    const auto player=PLAYER::PLAYER_PED_ID();
    if (!exists(player) || ENTITY::IS_ENTITY_DEAD(player)) { shutdown(); return; }
    const auto own=PED::GET_VEHICLE_PED_IS_USING(player,FALSE);
    const auto origin=ENTITY::GET_ENTITY_COORDS(player,TRUE);
    const float radius=static_cast<float>(command.radius);
    bool changed=false;
    for (int i=0;i<run.count;) {
        auto& c=run.cars[i];
        if (!eligible(c.car,player,own)) {
            remove(i,false);
            changed=true;
            continue;
        }
        c.pos=ENTITY::GET_ENTITY_COORDS(c.car,TRUE);
        if (!(planar2(c.anchor,origin)<=radius*radius &&
              planar2(c.pos,origin)<=(radius+c.stand_off+2)*(radius+c.stand_off+2) &&
              std::abs(c.pos.z-origin.z)<22)) {
            remove(i,true);
            changed=true;
            continue;
        }
        ++i;
    }
    if (now>=run.next_scan || run.radius!=command.radius) {
        changed=scan(player,own,origin,radius) || changed;
        run.next_scan=now+interval_ms;
        run.radius=command.radius;
    }
    if (changed || run.crushing!=command.crush || run.height!=command.height) arrange();
    if (!run.running || run.crushing!=command.crush) {
        char msg[116];
        std::snprintf(msg,sizeof(msg),"MagnetoPress: group %s, %d vehicles within %d m, %d clusters",
                      command.crush ? "crush" : "lift",run.count,run.radius,run.pairs);
        logLine(msg);
    }
    run.running=true;
    run.crushing=command.crush;
    run.height=command.height;
    for (int i=0;i<run.count;++i) {
        auto& c=run.cars[i];
        pressure(c,command.crush);
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(c.car,player,TRUE);
        if (own.valid()) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(c.car,own,TRUE);
        if (!run.crushing || run.count==1) {
            auto goal=c.anchor;
            goal.z+=static_cast<float>(command.height);
            move(c,goal,false);
        }
    }
    if (run.crushing)
        for (int i=0;i<run.pairs;++i) press(run.clusters[i],now);
    if (changed || now>=run.next_status) {
        publish();
        run.next_status=now+interval_ms;
    }
}
} // namespace group
