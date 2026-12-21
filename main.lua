-- Magneto: aim a pistol with L2 to lift a car or pull in a plane. R1 squeezes it, D-pad Down
-- sends two trains and R2 throws the held car in the camera direction.
-- MagnetoPress supplies the physical impacts. Ammo stays in the inventory.

local active = false
local ped_mode, ped_latched = false, false
local group_mode, group_latched = false, false
local radius = vh.store.get("group_radius", 35)
if type(radius) ~= "number" or radius%1~=0 or radius<15 or radius>60 then radius=35 end
local group_ready, group_sent, group_count, group_action = -10000, -10000, 0, nil
local track_aim = vh.store.get("track_aim", true) ~= false
local menu_open = false
local combo_latched = false
local show_settings, settings_latched = false, false
local SETTINGS_TITLE = "Magneto controls"
local target = nil
local anchor = nil
local PRESS_SECONDS = 8.0
local deform_max = vh.store.get("deform_max", 48)
if type(deform_max) ~= "number" or deform_max % 1 ~= 0 or
    deform_max < 1 or deform_max > 64 then deform_max = 48 end
local pressure = 0.0
local last_deform = nil
local last_frame = vh.ticks()
local page_dirty = false
local warned_shot = false
local failed = {}
local aim_result = vh.buffer(16) -- GTA VI Entity handles are 16 bytes.
local ray_result = vh.buffer(16)
local car_key, impulse, start_z
local pending_nonce, pending_ray, pending_plane
local last_aim_request, last_held = -10000, -10000
local RAY_MAX_AGE = 350
local PLANE_REACH, PLANE_HOLD = 2500, 50
local craft_labels={plane="Plane", heli="Helicopter", boat="Boat"}
local function clear_ray()
  pending_nonce, pending_ray, pending_plane = nil, nil, nil
end
local lift_locked = false
local sending, warned_bridge, warned_failure = false, false, false
local last_ready = -10000
local press_status = "waiting"
local last_press = -10000
local last_impulse = -10000
local THROW_SPEED = 134.112 -- 300 mph in metres per second
local down_latched, throw_latched, wait_for_aim_release = false, false, false
local train, last_train_ready, next_train = nil, -10000, 0
local buffered_train_until
vh.on("jamie.magneto.groupstatus", function(_, status)
  if status=="ready" then group_ready=vh.ticks() return end
  local count=tonumber(status)
  if group_action and count and count>=0 and count<=32 then
    group_count,group_ready=count,vh.ticks()
  end
end)
local function stop_group()
  if group_action then vh.emit("jamie.magneto.group","off") end
  group_action, group_sent, group_count = nil,-10000,0
end
local require_press_release = false
local function stop_press()
  if sending then vh.emit("jamie.magneto.press", "off") end
  sending, impulse, last_press = false, nil, -10000
  press_status = "waiting"
end

vh.on("jamie.magneto.status", function(_, status)
  if status == "ready" then last_ready = vh.ticks() end
  if not sending then return end
  if status == "armed" then press_status = "armed" end
  if status == "unavailable" then
    press_status = "failed"
    if not warned_failure then
      warned_failure = true
      vh.notify("Magneto could not create the impact objects. See ViceHook.log.")
    end
  end
end)

vh.on("jamie.magneto.impact", function(_, packet)
  if not sending or type(packet) ~= "string" then return end
  local key, x, y, z = packet:match("^([%x]+,[%x]+),([%d.-]+),([%d.-]+),([%d.-]+)$")
  if not key or key ~= car_key then return end
  x,y,z = tonumber(x),tonumber(y),tonumber(z)
  if not x or not y or not z or x*x + y*y + z*z > 39*39 then return end
  impulse = {x=x,y=y,z=z,started=vh.ticks(),remaining=1.60,fresh=true}
end)

local rail_labels = {
  queued = "Lifting for train collision", loading = "Loading trains",
  incoming = "Trains incoming", approach = "Trains incoming", strike = "Trains closing",
  closed = "Train contacts 2/2   Noses touched",
  partial = "Train contacts 1/2", hit = "Train contacts 2/2", miss = "Train contacts 0/2",
  failed = "Trains unavailable", cancelled = "Trains cancelled", busy = "Trains busy"
}
local KICK_SETTLE_MS, KICK_TRAVEL, TRAIN_TETHER = 80, 1.55, 1.70
local APPROACH_MS = 450 -- 160 ms run, 100 ms grace, 140 ms retry and one frame
vh.on("jamie.magneto.railstatus", function(_, status)
  if status == "ready" then last_train_ready = vh.ticks() return end
  if not train or not train.sent or train.finished or not rail_labels[status] then return end
  -- Ignore repeated or out-of-order notices. The first strike replaces
  -- the run-up window with its own shorter collision-settling interval.
  if status == "approach" or status == "strike" then
    if train.status == "strike" or train.status == status then return end
    train.status = status
    train.free_until = vh.ticks() + (status == "approach" and APPROACH_MS or KICK_SETTLE_MS)
    train.resting, train.next_trim = false, train.free_until
    if status == "strike" then train.refresh_scale = true end
    return
  end
  if train.free_until and (status == "loading" or status == "incoming") then return end
  -- Start the animation budget after streaming, once per pair.
  if status == "incoming" and train.status == "loading" then
    train.deadline = vh.ticks() + 6000
    last_train_ready = vh.ticks()
  end
  train.status = status
  if status ~= "loading" and status ~= "incoming" then
    train.kick = nil
    -- Keep deformation enabled briefly while collision contacts settle.
    local contact = status == "closed" or status == "hit" or status == "partial"
    train.finished = vh.ticks() + (contact and 350 or 0)
    vh.notify(rail_labels[status])
  end
end)

-- The native side aligns a braced locomotive before requesting a single
-- car impulse. Consume only the newest direction, never a backlog of hits.
vh.on("jamie.magneto.railkick", function(_, packet)
  if not train or not train.sent or train.finished or train.status ~= "strike" or
      type(packet) ~= "string" or #packet > 96 then return end
  local key, seq, x, y = packet:match("^([%x]+,[%x]+),([1-6]),([%+%-]?[%d.]+),([%+%-]?[%d.]+)$")
  if not key or key:lower() ~= car_key then return end
  seq, x, y = tonumber(seq), tonumber(x), tonumber(y)
  if seq <= (train.kick_seq or 0) or not x or not y or
      x < -1.01 or x > 1.01 or y < -1.01 or y > 1.01 then return end
  local length = math.sqrt(x*x + y*y)
  if not (length >= 0.99 and length <= 1.01) then return end
  train.kick_seq = seq
  train.received = train.received + 1
  train.kick = {x=x/length, y=y/length, received=vh.ticks()}
end)

local HEIGHTS = {3.0, 5.0, 8.0}
local ATTACK = vh.joaat("INPUT_ATTACK")
local ATTACK2 = vh.joaat("INPUT_ATTACK2")
local COVER = vh.joaat("INPUT_COVER")
local THROW = vh.joaat("INPUT_THROW")
local THROW_GRENADE = vh.joaat("INPUT_THROW_GRENADE")
local height_choice = vh.store.get("height_choice", 2)
if type(height_choice) ~= "number" or height_choice < 1 or height_choice > 3 or
    height_choice % 1 ~= 0 then height_choice = 2 end

local function native(name, ...)
  local ok, result = pcall(vh.native, name, ...)
  if not ok then
    if not failed[name] then
      failed[name] = true
      vh.log("Magneto native " .. tostring(name) .. " failed: " .. tostring(result))
      vh.notify("Magneto: a required game call failed; see ViceHook.log")
    end
    return nil
  end
  return result
end

local function clamp(x, lo, hi)
  return math.max(lo, math.min(hi, x))
end

local function valid_car(car)
  return car and native("ENTITY::DOES_ENTITY_EXIST", car) and
    native("ENTITY::IS_ENTITY_A_VEHICLE", car)
end

-- Only protect an ambient vehicle that isn't already owned by a mission.
-- Keep one recently dropped wreck around for a short re-aim window.
local kept, dropped
local function unpin(entry)
  if entry and valid_car(entry.car) and
      native("ENTITY::DOES_ENTITY_BELONG_TO_THIS_SCRIPT", entry.car) then
    native("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED", entry.reference)
  end
end

local function keep_car(car, source)
  if dropped and dropped.car == car then
    kept, dropped = dropped, nil
    return
  end
  if native("ENTITY::IS_ENTITY_A_MISSION_ENTITY", car) ~= false then return end
  native("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", car, true, false)
  if native("ENTITY::DOES_ENTITY_BELONG_TO_THIS_SCRIPT", car) then
    local ref = vh.buffer(16)
    ref:set_i64(0, source:i64(0))
    ref:set_i64(8, source:i64(8))
    kept = {car=car,reference=ref}
    vh.log("Magneto: holding vehicle against ambient cleanup")
  end
end

-- Release R1 to stop boosting impacts even if L2 keeps the car aloft.
-- The scale affects future collisions only. Existing dents remain.
local function release_pressure()
  if last_deform and valid_car(target) then
    native("VEHICLE::_0x900563B76B45FEF7", target, 1.0)
    native("VEHICLE::SET_VEHICLE_ACT_AS_IF_HIGH_SPEED_FOR_FRAG_SMASHING", target, false)
  end
  pressure, last_deform = 0.0, nil
end

local function kick_travel(run, pos)
  local start = run.catch
  local distance = math.sqrt((pos.x-start.x)^2+(pos.y-start.y)^2+(pos.z-start.z)^2)
  run.peak = math.max(run.peak, distance)
  return distance
end

local function stop_train(cancel)
  local previous = train
  train = nil
  if previous and previous.sent then
    if cancel then vh.emit("jamie.magneto.train", "off") end
    if valid_car(target) then
      if previous.catch then
        local pos = native("ENTITY::GET_ENTITY_COORDS", target, true)
        if pos then kick_travel(previous, pos) end
      end
      native("ENTITY::SET_ENTITY_HAS_GRAVITY", target, true)
      if previous.collision_disabled then
        native("ENTITY::SET_ENTITY_COLLISION", target, false, true, false)
      end
    end
    -- Count unique, well-formed requests for this car. Superseded, stale,
    -- off-centre and cancelled requests never reached the velocity writer.
    vh.log(string.format("Magneto train kicks %d accepted, %d dropped, peak travel %.2f m (%s)",
      previous.accepted, previous.received-previous.accepted, previous.peak,
      cancel and "cancelled" or previous.status))
  end
  release_pressure()
end

-- Share one camera ray between the hover controller and launch direction.
-- ViceHook camera angles are in radians. Never write to the player's camera.
local function aim_direction()
  local rot = native("CAM::GET_GAMEPLAY_CAM_ROT", 2)
  if not rot or type(rot.x) ~= "number" or type(rot.z) ~= "number" or
      not (math.abs(rot.x) < math.huge and math.abs(rot.z) < math.huge) then return end
  local cp = math.cos(rot.x)
  return {x=-math.sin(rot.z)*cp, y=math.cos(rot.z)*cp, z=math.sin(rot.x)}
end

local ground_z, ground_normal = vh.buffer(16), vh.buffer(16)
local function ground_at(x, y, z)
  if native("MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD", {x=x,y=y,z=z}, ground_z, ground_normal) then
    local floor = ground_z:f32(0)
    if floor and floor <= z + 0.4 and floor > z - 160 then return floor end
  end
end

-- A plane can start kilometres above us. Sample the ground near the hold
-- point, never the plane's initial altitude. Keep this point for fixed aim.
local function plane_anchor(origin)
  local cam = native("CAM::GET_GAMEPLAY_CAM_COORD")
  local dir = aim_direction()
  if not cam or not dir then return end
  local x,y,z = cam.x+dir.x*PLANE_HOLD, cam.y+dir.y*PLANE_HOLD, cam.z+dir.z*PLANE_HOLD
  if not (math.abs(x)<1e6 and math.abs(y)<1e6 and math.abs(z)<1e6) then return end
  local floor = ground_at(x,y,cam.z+15) or (origin.z-1)
  local now = vh.ticks()
  return {x=x,y=y,z=math.max(z-0.05,floor+4.52), range=PLANE_HOLD,
          plane=true,pulling=now,clearance=4.0,floor=floor,gx=x,gy=y,sample_after=now+150}
end

local function follow_aim(a, pos, now, is_ped)
  if not track_aim then return end
  local cam = native("CAM::GET_GAMEPLAY_CAM_COORD")
  if not cam then return end
  local dir = aim_direction()
  if not dir then return end
  if not a.range then
    local dx,dy,dz = pos.x-cam.x,pos.y-cam.y,pos.z-cam.z
    local d = math.sqrt(dx*dx+dy*dy+dz*dz)
    if not (d < 85) then return end
    a.range = clamp(d, 9, 65)
    local floor = ground_at(pos.x,pos.y,pos.z+1.0)
    local clearance = is_ped and 0.95 or 0.80
    a.clearance = floor and clamp(pos.z-floor,clearance,2.4) or clearance
    a.floor = floor or (pos.z-a.clearance)
    a.sample_after, a.gx, a.gy = now+150, pos.x, pos.y
  end
  local d = a.range
  local x,y = cam.x+dir.x*d, cam.y+dir.y*d
  local bias = is_ped and 0.16 or 0.05
  if now >= a.sample_after and ((x-a.gx)^2+(y-a.gy)^2 > 1 or now>=a.sample_after+500) then
    local floor = ground_at(x,y,a.plane and cam.z+15 or math.max(cam.z,pos.z)+2.0)
    if floor then a.floor = floor end
    a.sample_after, a.gx, a.gy = now+150, x, y
  end
  -- Bring a low target closer along the ray when possible, then stop at
  -- street level. Looking up raises it freely without driving the camera.
  local bottom = a.floor + a.clearance + (is_ped and 0.32 or 0.52)
  if not a.plane and dir.z < -0.01 and cam.z+dir.z*d-bias < bottom then
    d = clamp((cam.z-bottom-bias)/(-dir.z), math.max(9, a.range*0.72), a.range)
  end
  local nx,ny,nz = cam.x+dir.x*d, cam.y+dir.y*d, math.max(bottom,cam.z+dir.z*d-bias)
  if not (math.abs(nx)<1e6 and math.abs(ny)<1e6 and math.abs(nz)<1e6) then return end
  a.moving = (nx-a.x)^2+(ny-a.y)^2+(nz-a.z)^2 > 0.0004
  a.x,a.y,a.z = nx,ny,nz
end

local function seek_velocity(a,p,dt,limit)
  -- Close most of the error over a frame, with a speed cap on fast turns.
  -- A sudden camera cut must not teleport the held entity through traffic.
  local dx,dy,dz = a.x-p.x,a.y-p.y,a.z-p.z
  local gain = math.min(32, 0.82/math.max(dt,0.012), limit/math.max(0.01,math.sqrt(dx*dx+dy*dy+dz*dz)))
  return {x=dx*gain,y=dy*gain,z=dz*gain}
end

-- Ped mode owns only the current hold and this mod's temporary pose.
local held_ped, exiting_ped
vh.on("jamie.magneto.pedresult", function(_,result)
  if held_ped and result=="protected" then
    held_ped.protected=true
    return
  end
  if not held_ped or not held_ped.finish then return end
  held_ped.result=result
  if result=="unavailable" then
    vh.notify("Magneto: dismemberment unavailable. See ViceHook.log")
  end
end)
local function release_ped()
  local h = held_ped
  held_ped, exiting_ped = nil, nil
  if not h then return end
  vh.emit("jamie.magneto.pedfx","off")
  if h.posed and native("ENTITY::DOES_ENTITY_EXIST", h.ped) then
    vh.bone_rotation_clear(h.ped)
  end
  -- Gravity stays enabled. Stopping the velocity updates releases the ped.
end

local function ped_position(ped, player, origin, reach, exiting_car)
  if not ped or ped == player or not native("ENTITY::DOES_ENTITY_EXIST", ped)
      or not native("ENTITY::IS_ENTITY_A_PED", ped)
      or native("PED::IS_PED_A_PLAYER", ped) ~= false
      or native("ENTITY::IS_ENTITY_A_MISSION_ENTITY", ped) ~= false
      or native("ENTITY::IS_ENTITY_DEAD", ped) ~= false
      or native("PED::IS_PED_DEAD_OR_DYING", ped, true) ~= false
      or not native("PED::IS_PED_HUMAN", ped)
      or native("PED::IS_PED_GETTING_INTO_A_VEHICLE", ped) ~= false then return end
  local p = native("ENTITY::GET_ENTITY_COORDS", ped, true)
  if not p or not ((p.x-origin.x)^2 + (p.y-origin.y)^2 + (p.z-origin.z)^2 <= reach^2) then return end
  local seated = native("PED::IS_PED_IN_ANY_VEHICLE", ped, true, true, true)
  if native("ENTITY::IS_ENTITY_ATTACHED", ped) ~= false then
    -- A seat attachment is safe for exit only. Wait for it to clear even
    -- if the in-vehicle flag is cleared a frame before the attachment.
    local car = exiting_car or (seated and native("PED::GET_VEHICLE_PED_IS_USING", ped, false))
    if not valid_car(car) or not native("ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY", ped, car) then return end
    return p, true
  end
  return p, seated
end

local function exit_vehicle_allowed(car, player)
  return valid_car(car) and car ~= native("PED::GET_VEHICLE_PED_IS_USING", player, false)
    and native("ENTITY::IS_ENTITY_A_MISSION_ENTITY", car) == false
    and native("ENTITY::IS_ENTITY_ATTACHED", car) == false
end

local function ped_candidate(ped, player, origin)
  local p, seated = ped_position(ped, player, origin, 65)
  if not p then return end
  if seated == false and native("PED::IS_PED_ON_FOOT", ped) then return p end
  if seated and native("ENTITY::IS_ENTITY_VISIBLE", ped) then
    if ped==native("PLAYER::VI_GET_SECONDARY_PLAYER_PED") then return end
    local car = native("PED::GET_VEHICLE_PED_IS_USING", ped, false)
    if exit_vehicle_allowed(car, player) then return p, car end
  end
end

local function cancel_exit(reason)
  exiting_ped = nil
  wait_for_aim_release = true
  vh.log("Magneto: occupant pull cancelled ("..reason..")")
  vh.notify("Magneto  Occupant unavailable   Release L2 to retry")
  return false
end

local function exit_hud()
  vh.draw.text("MAGNETO  Pulling occupant out   Hold L2", 0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
  return true
end

local function start_exit(ped, car, key, now)
  -- One request for the selected NPC. A successful void call returns nil,
  -- so fall back only if the game lacks the warp handler or rejects the call.
  local ok = pcall(vh.native, "PED::_WARP_PED_OUT_OF_VEHICLE", ped)
  if not ok then
    ok = pcall(vh.native, "TASK::TASK_LEAVE_ANY_VEHICLE", ped, 0, 0)
    if not ok then return cancel_exit("exit native unavailable") end
  end
  exiting_ped = {ped=ped, car=car, key=key, deadline=now+2500}
  clear_ray()
  vh.log("Magneto: requested occupant exit")
  return exit_hud()
end

local function update_ped(player_index, player, now, dt, pressing, ray_candidate)
  local origin = native("ENTITY::GET_ENTITY_COORDS", player, true)
  if not origin and exiting_ped then return cancel_exit("player missing") end
  if not origin then release_ped() return false end
  local h, p = held_ped, nil
  if h then
    if h.protected then
      release_ped()
      wait_for_aim_release = true
      vh.notify("Magneto: protected character")
      return false
    end
    local seated
    p, seated = ped_position(h.ped, player, origin, 75)
    if not p or seated ~= false then
      release_ped()
      wait_for_aim_release = true
      return false
    end
  else
    local ped, key
    if exiting_ped then
      -- Ignore aim changes until this exact passenger has cleared the seat.
      -- Never write velocity, pose or effects to a ped inside a vehicle.
      local e, seated = exiting_ped
      if now >= e.deadline then return cancel_exit("timeout") end
      ped, key = e.ped, e.key
      p, seated = ped_position(ped, player, origin, 65, e.car)
      if not p or not exit_vehicle_allowed(e.car, player) then return cancel_exit("target lost") end
      local current = native("PED::GET_VEHICLE_PED_IS_USING", ped, false)
      if current and current ~= e.car then return cancel_exit("vehicle changed") end
      if seated ~= false then return exit_hud() end
      -- A helicopter passenger can be falling, and a boat passenger can
      -- already be swimming. Neither reports on foot during the handoff.
      if not native("PED::IS_PED_ON_FOOT",ped) and
          (current or not (native("ENTITY::IS_ENTITY_IN_AIR",ped) or
                           native("PED::IS_PED_FALLING",ped) or
                           native("PED::IS_PED_SWIMMING",ped) or
                           native("ENTITY::IS_ENTITY_IN_WATER",ped))) then return exit_hud() end
      exiting_ped = nil
    else
      local source, car = aim_result
      if native("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", player_index, aim_result)
          or native("PLAYER::GET_PLAYER_TARGET_ENTITY", player_index, aim_result) then
        ped = aim_result:entity(0)
        p, car = ped_candidate(ped, player, origin)
      end
      -- When the reticle hits bodywork, the bridge returns the nearest
      -- eligible occupant's handle. Never pass a vehicle key to ped effects.
      if not p then
        ped, source = ray_candidate, ray_result
        p, car = ped_candidate(ped, player, origin)
      end
      if not p then return false end
      key = string.format("%016x,%016x", source:i64(0), source:i64(8))
      if car then return start_exit(ped, car, key, now) end
    end
    h = {ped=ped, x=p.x, y=p.y, z=p.z+HEIGHTS[height_choice], start=p.z,
         key=key, beat=now-100,
         pressure=0, stage=0, next_pose=0}
    held_ped = h
    vh.emit("jamie.magneto.pedfx",h.key..",0")
    vh.log("Magneto: holding pedestrian")
    native("TASK::TASK_KNOCKED_OUT", ped, 700, false)
  end
  if now - h.beat >= 100 then
    h.beat = now
    vh.emit("jamie.magneto.held", h.key)
  end

  -- Let the game finish the effect before testing for a surviving NPC.
  if h.finish then
    if now >= h.finish then
      local hp = native("ENTITY::GET_ENTITY_HEALTH", h.ped) or 100
      if hp>0 then
        vh.log("Magneto: final ped damage after limb phase, bridge status "..(h.result or "no response"))
        native("PED::APPLY_DAMAGE_TO_PED", h.ped, math.max(1, hp + 50), 0, player, true, 0x29E48687)
      end
      release_ped()
      wait_for_aim_release = true
      return false
    end
    return true
  end
  follow_aim(h, p, now, true)
  if pressing and ((h.range and math.abs(h.z-p.z)<0.60) or p.z > h.start + 1.15) then
    h.pressure = math.min(1, h.pressure + dt / 4)
  elseif not pressing then
    if h.stage>0 then vh.emit("jamie.magneto.pedfx",h.key..",0") end
    h.pressure, h.stage = 0, 0
  end
  local q = h.pressure
  local wave = math.sin(now * 0.016) * q
  local v = h.range and seek_velocity(h,p,dt,38) or {
    x=clamp((h.x-p.x)*4, -8, 8), y=clamp((h.y-p.y)*4, -8, 8),
    z=clamp((h.z-p.z)*4, -9, 11)}
  v.z = v.z + 1.25*wave
  native("ENTITY::SET_ENTITY_VELOCITY",h.ped,v)
  if q == 0 and h.posed then
    vh.bone_rotation_clear(h.ped)
    h.posed = false
  elseif q > 0 and now >= h.next_pose and vh.bone_rotation and vh.bone_rotation_clear then
    h.next_pose, h.posed = now + 65, true
    vh.bone_rotation(h.ped, "SKEL_SPINE2", 18*q + 3*wave, 0, 0)
    vh.bone_rotation(h.ped, "SKEL_L_FOREARM", 0, 0, 43*q)
    vh.bone_rotation(h.ped, "SKEL_R_FOREARM", 0, 0, -43*q)
  end
  if q >= 1 then
    h.finish = now + 700
    vh.emit("jamie.magneto.pedfx",h.key..",8")
  elseif math.floor(q * 8) > h.stage then
    h.stage = math.floor(q * 8)
    vh.emit("jamie.magneto.pedfx",h.key..","..h.stage)
    local hp = native("ENTITY::GET_ENTITY_HEALTH", h.ped) or 100
    local damage = math.min(hp-1, 1+h.stage)
    if damage > 0 then
      native("PED::APPLY_DAMAGE_TO_PED", h.ped, damage, 0, player, true, 0x29E48687)
    end
  end
  vh.draw.text(string.format("MAGNETO  Ped  Hold R1 to crush  %.0f%%", q*100),
    0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
  return true
end

local function release_car(skip_brake, reason)
  buffered_train_until = nil
  if anchor and anchor.plane then
    vh.log(string.format("Magneto craft released (%s) after %d ms at %.0f m",
      reason or "mode or menu", vh.ticks()-anchor.started, anchor.distance or -1))
  end
  release_ped()
  stop_group()
  stop_press()
  stop_train(true)
  if not skip_brake and target and valid_car(target) then
    native("ENTITY::SET_ENTITY_VELOCITY", target, {x=0,y=0,z=0})
    native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY", target, {x=0,y=0,z=0})
  end
  if kept and anchor and anchor.pulling then
    -- A cancelled pull must be targetable again. The aircraft scan skips
    -- mission entities, including those pinned by our own hold.
    unpin(kept)
    kept = nil
  elseif kept then
    unpin(dropped)
    dropped, kept = kept, nil
    dropped.expires = vh.ticks() + 8000
  end
  target, anchor, car_key, start_z = nil, nil, nil, nil
  clear_ray()
  last_held, lift_locked = -10000, false
  last_impulse = -10000
end

local function set_ped_mode(on)
  on = not not on
  if ped_mode == on then return end
  release_car()
  if on then group_mode=false end
  ped_mode, page_dirty = on, true
  vh.notify(on and "Ped mode   L2 lift or pull out an occupant   R1 crush" or "Vehicle mode   L2 lift   R1 crush   Down trains")
end

local function set_group_mode(on)
  on = not not on
  if group_mode == on then return end
  release_car()
  if on then
    -- A recently held car would otherwise be skipped as a mission vehicle.
    unpin(dropped)
    dropped, ped_mode = nil, false
  end
  group_mode, page_dirty = on, true
  vh.notify(on and "Group mode   L2 lift nearby cars   R1 crush" or "Vehicle mode   L2 lift   R1 crush")
end

local function group_hold(now, pressing)
  if now-group_ready > 3000 then
    stop_group()
    vh.draw.text("MAGNETO  Group mode needs MagnetoPress. Press Insert.",
      0.02,0.10,0.024,0xA7E4FFFF,0)
    return
  end
  local action = pressing and "crush" or "lift"
  if action~=group_action or now-group_sent>=100 then
    group_action,group_sent=action,now
    vh.emit("jamie.magneto.group",string.format("%s,%d,%d,%d",action,HEIGHTS[height_choice],radius,deform_max))
  end
  local hint = group_count==0 and "Searching for vehicles" or
    (group_count==1 and "Need another car to crush" or (pressing and "Crushing" or "Hold R1 to crush"))
  vh.draw.text(string.format("MAGNETO  Group   %d vehicles   %d m   %s",group_count,radius,hint),
    0.02,0.10,0.024,0xA7E4FFFF,0)
end

local function close_settings()
  if not show_settings then return end
  show_settings = false
  vh.ui.focus(nil)
end

local function draw_settings()
  vh.block_input("pad")
  local close = false
  local open = vh.ui.window(SETTINGS_TITLE, 0.56, 0.12, 0.36, function()
    set_ped_mode(vh.ui.checkbox("Ped mode", ped_mode))
    set_group_mode(vh.ui.checkbox("Group mode", group_mode))
    if group_mode then
      local r = vh.ui.slider("Group radius (m)", radius, 15, 60, 5)
      if r~=radius then radius=r vh.store.set("group_radius",r) end
      vh.ui.label("L2 lifts up to 32 vehicles. R1 crushes pairs.")
    end
    local tracking = vh.ui.checkbox("Follow crosshair", track_aim)
    if tracking ~= track_aim then
      track_aim = tracking
      vh.store.set("track_aim", track_aim)
    end
    vh.ui.label("LB + Down peds   LB + Y group")
    local value = vh.ui.slider("Max deformation", deform_max, 1, 64, 1)
    if value ~= deform_max then
      deform_max = value
      vh.store.set("deform_max", value)
    end
    vh.ui.label("1x normal    48x default    64x maximum")
    close = vh.ui.button("Close")
  end)
  if close or not open then close_settings() end
end

local function set_active(on)
  on = not not on
  if active == on then return end
  active = on
  warned_shot = false
  page_dirty = true
  if not on then
    close_settings()
    release_car()
  end
  vh.notify(on and ("Magneto on   " .. (ped_mode and "Peds" or group_mode and "Group" or "Vehicles") ..
    "   LB + Down peds   LB + Y group   LB + Up settings") or "Magneto off")
end

local function get_player()
  return native("PLAYER::PLAYER_PED_ID"), native("PLAYER::GET_PLAYER_INDEX")
end

local function holding_pistol(ped)
  local weapon = native("WEAPON::_GET_PED_CURRENT_HELD_WEAPON", ped)
  return weapon and weapon ~= 0 and native("WEAPON::IS_WEAPON_PISTOL", weapon)
end

local function eligible_plane(car)
  if native("ENTITY::IS_ENTITY_ATTACHED", car) ~= false then return false end
  if native("ENTITY::IS_ENTITY_A_MISSION_ENTITY", car) == false then return true end
  -- Ambient vehicles pinned by this script become mission entities.
  return ((kept and kept.car == car) or (dropped and dropped.car == car)) and
    native("ENTITY::DOES_ENTITY_BELONG_TO_THIS_SCRIPT", car) == true
end

local function near_plane(car)
  if not vh.model_key or not native("ENTITY::IS_ENTITY_IN_AIR", car) then return false end
  local ok, model = pcall(vh.model_key, car)
  if not ok or not model or model==0 then return false end
  local checked, plane = pcall(vh.native, "VEHICLE::_0x535078529427C5E3", model)
  return checked and plane == true
end

local function vehicle_candidate(car, ped, marked_plane)
  if not valid_car(car) then return end
  local own = native("PED::GET_VEHICLE_PED_IS_USING", ped, false)
  if own and car == own then return end
  local p = native("ENTITY::GET_ENTITY_COORDS", ped, true)
  local c = native("ENTITY::GET_ENTITY_COORDS", car, true)
  if not p or not c then return end
  local dx, dy, dz = c.x - p.x, c.y - p.y, c.z - p.z
  -- Only a tagged native line-of-sight hit grants extended range.
  local reach = marked_plane=="boat" and 500 or (marked_plane and PLANE_REACH or 65)
  if not (dx*dx+dy*dy+dz*dz <= reach*reach) then return end
  if marked_plane or near_plane(car) then
    if not eligible_plane(car) then return end
    local point = plane_anchor(p)
    if point then
      point.label=craft_labels[marked_plane] or "Plane"
      point.reach=marked_plane=="boat" and 500 or PLANE_REACH
      return car,c,point
    end
    if marked_plane then return end
  end
  return car, c
end

local function get_aimed_car(player_index, ped)
  local found = native("PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", player_index,
    aim_result)
  if not found then
    found = native("PLAYER::GET_PLAYER_TARGET_ENTITY", player_index, aim_result)
  end
  if found then return vehicle_candidate(aim_result:entity(0), ped, false) end
end

vh.on("jamie.magneto.aimhit", function(_, packet)
  if not active or target or group_mode or menu_open or show_settings or wait_for_aim_release or
      not pending_nonce or type(packet) ~= "string" or #packet > 65 then return end
  local age = vh.ticks()-last_aim_request
  if age < 0 or age > RAY_MAX_AGE then return end
  local prefix,plane = packet:match("^(.+),([a-z]+)$")
  if plane and craft_labels[plane] then
    if ped_mode then return end
    packet=prefix
  else
    plane=nil
  end
  local nonce, a, b = packet:match("^(%d+),([%x]+),([%x]+)$")
  if nonce ~= pending_nonce or not a or #a ~= 16 or #b ~= 16 then return end
  local first, second = tonumber(a, 16), tonumber(b, 16)
  if not first or not second or (first==0 and second==0) then return end
  ray_result:set_i64(0, first)
  ray_result:set_i64(8, second)
  pending_ray = ray_result:entity(0)
  pending_plane = plane
  pending_nonce = nil
end)

local function get_ray_car(ped)
  local car, plane = pending_ray, pending_plane
  pending_ray, pending_plane = nil, nil
  if car and vh.ticks()-last_aim_request <= RAY_MAX_AGE then
    return vehicle_candidate(car, ped, plane)
  end
end

local function acquire_car(car, pos, source, point)
  target = car
  keep_car(car, source)
  car_key = string.format("%016x,%016x", source:i64(0), source:i64(8))
  start_z = pos.z
  anchor = point or {x = pos.x, y = pos.y, z = pos.z + HEIGHTS[height_choice]}
  lift_locked = false
  clear_ray()
  last_held = vh.ticks()
  vh.emit("jamie.magneto.held", car_key)
  -- TornadoPhysics relinquishes the car on this event. Clear its previous
  -- multiplier here before enabling any squeeze on the same frame.
  native("VEHICLE::_0x900563B76B45FEF7", target, 1.0)
  if anchor.plane then
    anchor.started = last_held
    native("PHYSICS::ACTIVATE_PHYSICS", car)
    anchor.physics = native("ENTITY::DOES_ENTITY_HAVE_PHYSICS", car)
    vh.log("Magneto "..anchor.label.." locked "..car_key.." physics="..tostring(anchor.physics))
    vh.notify("Magneto  "..anchor.label.." locked   Hold L2 to pull")
  else
    vh.notify("Magneto  R1 crush   D-pad Down trains   R2 throw")
  end
end

-- A distant traffic plane can have a live vehicle handle but ignore velocity.
-- Measure progress along the previous command so turning the camera does
-- not look like a stall. Leave planes with working physics on normal flight.
local function pull_plane(a, pos, now, dt, drift)
  local speed = math.min(260,55+0.40*(now-a.pulling),5.0*drift)
  local v = seek_velocity(a,pos,dt,speed)
  local step = math.min(dt,0.065)
  if not a.guided then
    if a.prev and step>0 then
      local old, vel = a.prev, a.velocity
      local moved = (pos.x-old.x)*vel.x+(pos.y-old.y)*vel.y+(pos.z-old.z)*vel.z
      local expected = (vel.x^2+vel.y^2+vel.z^2)*step
      a.slow = moved < 0.35*expected and (a.slow or 0)+step or 0
    end
    if a.physics == false or (a.slow or 0) >= 0.09 then
      a.guided = true
      vh.log(string.format("Magneto craft switching to position control at %.0f m",a.distance))
    end
  end
  if a.guided then
    -- Advance the same aircraft in small increments. Keep the previous
    -- commanded position through minor autopilot drift, never a large jump.
    local base = a.command or pos
    if (base.x-pos.x)^2+(base.y-pos.y)^2+(base.z-pos.z)^2 > (100*step)^2 then base=pos end
    local delta = seek_velocity(a,base,step,math.min(260,55+0.40*(now-a.pulling)))
    local point = {x=base.x+delta.x*step,y=base.y+delta.y*step,z=base.z+delta.z*step}
    native("ENTITY::SET_ENTITY_VELOCITY",target,{x=0,y=0,z=0})
    native("ENTITY::SET_ENTITY_COORDS_NO_OFFSET",target,point,true,true,false,-1.0)
    a.command = point
    if not a.woke and a.distance < 150 then
      native("PHYSICS::ACTIVATE_PHYSICS",target)
      a.woke = true
    end
    if not a.sample or drift < a.sample-0.25 then
      a.sample,a.progress = drift,now
    elseif now-a.progress>1800 and (a.distance>120 or not a.moving) then
      vh.notify("Magneto  "..a.label.." resisted movement. Release L2 to retry.")
      release_car(true,"position rejected")
      wait_for_aim_release = true
      return
    end
  else
    native("ENTITY::SET_ENTITY_VELOCITY",target,v)
    a.prev,a.velocity = pos,v
  end
  native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY",target,{x=0,y=0,z=0})
  if not a.next_log or now>=a.next_log then
    vh.log(string.format("Magneto craft pulling %.0f m (%s)",a.distance,a.guided and "position" or "velocity"))
    a.next_log=now+1000
  end
  vh.draw.text(string.format("MAGNETO  Pulling %s   %.0f m   Hold L2", a.label:lower(),a.distance),
    0.02,0.10,0.024,0xA7E4FFFF,0)
end

local function throw_car()
  local dir = aim_direction()
  if not dir then
    vh.notify("Magneto could not read the aim direction")
    return
  end
  -- This build reports camera angles in radians. Release the hover and
  -- impact controllers before writing the final throw velocity.
  local car = target
  release_car(false,"throw")
  wait_for_aim_release = true
  native("ENTITY::SET_ENTITY_MAX_SPEED", car, THROW_SPEED)
  native("ENTITY::SET_ENTITY_VELOCITY", car,
    {x=dir.x*THROW_SPEED, y=dir.y*THROW_SPEED, z=dir.z*THROW_SPEED})
  vh.notify("Magneto  300 mph throw")
end

local function lift_car(dt, now, pressing, pos, drift)
  local dx, dy, dz = anchor.x-pos.x, anchor.y-pos.y, anchor.z-pos.z
  local centered = drift <= 0.50
  local impact_active = impulse and now - impulse.started <=
    (impulse.fresh and 135 or 75)
  if pressing and centered and lift_locked and (anchor.range or pos.z > start_z + 1.35) and pressure > 0 then
    if now - last_press >= 70 then
      last_press, sending = now, true
      vh.emit("jamie.magneto.press", string.format("%s,%.3f", car_key,
        clamp(pressure, 0.001, 1)))
    end
  elseif not (pressing and impact_active) then
    stop_press()
  end
  -- Limit travel to 1.6 m across the entire impact, including short frames.
  if impact_active and pressing and centered and sending then
    local v = impulse
    v.fresh = false
    local speed = math.sqrt(v.x*v.x + v.y*v.y + v.z*v.z)
    local travel = math.max(0.001, speed * math.max(dt, 0.001))
    local scale = math.min(1.0, v.remaining / travel)
    last_impulse = now
    native("ENTITY::SET_ENTITY_VELOCITY", target,
      {x=v.x*scale, y=v.y*scale, z=v.z*scale})
    native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY", target, {x=0,y=0,z=0})
    v.remaining = v.remaining - travel * scale
    if v.remaining <= 0 then impulse = nil end
    return true
  end
  impulse = nil
  local tether = not anchor.range or (not anchor.moving and drift < 4.8 and (train or now-last_impulse<450))
  if lift_locked and tether and not anchor.plane and drift > 1.1 and now - last_impulse > 110 then
    native("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", target, anchor,
      true, true, false, -1.0)
    native("ENTITY::SET_ENTITY_VELOCITY", target, {x=0,y=0,z=0})
    native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY", target, {x=0,y=0,z=0})
    return true
  end
  if anchor.range then
    native("ENTITY::SET_ENTITY_VELOCITY",target,seek_velocity(anchor,pos,dt,train and 25 or 48))
    native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY",target,{x=0,y=0,z=0})
    return
  end
  -- Use position alone for the hover correction. The old velocity feedback
  -- could amplify the press's impact and launch a wreck away.
  local vx = clamp(dx * 3.0, -14.0, 14.0)
  local vy = clamp(dy * 3.0, -14.0, 14.0)
  local vz = clamp(dz * 3.0, -12.0, 12.0)
  native("ENTITY::SET_ENTITY_VELOCITY", target, {x = vx, y = vy, z = vz})
  native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY", target, {x=0,y=0,z=0})
end

local function train_hover(dt, now, pos, drift, centered)
  if not train.sent then
    lift_car(dt, now, false, pos, drift)
    return
  end
  if train.catch then
    -- The bridge keeps the opposite locomotive fixed for 155 ms. Let the
    -- solver finish a collision, but catch a miss before the next pass.
    local travel = kick_travel(train, pos)
    if not train.finished and now < train.catch.deadline and
        travel < KICK_TRAVEL-0.001 and drift < TRAIN_TETHER then return end
    train.catch, train.resting, train.next_trim = nil, false, now
    lift_car(dt, now, false, pos, drift)
    return
  end
  local kick = train.kick
  train.kick = nil
  local apply = kick and centered and lift_locked and train.status == "strike" and
    not train.finished and now >= kick.received and now-kick.received <= 125
  if train.status == "strike" and (train.refresh_scale or apply) then
    train.refresh_scale, last_deform = nil, now
    native("VEHICLE::_0x900563B76B45FEF7", target, deform_max)
  end
  if apply then
    local speed = math.min(52.0, KICK_TRAVEL / math.max(dt, 0.001))
    train.catch = {x=pos.x,y=pos.y,z=pos.z,deadline=math.min(now+KICK_SETTLE_MS,kick.received+125)}
    train.accepted, train.resting = train.accepted+1, false
    native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY", target, {x=0,y=0,z=0})
    native("ENTITY::SET_ENTITY_VELOCITY", target, {x=kick.x*speed, y=kick.y*speed, z=0})
    return
  end
  -- The initial two-sided impact gets the same brief protection against
  -- hover corrections. A large rebound still engages the tether at once.
  if not train.finished and train.free_until and now<train.free_until and drift<TRAIN_TETHER then return end
  if anchor.range and (anchor.moving or drift>0.08 or not train.resting) then
    train.resting = drift<=0.08 and not anchor.moving
    train.next_trim = now+100
    lift_car(dt, now, false, pos, drift)
    return
  end
  if drift > 1.1 then
    train.next_trim, train.resting = now + 100, true
    lift_car(dt, now, false, pos, drift)
    return
  end
  if now < train.next_trim then return end
  train.next_trim = now + 100
  if drift < 0.08 then
    if not train.resting then
      native("ENTITY::SET_ENTITY_VELOCITY", target, {x=0,y=0,z=0})
      native("ENTITY::SET_ENTITY_ANGULAR_VELOCITY", target, {x=0,y=0,z=0})
      train.resting = true
    end
    return
  end
  -- Gravity is off, so only correct measurable drift, at most 10 Hz.
  train.resting = false
  lift_car(dt, now, false, pos, drift)
end

local function enable_deformation()
  if not last_deform then
    native("VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED", target, true)
    native("VEHICLE::_0xDD0FC4180A6C4582", target, false) -- enable deformation
    native("VEHICLE::SET_VEHICLE_STRONG", target, false)
    native("VEHICLE::SET_VEHICLE_CAN_BREAK", target, true)
    native("PHYSICS::SET_DISABLE_FRAG_DAMAGE", target, false)
    native("VEHICLE::SET_VEHICLE_ACT_AS_IF_HIGH_SPEED_FOR_FRAG_SMASHING", target, true)
  end
end

local function update_train(now, request, centered)
  if request and not train then
    if now - last_train_ready > 3000 then
      vh.notify("Train plugin unavailable. Press Insert to reload.")
    elseif now < next_train then
      vh.notify(string.format("Trains ready in %.1f s", (next_train - now) / 1000))
    else
      stop_press()
      release_pressure()
      last_impulse = -10000
      train = {status="queued", deadline=now + 2000, received=0, accepted=0, peak=0}
    end
  end
  if not train then return end
  if train.finished then
    if now >= train.finished then stop_train(false) end
  elseif now >= train.deadline or now - last_train_ready > (train.status=="loading" and 4500 or 3000) then
    vh.notify(train.sent and "Train collision timed out" or "Lift the car and try again")
    stop_train(true)
  elseif not train.sent and centered then
    train.status, train.sent, train.deadline = "loading", true, now + 6000
    train.next_trim = now
    next_train = now + 4000
    train.collision_disabled = native("ENTITY::GET_ENTITY_COLLISION_DISABLED", target)
    native("ENTITY::SET_ENTITY_COLLISION", target, true, true, false)
    native("ENTITY::SET_ENTITY_HAS_GRAVITY", target, false)
    native("PHYSICS::ACTIVATE_PHYSICS", target)
    enable_deformation()
    last_deform = now
    native("VEHICLE::_0x900563B76B45FEF7", target, deform_max)
    vh.emit("jamie.magneto.train", car_key)
  end
end

local function squeeze_car(dt, now)
  enable_deformation()
  -- The press still uses its original linear speed ramp. Increase the
  -- panel response early, then ease into the cap without adding velocity.
  local previous = pressure
  pressure = math.min(1.0, pressure + dt / PRESS_SECONDS)
  if last_deform and now - last_deform < 125 and
      not (previous < 1.0 and pressure == 1.0) then return end
  last_deform = now
  local start = math.max(1.0, deform_max * 0.25)
  native("VEHICLE::_0x900563B76B45FEF7", target,
    start + (deform_max - start) * pressure * (2.0 - pressure))
end

local page = vh.page(vh.mod.name)
local function refresh_page()
  page:clear()
  page:toggle("Magneto mode", active, set_active)
  page:toggle("Ped mode", ped_mode, set_ped_mode)
  page:toggle("Group mode", group_mode, set_group_mode)
  page:choice("Lift height", {"3 m", "5 m", "8 m"}, height_choice,
    function(choice)
      height_choice = choice
      vh.store.set("height_choice", choice)
      page_dirty = true
    end)
  page:action("Give pistol", function()
    local ped = native("PLAYER::PLAYER_PED_ID")
    if ped then
      vh.give_weapon(ped, "weapon_pistol")
      vh.notify("Pistol added. Draw it and aim to use Magneto.")
    end
  end)
  page:info("LB + D-pad Left: Magneto on/off")
  page:info("LB + D-pad Up: maximum deformation")
  page:info("LB + D-pad Down: switch between peds and vehicles")
  page:info("In Ped mode, hold L2 on an occupant to pull them out and lift them.")
  page:info("LB + Y: group mode. Hold L2 to lift nearby vehicles and R1 to crush.")
  page:info("Follow crosshair is in LB + Up. Turn it off to use fixed lift height.")
  page:info("Aim with L2 to lift a vehicle or pull in a boat, helicopter or plane.")
  page:info("Hold L2 + R1 to crush. Release aim to drop.")
  page:info("Tap D-pad Down for trains or R2 to throw at 300 mph")
  page_dirty = false
end
refresh_page()

vh.on("menu_opened", function()
  menu_open = true
  buffered_train_until = nil
  if exiting_ped then exiting_ped, wait_for_aim_release = nil, true end
  clear_ray()
  close_settings()
end)
vh.on("menu_closed", function() menu_open = false end)
vh.hotkey("F18", function() set_active(not active) end)

vh.on_frame(function()
  local now = vh.ticks()
  if dropped and now >= dropped.expires then
    unpin(dropped)
    dropped = nil
  end
  local dt = clamp((now - last_frame) / 1000.0, 0.0, 0.15)
  last_frame = now
  if page_dirty then refresh_page() end

  local pad = vh.pad()
  local lt = pad and type(pad.lt) == "number" and pad.lt > 0.25
  local rt = pad and type(pad.rt) == "number" and pad.rt or 0
  local throw = lt and not throw_latched and rt > 0.35
  throw_latched = rt > 0.35 or (throw_latched and rt > 0.15)
  local down = pad and pad.down
  local request_train = lt and down and not down_latched and not pad.lb
  down_latched = not not down
  if buffered_train_until and (not lt or pad.lb or now > buffered_train_until) then
    buffered_train_until = nil
  end
  local combo = pad and pad.lb and pad.left
  local ped_combo = pad and pad.lb and down and not (pad.left or pad.right or pad.up)
  local toggle_peds = ped_combo and not ped_latched
  ped_latched = not not ped_combo
  local group_combo = pad and pad.lb and pad.y and not (pad.left or pad.right or pad.up or down)
  local toggle_group = group_combo and not group_latched
  group_latched = not not group_combo
  local settings_combo = pad and pad.lb and pad.up and not pad.left and not pad.right
  local toggle_settings = settings_combo and not settings_latched
  settings_latched = not not settings_combo
  if combo and not menu_open then vh.block_input("pad") end
  if combo and not combo_latched and not menu_open then
    set_active(not active)
  end
  combo_latched = not not combo
  if not active then return end

  local ped, player_index = get_player()
  if not ped or player_index == nil then release_car(false,"player missing") return end
  local pistol = holding_pistol(ped)
  if pistol then
    -- Kerosene can intercept DISABLE_PLAYER_FIRING for its gun modes, so
    -- also disable the game's actual attack controls on both gameplay pads.
    -- Do not change shared ammunition or suppress L2 aiming.
    -- ViceHook 0.27.1 lists the input-group disable under PED.
    native("PED::_0x4ED9C8D299271553", 0, ATTACK)
    native("PLAYER::DISABLE_PLAYER_FIRING", player_index, true)
    for pad_index = 0, 1 do
      native("PAD::DISABLE_CONTROL_ACTION", pad_index, ATTACK, true)
      native("PAD::DISABLE_CONTROL_ACTION", pad_index, ATTACK2, true)
      native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", pad_index, ATTACK, 0.0)
      native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", pad_index, ATTACK2, 0.0)
    end
    if not warned_shot and native("PED::IS_PED_SHOOTING", ped) then
      warned_shot = true
      vh.notify("Magneto detected a shot. Turn off Kerosene > World > Restricted Areas > Use Weapons.")
    end
  end
  if menu_open then release_car() return end
  if group_combo and not show_settings then
    vh.block_input("pad")
    if toggle_group then set_group_mode(not group_mode) end
    return
  end
  if ped_combo and not show_settings then
    vh.block_input("pad")
    if toggle_peds then set_ped_mode(not ped_mode) end
    return
  end
  if toggle_settings then
    if show_settings then
      close_settings()
    else
      release_car()
      show_settings = true
      vh.ui.focus(SETTINGS_TITLE)
    end
  end
  if show_settings then draw_settings() return end
  if settings_combo then vh.block_input("pad") return end
  if not pistol then
    release_car(false,"pistol unavailable")
    vh.draw.text("MAGNETO  Draw a pistol", 0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
    return
  end
  local mouse = vh.mouse()
  local aim_held = lt or (mouse and mouse.right)
  if not aim_held then wait_for_aim_release = false end
  local pressing = (lt and pad.rb) or (mouse and mouse.right and mouse.middle)
  if not ((pad and pad.rb) or (mouse and mouse.middle)) then require_press_release = false end
  if wait_for_aim_release then
    vh.draw.text("MAGNETO  Release L2 before aiming again", 0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
    return
  end
  if aim_held then
    -- On the default game layout R1/RB is cover or a throw while aiming.
    -- Keep that input from reaching the game while it is our squeeze button.
    for pad_index = 0, 1 do
      native("PAD::DISABLE_CONTROL_ACTION", pad_index, COVER, true)
      native("PAD::DISABLE_CONTROL_ACTION", pad_index, THROW, true)
      native("PAD::DISABLE_CONTROL_ACTION", pad_index, THROW_GRENADE, true)
      native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", pad_index, COVER, 0.0)
      native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", pad_index, THROW, 0.0)
      native("PAD::SET_CONTROL_VALUE_NEXT_FRAME", pad_index, THROW_GRENADE, 0.0)
    end
  end
  if (pad or mouse) and not aim_held then
    release_car(false,"aim released")
    vh.draw.text(group_mode and "MAGNETO  Hold L2 to lift nearby vehicles" or
      ped_mode and "MAGNETO  Aim at a pedestrian or occupant" or "MAGNETO  Aim at a vehicle",
      0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
    return
  end
  if not (pad or mouse) and not native("PLAYER::IS_PLAYER_FREE_AIMING", player_index) then
    release_car(false,"no aim input")
    return
  end

  if group_mode then group_hold(now, pressing) return end
  if ped_mode then
    local candidate = now-last_aim_request <= RAY_MAX_AGE and pending_ray or nil
    pending_ray, pending_plane = nil, nil
    if update_ped(player_index, ped, now, dt, pressing, candidate) then
      pending_nonce = nil
    elseif not wait_for_aim_release then
      if now - last_aim_request >= 200 then
        pending_nonce, last_aim_request = tostring(now), now
        vh.emit("jamie.magneto.aim", pending_nonce..",ped")
      end
      vh.draw.text("MAGNETO  Aim at a pedestrian or occupant", 0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
    end
    return
  end
  if not target then
    local car, pos, point = get_aimed_car(player_index, ped)
    if car then
      acquire_car(car, pos, aim_result, point)
    else
      car, pos, point = get_ray_car(ped)
      if car then acquire_car(car, pos, ray_result, point) end
    end
    if not target and now - last_aim_request >= 200 then
      pending_nonce = tostring(now)
      last_aim_request = now
      vh.emit("jamie.magneto.aim", pending_nonce)
    end
  end
  if not target then
    -- A native aim ray can return a few frames after the Down tap. Only
    -- remember a fresh, currently available request in this L2 hold.
    if request_train and now >= next_train and now-last_train_ready <= 3000 then
      buffered_train_until = now + 300
      vh.block_input("pad")
    end
    vh.draw.text("MAGNETO  Aim at a vehicle", 0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
    return
  end
  if buffered_train_until then
    request_train = request_train or not anchor.plane
    buffered_train_until = nil
  end
  if not valid_car(target) then release_car(true,"vehicle gone") return end
  local pos = native("ENTITY::GET_ENTITY_COORDS", target, true)
  if not pos then release_car(false,"no position") return end
  local plane_distance
  if anchor.plane then
    local origin = native("ENTITY::GET_ENTITY_COORDS", ped, true)
    if not origin or target == native("PED::GET_VEHICLE_PED_IS_USING", ped, false) then
      release_car(true,"player position or vehicle") return
    end
    if not eligible_plane(target) then release_car(true,"ownership or attachment") return end
    plane_distance = math.sqrt((origin.x-pos.x)^2+(origin.y-pos.y)^2+(origin.z-pos.z)^2)
    anchor.distance = plane_distance
    if not (plane_distance <= anchor.reach) then release_car(false,"out of range") return end
  end
  if now - last_held >= 100 then
    last_held = now
    vh.emit("jamie.magneto.held", car_key)
  end
  -- Keep the car over the collision line during the run-up. Releasing L2 still
  -- releases it immediately, and tracking resumes after the first impact.
  if train and (train.status == "incoming" or train.status == "approach" or
      train.kick or train.catch or (train.free_until and now < train.free_until)) then
    anchor.moving = false
  else
    follow_aim(anchor, pos, now, false)
  end
  local drift = math.sqrt((anchor.x-pos.x)^2 + (anchor.y-pos.y)^2 + (anchor.z-pos.z)^2)
  -- Traffic AI can advance the aircraft between our last correction and
  -- this frame. Verify the final short step immediately so a plane moving
  -- a metre per tick can actually transfer to the normal R1/R2 controls.
  if anchor.guided and plane_distance<=65 and drift>0.50 and
      drift<=math.min(7.5,dt*165) and not train and not impulse and now-last_impulse>110 then
    local point = {x=anchor.x,y=anchor.y,z=anchor.z}
    native("ENTITY::SET_ENTITY_COORDS_NO_OFFSET",target,point,true,true,false,-1.0)
    local placed = native("ENTITY::GET_ENTITY_COORDS",target,true)
    if placed then
      pos = placed
      drift = math.sqrt((anchor.x-pos.x)^2 + (anchor.y-pos.y)^2 + (anchor.z-pos.z)^2)
      anchor.command = point
    end
  end
  local centered = drift <= 0.50 and (anchor.range ~= nil or pos.z > start_z + 1.35)
  if anchor.pulling then
    if not centered or plane_distance > 65 then
      pull_plane(anchor,pos,now,dt,drift)
      return
    end
    vh.log(string.format("Magneto craft arrived at %.0f m",plane_distance))
    anchor.pulling = nil
  end
  if centered then lift_locked = true end
  if lt and down then vh.block_input("pad") end
  if throw and lift_locked and (anchor.range or pos.z > start_z + 1.35) then throw_car() return end
  if train and pressing then require_press_release = true end
  update_train(now, request_train, centered)
  if train then
    if pressing then require_press_release = true end
    train_hover(dt, now, pos, drift, centered)
    vh.draw.text("MAGNETO  " .. rail_labels[train.status] .. "   R2 throw", 0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
    return
  end
  if require_press_release then pressing = false end
  local can_press = pressing and now - last_ready <= 3000
  if can_press then
    squeeze_car(dt, now)
  else
    if pressing and not warned_bridge then
      warned_bridge = true
      vh.notify("Magneto needs the impact plugin. Press Insert once to reload.")
    end
    if last_deform then release_pressure() end
  end
  lift_car(dt, now, can_press, pos, drift)
  local label = not pressing and "R1 crush   D-pad Down trains   R2 throw" or
    press_status == "armed" and "Crushing" or
    press_status == "failed" and "Impacts unavailable" or
    now - last_ready > 3000 and "Press Insert to reload" or "Positioning"
  local prefix = anchor.plane and string.format("MAGNETO  %s %.0f m   ",anchor.label,plane_distance) or "MAGNETO  "
  vh.draw.text(prefix .. label .. (pressing and string.format("  %.0f%%", pressure * 100) or ""),
    0.02, 0.10, 0.024, 0xA7E4FFFF, 0)
end)

vh.on_unload(function()
  close_settings()
  release_car()
  unpin(dropped)
  dropped = nil
end)

vh.log("Magneto 0.2.15 loaded. LB + Left toggles Magneto, LB + Down peds, LB + Y group. L2 lifts or pulls occupants, R1 crushes.")
