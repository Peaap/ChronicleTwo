-- Synthetic host for the effect script cadence audit. No renderer or native collision.
local colors, visibility, moduleName, dt, frame, mode, calls, state, start, writes, seed
local vmhost = {step_fraction=function() return dt end, skipping=function() return false end}
local cmath = {sinf=math.sin, cosf=math.cos}
local function invoke(key, ...)
    local a,b,c,d,e,f = ...
    if key == "add_vectors" then return a+d,b+e,c+f end
    if key == "subtract_vectors" then return a-d,b-e,c-f end
    if key == "scale_vector" then return a*d,b*d,c*d end
    if key == "copy_vector" then return a,b,c end
    if key == "divide_vector" and d ~= 0 then return a/d,b/d,c/d end
    if key == "get_vector_length" then return math.sqrt(a*a+b*b+c*c) end
    if key == "normalize_vector" then
        local l=math.max(1e-8,math.sqrt(a*a+b*b+c*c))
        return a/l,b/l,c/l
    end
    if key == "get_first_work_vector" then return 10,20,30 end
    if key == "get_second_work_vector" then return 1,1,1 end
    if key == "get_random_number" or key == "get_random_number_int" then
        seed=(seed*16807)%2147483647
        local v=seed/2147483647*(a or 1)
        return if key=="get_random_number_int" then math.floor(v) else v
    end
    if key == "set_effect_character_motion" then start=frame end
    if key == "is_effect_character_motion_finished" then return if frame-start>=24 then 1 else 0 end
    if key == "get_effect_character_motion_progress" then return math.min(1,(frame-start)/24) end
    if key == "get_collision_primitive_hit_count" then return if mode==1 and frame>=5 then 1 else 0 end
    if key=="allocate_sprites_2" or key=="create_damage_object" or key=="create_effect_2" then return 1 end
    if key=="get_direction_vector" or key=="get_effect_character_direction" then return 0,0,1 end
    if key:find("^get_intersection_point") then
        local result=if mode==2 and frame>=6 then 0 else -1
        if key=="get_intersection_point_8" then return result end
        if key=="get_intersection_point_11" then return e,f,select(7,...),result end
        return e,f,select(7,...),0,1,0,result,0,0
    end
    if moduleName=="dungeon/eff_script/sun_rose" and key=="get_script_value" and a==2 then return 30 end
    if key == "get_script_value" or key == "get_script_value_float" then return mode end
    if key == "get_sprite_position" then return unpack(state[a] or {0,0,0}) end
    if key == "set_sprite_position" then state[a]={b,c,d} end
    if key == "get_sprite_color" then return unpack(colors[a] or {128,128,128,128}) end
    if key == "set_sprite_color" then colors[a]={b,c,d,e} end
    if key == "set_sprite_visible" then visibility[a]=b end
    if key == "get_sprite_scale" then return 1,1 end
    if key == "is_sprite_visible" then return visibility[a] or 1 end
    if key:find("position") and key:find("^get") then return 10+frame,20+frame,30+frame end
    if key == "get_distance_between" then return 100 end
    if key == "get_target_character" then return 2 end
    if key == "get_owner_character" then return 1 end
    return 0,0,0,0,0,0
end
local effect=setmetatable({}, {__index=function(t,key)
    local function call(...)
        calls+=1
        if calls>3000000 then error("call budget") end
        if key:find("^spread_") or key:find("^set_") or key:find("^offset_") or key:find("^rotate_") or key:find("^get_random") or key:find("^play_") or key:find("^create_") or key:find("^delete_") or key:find("^get_collision") or key:find("^is_effect") then
            local line=debug.info(2,"l")
            local id=key.."@"..line
            local w=writes[id]
            if not w then w={count=0,times={},changed=0,last={}} writes[id]=w end
            w.count+=1
            if w.times[#w.times]~=frame then table.insert(w.times,frame) end
            if not key:find("position") and not key:find("rotation") and not key:find("scale") and not key:find("color") and not key:find("size") then return invoke(key,...) end
            local args={...}
            local slot=if key:find("sprite") then tostring(args[1]) else "main"
            local sig=""
            for _,v in args do sig..=tostring(v).."," end
            if w.last[slot] and w.last[slot]~=sig and w.changeframe~=frame then
                w.changed+=1 w.changeframe=frame
            end
            w.last[slot]=sig
        end
        return invoke(key,...)
    end
    t[key]=call
    return call
end})
local libs={}
local function require(k) return assert(libs[k],k) end
local function run(name, factory)
    moduleName=name
    for scenario=0,(if finishOnly then 1 else 2) do
        for _,step in {1,0.5} do
            mode,dt,frame,calls,state,start,writes,seed=scenario,step,0,0,{},0,{},17
            colors,visibility={},{}
            local script=factory()
            local co=coroutine.create(if finishOnly then script.on_finish else script.on_start)
            local status="cap"
            while frame<180 do
                local ok,y=coroutine.resume(co)
                if not ok then status=tostring(y) break end
                if coroutine.status(co)=="dead" then status="end" break end
                frame+=if y=="dc2-next-simulation-field" then dt else 1
            end
            print("S",name,mode,dt,status,frame)
            for id,w in writes do
                local gap=999
                for i=2,#w.times do gap=math.min(gap,w.times[i]-w.times[i-1]) end
                print("W",id,w.count,#w.times,w.changed,w.times[1],w.times[#w.times],gap)
            end
        end
    end
end
