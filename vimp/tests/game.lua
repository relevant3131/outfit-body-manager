-- The resource's own scripts (client and server) running on VI:MP's own Lua layer, with a stand-in for the game under it:
-- two players on one server, their peds, what those wear, and the page's calls.
--   lua5.4 vimp/tests/game.lua <a checkout of VI:MP, for server/src/prelude*.lua> <the resource>
local VIMP, RESDIR = arg[1], arg[2]
local NAME = 'solacevi'
local bad, total = 0, 0
local function check(ok, what)
    total = total + 1
    if not ok then bad = bad + 1 end
    print((ok and '  ok    ' or '  FAIL  ') .. what)
end
local function read(p) local f = assert(io.open(p, 'rb'), p) local s = f:read('a') f:close() return s end

-- ---- json and message packing, enough for this ----
local json = {}
local function enc(v)
    local t = type(v)
    if t == 'table' then
        if next(v) == nil then return '[]' end
        local out = {}
        if #v > 0 then for i, x in ipairs(v) do out[i] = enc(x) end return '[' .. table.concat(out, ',') .. ']' end
        for k, x in pairs(v) do out[#out + 1] = enc(tostring(k)) .. ':' .. enc(x) end
        return '{' .. table.concat(out, ',') .. '}'
    elseif t == 'string' then return '"' .. v:gsub('[%c"\\]', function(c) return ('\\u%04x'):format(c:byte()) end) .. '"'
    elseif t == 'number' or t == 'boolean' then return tostring(v)
    elseif t == 'nil' then return 'null' end
    error('json: ' .. t)
end
json.encode = enc
function json.decode(s)
    local i = 1
    local val
    local function ws() i = s:match('^%s*()', i) end
    local function str()
        local out = {}
        i = i + 1
        while true do
            local a, c = s:match('^([^"\\]*)(["\\])', i)
            assert(c, 'json string')
            out[#out + 1] = a
            i = i + #a + 1
            if c == '"' then return table.concat(out) end
            local e = s:sub(i, i)
            if e == 'u' then out[#out + 1] = utf8.char(tonumber(s:sub(i + 1, i + 4), 16)) i = i + 5
            else out[#out + 1] = ({ n = '\n', t = '\t', r = '\r', b = '\b', f = '\f' })[e] or e i = i + 1 end
        end
    end
    function val()
        ws()
        local c = s:sub(i, i)
        if c == '{' then
            local r = {}
            i = i + 1 ws()
            if s:sub(i, i) == '}' then i = i + 1 return r end
            while true do
                ws() local k = str() ws() assert(s:sub(i, i) == ':') i = i + 1
                r[k] = val() ws()
                local d = s:sub(i, i) i = i + 1
                if d == '}' then return r end assert(d == ',', 'json object')
            end
        elseif c == '[' then
            local r = {}
            i = i + 1 ws()
            if s:sub(i, i) == ']' then i = i + 1 return r end
            while true do r[#r + 1] = val() ws() local d = s:sub(i, i) i = i + 1 if d == ']' then return r end assert(d == ',', 'json array') end
        elseif c == '"' then return str() end
        local w = s:match('^[%w%.%+%-]+', i)
        assert(w, 'json')
        i = i + #w
        if w == 'true' then return true elseif w == 'false' then return false elseif w == 'null' then return nil end
        return assert(tonumber(w), 'json number')
    end
    local r = val() ws()
    assert(i > #s, 'json: more after the end')
    return r
end
local function ser(v)  -- types stay as they are, as msgpack keeps them
    local t = type(v)
    if t == 'table' then
        local out = {}
        for k, x in pairs(v) do assert(type(k) ~= 'table') out[#out + 1] = '[' .. ser(k) .. ']=' .. ser(x) end
        return '{' .. table.concat(out, ',') .. '}'
    elseif t == 'string' then return ('%q'):format(v)
    elseif t == 'number' or t == 'boolean' or t == 'nil' then return t == 'number' and ('%q'):format(v) or tostring(v) end
    error('cannot be sent: ' .. t)
end
local msgpack = {}
function msgpack.pack(v) return 'return ' .. ser(v) end
function msgpack.unpack(s) return load(s)() end
function msgpack.pack_args(...) local a = table.pack(...) local out = {} for i = 1, a.n do out[i] = ser(a[i]) end return 'return ' .. table.concat(out, ',') end
function msgpack.unpack_args(s) return load(s)() end

-- ---- the world ----
local clock = 1000
local files, asked = {}, {}                         -- the resource's own folder on the server
local vms, queue, kvp, bags, convars, players = {}, {}, {}, {}, {}, {}
local LUCIA, JASON = 0x6B13B6B43F959856, tonumber('0xFBF1DAE41545B75D')
local HEAD, BODY, HAIR, TOPS, DRESS = 0x378AD10C, 0x34596CE1, 0x864B03AE, 0xB7174333, 0xE067789F
local peds, nextPed = {}, 100
-- Every new ped gets a build and a size of its own, whoever's model it is, as the game does it: hip width, more and less, and the back's muscle.
local IDS, spawned = { '6c83d62b', '0978bf99', '596b89f1', '083e8443' }, 0
local NAMES = { ['6c83d62b'] = { 'hip_width' }, ['0978bf99'] = { 'hip_fat' }, ['596b89f1'] = { 'hip_fat', true }, ['083e8443'] = { 'back_muscle' } }
local CAT = {}                                      -- where an item sits, 0 for those with no place of their own
local NOT_HERE, SLOW = {}, {}
local function ped(model, worn, at)
    nextPed, spawned = nextPed + 1, spawned + 1
    local own = {}
    for i, id in ipairs(IDS) do own[id] = ((spawned * (i + 2)) % 5) / 10 end
    peds[nextPed] = { own = own, size = 0.92 + (spawned % 4) * 0.04, model = model, worn = worn or {}, x = at or 0, h = 0.0, dead = false, shape = nil, scale = nil, readyAt = clock + 600 }
    return nextPed
end
local function born(model) return { { hash = model == LUCIA and 0xA0000001 or 0xA0000002, variant = 0x44E21C90 }, { hash = 0xF31883A7, variant = 0x44E21C90 }, { hash = 0xA0000010, variant = 7 } } end
CAT[0xA0000001], CAT[0xA0000002], CAT[0xF31883A7], CAT[0xA0000010] = HEAD, HEAD, BODY, HAIR
local errors = {}
local function deliver(vm, fn, ...) local ok, e = pcall(fn, ...) if not ok then errors[#errors + 1] = vm.name .. ': ' .. tostring(e) end end
local function later(ms, fn) queue[#queue + 1] = { at = clock + ms, fn = fn } end

local function newVm(name, id)
    local vm = { name = name, id = id, nui = {}, replies = {}, nextCall = 0, focus = nil, pad = 0, axes = { 0, 0, 0, 0 }, calls = {} }
    local server = id == nil
    local P = server and nil or players[id]
    local env = { string = string, table = table, math = math, coroutine = coroutine, utf8 = utf8, pcall = pcall, xpcall = xpcall, error = error, assert = assert, type = type, tostring = tostring, tonumber = tonumber,
        next = next, pairs = pairs, ipairs = ipairs, select = select, setmetatable = setmetatable, getmetatable = getmetatable, rawget = rawget, rawset = rawset, rawlen = rawlen, rawequal = rawequal, print = print,
        os = { time = os.time, clock = os.clock, date = os.date }, debug = { traceback = debug.traceback, getinfo = debug.getinfo }, _VERSION = _VERSION, json = json, msgpack = msgpack }
    env._G = env
    env.load = function(s, n, m, e) return load(s, n, m, e or env) end
    local function me() return peds[P.ped] end
    local function say(...) vm.calls[#vm.calls + 1] = table.pack(...) end
    local function rows(p) local out = {} for _, r in ipairs(p.worn) do out[#out + 1] = { hash = r.hash, variant = r.variant, category = CAT[r.hash] or 0 } end return out end
    local function has(p, h) for i, r in ipairs(p.worn) do if r.hash == h then return i end end end
    local natives = {
        PlayerPedId = function() return P.ped end, GetPlayerIndex = function() return 0 end, DoesEntityExist = function(e) return peds[e] ~= nil end, IsEntityDead = function(e) return peds[e].dead end,
        GetPedHeight = function(e) return (peds[e].model ~= LUCIA and 1.8208 or 1.7197) * peds[e].size end,
        IsPedMale = function(e) return peds[e].model ~= LUCIA end, IsPedInAnyVehicle = function() return P.car == true end, GetEntityCoords = function(e) return env.vector3(peds[e].x, 0.0, 0.0) end,
        GetEntityHeading = function(e) return peds[e].h end, SetEntityHeading = function(e, h) peds[e].h = h end, ClearPedTasks = function(e) peds[e].scenario = nil end,
        TaskStartScenarioInPlaceHash = function(e, h) if h ~= 0xBAD and not SLOW[h] then peds[e].scenario = h end end,
        TaskStartScenarioAtPosition = function(e, h, v, hd, ms, seated) assert(type(v) == 'table' and v.x, 'a place') if h ~= 0xBAD then peds[e].scenario = h peds[e].seated = seated end end,
        IsPedUsingAnyScenario = function(e) return peds[e].scenario ~= nil end, DisableControlAction = function(_, c) say('disable', c) end,
        IsMetaPedUsingComponent = function(e, item) assert(math.type(item) == 'integer') return has(peds[e], item) ~= nil and not (vm.blind or {})[item] end,
        N_0x115d54f1c14fda93 = function(e) assert(peds[e]) say('redraw', e) for i = #peds[e].worn, 1, -1 do if peds[e].worn[i].hash == vm.drops then table.remove(peds[e].worn, i) end end return true end,
    }
    if vm.old then natives.N_0x115d54f1c14fda93 = nil end
    local host = {}
    setmetatable(host, { __index = function() return nil end })
    host.resource_name = function() return NAME end
    host.is_server = function() return server end
    host.now = function() return clock end
    host.error = function(e) errors[#errors + 1] = name .. ': ' .. tostring(e) end
    host.print = function(s) if s:find('SolaceVI:', 1, true) then errors[#errors + 1] = name .. ' said ' .. s end end
    host.joaat = function(s) local h = 0 for c in s:lower():gmatch('.') do h = (h + c:byte()) & 0xFFFFFFFF h = (h + (h << 10)) & 0xFFFFFFFF h = h ~ (h >> 6) end h = (h + (h << 3)) & 0xFFFFFFFF h = h ~ (h >> 11) return (h + (h << 15)) & 0xFFFFFFFF end
    local cbs = 0
    host.next_callback_id = function() cbs = cbs + 1 return cbs end
    host.register_command = function() end
    host.commands = function() return {} end
    host.get_convar = function(k) return convars[k] end
    host.set_convar = function(k, v) convars[k] = tostring(v) return true end
    host.resources = function() return { NAME } end
    host.resource_state = function() return 'started' end
    host.manifest = function(_, k) return k == 'version' and { '0.1.0' } or {} end
    host.trigger_local = function(n, p) deliver(vm, env.__vimp_dispatch, n, p, nil, false, NAME) end
    host.state_get = function(b, k) return bags[b] and bags[b][k] end
    host.state_set = function(b, k, p)
        if b == 'player:-1' then b = 'player:' .. id end
        assert(#p < 4096, 'a state value over 4096 bytes')
        bags[b] = bags[b] or {} bags[b][k] = p
        for _, o in ipairs(vms) do deliver(o, o.env.__vimp_statechange, b, k, p, true) end
    end
    host.player_name = function(i) return players[i] and players[i].name end
    if server then
        host.trigger_client = function(n, target, p) later(30, function() for _, o in ipairs(vms) do if o.id and (target == '-1' or tonumber(target) == o.id) then deliver(o, o.env.__vimp_dispatch, n, p, 65535, true) end end end) end
        host.trigger_client_latent = function(n, target, p, bps) vm.latent = #p later(30 + #p * 1000 // math.max(bps > 0 and bps or 25000, 1), function() for _, o in ipairs(vms) do if o.id == tonumber(target) then deliver(o, o.env.__vimp_dispatch, n, p, 65535, true) end end end) end
        host.players = function() local r = {} for i in pairs(players) do r[#r + 1] = i end return r end
        host.player_license = function(i) return players[i] and players[i].license end
        host.player_endpoint = function(i) return players[i].endpoint end
        host.ace_check = function() return false end
        host.ace_player = function(i, o) return players[i].ace == o end
        host.load_file = function(r, p) assert(r == NAME) asked[#asked + 1] = p return files[p] end
        host.kvp_get = function(k) return kvp[k] end
        host.kvp_set = function(k, v) kvp[k] = v end
        host.kvp_keys = function(prefix) local r = {} for k in pairs(kvp) do if k:sub(1, #prefix) == prefix then r[#r + 1] = k end end table.sort(r) return r end
        setmetatable(host, { __index = function(_, k) if k:find('player') then return function() return nil end end end })
    else
        host.my_server_id = function() return id end
        host.players = function() local r = {} for i in pairs(players) do if i ~= id then r[#r + 1] = i end end return r end
        host.player_ped = function(i) return players[i] and players[i].ped end
        host.trigger_server = function(n, p) later(30, function() deliver(vms[1], vms[1].env.__vimp_dispatch, n, p, id, true) end) end
        host.trigger_server_latent = function(n, p) host.trigger_server(n, p) end
        host.native = function(n) return natives[n] end
        host.nui_message = function(s) vm.nui[#vm.nui + 1] = json.decode(s) end
        host.nui_reply = function(cid, s) vm.replies[cid] = json.decode(s) end
        host.nui_focus = function(a, b) vm.focus = { a, b } end
        host.block_keys = function(on) vm.blocked = on end
        host.key_mapping = function(...) vm.key = table.pack(...) end
        host.block_mouse = function() end
        host.pad_buttons = function() return vm.pad end
        host.pad_axes = function() return table.unpack(vm.axes) end
        host.entity_model = function(e) return peds[e] and peds[e].model or 0 end
        host.net_of = function() return 0 end
        host.set_player_model = function(m)
            local key = type(m) == 'string' and math.tointeger(tonumber(m)) or m
            say('model', key)
            if P.refuseModel then P.modelState = 1 later(300, function() P.modelState = -1 end) return true end
            P.modelState = 1
            later(700, function() local was = me() P.ped = ped(key, born(key), was.x) P.modelState = 2 end)
            return true
        end
        host.player_model_state = function() return P.modelState or 0 end
        host.get_player_outfit = function() return rows(me()) end
        host.get_player_outfit_now = function() local r = rows(me()) for _, x in ipairs(r) do x.category = 0 end return r end
        host.set_player_outfit = function(items, variants)
            if P.busyTill and clock < P.busyTill then return false, 'busy' end
            assert(#items <= 64 and #items == #variants)
            for i, h in ipairs(items) do assert(math.type(h) == 'integer' and h > 0 and math.type(variants[i]) == 'integer', 'whole numbers') end
            say('outfit', #items)
            local target = P.ped
            P.busyTill = clock + 500
            later(500, function() local w = {} for i, h in ipairs(items) do if CAT[h] and not NOT_HERE[h] then w[#w + 1] = { hash = h, variant = variants[i] == 0 and 0x44E21C90 or variants[i] } end end peds[target].worn = w end)
            later(2500, function() for i, h in ipairs(items) do if not CAT[h] and not NOT_HERE[h] and not has(peds[target], h) then table.insert(peds[target].worn, { hash = h, variant = variants[i] == 0 and 0x44E21C90 or variants[i] }) end end end)
            return true
        end
        host.set_outfit_piece = function(h, variant, remove)
            assert(math.type(h) == 'integer' and math.type(variant) == 'integer' and type(remove) == 'boolean')
            vm.asks = (vm.asks or 0) + 1
            if P.offTill and clock < P.offTill then return false, 'not available' end
            if P.busyTill and clock < P.busyTill then return false, 'busy' end
            local target = P.ped
            say(remove and 'off' or 'on', h)
            if remove then if not has(me(), h) then return false, 'expected one worn item' end later(60, function() local i = has(peds[target], h) if i then table.remove(peds[target].worn, i) end end) return true end
            if NOT_HERE[h] then return false, 'unknown item' end
            P.busyTill = clock + 300
            if not SLOW[h] then later(300, function() table.insert(peds[target].worn, { hash = h, variant = variant == 0 and 0x44E21C90 or variant }) end) end
            return true
        end
        host.rebuild_outfit = function() say('rebuild') return true end
        host.get_player_outfit_refs = function() return 'v1:snapshot' end
        host.set_player_outfit_refs = function(s) say('refs', s) P.refState = 1 later(400, function() P.refState = 2 end) return true end
        host.player_outfit_refs_state = function() return P.refState or 0 end
        host.set_ped_body_shape = function(e, s) local p = peds[e] if clock < p.readyAt then return false, 'not ready' end p.shape = s return true end
        host.set_ped_body_scale = function(e, z) peds[e].scale = z return true end
        host.reset_ped_body = function(e) peds[e].shape = nil peds[e].scale = nil return true end
        host.get_ped_body_controls = function(e)
            local out = {}
            for _, id in ipairs(IDS) do out[#out + 1] = { id = id, value = peds[e].own[id], name = NAMES[id][1], less = NAMES[id][2] or false } end
            return out
        end
        host.shared_npcs = function() return {} end
    end
    env.__host = host
    vm.env = env
    vms[#vms + 1] = vm
    for _, f in ipairs({ 'prelude.lua', 'prelude_compat.lua' }) do env.__host = host assert(load(read(VIMP .. '/server/src/' .. f), '@vimp/' .. f, 't', env))() end
    -- people on the street that the server shares
    if not server then
        env.GetSharedNpcs = function() return { [77] = P.npc } end
        env.GetSharedNpcOutfit = function(net) if P.npcMine then return rows(peds[P.npc]) end return nil, 'not owner' end
    end
    for _, f in ipairs(server and { 'config.lua', 'server/main.lua' } or { 'config.lua', 'client/main.lua' }) do
        local fn, why = env.__vimp_load(read(RESDIR .. '/' .. f), '@' .. NAME .. '/' .. f)
        assert(fn, why)
        env.CreateThreadNow(fn)
    end
    return vm
end
local function run(ms)
    local till = clock + ms
    while clock < till do
        clock = clock + 16
        local due, rest = {}, {}
        for _, q in ipairs(queue) do if q.at <= clock then due[#due + 1] = q else rest[#rest + 1] = q end end
        queue = rest
        for _, q in ipairs(due) do q.fn() end
        for _, vm in ipairs(vms) do deliver(vm, vm.env.__vimp_tick) end
    end
end
local function call(vm, name, data, ms)  -- the page asks, and waits for its answer
    vm.nextCall = vm.nextCall + 1
    local id = vm.nextCall
    deliver(vm, vm.env.__vimp_nui_call, name, data and json.encode(data) or '{}', id)
    if ms == 0 then return id end
    local till = clock + (ms or 30000)
    while not vm.replies[id] and clock < till do run(16) end
    return vm.replies[id]
end
local function last(vm, kind) for i = #vm.nui, 1, -1 do if vm.nui[i].type == kind then return vm.nui[i], i end end end
local function wears(p, h) for _, r in ipairs(peds[p.ped].worn) do if r.hash == h then return r end end end
local function did(vm, what) for _, c in ipairs(vm.calls) do if c[1] == what then return c end end end

-- ---- two people play ----
local function play()
local A = { name = 'Nate', license = 'aaa111', endpoint = '127.0.0.1:5000' }
local B = { name = 'Hanna', license = 'bbb222', endpoint = '10.0.0.9:5000' }
A.ped, B.ped = ped(LUCIA, born(LUCIA), 0), ped(LUCIA, born(LUCIA), 4)
A.npc = ped(JASON, { { hash = 0xC0000001, variant = 5 } }, 9)
B.npc = A.npc
CAT[0xC0000001] = TOPS
players[1], players[2] = A, B
local S, a, b = newVm('server'), newVm('Nate', 1), newVm('Hanna', 2)
for _, vm in ipairs(vms) do deliver(vm, vm.env.__vimp_dispatch, vm.id and 'onClientResourceStart' or 'onResourceStart', msgpack.pack_args(NAME), nil, false) end
run(500)
local r = call(a, 'ready')
check(r and r.key == 'F4' and r.allow.body and r.state.model == '6B13B6B43F959856' and #r.state.worn == 3, 'the page is told who you are and what you wear')
check(r.state.worn[1].cat ~= 0 and r.state.worn[1].style == 0 and r.state.worn[3].style == 7, 'pieces come with their place and style')
call(b, 'ready')
run(500)
local s = last(a, 'saves')
check(s and #s.looks == 0 and s.world == true and last(b, 'saves').world == false, "nothing saved yet, and only the one on the server's own PC may change the weather")

deliver(a, a.env.__vimp_command, '+solacevi', 0, '')
run(50)
check(last(a, 'open') and a.focus[1] and a.focus[2] and a.blocked == true, 'the key opens it, and the game stops listening')
CAT[0xB0000001], CAT[0xB0000002], CAT[0xB0000003] = TOPS, TOPS, DRESS
r = call(a, 'piece', { item = 0xB0000001, style = 0, off = {} })
check(r.ok and wears(A, 0xB0000001), 'a top goes on')
r = call(a, 'piece', { item = 0xB0000002, style = 0x1234, off = { 0xB0000001 }, rebuild = true })
check(r.ok and wears(A, 0xB0000002) and wears(A, 0xB0000002).variant == 0x1234 and not wears(A, 0xB0000001) and did(a, 'rebuild'), 'another in its place, in its own style')
r = call(a, 'piece', { item = 0xB0000002, style = 0x9999, off = {} })
check(r.ok and wears(A, 0xB0000002).variant == 0x9999, 'the same one in another style')
NOT_HERE[0xD0000001] = true
r = call(a, 'piece', { item = 0xD0000001, style = 0, off = { 0xB0000002 } })
check(not r.ok and r.why == 'unknown item' and wears(A, 0xB0000002), 'one this body has no version of: said so, and nothing else comes off')
SLOW[0xD0000002] = true
r = call(a, 'piece', { item = 0xD0000002, style = 0, off = { 0xB0000002 } })
check(not r.ok and r.why == 'refused' and wears(A, 0xB0000002), 'one that never arrives: the old one stays on')
r = call(a, 'piece', { off = { 0xB0000002, 0xE0000001 }, rebuild = true })
check(r.ok and not wears(A, 0xB0000002) and r.left == 0, 'take off')

-- two presses at once: only the newest counts
local one = call(a, 'piece', { item = 0xB0000001, style = 0, off = {} }, 0)
run(32)
r = call(a, 'dress', { list = { { item = 0xA0000001, style = 0 }, { item = 0xF31883A7, style = 0 }, { item = 0xB0000003, style = 0 }, { item = 0xFACE0001, style = 0 } } })
check(r.ok and #r.missing == 0 and wears(A, 0xB0000003) and wears(A, 0xFACE0001) and a.replies[one].why == 'newer', 'a whole outfit, the beard that comes after the rest too; the press before it gives way')
r = call(a, 'dress', { list = { { item = 0xA0000001, style = 0 }, { item = 0xF31883A7, style = 0 }, { item = 0xD0000001, style = 0 } } })
check(r.ok and #r.missing == 1 and r.missing[1] == 0xD0000001, 'what would not go on is named')

r = call(a, 'body', { shape = { hip_width = 0.3, ['bad;key'] = 2 }, size = 1.05 })
run(1200)
check(peds[A.ped].shape and peds[A.ped].shape.hip_width == 0.3 and peds[A.ped].shape['bad;key'] == nil and peds[A.ped].scale == 1.05, 'your body changes on your own screen')
check(bags['player:1'] and bags['player:1'].solacevi_body and #bags['player:1'].solacevi_body < 4096, 'and is passed to the others')
peds[A.ped].shape = nil
b.env.Player(1)
run(600)
r = call(a, 'model', { key = 'FBF1DAE41545B75D' })
check(r.ok and r.state.model == 'FBF1DAE41545B75D' and peds[A.ped].model == JASON, 'you become somebody else')
run(1500)
check(peds[A.ped].shape == nil, "the last one's body is not put on the new one")
check(not last(a, 'newBody'), 'and that new body is not taken for the game changing you')
call(a, 'body', { shape = { belly_fat = -0.2 }, size = 1.0 })
run(1500)
check(peds[A.ped].shape and peds[A.ped].shape.belly_fat == -0.2, 'a new body gets its own')
A.car = true
r = call(a, 'model', { key = '6B13B6B43F959856' })
check(not r.ok and r.why == 'foot', 'not in a car')
A.car = false
A.refuseModel = true
r = call(a, 'model', { key = '6B13B6B43F959856' })
check(not r.ok and r.why == 'refused' and peds[A.ped].model == JASON, 'somebody the game would not make: you stay who you are')
A.refuseModel = false
r = call(a, 'model', { key = '0000; drop' })
check(not r.ok, 'nonsense is no person')
r = call(a, 'dress', { list = { { item = 0xA0000002, style = 0 } }, refs = 'v1:snapshot' })
check(r.ok and did(a, 'refs'), 'a saved look of their model goes on first')

-- a save's own build: whatever the game made this time, that's what the ped has in the end, on every screen
local function has(p, id) local d = peds[p] return d.own[id] + ((d.shape or {})[id] or 0) end
local function near(x, y) return math.abs(x - y) < 0.002 end
local want = { ['6C83D62B'] = 0.1, ['0978BF99'] = 0.35, ['596B89F1'] = 0, ['083E8443'] = 0.5 }
do
    local good, tall, sizes, seen = true, true, {}, {}
    for i = 1, 4 do
        call(a, 'model', { key = i % 2 == 0 and 'FBF1DAE41545B75D' or '0000000012345678' })
        local bd = call(a, 'build')
        if not (bd.ok and near(bd.c['083E8443'], peds[A.ped].own['083e8443']) and math.abs(bd.size - peds[A.ped].size) < 0.001) then good = false end
        seen[('%.1f'):format(bd.c['083E8443'])] = true
        call(a, 'body', { shape = {}, size = 1.0, base = { size = 0.971, c = want } })
        run(900)
        for id, x in pairs(want) do if not near(has(A.ped, id:lower()), x) then good = false end end
        if math.abs(peds[A.ped].size * peds[A.ped].scale - 0.971) > 0.001 then tall = false end
        sizes[peds[A.ped].size] = true
    end
    local n, m = 0, 0
    for _ in pairs(seen) do n = n + 1 end
    for _ in pairs(sizes) do m = m + 1 end
    check(good and n > 1, 'a saved build comes out the same on four peds the game made differently')
    check(tall and m > 1, 'and so does the height')
    -- the copy Hanna's game shows of Nate has yet another build
    local copy = ped(peds[A.ped].model, {}, 0)
    local real = b.env.GetPlayerPed
    b.env.GetPlayerPed = function(i) if i == 1001 then return copy end return real(i) end
    run(6500)
    local same = true
    for id, x in pairs(want) do if not near(has(copy, id:lower()), x) then same = false end end
    check(same and math.abs(peds[copy].size * peds[copy].scale - 0.971) < 0.001, "and on somebody else's screen, where the game made it differently again")
    check(#bags['player:1'].solacevi_body < 4096, 'what is sent for it stays small')
    peds[copy].own['0978bf99'] = 0.05
    run(33000)
    check(near(has(copy, '0978bf99'), 0.35), 'the game changes its mind about the build later: followed')
    call(a, 'body', { shape = { hip_fat = 0.2, back_muscle = -0.1, hip_width = 0.05 }, size = 1.02, base = { size = 0.971, c = want } })
    run(1500)
    check(near(has(A.ped, '0978bf99'), 0.55) and near(has(A.ped, '083e8443'), 0.4) and near(has(A.ped, '6c83d62b'), 0.15) and near(has(A.ped, '596b89f1'), 0) and math.abs(peds[A.ped].size * peds[A.ped].scale - 0.971 * 1.02) < 0.001, 'sliders go on top of it')
    call(a, 'body', { shape = { hip_fat = -0.2 }, size = 1.0, base = { size = 0.971, c = want } })
    run(1500)
    check(near(has(A.ped, '596b89f1'), 0.2) and near(has(A.ped, '0978bf99'), 0.35), 'less of something is its own control')
    b.env.GetPlayerPed = real
    call(a, 'body', { shape = {}, size = 1.0 })
    run(1500)
    check(peds[A.ped].shape == nil, 'and without one, it goes back to what the game made')
end

-- you die, and the game gives you another body
A.ped = ped(LUCIA, born(LUCIA), 0)
run(4500)
check(last(a, 'newBody') and last(a, 'newBody').state.model == '6B13B6B43F959856', 'a new body from the game is told to the page')

-- saves
local text = '{"type":"outfit","name":"Beach","outfit":"12510F45"}'
call(a, 'put', { id = 'abc123', json = text })
call(a, 'put', { id = 'big1', json = '{"x":"' .. ('y'):rep(9000) .. '"}' })
call(a, 'put', { id = '../bad', json = text })
call(a, 'put', { id = 'broken', json = '{"x":' })
run(300)
check(kvp['look:aaa111:abc123'] == text and kvp['look:aaa111:big1'], 'looks are kept on the server, by who you are')
local n = 0
for k in pairs(kvp) do if k:find('^look:') then n = n + 1 end end
check(n == 2 and last(a, 'kept').ok == false, 'and nothing else is')
call(a, 'last', { json = '{"model":"x"}' })
call(a, 'prefs', { json = '{"sounds":false}', share = true })
run(200)
call(a, 'ready')
run(1000)
s = last(a, 'saves')
check(#s.looks == 2 and s.last == '{"model":"x"}' and s.prefs == '{"sounds":false}', 'they are there again when you come back')
call(b, 'ready')
run(1000)
check(#last(b, 'saves').looks == 0, "nobody gets anybody else's")
call(a, 'drop', { id = 'big1' })
run(100)
check(not kvp['look:aaa111:big1'] and kvp['look:aaa111:abc123'], 'delete takes only that one')

-- the host's story mode saves
local function pieces(vm, v) local out, n, all = {}, 0, {} for _, m in ipairs(vm.nui) do if m.type == 'storyPiece' and m.v == v then all[#all + 1] = m end end table.sort(all, function(x, y) return x.i < y.i end) for _, m in ipairs(all) do do local k = m.set .. '-' .. m.kind out[k] = (out[k] or '') .. m.text n = n + 1 end end return out, n end
check(last(a, 'saves').story == true and last(b, 'saves').story == false, 'only the one on the server\'s own PC has a Story Mode folder')
r = call(a, 'story', { have = 0 })
check(r.ok and r.of == 0, 'no saves there yet')
local long = {}
for i = 1, 9000 do long[i] = '{\n  "type": "outfit", "name": "N\u{e9}' .. i .. '", "outfit": "' .. ('=A1B2C3D4,'):rep(4) .. '"\n}\n' end
long = table.concat(long)
files['story/1-outfits.json'], files['story/1-both.json'], files['story/2-bodies.json'] = long, '{"type":"both"}', '{"type":"body"}'
r = call(a, 'story', { have = r.v })
run(6000)
local got, n2 = pieces(a, r.v)
check(r.ok and n2 == r.of and got['1-outfits'] == long and got['1-both'] == '{"type":"both"}' and got['2-bodies'] == '{"type":"body"}', ('they arrive whole, %.1f MB in %d pieces'):format(#long / 1e6, n2))
do local good = true for _, m in ipairs(a.nui) do if m.type == 'storyPiece' and not utf8.len(m.text) then good = false end end check(good, 'and no letter is cut in two') end
local v1 = r.v
r = call(a, 'story', { have = v1 })
run(3000)
check(r.same == true and select(2, pieces(a, v1)) == n2, 'nothing new: nothing is sent again')
files['story/1-both.json'] = '{"type":"both","name":"new"}'
r = call(a, 'story', { have = v1 })
run(6000)
check(r.v ~= v1 and pieces(a, r.v)['1-both'] == '{"type":"both","name":"new"}', 'a save that changed comes with the next look')
r = call(b, 'story', { have = 0 })
run(3000)
check(r.ok == false and not last(b, 'storyPiece'), 'a friend who asks gets nothing')
B.endpoint = '127.0.0.1:6000'   -- through a tunnel app everybody looks like this PC
call(b, 'ready')
run(500)
r = call(b, 'story', { have = 0 })
run(3000)
check(last(b, 'saves').story == false and r.ok == false and not last(b, 'storyPiece'), 'not even when they come in through a tunnel on this PC')
B.endpoint = '10.0.0.9:5000'
do local fine = true for _, p in ipairs(asked) do if not p:match('^story/%d%-%l+%.json$') then fine = false end end check(fine and #asked > 0, 'the server reads only its own story folder') end

-- the others
r = call(b, 'near')
check(#r.list == 2 and r.list[1].name == 'Nate' and r.list[1].m == 4 and r.list[2].kind == 'npc', 'who is near, closest first')
r = call(b, 'look', { kind = 'player', id = 1 })
check(r.ok and r.model == '6B13B6B43F959856' and #r.worn == #peds[A.ped].worn, "another player's look, asked from their own game")
call(a, 'prefs', { json = '{}', share = false })
r = call(b, 'look', { kind = 'player', id = 1 })
check(not r.ok and r.why == 'no', 'not when they said no')
r = call(b, 'look', { kind = 'player', id = 55 })
check(not r.ok, 'nor somebody who is not there')
r = call(a, 'look', { kind = 'npc', id = 77 })
check(not r.ok and r.why == 'owner', 'a person another game runs is said to be out of reach')
A.npcMine = true
r = call(a, 'look', { kind = 'npc', id = 77 })
check(r.ok and r.worn[1].item == 0xC0000001 and r.worn[1].style == 5, 'and one of yours is read')

-- what the others see of you
r = call(a, 'seen')
check(r.ok and #r.list == 1 and r.list[1].name == 'Hanna' and #r.list[1].off == 0 and r.asked == #peds[A.ped].worn, 'the others see everything you wear')
b.blind = { [peds[A.ped].worn[1].hash] = true }
r = call(a, 'seen')
check(r.ok and #r.list[1].off == 1 and r.list[1].off[1] == peds[A.ped].worn[1].hash, 'a piece your copy lacks on their screen is named')
b.blind = nil
a.blind = { [peds[A.ped].worn[1].hash] = true }
r = call(a, 'seen')
check(r.ok and #r.dark == 1 and #r.list[1].off == 0, 'one the game does not answer for on yourself is not asked about')
a.blind = nil
r = call(b, 'seen')
check(r.ok and #r.list == 1 and r.list[1].name == 'Nate', 'and the other way round')
players[2] = nil
r = call(a, 'seen')
check(r.ok and #r.list == 0, 'nobody else here: said so')
players[2] = B

-- VI:MP's clothes system not ready yet, or off for good
A.offTill = clock + 700
r = call(a, 'piece', { item = 0xB0000001, style = 0, off = {} })
check(r.ok and wears(A, 0xB0000001), 'asked a moment too early: tried again, and the piece goes on')
A.offTill = clock + 1e9
local t0 = clock
r = call(a, 'piece', { off = { 0xB0000001 } })
r = call(a, 'piece', { item = 0xB0000002, style = 0, off = {} })
check(not r.ok and r.why == 'not available' and clock - t0 < 5000, 'off for good: said so, soon')
a.asks, t0 = 0, clock
r = call(a, 'piece', { item = 0xB0000002, style = 0, off = {} })
check(not r.ok and a.asks == 1 and clock - t0 < 300, 'and at once the next time')
A.offTill = nil
r = call(a, 'piece', { off = { 0xB0000001 } })
check(r.ok and not wears(A, 0xB0000001), 'back on: it works again')

-- hair colour for the others: two ways to try
local DYE, INK = 0xD1E00001, 0xD1E00002
table.insert(peds[A.ped].worn, { hash = INK, variant = 0x44E21C90 })
r = call(a, 'hair', { way = 1, colour = DYE, small = {} })
check(not r.ok and r.why == 'colour', 'no hair colour on: nothing is tried')
table.insert(peds[A.ped].worn, { hash = DYE, variant = 0x44E21C90 })
local function count(vm, what) local n = 0 for _, c in ipairs(vm.calls) do if c[1] == what then n = n + 1 end end return n end
r = call(a, 'hair', { way = 1, colour = DYE, small = { DYE, INK } })
check(r.ok and #r.missing == 1 and r.missing[1].name == 'Hanna' and #r.missing[1].off == 0 and did(b, 'redraw')[2] == A.ped and count(b, 'redraw') == 1 and not did(a, 'redraw'), 'way 1: the other game draws your copy again, once, and nobody else')
r = call(a, 'hair', { way = 1, colour = DYE, small = { DYE, INK } })
check(r.ok and count(b, 'redraw') == 1 + (r.missing[1].wait and 0 or 1), 'asked again too soon: it waits')
run(3500)
b.blind = { [DYE] = true }
r = call(a, 'hair', { way = 1, colour = DYE, small = { DYE, INK } })
check(r.ok and r.missing[1].wait, 'a copy without its colour yet is left alone')
b.blind = nil
b.drops = 0xD1E00003
table.insert(peds[A.ped].worn, 1, { hash = 0xD1E00003, variant = 0x44E21C90 })
run(3500)
local n0 = #peds[A.ped].worn
r = call(a, 'hair', { way = 1, colour = DYE, small = { DYE, INK } })
check(r.ok and r.missing[1].off[1] == 0xD1E00003 and r.missing[1].again == true and wears(A, DYE) and wears(A, INK), 'a piece that falls off is named, and your look is sent again')
b.drops = nil
local function order() local t = {} for _, x in ipairs(peds[A.ped].worn) do t[#t + 1] = x.hash end return table.concat(t, ' ') end
local function hashes() local t = {} for _, x in ipairs(peds[A.ped].worn) do t[#t + 1] = x.hash end table.sort(t) return table.concat(t, ' ') end
for _, small in ipairs({ { DYE, INK }, { DYE, INK }, { DYE } }) do
    local o, h = order(), hashes()
    r = call(a, 'hair', { way = 2, colour = DYE, small = small })
    check(r.ok and hashes() == h and (order() ~= o or #small == 1), 'way 2: the same pieces in another order, so they are sent again')
end
r = call(a, 'hair', { way = 1, me = true, colour = DYE })
check(r.ok and #r.missing == 0 and did(a, 'redraw')[2] == A.ped, 'way 1 on yourself')
do local h = hashes() r = call(a, 'hair', { way = 2, me = true, colour = DYE }) check(r.ok and #r.missing == 0 and hashes() == h, 'way 2 on yourself: everything stays on') end
for i = #peds[A.ped].worn, 1, -1 do if ({ [DYE] = 1, [INK] = 1 })[peds[A.ped].worn[i].hash] then table.remove(peds[A.ped].worn, i) end end
check(call(b, 'hair', { way = 1, colour = -5 }).why == 'colour', 'nonsense is refused')
run(4000)
for i = #peds[A.ped].worn, 1, -1 do if ({ [DYE] = 1, [INK] = 1 })[peds[A.ped].worn[i].hash] then table.remove(peds[A.ped].worn, i) end end
table.insert(peds[A.ped].worn, { hash = INK, variant = 7 })
table.insert(peds[A.ped].worn, { hash = DYE, variant = 0x44E21C90 })
b.drops, a.drops = 0xD1E00003, 0xD1E00003
do
    run(3500)
    local h, n1, o = hashes(), count(b, 'redraw'), order()
    r = call(a, 'hair', { way = 3, colour = DYE, small = { INK, DYE } })
    check(r.ok and count(b, 'redraw') == n1 + 1 and order() ~= o and wears(A, INK).variant == 7, 'both in one press, for the others')
    table.insert(peds[A.ped].worn, 1, { hash = 0xD1E00003, variant = 0x44E21C90 })
    CAT[0xD1E00003] = 0x77
    h = hashes()
    r = call(a, 'hair', { way = 3, me = true, colour = DYE })
    run(4000)
    check(r.ok and hashes() == h, 'both on yourself: what comes off on the way is back on')
    CAT[0xD1E00003] = nil
    for _, x in ipairs(peds[A.ped].worn) do if x.hash == INK then x.variant = 7 end end
end
a.drops, b.drops = nil, nil

-- and by themselves
run(20000)
local n1, h1 = count(b, 'redraw'), hashes()
check(n1 == count(b, 'redraw') and bags['player:1'].solacevi_hair == nil, 'nothing happens before the page names a colour')
b.blind = { [DYE] = true }
call(a, 'colours', { colours = { DYE, 0x99 }, styles = { 0xA0000010, 0x98 }, small = { INK, DYE } })
run(8000)
check(count(b, 'redraw') == n1 and #bags['player:1'].solacevi_hair < 4096, "your copy doesn't have the colour yet: left alone")
b.blind = nil
local offs = count(a, 'off')
run(2000)
check(count(b, 'redraw') == n1, 'it only just got it: a moment more')
run(1500)
check(count(b, 'redraw') == n1 + 1 and count(a, 'off') == offs, 'then it is marked to be drawn again')
local mid
for _ = 1, 400 do run(16) if not wears(A, INK) then mid = call(a, 'state') if not wears(A, INK) then break end end end
local counted = 0
for _, w in ipairs(mid and mid.worn or {}) do if w.item == INK and w.style == 7 then counted = counted + 1 end end
check(counted == 1, 'the small piece that is off for it still counts as worn, for a save made right then')
run(6000)
check(count(a, 'off') == offs + 1 and hashes() == h1 and wears(A, INK).variant == 7, 'and your look is sent once more, with everything on')
run(120000)
check(count(b, 'redraw') == n1 + 1 and count(a, 'off') == offs + 1, 'once: two minutes later nothing more happened')
call(a, 'colours', { colours = { DYE }, styles = { 0xA0000010 }, small = { DYE, INK } })
run(30000)
check(count(b, 'redraw') == n1 + 1, 'the same colour told again changes nothing')
-- a third player comes along
local C = { name = 'Sam', license = 'ccc333', endpoint = '10.0.0.10:5000', ped = ped(JASON, born(JASON), 8), npc = A.npc }
players[3] = C
local c = newVm('Sam', 3)
deliver(c, c.env.__vimp_dispatch, 'onClientResourceStart', msgpack.pack_args(NAME), nil, false)
run(20000)
check(count(c, 'redraw') == 1 and count(b, 'redraw') == n1 + 1 and count(a, 'off') == offs + 2 and hashes() == h1, 'somebody who joins later: only their game does it, and it is sent once')
-- a new hairstyle, and something pressed while the piece is off
CAT[0xA0000020] = HAIR
call(a, 'piece', { item = 0xA0000020, style = 0, off = { 0xA0000010 }, rebuild = true })
call(a, 'colours', { colours = { DYE }, styles = { 0xA0000020 }, small = { INK, DYE } })
for _ = 1, 900 do run(16) if not wears(A, INK) then break end end
check(not wears(A, INK), 'another hairstyle under the colour: again')
r = call(a, 'dress', { list = { { item = 0xA0000001, style = 0 }, { item = 0xF31883A7, style = 0 }, { item = 0xB0000001, style = 0 }, { item = DYE, style = 0 }, { item = 0xA0000020, style = 0 } } })
run(9000)
check(r.ok and wears(A, 0xB0000001) and not wears(A, INK), 'an outfit picked right then waits for it, and the piece that was off is not added to it')
call(a, 'colours', { colours = { DYE }, styles = { 0xA0000020 }, small = { 0xB0000001 } })
run(60000)
-- the piece can't come back on: the whole look goes on again
local realSlow = SLOW[0xB0000001]
SLOW[0xB0000001] = true
CAT[DYE] = nil
offs = count(a, 'off')
n1 = count(b, 'redraw') + count(c, 'redraw')
call(a, 'colours', { colours = { DYE }, styles = {}, small = { 0xB0000001 } })
run(60000)
check(count(b, 'redraw') + count(c, 'redraw') == n1 + 2 and count(a, 'off') > offs and wears(A, 0xB0000001) and wears(A, DYE), "a piece that won't go back on by itself: the whole look is put on again, so nothing stays off")
SLOW[0xB0000001] = realSlow
-- it can't go on for ever
b.blind = { [DYE] = true }
n1 = count(b, 'redraw')
for _ = 1, 12 do b.blind = { [DYE] = true } run(8000) b.blind = nil run(22000) end
check(count(b, 'redraw') - n1 <= 3, 'a colour that keeps going missing: a few times, then no more: ' .. (count(b, 'redraw') - n1))
r = call(a, 'piece', { off = { DYE }, rebuild = true })
call(a, 'colours', { colours = {}, styles = {}, small = {} })
n1, offs = count(b, 'redraw') + count(c, 'redraw'), count(a, 'off')
run(40000)
check(bags['player:1'].solacevi_hair == msgpack.pack(false) and count(b, 'redraw') + count(c, 'redraw') == n1 and count(a, 'off') == offs, 'no colour on any more: nothing is done')
deliver(vms[1], vms[1].env.__vimp_dispatch, 'solacevi:drawn', msgpack.pack_args(1), 2, true)
deliver(vms[1], vms[1].env.__vimp_dispatch, 'solacevi:drawn', msgpack.pack_args('x'), 2, true)
run(10000)
check(count(a, 'off') == offs, 'and asking for it without one does nothing')
players[3] = nil
for i = #vms, 1, -1 do if vms[i] == c then table.remove(vms, i) end end

-- emotes
r = call(a, 'emote', { hash = 0x663E823F })
check(r.ok and peds[A.ped].scenario == 0x663E823F, 'an emote plays')
r = call(a, 'emote', { hash = 0x111, seated = true })
check(r.ok and peds[A.ped].seated == true, 'sitting ones sit where you stand')
r = call(a, 'emote', { hash = 0xBAD })
check(not r.ok and peds[A.ped].scenario == nil, 'one that will not start is said so, and you can walk')
call(a, 'emote', { hash = 0x663E823F })
call(a, 'stopEmote')
check(peds[A.ped].scenario == nil, 'stop')

-- weather
call(a, 'world', { what = 'weather', value = 'am_rain' })
call(a, 'world', { what = 'time', value = '21:30' })
run(100)
check(convars.vimp_weather == 'am_rain' and convars.vimp_time == '21:30', 'the host changes the weather and the time')
call(b, 'world', { what = 'weather', value = 'am_fog' })
call(a, 'world', { what = 'weather', value = 'x; quit' })
call(a, 'world', { what = 'time', value = '99:99' })
run(100)
check(convars.vimp_weather == 'am_rain' and convars.vimp_time == '21:30', 'nobody else does, and nonsense changes nothing')
B.ace = 'solacevi.world'
call(b, 'world', { what = 'freeze', value = 'on' })
run(100)
check(convars.vimp_time_scale == '0', 'unless the server lets them')

-- the controller, and closing
call(a, 'close')
check(a.focus[1] == false and a.blocked == true, 'closed: the key that did it is kept from the game')
run(400)
check(a.blocked == false, 'and then the game has its keys again')
deliver(a, a.env.__vimp_command, '+solacevi', 0, '')
run(16)
deliver(a, a.env.__vimp_command, '-solacevi', 0, '')
deliver(a, a.env.__vimp_command, '+solacevi', 0, '')
run(400)
check(a.focus[1] == true and a.blocked == true, 'a key that bounces opens it once')
call(a, 'close')
run(16)
deliver(a, a.env.__vimp_command, '+solacevi', 0, '')
run(400)
check(a.focus[1] == false and a.blocked == false, 'and the press that closed it does not open it again')
a.pad = 0x82
run(100)
check(last(a, 'open') and a.focus[1] == true, 'the right stick and D-pad down open it')
do
    run(1500)
    local downs = 0
    for _, m in ipairs(a.nui) do if m.type == 'pad' and m.key == 'down' then downs = downs + 1 end end
    check(a.focus[1] == true and downs == 0, 'held on: it stays open, and nothing moves')
end
a.pad = 0
run(50)
a.pad = 0x2
run(700)
a.pad = 0
local ups = 0
for _, m in ipairs(a.nui) do if m.type == 'pad' and m.key == 'down' then ups = ups + 1 end end
check(ups >= 3 and ups <= 8, 'held down goes on by itself: ' .. ups)
a.axes = { 0, 0, 1, 0 }
local h = peds[A.ped].h
run(100)
a.axes = { 0, 0, 0, 0 }
check(peds[A.ped].h ~= h and did(a, 'disable'), 'the right stick turns you, and the game does not get the buttons')
peds[A.ped].dead = true
run(800)
check(a.focus[1] == false, 'it closes when you die')
peds[A.ped].dead = false
-- a flood of saves
for i = 1, 1200 do deliver(b, b.env.__vimp_nui_call, 'put', json.encode({ id = 'f' .. i, json = text }), 90000 + i) end
run(2000)
n = 0
for k in pairs(kvp) do if k:find('^look:bbb222') then n = n + 1 end end
check(n == 400, 'no more looks than the server allows: ' .. n)
deliver(a, a.env.__vimp_dispatch, 'onClientResourceStop', msgpack.pack_args(NAME), nil, false)
check(peds[A.ped].shape == nil and peds[B.ped].shape == nil, 'when it stops, everybody has their own body')
check(#errors == 0, 'no script errors' .. (#errors > 0 and ': ' .. table.concat(errors, '\n'):sub(1, 1500) or ''))
end
local ok, why = xpcall(play, debug.traceback)
if not ok then bad = bad + 1 print(why) print(table.concat(errors, '\n'):sub(1, 3000)) end
print(('%d of %d passed'):format(total - bad, total))
os.exit(bad == 0)
