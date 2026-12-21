"""Exercise Magneto's controls and native calls with a stub ViceLua host."""

from pathlib import Path

from lupa.lua54 import LuaRuntime


HOST = r'''
now, calls, notes, hooks, hotkeys, pages, frames = 0, {}, {}, {}, {}, {}, {}
pad_state, mouse_state, aim_entity, target_entity, ray_entity = nil, nil, nil, nil, nil
free_aim, held_weapon = false, 123
camera_rot = {x=0,y=0,z=0}
player = {id=1, kind="ped", x=0, y=0, z=0}
car = {id=2, kind="vehicle", x=12, y=0, z=0}
other = {id=3, kind="ped", x=10, y=0, z=0}
own_car = nil
store = {}
focus_title, slider_next, back, close_button = nil, nil, false, false
local function record(name, ...)
  calls[#calls+1] = {name=name, args={...}}
end
vh = {
  mod={name="Magneto"},
  ticks=function() return now end,
  store={get=function(k,d) if store[k]~=nil then return store[k] end return d end,
         set=function(k,v) store[k]=v end},
  model_key=function(e) return e.plane and 0xc900111122223333 or 123 end,
  pad=function() return pad_state end,
  mouse=function() return mouse_state end,
  joaat=function(name) return name end,
  notify=function(t) notes[#notes+1]=t end,
  bone_rotation=function(...) record("pose",...) return true end,
  bone_rotation_clear=function(...) record("pose_clear",...) return true end,
  log=function() end,
  emit=function(name,payload) record(name,payload) end,
  block_input=function(w) record("block_input",w) end,
  give_weapon=function(p,w) record("give_weapon",p,w) end,
  buffer=function(size)
    assert(size==16)
    local buf={a=0xc900111122223333,b=0x444455556666,selected=nil}
    function buf:entity() return self.selected end
    function buf:i64(offset) return offset==0 and self.a or self.b end
    function buf:set_i64(offset,value)
      if offset==0 then self.a=value else self.b=value end
      self.selected=ray_entity
    end
    return buf
  end,
  on=function(name,fn) hooks[name]=fn end,
  on_unload=function(fn) hooks.unload=fn end,
  hotkey=function(name,fn) hotkeys[name]=fn end,
  on_frame=function(fn) frames[#frames+1]=fn end,
  draw={text=function(label) record("text",label) end},
  ui={
    checkbox=function(label,on)
      assert(label=="Ped mode" or label=="Follow crosshair" or label=="Group mode")
      return on
    end,
    focus=function(title) focus_title=title end,
    window=function(title,_,_,_,fn)
      assert(title==focus_title)
      fn()
      return not back
    end,
    slider=function(label,value,lo,hi,step)
      if label=="Group radius (m)" then
        assert(lo==15 and hi==60 and step==5)
        return group_radius_next or value
      end
      assert(label=="Max deformation" and lo==1 and hi==64 and step==1)
      record("slider",value)
      local changed=slider_next or value
      slider_next=nil
      return changed
    end,
    label=function() end,
    button=function(label) assert(label=="Close") return close_button end,
  },
  page=function()
    local page = {items={}}
    function page:clear() self.items={} end
    function page:toggle(name,on,fn) self.items[name]={on=on,fn=fn} end
    function page:choice(name,options,index,fn) self.items[name]={index=index,fn=fn} end
    function page:action(name,fn) self.items[name]={fn=fn} end
    function page:info() end
    pages[#pages+1]=page
    return page
  end,
}
vh.native=function(name,...)
  record(name,...)
  local args={...}
  if name=="PLAYER::PLAYER_PED_ID" then return player end
  if name=="PLAYER::GET_PLAYER_INDEX" then return 0 end
  if name=="CAM::GET_GAMEPLAY_CAM_ROT" then assert(args[1]==2) return camera_rot end
  if name=="CAM::GET_GAMEPLAY_CAM_COORD" then return camera_pos end
  if name=="WEAPON::_GET_PED_CURRENT_HELD_WEAPON" then return held_weapon end
  if name=="WEAPON::IS_WEAPON_PISTOL" then return held_weapon==123 end
  if name=="PLAYER::IS_PLAYER_FREE_AIMING" then return free_aim end
  if name=="PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT" then
    if aim_entity then args[2].selected=aim_entity end
    return aim_entity~=nil
  end
  if name=="PLAYER::GET_PLAYER_TARGET_ENTITY" then
    if target_entity then args[2].selected=target_entity end
    return target_entity~=nil
  end
  if name=="PED::GET_VEHICLE_PED_IS_USING" then
    if args[1]==player then return own_car end
    return args[1].vehicle
  end
  if name=="PED::_WARP_PED_OUT_OF_VEHICLE" and warp_missing then error("native unavailable") end
  if name=="VEHICLE::_0x900563B76B45FEF7" then
    args[1].deformation=args[2]
  end
  if name=="ENTITY::DOES_ENTITY_EXIST" then return args[1]~=nil and not args[1].gone end
  if name=="ENTITY::IS_ENTITY_VISIBLE" then return not args[1].hidden end
  if name=="ENTITY::IS_ENTITY_A_VEHICLE" then return args[1].kind=="vehicle" end
  if name=="ENTITY::IS_ENTITY_IN_AIR" then return args[1].airborne or false end
  if name=="PED::IS_PED_SWIMMING" then return args[1].swimming or false end
  if name=="PLAYER::VI_GET_SECONDARY_PLAYER_PED" then return secondary_player end
  if name=="ENTITY::IS_ENTITY_ATTACHED" then return args[1].attached or false end
  if name=="ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY" then return args[1].attached_to==args[2] end
  if name=="VEHICLE::_0x535078529427C5E3" then return args[1]==0xc900111122223333 end
  if name=="ENTITY::IS_ENTITY_A_PED" then return args[1].kind=="ped" end
  if name=="PED::IS_PED_A_PLAYER" then return args[1]==player or args[1].human_player or false end
  if name=="PED::IS_PED_ON_FOOT" then return not (args[1].seated or args[1].exiting) end
  if name=="PED::IS_PED_GETTING_INTO_A_VEHICLE" then return args[1].entering or false end
  if name=="PED::IS_PED_DEAD_OR_DYING" then return args[1].dying or args[1].dead or false end
  if name=="PED::IS_PED_IN_ANY_VEHICLE" then return args[1].seated or false end
  if name=="PED::IS_PED_HUMAN" then return not args[1].animal end
  if name=="ENTITY::GET_ENTITY_HEALTH" then return args[1].hp or 100 end
  if name=="ENTITY::IS_ENTITY_A_MISSION_ENTITY" then return args[1].mission or false end
  if name=="ENTITY::SET_ENTITY_AS_MISSION_ENTITY" then
    assert(args[2] and not args[3])
    args[1].kept=true
  end
  if name=="ENTITY::DOES_ENTITY_BELONG_TO_THIS_SCRIPT" then return args[1].kept or false end
  if name=="ENTITY::IS_ENTITY_DEAD" then return args[1].dead or false end
  if name=="ENTITY::GET_ENTITY_COLLISION_DISABLED" then return args[1].collision==false end
  if name=="ENTITY::SET_ENTITY_COLLISION" then args[1].collision=args[2] end
  if name=="ENTITY::SET_ENTITY_HAS_GRAVITY" then args[1].gravity=args[2] end
  if name=="ENTITY::GET_ENTITY_COORDS" then
    return {x=args[1].x,y=args[1].y,z=args[1].z}
  end
  if name=="ENTITY::SET_ENTITY_COORDS_NO_OFFSET" and not args[1].refuse_position then
    args[1].x,args[1].y,args[1].z=args[2].x,args[2].y,args[2].z
  end
end
function frame(t)
  now=t
  for _,fn in ipairs(frames) do fn() end
end
function last_call(name)
  for i=#calls,1,-1 do if calls[i].name==name then return calls[i] end end
end
function count_calls(name)
  local n=0
  for _,call in ipairs(calls) do if call.name==name then n=n+1 end end
  return n
end
'''

def load_mod(saved_max=None, *, tracking=True):
    runtime = LuaRuntime(unpack_returned_tuples=True)
    runtime.execute(HOST)
    runtime.globals().store.track_aim = tracking
    if saved_max is not None:
        runtime.globals().store.deform_max = saved_max
    runtime.execute(Path(__file__).with_name("main.lua").read_text(encoding="utf-8"))
    return runtime


lua = load_mod()
lua.execute(r'''
assert(hotkeys.F18 and hooks.unload and pages[1].items["Give pistol"])
frame(100)
assert(count_calls("PLAYER::DISABLE_PLAYER_FIRING")==0)

pad_state={lb=true,left=true,lt=0,rt=0,rb=false}
frame(200)
assert(last_call("block_input").args[1]=="pad")
assert(last_call("PLAYER::DISABLE_PLAYER_FIRING").args[1]==0)
assert(last_call("PED::_0x4ED9C8D299271553").args[2]=="INPUT_ATTACK")
frame(230)
assert(pages[1].items["Magneto mode"].on==true)

pad_state={lb=false,left=false,lt=1,rt=0,rb=false}
free_aim=true
aim_entity=car
frame(300)
assert(car.kept and count_calls("ENTITY::SET_ENTITY_AS_MISSION_ENTITY")==1)
local lift=last_call("ENTITY::SET_ENTITY_VELOCITY")
assert(lift and lift.args[1]==car and lift.args[2].z>0)
local key="c900111122223333,0000444455556666"
assert(last_call("jamie.magneto.held").args[1]==key)
pad_state.rt=1
frame(450)
assert(last_call("VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED")==nil)

free_aim=false -- raw LT keeps the target latched
pad_state.rt=0
pad_state.rb=true
hooks["jamie.magneto.status"](nil,"ready")
car.z=4
frame(600)
assert(last_call("VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED").args[2])
assert(last_call("VEHICLE::_0xDD0FC4180A6C4582").args[2]==false)
assert(last_call("VEHICLE::SET_VEHICLE_CAN_BREAK").args[2])
assert(last_call("PHYSICS::SET_DISABLE_FRAG_DAMAGE").args[2]==false)
assert(last_call("jamie.magneto.press")==nil) -- not centered yet
car.z=4.8
frame(650)
assert(last_call("jamie.magneto.press").args[1]:sub(1,33)==key)
hooks["jamie.magneto.impact"](nil,"abcd,0000,13.0,0.0,0.0")
frame(651)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x==0)
hooks["jamie.magneto.impact"](nil,key..",38.0,0.0,0.0")
frame(665)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x==38)
assert(last_call("ENTITY::SET_ENTITY_ANGULAR_VELOCITY").args[2].x==0)
assert(count_calls("VEHICLE::SET_VEHICLE_BODY_HEALTH")==0)
assert(count_calls("VEHICLE::SET_VEHICLE_ENGINE_HEALTH")==0)

car.x=14
frame(850)
assert(last_call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET").args[1]==car)
assert(car.x==12)
pad_state.rb=false
frame(900)
assert(last_call("jamie.magneto.press").args[1]=="off")
assert(car.deformation==1)
assert(last_call("VEHICLE::SET_VEHICLE_ACT_AS_IF_HIGH_SPEED_FOR_FRAG_SMASHING").args[2]==false)
pad_state.lt=0
frame(950)
assert(last_call("VEHICLE::_0x900563B76B45FEF7").args[2]==1.0)
assert(last_call("ENTITY::SET_ENTITY_ANGULAR_VELOCITY").args[2].x==0)

local before_own=count_calls("jamie.magneto.held")
own_car=car
pad_state.lt=1
frame(1000)
assert(count_calls("jamie.magneto.held")==before_own)
assert(last_call("jamie.magneto.aim")) -- own vehicle excluded

own_car=nil
aim_entity=nil
target_entity=car
car.dead=true
frame(1100)
assert(last_call("PLAYER::GET_PLAYER_TARGET_ENTITY"))
assert(last_call("jamie.magneto.held").args[1]==key)
pad_state.lt=0
frame(1200)

target_entity=nil
ray_entity=car
pad_state.lt=1
frame(1300)
local nonce=last_call("jamie.magneto.aim").args[1]
local before_ray=count_calls("jamie.magneto.held")
hooks["jamie.magneto.aimhit"](nil,"000000,0000000000000002,0000000000000000")
assert(count_calls("jamie.magneto.held")==before_ray)
hooks["jamie.magneto.aimhit"](nil,nonce..","..key)
frame(1400)
assert(last_call("jamie.magneto.held").args[1]==key)
assert(count_calls("ENTITY::IS_ENTITY_DEAD")==0)

car.z=10
pad_state.rb=true
hooks["jamie.magneto.status"](nil,"ready")
frame(1500)
hooks["jamie.magneto.impact"](nil,key..",38,0,0")
frame(1600)
local capped=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2]
assert(capped.x>15 and capped.x<17) -- 38 m/s over 0.1 s, capped to 1.6 m
hooks.unload()
assert(car.deformation==1)
assert(count_calls("ENTITY::SET_ENTITY_AS_MISSION_ENTITY")==1)
assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==1)
assert(last_call("jamie.magneto.press").args[1]=="off")
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].y==0)
assert(last_call("ENTITY::SET_ENTITY_ANGULAR_VELOCITY").args[2].z==0)
assert(count_calls("WEAPON::SET_AMMO_IN_CLIP")==0)
assert(count_calls("WEAPON::SET_PED_AMMO_BY_TYPE")==0)
''')

# Use a new host to check timed release independently of unloading the mod.
lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pad_state={lt=1,rt=0,rb=false}
aim_entity=car
frame(100)
car.dead=true
frame(10100)
assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==0)
pad_state.lt=0
frame(10200)
frame(18199)
assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==0)
frame(18200)
assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==1)
local ref=last_call("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED").args[1]
assert(ref:i64(0)==0xc900111122223333 and ref:i64(8)==0x444455556666)
aim_entity={kind="vehicle",mission=true,x=12,y=0,z=0}
pad_state.lt=1
frame(18300)
assert(count_calls("ENTITY::SET_ENTITY_AS_MISSION_ENTITY")==1)
hooks.unload()
assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==1)
''')

# Simulate takeover from the tornado and a long squeeze. The multiplier
# increases without affecting the speed protocol or any unrelated vehicle.
lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pad_state={lt=1,rt=0,rb=false}
aim_entity=car
car.deformation=18
frame(300)
assert(car.deformation==1)
car.z=5
pad_state.rb=true
frame(400)
assert(car.deformation==1) -- missing plugin
local last=0
for step=1,80 do
  hooks["jamie.magneto.status"](nil,"ready")
  frame(400+125*step)
  assert(car.deformation>=12 and car.deformation<=48 and car.deformation>=last)
  if step==1 then assert(car.deformation<14) end
  if step==32 then
    assert(car.deformation==39)
    assert(last_call("jamie.magneto.press").args[1]:sub(-5)=="0.500")
  end
  if step>=64 then
    assert(car.deformation==48)
    assert(last_call("jamie.magneto.press").args[1]:sub(-5)=="1.000")
  end
  last=car.deformation
end
pad_state.rb=false
frame(10500)
assert(car.deformation==1)
assert(last_call("jamie.magneto.press").args[1]=="off")
pad_state.rb=true
frame(10550)
assert(car.deformation>12 and car.deformation<14) -- immediate restart
frame(13500) -- lost heartbeat while squeezing
assert(car.deformation==1)
assert(last_call("jamie.magneto.press").args[1]=="off")
hooks["jamie.magneto.status"](nil,"ready")
frame(13600)
assert(car.deformation>12)
pad_state.lt=0
frame(13700)
assert(car.deformation==1)
pad_state.lt=1
frame(13800)
assert(car.deformation>12)
hotkeys.F18()
assert(car.deformation==1)
assert(count_calls("VEHICLE::SET_VEHICLE_BODY_HEALTH")==0)
assert(count_calls("VEHICLE::SET_VEHICLE_ENGINE_HEALTH")==0)
for _,call in ipairs(calls) do
  if call.name=="VEHICLE::_0x900563B76B45FEF7" then assert(call.args[1]==car) end
end
''')

# Menu input, pressure release, button latching and stored settings.
lua = load_mod()
lua.execute(r'''
pad_state={lb=true,up=true,lt=0}
frame(10)
assert(focus_title==nil) -- unavailable until enabled
hotkeys.F18()
pad_state={lb=true,up=true,right=true,lt=0}
frame(50)
assert(focus_title==nil) -- reserve LB + Right for the tornado
pad_state={lt=1,rb=true}
aim_entity=car
hooks["jamie.magneto.status"](nil,"ready")
frame(100)
car.z=5
frame(200)
assert(car.deformation>=12)
pad_state.lb,pad_state.up=true,true
frame(250)
assert(focus_title=="Magneto controls" and last_call("slider").args[1]==48)
assert(last_call("block_input").args[1]=="pad")
assert(last_call("jamie.magneto.press").args[1]=="off" and car.deformation==1)
local held=count_calls("jamie.magneto.held")
slider_next=64
frame(300)
assert(focus_title=="Magneto controls" and store.deform_max==64)
pad_state.lb,pad_state.up=false,false
frame(350)
assert(last_call("slider").args[1]==64)
back=true
frame(400)
assert(focus_title==nil and count_calls("jamie.magneto.held")==held)
back=false
frame(450)
assert(car.deformation>16)
pad_state={lb=true,up=true,lt=0}
slider_next=1
frame(500)
assert(store.deform_max==1 and focus_title=="Magneto controls")
pad_state={lt=0}
frame(550)
pad_state={lb=true,up=true,lt=0}
frame(600)
assert(focus_title==nil)
pad_state={lt=1,rb=true}
frame(700)
assert(car.deformation==1)
pad_state={lb=true,up=true,lt=0}
frame(750)
hotkeys.F18()
assert(focus_title==nil)
''')

for saved_max, expected in [(64, 64), (1, 1), (7, 7), (80, 48), ("bad", 48), (2.5, 48)]:
    lua = load_mod(saved_max)
    lua.globals().expected = expected
    lua.execute(r'''
hotkeys.F18()
pad_state={lb=true,up=true,lt=0}
close_button=true
frame(100)
assert(focus_title==nil and last_call("slider").args[1]==expected)
pad_state={lt=1,rb=true}
aim_entity=car
for step=1,66 do
  hooks["jamie.magneto.status"](nil,"ready")
  frame(100+step*125)
  assert(car.deformation>=1 and car.deformation<=expected)
  if step==1 and expected>1 then assert(car.deformation<expected) end
  car.z=5
end
assert(car.deformation==expected)
close_button=false
pad_state={lb=true,up=true,lt=0}
frame(8500)
assert(focus_title=="Magneto controls" and car.deformation==1)
hooks.unload()
assert(focus_title==nil)
''')

# A brief Down tap may precede either the direct aim result or native ray.
# Consume it on acquisition once, then wait for the normal lift to finish.
for source in ["direct", "ray"]:
    lua = load_mod()
    lua.globals().source = source
    lua.execute(r'''
hotkeys.F18()
hooks["jamie.magneto.railstatus"](nil,"ready")
pad_state={lt=1,down=true}
frame(100)
assert(last_call("block_input").args[1]=="pad")
pad_state.down=false
frame(150)
if source=="direct" then
  aim_entity=car
else
  ray_entity=car
  local nonce=last_call("jamie.magneto.aim").args[1]
  hooks["jamie.magneto.aimhit"](nil,nonce..",c900111122223333,0000444455556666")
end
frame(400)
assert(last_call("text").args[1]:find("Lifting"))
assert(not last_call("jamie.magneto.train"))
car.z=5
frame(450)
frame(500)
assert(count_calls("jamie.magneto.train")==1)
assert(last_call("jamie.magneto.train").args[1]==last_call("jamie.magneto.held").args[1])
''')

for cancel in ["expired", "release", "menu", "off", "ped", "group", "settings",
               "lb", "no_aim", "no_bridge"]:
    lua = load_mod()
    lua.globals().cancel = cancel
    lua.execute(r'''
hotkeys.F18()
local rail=hooks["jamie.magneto.railstatus"]
if cancel~="no_bridge" then rail(nil,"ready") end
pad_state={lt=cancel=="no_aim" and 0 or 1,down=true}
frame(100)
pad_state.down=false
if cancel=="release" then pad_state.lt=0; mouse_state={right=true}; frame(120)
elseif cancel=="menu" then hooks.menu_opened(); hooks.menu_closed()
elseif cancel=="off" then hotkeys.F18(); hotkeys.F18()
elseif cancel=="ped" or cancel=="group" then
  local toggle=pages[1].items[cancel=="ped" and "Ped mode" or "Group mode"].fn
  toggle(true); toggle(false)
elseif cancel=="settings" then
  pad_state={lt=1,lb=true,up=true}; frame(120)
  back=true; pad_state={lt=1}; frame(140)
elseif cancel=="lb" then pad_state.lb=true; frame(120)
elseif cancel=="no_bridge" then rail(nil,"ready") end
aim_entity=car
pad_state={lt=1,down=cancel=="no_aim"}
frame(cancel=="expired" and 401 or 200)
assert(last_call("jamie.magneto.held"))
car.z=5
frame(500)
assert(not last_call("jamie.magneto.train") and car.deformation==1)
''')

# A single D-pad press queues while lifting. Trains supersede R1 until the
# collision settles, with no repeated launches while the button is held.
lua = load_mod(64)
lua.execute(r'''
hotkeys.F18()
aim_entity=car
pad_state={lt=1,down=true}
local train="jamie.magneto.train"
local rail=hooks["jamie.magneto.railstatus"]
frame(100)
assert(car.deformation==1 and count_calls(train)==0) -- no train heartbeat
rail(nil,"ready")
frame(200)
assert(count_calls(train)==0)
pad_state.down=false
frame(300)
pad_state.down=true
frame(400)
assert(last_call("text").args[1]:find("Lifting"))
assert(count_calls(train)==0 and car.deformation==1)
assert(last_call("block_input").args[1]=="pad")
pad_state.down=false
car.z=4.3
frame(500)
assert(count_calls(train)==0)
hooks["jamie.magneto.status"](nil,"ready")
pad_state.rb=true
car.z=4.8
frame(600)
assert(count_calls(train)==1 and last_call(train).args[1]==last_call("jamie.magneto.held").args[1])
assert(car.deformation==64 and count_calls("jamie.magneto.press")==0)
assert(last_call("VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED").args[2])
rail(nil,"loading")
frame(700)
assert(last_call("text").args[1]:find("Loading"))
rail(nil,"incoming")
frame(800)
assert(last_call("text").args[1]:find("incoming"))
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].z>0)
assert(count_calls("jamie.magneto.held")==8)
rail(nil,"hit")
frame(1149)
assert(car.deformation==64 and count_calls("jamie.magneto.press")==0)
frame(1150)
assert(car.deformation==1 and car.gravity and count_calls("jamie.magneto.press")==0)
pad_state.rb=false
frame(1160)
pad_state.rb=true
frame(1190)
assert(car.deformation>16 and car.deformation<18)
assert(last_call("jamie.magneto.press").args[1]~="off")
pad_state.rb=false
pad_state.down=true
frame(1200)
assert(count_calls(train)==1 and car.deformation==1)
rail(nil,"ready")
frame(4650) -- still holding after cooldown
rail(nil,"ready")
frame(4700)
assert(count_calls(train)==1)
pad_state.down=false
frame(4750)
pad_state.down=true
frame(4800)
assert(count_calls(train)==2 and car.deformation==64)
rail(nil,"failed")
frame(4850)
assert(car.deformation==1)
rail(nil,"ready")
frame(9000)
assert(count_calls(train)==2)
''')

# Give the physical Hauler run up to 450 ms without hover overwrites. A
# strike replaces the run-up timer with a fresh 80 ms, even after a retry.
for phase in ["expired", "strike", "retry", "drift", "release"]:
    lua = load_mod()
    lua.globals().phase = phase
    lua.execute(r'''
hotkeys.F18()
aim_entity=car
pad_state={lt=1}
local rail=hooks["jamie.magneto.railstatus"]
local velocity="ENTITY::SET_ENTITY_VELOCITY"
local cam="CAM::GET_GAMEPLAY_CAM_COORD"
rail(nil,"ready")
frame(100)
car.z=5
pad_state.down=true
frame(200)
rail(nil,"incoming")
frame(220)
rail(nil,"approach")
local writes, reads=count_calls(velocity),count_calls(cam)
car.x=12.4
frame(380)
assert(last_call("text").args[1]:find("incoming"))
assert(car.gravity==false and count_calls(velocity)==writes and count_calls(cam)==reads)
if phase=="drift" then
  car.x=13.8
  frame(400)
  assert(car.x==12 and count_calls(velocity)==writes+1)
elseif phase=="release" then
  pad_state.lt=0
  frame(400)
  assert(car.gravity and car.deformation==1 and last_call("jamie.magneto.train").args[1]=="off")
elseif phase=="expired" then
  rail(nil,"approach")
  frame(669)
  assert(count_calls(velocity)==writes)
  frame(670)
  assert(count_calls(velocity)==writes+1 and last_call(velocity).args[2].x<0)
  assert(count_calls(cam)==reads) -- keep the same anchor while awaiting strike
else
  if phase=="retry" then frame(630) end
  local strike=now
  rail(nil,"strike")
  frame(strike+40)
  rail(nil,"approach")
  rail(nil,"strike")
  frame(strike+79)
  assert(last_call("text").args[1]:find("closing"))
  assert(count_calls(velocity)==writes and count_calls(cam)==reads)
  frame(strike+80)
  assert(count_calls(velocity)==writes+1 and last_call(velocity).args[2].x<0)
end
''')

# An aligned locomotive can request one bounded impulse per sequence number.
# Hover waits for contact to settle, or catches a missed impulse early.
lua = load_mod(53)
lua.execute(r'''
hotkeys.F18()
aim_entity=car
pad_state={lt=1}
local rail=hooks["jamie.magneto.railstatus"]
local kick=hooks["jamie.magneto.railkick"]
local velocity="ENTITY::SET_ENTITY_VELOCITY"
local scale="VEHICLE::_0x900563B76B45FEF7"
local summaries={}
vh.log=function(msg) if msg:find("Magneto train kicks") then summaries[#summaries+1]=msg end end
rail(nil,"ready")
frame(100)
local key=last_call("jamie.magneto.held").args[1]
car.z=5
pad_state.down=true
frame(200)
local writes=count_calls(velocity)
kick(nil,key..",1,1.0,0") -- sent but no strike yet
frame(210)
assert(count_calls(velocity)==writes)
rail(nil,"strike")
kick(nil,nil)
kick(nil,"0000000000000000,0000000000000000,1,1,0")
for _,bad in ipairs({"0,1,0","7,1,0","1,0,0","1,1,1","1,nan,0","1,1..0,0","1,1,0junk"}) do
  kick(nil,key..","..bad)
end
frame(220)
assert(count_calls(velocity)==writes)
local boosts=count_calls(scale)
car.deformation=1
kick(nil,key..",1,+0.600000,-0.800000")
kick(nil,key..",1,-1,0") -- duplicate cannot replace a pending direction
frame(270)
local v=last_call(velocity).args[2]
assert(count_calls(velocity)==writes+1 and math.abs(v.x-18.6)<0.001 and math.abs(v.y+24.8)<0.001 and v.z==0)
assert(count_calls(scale)==boosts+1 and car.deformation==53 and store.deform_max==53)
car.x=13.55
kick(nil,key..",1,1,0")
frame(285) -- a miss used the full travel budget, so catch it immediately
assert(car.x==12 and last_call(velocity).args[2].x==0)
kick(nil,key..",2,-1,0")
frame(301)
assert(last_call(velocity).args[2].x==-52)
local before=count_calls(velocity)
frame(317)
frame(380)
assert(count_calls(velocity)==before)
frame(381)
assert(last_call(velocity).args[2].x==0)
boosts=count_calls(scale)
kick(nil,key..",1,1,0")
frame(400)
kick(nil,key..",3,1,0")
frame(527) -- stale
kick(nil,key..",3,1,0")
frame(543)
car.x=12.7
kick(nil,key..",4,1,0")
frame(559) -- target out of centre
car.x=12
frame(575)
assert(count_calls(scale)==boosts)
kick(nil,key..",5,0,1")
frame(591)
assert(last_call(velocity).args[2].y==52)
frame(607)
kick(nil,key..",6,1,0")
rail(nil,"closed")
frame(623)
kick(nil,key..",6,1,0")
frame(639)
assert(count_calls(scale)==boosts+1 and last_call(velocity).args[2].x==0)
assert(count_calls("jamie.magneto.press")==0)
assert(#summaries==0)
frame(957)
assert(#summaries==1 and summaries[1]:find("3 accepted, 3 dropped, peak travel 1.55 m",1,true))
''')

# At 20 FPS a braced hit should get two physics steps before the hover
# resumes. Releasing aim interrupts the second pass even while R1 is held.
lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pad_state={lt=1}
aim_entity=car
local rail=hooks["jamie.magneto.railstatus"]
local kick=hooks["jamie.magneto.railkick"]
local velocity="ENTITY::SET_ENTITY_VELOCITY"
local angular="ENTITY::SET_ENTITY_ANGULAR_VELOCITY"
local coords="ENTITY::SET_ENTITY_COORDS_NO_OFFSET"
local summaries={}
vh.log=function(msg) if msg:find("Magneto train kicks") then summaries[#summaries+1]=msg end end
rail(nil,"ready")
hooks["jamie.magneto.status"](nil,"ready")
frame(100)
local key=last_call("jamie.magneto.held").args[1]
car.z=5
pad_state.down,pad_state.rb=true,true
frame(200)
rail(nil,"strike")
car.x=13.25
local moves=count_calls(velocity)
frame(250)
assert(car.x==13.25 and count_calls(velocity)==moves and count_calls(coords)==0)
frame(300)
assert(car.x==12 and count_calls(coords)==1)
kick(nil,key..",2,1,0")
frame(350)
assert(math.abs(last_call(velocity).args[2].x-31)<0.001)
moves=count_calls(velocity)
local turns=count_calls(angular)
car.x=12.35
frame(400)
assert(count_calls(velocity)==moves and count_calls(angular)==turns and count_calls(coords)==1)
frame(450)
assert(count_calls(velocity)==moves+1 and last_call(velocity).args[2].x<0)
car.x=12
frame(500)
frame(550)
kick(nil,key..",3,-1,0")
frame(600)
assert(math.abs(last_call(velocity).args[2].x+31)<0.001)
car.x=11.39
pad_state.lt=0
frame(650)
assert(last_call("jamie.magneto.train").args[1]=="off")
assert(last_call(velocity).args[2].x==0 and car.gravity and car.deformation==1)
assert(#summaries==1 and summaries[1]:find("2 accepted, 0 dropped, peak travel 0.61 m",1,true))
moves=count_calls(velocity)
kick(nil,key..",4,1,0")
frame(900)
assert(count_calls(velocity)==moves and #summaries==1 and not last_call("jamie.magneto.press"))
''')

# The 1.70 m anchor restraint catches a rebound even if the impulse started
# off centre and the car travelled less than its 1.55 m individual budget.
lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pad_state={lt=1}
aim_entity=car
local rail=hooks["jamie.magneto.railstatus"]
rail(nil,"ready")
frame(100)
local key=last_call("jamie.magneto.held").args[1]
car.z=5
pad_state.down=true
frame(200)
rail(nil,"strike")
car.x=12.4
hooks["jamie.magneto.railkick"](nil,key..",1,1,0")
frame(220)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x==52)
car.x=13.72
frame(240)
assert(car.x==12 and last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x==0)
''')

for outcome, contacts in [("hit", "2/2"), ("partial", "1/2"), ("miss", "0/2"), ("closed", "Noses touched")]:
    lua = load_mod()
    lua.globals().outcome = outcome
    lua.globals().contacts = contacts
    lua.execute(r'''
hotkeys.F18()
aim_entity=car
car.collision=false
pad_state={lt=1}
local rail=hooks["jamie.magneto.railstatus"]
local velocity="ENTITY::SET_ENTITY_VELOCITY"
rail(nil,"ready")
frame(100)
car.z=5
pad_state.down=true
frame(200)
assert(car.collision and car.gravity==false and car.deformation==48)
assert(last_call("PHYSICS::ACTIVATE_PHYSICS").args[1]==car)
local writes=count_calls(velocity)
rail(nil,"incoming")
frame(300)
assert(count_calls(velocity)==writes)
rail(nil,"strike")
car.x=12.45
frame(340)
rail(nil,"strike")
frame(379)
assert(count_calls(velocity)==writes)
frame(380)
assert(count_calls(velocity)==writes+1 and last_call(velocity).args[2].x<0)
frame(410)
assert(count_calls(velocity)==writes+1)
car.x=14
frame(420)
assert(car.x==12)
rail(nil,outcome)
assert(notes[#notes]:find(contacts))
frame(769)
if outcome~="miss" then assert(car.gravity==false and car.deformation==48) end
frame(770)
assert(car.gravity and not car.collision and car.deformation==1)
''')

# D-pad cancellation shares the same release path as changing modes, losing
# the aimed car, opening settings, unloading the script or dropping L2.
for exit_case in ["release", "toggle", "settings", "unload", "timeout", "heartbeat"]:
    lua = load_mod()
    lua.globals().exit_case = exit_case
    lua.execute(r'''
hotkeys.F18()
pad_state={lt=1,rb=true}
aim_entity=car
local train="jamie.magneto.train"
local rail=hooks["jamie.magneto.railstatus"]
hooks["jamie.magneto.status"](nil,"ready")
rail(nil,"ready")
frame(100)
car.z=5
frame(200)
pad_state.down=true
frame(300)
assert(last_call("jamie.magneto.press").args[1]=="off")
assert(count_calls(train)==1 and car.deformation==48)
local kick=hooks["jamie.magneto.railkick"]
local key=last_call("jamie.magneto.held").args[1]
rail(nil,"strike")
kick(nil,key..",1,1,0")
pad_state.rb=false
if exit_case=="release" then pad_state.lt=0; frame(400)
elseif exit_case=="toggle" then hotkeys.F18()
elseif exit_case=="settings" then pad_state={lb=true,up=true}; frame(400)
elseif exit_case=="unload" then hooks.unload()
elseif exit_case=="timeout" then
  for t=1300,5300,1000 do rail(nil,"ready"); frame(t) end
  assert(car.deformation==48 and count_calls(train)==1)
  frame(6300)
else frame(3300) end
assert(count_calls(train)==2 and last_call(train).args[1]=="off")
assert(car.deformation==1 and car.gravity and car.collision)
rail(nil,"hit") -- stale reply can't re-arm
kick(nil,key..",2,1,0")
for _,call in ipairs(calls) do
  if call.name=="ENTITY::SET_ENTITY_VELOCITY" then assert(call.args[2].x==0) end
end
assert(car.deformation==1)
''')

lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pad_state={lt=1,down=true}
aim_entity=car
hooks["jamie.magneto.railstatus"](nil,"ready")
frame(100)
frame(2100)
car.z=5
frame(2200)
assert(count_calls("jamie.magneto.train")==0 and car.deformation==1) -- expired lift queue
''')

# Throw operates on a fresh R2 edge only and cancels the train/jaw before
# setting the velocity. Re-aim requires letting go of L2, even if R2 cycles.
for attack in ["jaw", "rail"]:
    lua = load_mod()
    lua.globals().attack = attack
    lua.execute(r'''
hotkeys.F18()
aim_entity=car
pad_state={lt=1,rt=1}
hooks["jamie.magneto.railstatus"](nil,"ready")
hooks["jamie.magneto.status"](nil,"ready")
frame(100)
car.z=5
frame(200)
assert(count_calls("ENTITY::SET_ENTITY_MAX_SPEED")==0)
pad_state.rt=0
pad_state.rb=attack=="jaw"
pad_state.down=attack=="rail"
frame(300)
if attack=="rail" then
  hooks["jamie.magneto.railstatus"](nil,"strike")
  hooks["jamie.magneto.railkick"](nil,last_call("jamie.magneto.held").args[1]..",1,0,1")
end
camera_rot={x=math.pi/6,y=0,z=math.pi/2}
pad_state.rt=1
pad_state.rb,pad_state.down=true,true
frame(400)
local source=attack=="jaw" and "jamie.magneto.press" or "jamie.magneto.train"
assert(last_call(source).args[1]=="off")
if attack=="rail" then assert(car.gravity and car.collision) end
assert(car.deformation==1)
local v=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2]
assert(math.abs(v.x+134.112*math.sqrt(3)/2)<0.001)
assert(math.abs(v.y)<0.001 and math.abs(v.z-67.056)<0.001)
assert(math.abs(math.sqrt(v.x^2+v.y^2+v.z^2)-134.112)<0.001)
assert(last_call("ENTITY::SET_ENTITY_MAX_SPEED").args[2]==134.112)
local held=count_calls("jamie.magneto.held")
local firing=count_calls("PLAYER::DISABLE_PLAYER_FIRING")
frame(500)
pad_state.rt=0
frame(600)
pad_state.rt=1
frame(700)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2]==v)
assert(count_calls("jamie.magneto.held")==held)
assert(count_calls("PLAYER::DISABLE_PLAYER_FIRING")==firing+3)
pad_state={lt=0,rt=0}
frame(800)
pad_state.lt=1
frame(900)
assert(count_calls("jamie.magneto.held")==held+1)
car.z=10
frame(1000)
pad_state.rt=1
camera_rot={x=0,y=0,z=0}
frame(1100)
assert(count_calls("ENTITY::SET_ENTITY_MAX_SPEED")==2)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].y==134.112)
''')

lua = load_mod()
lua.execute(r'''
hotkeys.F18()
aim_entity=car
pad_state={lt=1,rb=true}
hooks["jamie.magneto.status"](nil,"ready")
frame(100)
car.z=5
frame(200)
hooks["jamie.magneto.impact"](nil,last_call("jamie.magneto.held").args[1]..",38,0,0")
frame(230)
local first=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x
frame(260)
local second=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x
assert(first==38 and math.abs(0.03*(first+second)-1.60)<0.001)
frame(270)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].x==0)
''')
print("Magneto hold, pressure, 300 mph throw, train controls, one-frame kicks, heartbeat, cooldown and cleanup checks passed")

# Bridge-marked aircraft can be acquired beyond the normal 65 m ray. Move
# the simulated airframe each frame, with gravity and varying frame lengths.
for tracking in (True, False):
    lua = load_mod(tracking=tracking)
    lua.globals().tracking = tracking
    lua.execute(r'''
hotkeys.F18()
camera_pos={x=0,y=0,z=2}
camera_rot.x=math.pi/6
car.x,car.y,car.z=0,1700,984
ray_entity=car -- the native's model list may succeed when the Lua predicate does not
pad_state={lt=1}
frame(100)
local nonce=last_call("jamie.magneto.aim").args[1]
assert(nonce=="100")
local key="c900111122223333,0000444455556666"
hooks["jamie.magneto.aimhit"](nil,nonce..","..key..",plane")
local vname="ENTITY::SET_ENTITY_VELOCITY"
local elapsed=100
local arrived=false
for step=1,265 do
  local ms=({35,50,45,40,50})[(step-1)%5+1]
  elapsed=elapsed+ms
  if step==3 then car.mission=true end -- recently pinned by this script
  if step==5 then
    camera_rot.z=-math.pi/2
    pad_state.rt,pad_state.rb,pad_state.down=1,true,true
    hooks["jamie.magneto.railstatus"](nil,"ready")
    hooks["jamie.magneto.status"](nil,"ready")
  elseif step==10 then pad_state.rt,pad_state.rb,pad_state.down=0,false,false end
  frame(elapsed)
  local v=last_call(vname).args[2]
  assert(last_call(vname).args[1]==car and math.sqrt(v.x^2+v.y^2+v.z^2)<=260.001)
  if step==1 then
    assert(car.kept and v.z<0 and v.y<0 and last_call("jamie.magneto.held").args[1]==key)
    assert(last_call("text").args[1]:find("Pulling plane") and last_call("text").args[1]:find(" m"))
  end
  assert(not last_call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET"))
  assert(not last_call("ENTITY::SET_ENTITY_MAX_SPEED"))
  assert(not last_call("jamie.magneto.press") and not last_call("jamie.magneto.train"))
  for _,call in ipairs(calls) do
    if call.name=="MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD" then assert(call.args[1].z<30) end
  end
  local dt=ms/1000
  car.x,car.y,car.z=car.x+dt*v.x,car.y+dt*v.y,car.z+dt*v.z-4.905*dt*dt
  if last_call("text").args[1]:find("R1 crush") then arrived=true break end
end
assert(arrived and count_calls("jamie.magneto.held")>40)
local horizon=math.cos(math.pi/6)*50
assert(math.abs(car.x-(tracking and horizon or 0))<0.5)
assert(math.abs(car.y-(tracking and 0 or horizon))<0.5 and math.abs(car.z-26.95)<0.5)
hooks["jamie.magneto.status"](nil,"ready")
pad_state.rb=true
frame(elapsed+45)
assert(last_call("jamie.magneto.press").args[1]:sub(1,33)==key)
pad_state.rb,pad_state.rt=false,1
frame(elapsed+90)
assert(last_call("jamie.magneto.press").args[1]=="off")
assert(last_call("ENTITY::SET_ENTITY_MAX_SPEED").args[2]==134.112)
local v=last_call(vname).args[2]
assert(math.abs(math.sqrt(v.x^2+v.y^2+v.z^2)-134.112)<0.01)
''')

# A distant jet can keep its scripted flight path or ignore all velocity
# writes. Simulate both, plus letting go while position corrections run.
for flight in ("outbound", "stationary", "cancel", "persistent"):
    lua = load_mod()
    lua.globals().flight = flight
    lua.execute(r'''
hotkeys.F18()
camera_pos={x=0,y=0,z=0}
camera_rot.x=math.pi/6
local cos=math.cos(camera_rot.x)
car.x,car.y,car.z=0,1341*cos,670.5
car.airborne,car.plane=true,true
local function range() return math.sqrt(car.x^2+car.y^2+car.z^2) end
local function error_to_hold() return math.sqrt(car.x^2+(car.y-50*cos)^2+(car.z-24.95)^2) end
local coords="ENTITY::SET_ENTITY_COORDS_NO_OFFSET"
local velocity="ENTITY::SET_ENTITY_VELOCITY"
local angular="ENTITY::SET_ENTITY_ANGULAR_VELOCITY"
local spawns=0
vh.spawn_vehicle=function() spawns=spawns+1 end
pad_state={lt=1}
ray_entity=car
frame(100)
local nonce=last_call("jamie.magneto.aim").args[1]
hooks["jamie.magneto.aimhit"](nil,nonce..",c900111122223333,0000444455556666,plane")
local at,corrections,arrived,previous=100,0,false,error_to_hold()
for step=1,200 do
  at=at+50
  local x,y,z,offset=car.x,car.y,car.z,#calls
  frame(at)
  if step==1 then
    assert(car.kept and math.abs(range()-1341)<0.01)
    car.mission=true -- pinned by our own script
  end
  local travel=0
  for i=offset+1,#calls do
    local call=calls[i]
    assert(call.name~="VEHICLE::CREATE_VEHICLE" and call.name~="ENTITY::DELETE_ENTITY")
    if call.name==coords then
      assert(call.args[1]==car)
      local p=call.args[2]
      local delta=math.sqrt((p.x-x)^2+(p.y-y)^2+(p.z-z)^2)
      travel=travel+delta
      if delta>0 then corrections=corrections+1 end
      x,y,z=p.x,p.y,p.z
    end
  end
  assert(travel<25, "unbounded 50 ms plane correction")
  if flight=="cancel" and corrections>=6 then
    assert(range()>500)
    break
  end
  if last_call("text").args[1]:find("R1 crush") then
    assert(error_to_hold()<0.6 and math.abs(range()-50)<0.6)
    arrived=true
    break
  end
  if step%20==0 then
    assert(error_to_hold()<previous, flight.." plane stalled at "..range().." m")
    previous=error_to_hold()
  end
  if flight=="outbound" or flight=="persistent" then
    if range()>100 or flight=="persistent" then
      -- At 30 m/s the AI flies another 1.5 m per frame, ignoring velocity.
      car.x,car.y=car.x+0.9,car.y+1.2
    else
      local v=last_call(velocity).args[2]
      car.x,car.y,car.z=car.x+0.05*v.x,car.y+0.05*v.y,car.z+0.05*v.z
    end
  end
end
assert(spawns==0 and count_calls("jamie.magneto.aim")==1)
assert(corrections>=6 and (flight=="cancel" or arrived), flight.." did not complete in 10 seconds")
if flight=="persistent" then
  for _=1,12 do
    car.x,car.y=car.x+0.9,car.y+1.2
    at=at+50
    frame(at)
    assert(error_to_hold()<0.6 and last_call("text").args[1]:find("R1 crush"))
  end
end
local n=count_calls(coords)
pad_state.lt=0
frame(at+50)
local v=last_call(velocity).args[2]
assert(v.x==0 and v.y==0 and v.z==0 and count_calls(coords)==n)
if flight=="cancel" then assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==1) end
local pushes,turns,held=count_calls(velocity),count_calls(angular),count_calls("jamie.magneto.held")
for t=at+100,at+1000,50 do frame(t) end
assert(count_calls(coords)==n and count_calls(velocity)==pushes and count_calls(angular)==turns)
assert(count_calls("jamie.magneto.held")==held)
''')
# If the simulation rejects both velocity and coordinates, fail cleanly.
# Holding L2 must not start another capture loop after the failed pull.
for distance in (1341, 53):
    lua = load_mod()
    lua.globals().refused_distance = distance
    lua.execute(r'''
hotkeys.F18()
camera_pos={x=0,y=0,z=0}
camera_rot.x=math.pi/6
ray_entity=car
pad_state={lt=1}
frame(100)
hooks["jamie.magneto.aimhit"](nil,"100,c900111122223333,0000444455556666,plane")
car.refuse_position=true
for t=150,3100,50 do
  car.x,car.y,car.z=0,refused_distance*math.cos(camera_rot.x),refused_distance*0.5
  frame(t)
end
local coords="ENTITY::SET_ENTITY_COORDS_NO_OFFSET"
local writes=count_calls(coords)
assert(writes>0 and count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==1)
assert(count_calls("jamie.magneto.aim")==1 and notes[#notes]:find("resisted"))
frame(3200)
assert(count_calls(coords)==writes and count_calls("jamie.magneto.aim")==1)
pad_state.lt=0
frame(3250)
pad_state.lt=1
frame(3300)
assert(count_calls("jamie.magneto.aim")==2)
''')
print("Plane fallback against scripted flight and stationary physics, step limits, rejection and cancellation passed")

for case in ("ordinary", "direct_far", "old_nonce", "old_reply", "delayed_frame", "own", "mission",
             "attached", "ped", "too_far", "release", "menu", "settings", "switch", "missing_camera"):
    lua = load_mod()
    lua.globals().case = case
    lua.execute(r'''
hotkeys.F18()
camera_pos={x=0,y=0,z=2}
car.x,car.y,car.z=0,1500,400
ray_entity=car
pad_state={lt=1}
if case=="own" then own_car=car
elseif case=="mission" then car.mission=true
elseif case=="attached" then car.attached=true
elseif case=="ped" then ray_entity=other
elseif case=="too_far" then car.y=2501
elseif case=="missing_camera" then camera_pos=nil
elseif case=="direct_far" then aim_entity=car; car.plane,car.airborne=true,true end
frame(100)
local nonce=last_call("jamie.magneto.aim").args[1]
local key="c900111122223333,0000444455556666"
if case=="old_nonce" then nonce="99"
elseif case=="old_reply" then now=500
elseif case=="menu" then hooks.menu_opened(); hooks.menu_closed()
elseif case=="switch" then pages[1].items["Ped mode"].fn(true)
elseif case=="settings" then pad_state={lb=true,up=true}
elseif case=="release" then pad_state.lt=0 end
local suffix=(case=="ordinary" or case=="direct_far") and "" or ",plane"
hooks["jamie.magneto.aimhit"](nil,nonce..","..key..suffix)
frame((case=="old_reply" or case=="delayed_frame") and 520 or 145)
assert(not last_call("jamie.magneto.held") and not last_call("ENTITY::SET_ENTITY_VELOCITY"))
assert(not last_call("ENTITY::SET_ENTITY_AS_MISSION_ENTITY"))
''')

lua = load_mod()
lua.execute(r'''
hotkeys.F18()
camera_pos={x=0,y=0,z=2}
car.x,car.y,car.z,car.plane,car.airborne=0,25,20,true,true
aim_entity=car
pad_state={lt=1}
frame(100)
assert(last_call("text").args[1]:find("Pulling plane"))
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].z<0)
pad_state.lt=0
frame(150)
local v=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2]
assert(v.x==0 and v.y==0 and v.z==0)
assert(count_calls("ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED")==1)
local writes=count_calls("ENTITY::SET_ENTITY_VELOCITY")
frame(200)
assert(count_calls("ENTITY::SET_ENTITY_VELOCITY")==writes)
''')
print("Airborne plane range, tracking, fixed aim, velocity pull, handoff, drop and stale hit checks passed")

for tag, distance, expected in (("boat", 355, True), ("heli", 1150, True),
                                ("boat", 560, False), ("heli", 2520, False),
                                ("other", 150, False)):
    lua = load_mod()
    lua.globals().tag, lua.globals().distance, lua.globals().expected = tag, distance, expected
    lua.execute(r'''
hotkeys.F18()
camera_pos={x=0,y=0,z=2}
car.x,car.y,car.z=0,distance,tag=="heli" and 180 or 1
ray_entity=car
pad_state={lt=1}
frame(100)
hooks["jamie.magneto.aimhit"](nil,"100,c900111122223333,0000444455556666,"..tag)
frame(145)
if expected then
  local vel=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2]
  assert(vel.y<0 and (tag~="heli" or vel.z<0))
  assert(last_call("text").args[1]:find(tag=="boat" and "Pulling boat" or "Pulling helicopter"))
else
  assert(not last_call("jamie.magneto.held") and not last_call("ENTITY::SET_ENTITY_VELOCITY"))
end
''')
print("Helicopter and boat grabs, distance limits, and invalid type checks passed")

lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pad_state={lt=1,lb=true,down=true}
frame(10)
frame(50)
assert(pages[1].items["Ped mode"].on)
pad_state={lt=1,rb=true}
for i,v in ipairs({car,player, {kind="ped",human_player=true}, {kind="ped",animal=true},
  {kind="ped",mission=true}, {kind="ped",seated=true,x=12,y=0,z=0}, {kind="ped",dead=true},
  {kind="ped",x=88,y=0,z=0}}) do
  aim_entity=v
  frame(100+i*10)
end
assert(not last_call("ENTITY::SET_ENTITY_VELOCITY"))
aim_entity=other
frame(300)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[1]==other)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[2].z>0)
assert(last_call("jamie.magneto.held") and not last_call("jamie.magneto.train"))
other.z=5
pad_state.down=true
pad_state.rt=1
for t=400,1000,100 do frame(t) end
assert(last_call("pose") and last_call("PED::APPLY_DAMAGE_TO_PED").args[1]==other)
assert(not last_call("jamie.magneto.press") and not last_call("jamie.magneto.train"))
assert(not last_call("ENTITY::SET_ENTITY_MAX_SPEED"))
pad_state.rb=false
frame(1100)
assert(last_call("pose_clear").args[1]==other)
pad_state.rb=true
for t=1200,5400,100 do frame(t) end
assert(count_calls("PED::EXPLODE_PED_HEAD")==0)
assert(last_call("jamie.magneto.pedfx").args[1]:sub(-2)==",8")
frame(5900)
assert(last_call("jamie.magneto.pedfx").args[1]=="off")
assert(last_call("PED::APPLY_DAMAGE_TO_PED").args[2]>100)
local n=count_calls("jamie.magneto.held")
frame(5910)
assert(count_calls("jamie.magneto.held")==n)
pad_state={lt=0}
frame(5920)
aim_entity=nil
ray_entity=other
pad_state.lt=1
frame(6150)
local nonce=last_call("jamie.magneto.aim").args[1]:match("^(%d+),ped$")
assert(nonce)
hooks["jamie.magneto.aimhit"](nil,nonce..",0000000000000003,0000000000000000")
frame(5870)
assert(last_call("jamie.magneto.held").args[1]=="0000000000000003,0000000000000000")
other.z=10
pad_state.rb=true
frame(6000)
local resets=count_calls("pose_clear")
pad_state={lb=true,down=true}
frame(6100)
frame(6200)
assert(not pages[1].items["Ped mode"].on and count_calls("pose_clear")==resets+1)
aim_entity=car
pad_state={lt=1}
frame(6300)
assert(last_call("ENTITY::SET_ENTITY_VELOCITY").args[1]==car)
hooks.unload()
''')
print("Ped mode filters, controls, pose reset, aim ray, finishing effect and vehicle handoff passed")

# Leave the transition under test control. A successful exit request does
# not mean the game has released the seat or finished the exit animation.
SEATED = r'''
hotkeys.F18()
pages[1].items["Ped mode"].fn(true)
pad_state={lt=1,rb=true}
camera_pos={x=0,y=0,z=2}
car.x,car.y=0,12
other.x,other.y,other.seated,other.vehicle=0.2,12,true,car
aim_entity=other
warp,leave="PED::_WARP_PED_OUT_OF_VEHICLE","TASK::TASK_LEAVE_ANY_VEHICLE"
velocity="ENTITY::SET_ENTITY_VELOCITY"
function no_lift()
  for _,name in ipairs({velocity,"ENTITY::SET_ENTITY_COORDS_NO_OFFSET","TASK::TASK_KNOCKED_OUT",
                        "jamie.magneto.held","jamie.magneto.pedfx","PED::APPLY_DAMAGE_TO_PED"}) do
    assert(not last_call(name),name)
  end
end
'''
for case in ("direct", "car", "boat", "helicopter", "seat_attachment", "fallback"):
    lua = load_mod()
    lua.globals().case = case
    lua.execute(SEATED + r'''
local key="c900111122223333,0000444455556666"
warp_missing=case=="fallback"
if case=="seat_attachment" then other.attached,other.attached_to=true,car end
if case=="car" or case=="boat" or case=="helicopter" then
  -- The free-aim buffer contains a vehicle. Only the native ray returns
  -- the selected occupant, whose two-cell key must survive losing aim.
  car[case]=true
  aim_entity,ray_entity=car,other
  frame(100)
  no_lift()
  assert(not last_call(warp) and not last_call(leave))
  local nonce=last_call("jamie.magneto.aim").args[1]:match("^(%d+),ped$")
  key="0000000000000003,feed0123456789ab"
  hooks["jamie.magneto.aimhit"](nil,nonce..","..key)
end
frame(120)
assert(last_call(warp) and last_call(warp).args[1]==other,case)
if warp_missing then
  local a=last_call(leave).args
  assert(a[1]==other and a[2]==0 and a[3]==0)
end
-- Moving the reticle onto a second NPC must not change the pending target.
aim_entity,ray_entity={kind="ped",x=-1,y=13,z=1},nil
for t=150,550,50 do frame(t) end
other.attached,other.attached_to,other.vehicle=false,nil,nil
frame(600)
other.seated,other.exiting=false,true
frame(650)
no_lift()
if case=="boat" then other.swimming=true
elseif case=="helicopter" then other.airborne=true
else other.exiting=false end
frame(700)
local lift=last_call(velocity)
assert(lift and lift.args[1]==other and lift.args[2].z>0,case)
assert(last_call("jamie.magneto.held").args[1]==key)
assert(last_call("jamie.magneto.pedfx").args[1]==key..",0")
assert(count_calls(warp)==1 and count_calls(leave)==(warp_missing and 1 or 0))
assert(not car.kept and not last_call("jamie.magneto.press") and not last_call("jamie.magneto.train"))
local n=count_calls(velocity)
pad_state.lt=0
frame(750)
frame(1000)
assert(count_calls(velocity)==n and last_call("jamie.magneto.pedfx").args[1]=="off")
hooks.unload()
''')

for case in ("player", "human_player", "mission", "animal", "dead", "dying", "hidden", "attached", "entering",
             "own_car", "mission_car", "attached_car", "missing_car", "too_far"):
    lua = load_mod()
    lua.globals().case = case
    lua.execute(SEATED + r'''
if case=="player" then aim_entity,player.seated,own_car=player,true,car
elseif case=="own_car" then own_car=car
elseif case=="mission_car" then car.mission=true
elseif case=="attached_car" then car.attached=true
elseif case=="missing_car" then other.vehicle=nil
elseif case=="too_far" then car.y,other.y=90,90
else other[case]=true end
frame(100)
frame(400)
assert(not last_call(warp) and not last_call(leave),case)
no_lift()
''')

for case in ("release", "menu", "off", "lost_weapon", "switch_car", "car_gone", "protected", "timeout"):
    lua = load_mod()
    lua.globals().case = case
    lua.execute(SEATED + r'''
frame(100)
assert(count_calls(warp)==1)
if case=="release" then pad_state.lt=0
elseif case=="menu" then hooks.menu_opened()
elseif case=="off" then hotkeys.F18()
elseif case=="lost_weapon" then held_weapon=456
elseif case=="switch_car" then other.vehicle={kind="vehicle",x=0,y=13,z=0}
elseif case=="car_gone" then car.gone=true
elseif case=="protected" then other.mission=true
elseif case=="timeout" then
  for t=200,4800,100 do frame(t) end
  assert(count_calls(warp)==1 and not last_call(leave))
  no_lift()
  pad_state.lt=0
  frame(4900)
  pad_state.lt=1
  frame(5000)
  assert(count_calls(warp)==2) -- only a fresh aim can retry
  return
end
frame(200)
if case=="menu" then hooks.menu_closed() end
if case=="off" then hotkeys.F18() end
pad_state.lt,held_weapon,other.mission,car.gone=1,123,false,false
aim_entity,other.vehicle,other.seated=nil,nil,false
frame(400)
assert(count_calls(warp)==1 and not last_call(leave),case)
no_lift()
hooks.unload()
''')
print("Seated NPC selection, one exit, on-foot handoff, player and mission guards, cancellation and timeout passed")

# Accepted cuts stay alive until the delayed finishing damage.
lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pages[1].items["Ped mode"].fn(true)
aim_entity=other
pad_state={lt=1,rb=true}
frame(50)
other.z=5
for t=150,4200,100 do frame(t) end
local count=count_calls("PED::APPLY_DAMAGE_TO_PED")
assert(count==7)
local stages={}
for _,call in ipairs(calls) do
  if call.name=="jamie.magneto.pedfx" then
    stages[#stages+1]=call.args[1]:sub(-1)
  end
end
assert(table.concat(stages)=="012345678")
hooks["jamie.magneto.pedresult"](nil,"accepted")
for t=4250,5200,50 do frame(t) end
assert(last_call("jamie.magneto.pedfx").args[1]=="off")
assert(count_calls("PED::APPLY_DAMAGE_TO_PED")==count+1)
assert(last_call("PED::APPLY_DAMAGE_TO_PED").args[2]>100)
assert(count_calls("jamie.magneto.pedfx")==10)
hooks.unload()
''')
print("All eight pressure events emitted once; accepted cuts precede finishing damage")

lua = load_mod()
lua.execute(r'''
hotkeys.F18()
pages[1].items["Ped mode"].fn(true)
aim_entity=other
pad_state={lt=1,rb=true}
frame(50)
hooks["jamie.magneto.pedresult"](nil,"protected")
other.z=5
for t=150,5200,100 do frame(t) end
assert(last_call("jamie.magneto.pedfx").args[1]=="off")
assert(count_calls("PED::APPLY_DAMAGE_TO_PED")==0)
hooks.unload()
''')
print("Protected target is released without pressure or damage fallback")

for kind in ["ped", "vehicle"]:
    lua = load_mod()
    lua.globals().kind = kind
    lua.execute(r'''
hotkeys.F18()
local ped=kind=="ped"
if ped then pages[1].items["Ped mode"].fn(true) end
camera_pos={x=0,y=0,z=2}
aim_entity=ped and other or car
aim_entity.x,aim_entity.y=0,15
pad_state={lt=1}
local function step(t)
  frame(t)
  local v=last_call("ENTITY::SET_ENTITY_VELOCITY").args[2]
  assert(math.sqrt(v.x*v.x+v.y*v.y+v.z*v.z) < 49)
  for _,axis in ipairs({"x","y","z"}) do aim_entity[axis]=aim_entity[axis]+v[axis]*0.05 end
end
for t=50,600,50 do step(t) end
local distance=math.sqrt(229)
assert(math.abs(aim_entity.y-distance)<0.05 and aim_entity.z>1.7)
camera_rot.z=-math.pi/2
camera_rot.x=math.pi/6
camera_pos.x=1.5
for t=650,1800,50 do step(t) end
assert(math.abs(aim_entity.x-(1.5+math.sqrt(3)*distance/2))<0.05)
assert(math.abs(aim_entity.y)<0.05)
assert(math.abs(aim_entity.z-(2+distance/2))<0.20)
camera_rot.x=-0.62
for t=1850,2750,50 do step(t) end
assert(aim_entity.z>=0.3 and aim_entity.z<=0.65)
assert(not last_call("ENTITY::SET_ENTITY_COORDS_NO_OFFSET"))
pad_state.lt=0
frame(2800)
local n=count_calls("ENTITY::SET_ENTITY_VELOCITY")
frame(3000)
assert(n==count_calls("ENTITY::SET_ENTITY_VELOCITY"))
''')
print("Camera tracking for both modes, 90 degree turn, translation, pitch, clearance and drop passed")

lua = load_mod(53)
lua.execute(r'''
hotkeys.F18()
local group="jamie.magneto.group"
local status=hooks["jamie.magneto.groupstatus"]
aim_entity=car
pad_state={lb=true,y=true}
frame(100)
frame(150)
assert(pages[1].items["Group mode"].on)
pad_state={lt=1,rt=1,down=true}
frame(200)
assert(not last_call(group))
status(nil,"ready")
frame(250)
assert(last_call(group).args[1]=="lift,5,35,53")
status(nil,"8")
frame(270)
assert(count_calls(group)==1 and last_call("text").args[1]:find("8 vehicles"))
pad_state.rb=true
frame(300)
assert(last_call(group).args[1]=="crush,5,35,53")
frame(410)
assert(count_calls(group)==3)
pad_state.rb=false
frame(430)
assert(last_call(group).args[1]=="lift,5,35,53")
assert(not last_call("jamie.magneto.press") and not last_call("jamie.magneto.train"))
assert(not last_call("ENTITY::SET_ENTITY_MAX_SPEED"))
pad_state={lb=true,up=true}
group_radius_next=60
frame(600)
assert(store.group_radius==60 and last_call(group).args[1]=="off")
back=true
pad_state={}
frame(650)
back=false
pad_state={lt=1,rb=true}
frame(700)
assert(last_call(group).args[1]=="crush,5,60,53")
frame(4000)
assert(last_call(group).args[1]=="off")
status(nil,"ready")
frame(4050)
assert(last_call(group).args[1]=="crush,5,60,53")
pad_state={lb=true,down=true}
frame(4300)
frame(4500)
assert(last_call(group).args[1]=="off")
assert(pages[1].items["Ped mode"].on and not pages[1].items["Group mode"].on)
pages[1].items["Group mode"].fn(true)
pad_state={lt=1}
frame(4550)
assert(not pages[1].items["Ped mode"].on and pages[1].items["Group mode"].on)
hooks.unload()
assert(last_call(group).args[1]=="off")
''')
print("Group grab, trigger changes, radius, stale plugin, single-mode isolation and release passed")
