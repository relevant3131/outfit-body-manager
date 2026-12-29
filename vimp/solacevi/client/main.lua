-- SolaceVI for VI:MP, on each player's PC: does what the menu's page asks for with the player's own ped, and shows everyone's
-- body sliders. Copyright (c) 2026 the Outfit & Body Manager authors. MIT License.

local ALLOW = Config.Allow or {}
local PLAIN = 0x44E21C90
local open, ready, page = false, false, false
local job = 0                    -- the newest change asked for: an older one stops as soon as it sees it isn't it any more
local host = false
local away = nil                 -- a piece that is off for a moment only to be sent again: it still counts as worn

local function me() return PlayerPedId() end
local function alive()
    local p = me()
    return p and p ~= 0 and DoesEntityExist(p) and not IsEntityDead(p)
end
local function send(kind, data)
    data = data or {}
    data.type = kind
    SendNUIMessage(data)
end
local function try(fn, ...)      -- a function an older VI:MP doesn't have, or one that fails, is "no"
    if type(fn) ~= 'function' then return nil, 'missing' end
    local r = table.pack(pcall(fn, ...))
    if not r[1] then return nil, tostring(r[2]) end
    return table.unpack(r, 2, r.n)
end
local function key64(n) return n and string.format('%016X', n) or '' end
local function modelOf(ped) return key64(try(GetEntityModel, ped)) end
local function u32(v)
    v = math.tointeger(tonumber(v))
    return v and v >= 0 and v <= 0xFFFFFFFF and v or nil
end
local function onFoot()
    local ok = try(IsPedInAnyVehicle, me(), false, false, false)
    return not ok
end

-- ---- What the player wears ----------------------------------------------------------------------------------------------------
local function worn()
    local rows = try(GetPlayerOutfitNow)
    if type(rows) ~= 'table' or #rows == 0 then rows = try(GetPlayerOutfit) end
    local out, seen = {}, {}
    for _, r in ipairs(type(rows) == 'table' and rows or {}) do
        local item = u32(r.hash)
        if item and item ~= 0 and not seen[item] then
            seen[item] = true
            local style = u32(r.variant) or 0
            out[#out + 1] = { item = item, style = style == PLAIN and 0 or style, cat = u32(r.category) or 0 }
        end
    end
    -- the quick read can leave the places out: they come from the one VI:MP keeps
    local places = {}
    for _, r in ipairs(try(GetPlayerOutfit) or {}) do places[r.hash] = r.category end
    for _, r in ipairs(out) do if r.cat == 0 then r.cat = u32(places[r.item]) or 0 end end
    return out
end
local function has(rows, item)
    for _, r in ipairs(rows) do if r.item == item then return r end end
end
local function wearing()          -- worn, with the piece that is only off for a moment
    local out = worn()
    if away and not has(out, away.item) then out[#out + 1] = { item = away.item, style = away.style, cat = away.cat } end
    return out
end
local function state()
    local ped = me()
    return { model = modelOf(ped), worn = wearing(), male = try(IsPedMale, ped) == true, alive = alive() and true or false, foot = onFoot(), name = GetPlayerName(PlayerId()) or 'You' }
end

-- ---- The body: sliders and height, on everyone this PC shows ---------------------------------------------------------------
local BODY = 'solacevi_body'     -- in each player's own state: { m = model, s = { name = offset }, z = size, b = { control = number }, a = size }
                                 -- b, a: the build itself, for a person whose own numbers are known. Every new ped of a model gets another one at random.
local HAIR = 'solacevi_hair'     -- { c = hair colors, k = hairstyles, m = model, r = how often sent again, dark = the game doesn't answer for the colors }
local mine, mineText = nil, ''
local applied = {}               -- [server id] = { ped, text }
local theirs = {}                -- [server id] = what that player shares, read once and again when it changes
local hairStep                   -- below

-- The game's own height for a body of size 1, in meters (Lucia, 0.942: 1.62 m. Jason, 1.027: 1.87 m).
local TALL_MAN, TALL_WOMAN = 1.8208, 1.7197
local sizes = {}                 -- [ped] = { model, own }: the size the game made it, read before anything of ours is on it
local function ownSize(ped, model)
    local was = sizes[ped]
    if was and was.model == model and was.fixed then return was.own end
    local h = tonumber((try(GetPedHeight, ped)))
    local own = h and h / (try(IsPedMale, ped) == true and TALL_MAN or TALL_WOMAN) or 0
    if not (own > 0.85 and own < 1.2) then own = nil end
    sizes[ped] = { model = model, own = own }
    return own
end
local function ownBuild(ped)     -- { [control] = number } without anything of ours, and which names have a "less" side
    local rows, out, pair, n = try(GetPedBodyControls, ped), {}, {}, 0
    for _, r in ipairs(type(rows) == 'table' and rows or {}) do
        local id, v = tonumber(tostring(r.id), 16), tonumber(r.value)
        if id and v and v == v then
            out[id] = { v = v, name = r.name, less = r.less == true }
            n = n + 1
            if r.name and r.less then pair[r.name] = true end
        end
    end
    return n > 0 and out or nil, pair
end
-- What to add to each control of this ped so that it has the build b.b, with b's sliders on top.
local function offsets(ped, b)
    local own, pair = ownBuild(ped)
    if not own then return nil end
    local out, t = {}, {}
    for id, c in pairs(own) do
        local v, s = (b.b[id] or c.v) - c.v, c.name and b.s[c.name] or 0
        if c.less then if s < 0 then v = v - s end
        elseif s > 0 or (s < 0 and not pair[c.name]) then v = v + s end
        if math.abs(v) >= 0.004 then
            local k = string.format('%08x', id)
            out[k] = math.max(-2.0, math.min(2.0, v))
            t[#t + 1] = k .. string.format('%.3f', v)
        end
    end
    table.sort(t)
    return out, table.concat(t, ';')
end
local function cleanBody(v)
    if type(v) ~= 'table' then return nil end
    local s, n = {}, 0
    for k, x in pairs(type(v.s) == 'table' and v.s or {}) do
        x = tonumber(x)
        if type(k) == 'string' and k:match('^[a-z_]+$') and #k <= 32 and x and x == x and n < 64 then
            s[k], n = math.max(-1.5, math.min(1.5, x)), n + 1
        end
    end
    local z = tonumber(v.z) or 1.0
    if z ~= z then z = 1.0 end
    local b, count = {}, 0
    for k, x in pairs(type(v.b) == 'table' and v.b or {}) do
        local id = type(k) == 'string' and k:match('^%x+$') and #k <= 8 and tonumber(k, 16)
        x = tonumber(x)
        if id and x and x == x and math.abs(x) <= 4 and count < 96 then b[id], count = x, count + 1 end
    end
    local a = tonumber(v.a)
    if count == 0 or not (a and a > 0.85 and a < 1.2) then a = nil end
    return { m = type(v.m) == 'string' and v.m or '', s = s, z = math.max(0.85, math.min(1.25, z)), b = count > 0 and b or nil, a = a }
end
local function plainBody(b)      -- as it is sent
    if not b then return false end
    local out = { m = b.m, s = b.s, z = b.z, a = b.a }
    if b.b then out.b = {} for id, x in pairs(b.b) do out.b[string.format('%08x', id)] = math.floor(x * 1000 + 0.5) / 1000 end end
    return out
end
local function bodyText(b)
    if not b then return '' end
    local t = {}
    for k, x in pairs(b.s) do t[#t + 1] = k .. '=' .. string.format('%.3f', x) end
    for id, x in pairs(b.b or {}) do t[#t + 1] = string.format('%08x=%.3f', id, x) end
    table.sort(t)
    return b.m .. '|' .. string.format('%.4f', b.z) .. '|' .. string.format('%.3f', b.a or 0) .. '|' .. table.concat(t, ';')
end
-- true: it's on (or there is nothing to do); false: not yet, ask again.
local function putBody(ped, b)
    if not SetPedBodyShape then return true, 'missing' end
    if not b then try(ResetPedBody, ped) return true end
    if modelOf(ped) ~= b.m then return false, 'other body' end   -- a new ped is on its way, or the values are for the last one
    local set, held = b.s, nil
    if b.b then
        set, held = offsets(ped, b)
        if not set then return false, 'not ready' end
    end
    local ok, why = try(SetPedBodyShape, ped, set)
    if ok == false and why ~= 'none of the controls is on this ped' then return false, why end
    local z, own = b.z, ownSize(ped, b.m)
    if b.a and own then z = math.max(0.85, math.min(1.25, b.a * b.z / own)) end
    local ok2, why2 = try(SetPedBodyScale, ped, z)
    if ok2 == false then return false, why2 end
    if sizes[ped] then sizes[ped].fixed = true end  -- ours is on it: what the game says from now on isn't its own any more
    return true, nil, held
end
local function shareBody()
    if not LocalPlayer then return end
    LocalPlayer.state:set(BODY, plainBody(mine), true)
end
local shareAt = 0
local function setBody(b)
    mine = cleanBody(b)
    if mine and next(mine.s) == nil and math.abs(mine.z - 1.0) < 0.0005 and not mine.b then mine = nil end
    mineText = bodyText(mine)
    applied[GetPlayerServerId(PlayerId())] = { ped = 0, text = '-' }  -- also when it goes back to nothing
    shareAt = GetGameTimer() + 350  -- a slider being moved: the others get where it stops
end

local function numbers(s)
    local out = {}
    for x in tostring(s or ''):gmatch('%d+') do x = u32(x) if x and x > 0 and #out < 8 then out[#out + 1] = x end end
    return out
end
local function shared(sid, now)
    local t = theirs[sid]
    if t and now < t.till then return t end
    local state = Player(sid).state
    local b, h = cleanBody(state[BODY]), state[HAIR]
    local n = { till = now + 15000, body = b, text = bodyText(b) }
    if type(h) == 'table' and type(h.c) == 'string' and h.c ~= '' and type(h.m) == 'string' then
        n.hair = { colours = numbers(h.c), styles = numbers(h.k), model = h.m, dark = h.dark == true, r = tonumber(h.r) or 0, key = h.m .. '|' .. h.c .. '|' .. tostring(h.k) }
    end
    theirs[sid] = n
    return n
end
if AddStateBagChangeHandler then
    for _, k in ipairs({ BODY, HAIR }) do
        AddStateBagChangeHandler(k, nil, function(bag)
            local sid = math.tointeger(tonumber(tostring(bag):match('^player:(%d+)$')))
            if sid then theirs[sid] = nil end
        end)
    end
end

CreateThread(function()
    while true do
        Wait(open and 150 or 500)  -- closed, it only looks whether somebody has a new body
        if shareAt > 0 and GetGameTimer() >= shareAt then shareAt = 0 shareBody() end
        local here = {}
        for _, idx in ipairs(GetActivePlayers()) do
            local sid, ped = GetPlayerServerId(idx), GetPlayerPed(idx)
            if sid and sid ~= 0 and ped and ped ~= 0 then
                here[sid] = true
                local b, text, was = mine, mineText, applied[sid]
                if ped ~= me() then
                    local t = shared(sid, GetGameTimer())
                    b, text = t.body, t.text
                    if hairStep then hairStep(sid, ped, t.hair, GetGameTimer()) end
                end
                if not was and text == '' then
                    applied[sid] = { ped = ped, text = '' }
                elseif not was or was.ped ~= ped or was.text ~= text then
                    local now = GetGameTimer()
                    if b and b.b and ped ~= me() and (not was or was.seen ~= ped) then  -- somebody else's copy is dressed first, and the game settles its build
                        applied[sid] = { ped = was and was.ped or 0, text = was and was.text or '-', seen = ped, tryAt = now + 2500 }
                    elseif not was or not was.tryAt or now >= was.tryAt then
                        local ok, _, held = putBody(ped, b)
                        if ok then applied[sid] = { ped = ped, text = text, seen = ped, held = held, looks = 0, lookAt = now + 1500 }
                        else applied[sid] = { ped = was and was.ped or 0, text = was and was.text or '-', seen = was and was.seen, tryAt = now + 500 } end
                    end
                elseif was.held and GetGameTimer() >= was.lookAt then  -- the game can give the ped its own numbers later, or anew: what's added follows them
                    was.looks = was.looks + 1
                    was.lookAt = GetGameTimer() + (was.looks < 4 and 2500 or 30000)
                    local set, held = offsets(ped, b)
                    if set and held ~= was.held and try(SetPedBodyShape, ped, set) ~= false then was.held = held end
                end
            end
        end
        for sid, x in pairs(applied) do if not here[sid] then sizes[x.ped], applied[sid], theirs[sid] = nil, nil, nil end end
        for ped in pairs(sizes) do if not DoesEntityExist(ped) then sizes[ped] = nil end end
    end
end)

-- ---- Changes, one at a time -------------------------------------------------------------------------------------------------------
local function waitFor(ms, id, fn)
    local till = GetGameTimer() + ms
    while GetGameTimer() < till do
        if id and id ~= job then return nil end  -- no id: it goes on whatever else is asked for
        local r = fn()
        if r then return r end
        Wait(100)
    end
    return false
end
-- fn answers ok, why. "busy" is VI:MP still at the change before: asked again for a while. "not available" can be a body that isn't ready
-- yet: asked again for a moment. After that it's VI:MP's clothes system itself that's off, which lasts until the game is started again.
local clothesOff = false
local function asked(ms, id, fn, ...)
    local till, args, why = GetGameTimer() + ms, table.pack(...), nil
    local offAt = GetGameTimer() + math.min(ms, 1500)
    repeat
        if id and id ~= job then return false, 'newer' end
        local ok
        ok, why = try(fn, table.unpack(args, 1, args.n))
        if ok then clothesOff = false return true end
        if why == 'not available' then
            if clothesOff or GetGameTimer() >= offAt then clothesOff = true return false, why end
        elseif why ~= 'busy' and why ~= 'capture failed' and why ~= 'no clothing component' then return false, why end
        Wait(150)
    until GetGameTimer() > till
    return false, why
end

local function toModel(key, id, again)
    if type(key) ~= 'string' or not key:match('^%x%x%x%x%x%x%x%x%x%x%x%x%x%x%x%x$') then return false, 'bad' end
    if modelOf(me()) == key and not again then return true, 'same' end
    if not onFoot() then return false, 'foot' end
    if not alive() then return false, 'dead' end
    local was = me()
    local ok, why = try(SetPlayerModel, PlayerId(), '0x' .. key)
    if not ok then return false, why or 'refused' end
    Wait(0)
    local done = waitFor(20000, id, function()
        local s = GetPlayerModelChangeState()
        return (s == 2 and (me() ~= was or modelOf(me()) == key) and 'done') or (s == -1 and 'failed')
    end)
    if done ~= 'done' then return false, done == 'failed' and 'refused' or done == nil and 'newer' or 'slow' end
    waitFor(6000, id, function() return modelOf(me()) == key and #worn() > 0 end)
    Wait(300)
    return modelOf(me()) == key, 'refused'
end
-- Puts exactly this list on. The answer: which of it isn't on after a while (beards and makeup go on a moment after the rest).
local function dress(list, id)
    local items, styles = {}, {}
    for _, p in ipairs(list) do
        local item, style = u32(p.item), u32(p.style) or 0
        if item and item ~= 0 and #items < 64 then
            items[#items + 1] = item
            styles[#styles + 1] = style
        end
    end
    if #items == 0 then return false, 'empty' end
    local ok, why = asked(18000, id, SetPlayerOutfit, items, styles)
    if not ok then return false, why end
    local missing, steady, last = items, 0, -1
    waitFor(9000, id, function()
        Wait(200)
        local now = worn()
        missing = {}
        for _, item in ipairs(items) do if not has(now, item) then missing[#missing + 1] = item end end
        if #missing == 0 then return true end
        if #missing == last then steady = steady + 1 else steady, last = 0, #missing end
        return steady >= 13  -- nothing more came for four seconds
    end)
    return true, nil, missing
end
local function rebuild(id)
    if not RebuildPlayerOutfit then return end
    local ok = asked(3000, id, RebuildPlayerOutfit)
    if ok then Wait(250) end
end
-- One piece on, the ones it takes the place of off.
local function piece(d, id)
    local item, style = u32(d.item), u32(d.style) or 0
    local before = worn()
    if item then
        local was = has(before, item)
        if was and was.style ~= style then  -- another style of the same piece: that one off first
            asked(2000, id, SetPlayerOutfitPiece, item, was.style, true)
            waitFor(1200, id, function() return not has(worn(), item) end)
            was = nil
        end
        if not was then
            local ok, why = asked(8000, id, SetPlayerOutfitPiece, item, style, false)
            if not ok then return false, why end
            local on = waitFor(8500, id, function() return has(worn(), item) end)
            if on == nil then return false, 'newer' end
            if not on then return false, 'refused' end
        end
    end
    local left = 0
    for _, x in ipairs(type(d.off) == 'table' and d.off or {}) do
        local o = u32(x)
        if o and o ~= item then
            local r = has(worn(), o)
            if r then
                local ok = asked(2500, id, SetPlayerOutfitPiece, o, r.style, true)
                if not ok or waitFor(1200, id, function() return not has(worn(), o) end) == false then left = left + 1 end
            end
        end
    end
    if d.rebuild then rebuild(id) end
    return true, nil, left
end

local working = 0    -- changes being made right now
local quiet = 0      -- until then a new ped is ours, not the game's
local lastPed, lastModel = 0, ''
local function settle()
    lastPed, lastModel, quiet = me(), modelOf(me()), GetGameTimer() + 1500
end
local function change(name, fn, allowed)
    RegisterNUICallback(name, function(data, cb)
        if allowed == false then return cb({ ok = false, why = 'off' }) end
        job = job + 1
        local id = job
        CreateThread(function()
            quiet = GetGameTimer() + 40000
            working = working + 1
            for _ = 1, 300 do if not away then break end Wait(50) end  -- a piece is on its way back on
            local ok, done, why, extra = pcall(fn, type(data) == 'table' and data or {}, id)
            working = working - 1
            if not ok then print('^1SolaceVI: ' .. name .. ': ' .. tostring(done) .. '^7') done, why = false, 'error' end
            if id == job then settle() end
            cb({ ok = done and true or false, why = why or (id ~= job and 'newer') or nil, missing = type(extra) == 'table' and extra or {}, left = type(extra) == 'number' and extra or 0, state = state() })
        end)
    end)
end
change('model', function(d, id) return toModel(d.key, id, d.again == true) end, ALLOW.Peds)
change('dress', function(d, id)
    if type(d.refs) == 'string' and d.refs ~= '' and SetPlayerOutfitRefs then  -- the look of its model this person was saved in
        for _ = 1, 2 do
            if not try(SetPlayerOutfitRefs, d.refs) then break end
            local s = waitFor(15500, id, function() local x = try(GetPlayerOutfitRefsState) return x == 2 and 2 or x == -1 and -1 end)
            if s ~= -1 then break end
        end
        if id ~= job then return false, 'newer' end
    end
    local ok, why, missing = dress(type(d.list) == 'table' and d.list or {}, id)
    if ok and d.rebuild then rebuild(id) end
    return ok, why, missing
end, ALLOW.Clothes)
change('piece', piece, ALLOW.Clothes)

local function call(name, fn)
    RegisterNUICallback(name, function(data, cb)
        CreateThread(function()
            local ok, r = pcall(fn, type(data) == 'table' and data or {})
            if not ok then print('^1SolaceVI: ' .. name .. ': ' .. tostring(r) .. '^7') r = { ok = false, why = 'error' } end
            cb(r or { ok = true })
        end)
    end)
end
call('state', state)
call('refs', function()
    local r = try(GetPlayerOutfitRefs)
    return { refs = type(r) == 'string' and r or '' }
end)
call('body', function(d)
    if ALLOW.Body == false then return { ok = false, why = 'off' } end
    if not SetPedBodyShape then return { ok = false, why = 'missing' } end
    local b = type(d.base) == 'table' and d.base or {}
    setBody({ m = modelOf(me()), s = d.shape, z = d.size, b = b.c, a = b.size })
    return { ok = true }
end)
call('build', function()          -- the numbers of your own body, without anything of ours: read once they stay the same
    local ped, last, same = me(), nil, 0
    for _ = 1, 12 do
        Wait(350)
        if me() ~= ped or not alive() then return { ok = false } end
        local own, c, t = ownBuild(ped), {}, {}
        for id, x in pairs(own or {}) do
            local k = string.format('%08X', id)
            c[k] = math.floor(x.v * 1000 + 0.5) / 1000
            t[#t + 1] = k .. c[k]
        end
        table.sort(t)
        t = table.concat(t, ' ')
        same = t ~= '' and t == last and same + 1 or 0
        last = t
        if same >= 2 then return { ok = true, model = modelOf(ped), size = ownSize(ped, modelOf(ped)) or 0, c = c } end
    end
    return { ok = false }
end)
call('controls', function()  -- which sliders this ped has
    local rows, names = try(GetPedBodyControls, me()), {}
    for _, r in ipairs(type(rows) == 'table' and rows or {}) do if r.name then names[r.name] = true end end
    local out = {}
    for k in pairs(names) do out[#out + 1] = k end
    return { names = out }
end)
call('turn', function(d)
    local by = tonumber(d.by)
    if by and alive() and onFoot() then SetEntityHeading(me(), GetEntityHeading(me()) + by) end
end)

-- ---- Emotes ----------------------------------------------------------------------------------------------------------------------------
local emote = 0
local function stopEmote()
    emote = emote + 1
    if alive() then ClearPedTasks(me(), true, false) end
end
call('emote', function(d)
    if ALLOW.Emotes == false then return { ok = false, why = 'off' } end
    if not alive() or not onFoot() then return { ok = false, why = 'foot' } end
    local hash = u32(d.hash)
    if not hash then return { ok = false, why = 'bad' } end
    emote = emote + 1
    local id, ped = emote, me()
    local function playing() return try(IsPedUsingAnyScenario, ped, false) == true end
    local function start(how)
        ClearPedTasks(ped, true, false)
        if how == 1 then TaskStartScenarioInPlaceHash(ped, hash, -1, true, 0, -1.0, false)
        elseif how == 2 then TaskStartScenarioAtPosition(ped, hash, GetEntityCoords(ped, true), GetEntityHeading(ped), -1, d.seated and true or false, true, 0, -1.0, false)
        else TaskStartScenarioInPlaceHash(ped, hash, -1, false, 0, -1.0, false) end
    end
    for _, how in ipairs(d.seated and { 2, 1, 3 } or { 1, 2, 3 }) do
        start(how)
        for _ = 1, 12 do
            Wait(150)
            if id ~= emote then return { ok = true, newer = true } end
            if playing() then return { ok = true } end
        end
    end
    ClearPedTasks(ped, true, false)
    return { ok = false, why = 'refused' }
end)
call('stopEmote', function() stopEmote() end)

-- ---- People near you ------------------------------------------------------------------------------------------------------------------
local function dist(a, b)
    local dx, dy, dz = a.x - b.x, a.y - b.y, a.z - b.z
    return math.sqrt(dx * dx + dy * dy + dz * dz)
end
call('near', function()
    local at, out = GetEntityCoords(me(), true), {}
    if ALLOW.CopyPlayers ~= false then
        for _, idx in ipairs(GetActivePlayers()) do
            local ped = GetPlayerPed(idx)
            if idx ~= PlayerId() and ped and ped ~= 0 then
                out[#out + 1] = { kind = 'player', id = GetPlayerServerId(idx), name = GetPlayerName(idx) or 'Player', model = modelOf(ped), m = math.floor(dist(at, GetEntityCoords(ped, true)) + 0.5) }
            end
        end
    end
    for net, ped in pairs(try(GetSharedNpcs) or {}) do
        if ped and ped ~= 0 and not IsEntityDead(ped) then
            local m = dist(at, GetEntityCoords(ped, true))
            if m <= 30 then out[#out + 1] = { kind = 'npc', id = net, model = modelOf(ped), m = math.floor(m + 0.5) } end
        end
    end
    table.sort(out, function(a, b) return a.m < b.m end)
    return { list = out }
end)
call('look', function(d)  -- what that one wears
    if d.kind == 'npc' then
        local rows, why = try(GetSharedNpcOutfit, math.tointeger(tonumber(d.id)) or 0)
        if type(rows) ~= 'table' or #rows == 0 then return { ok = false, why = why == 'not owner' and 'owner' or 'read' } end
        local out = {}
        for _, r in ipairs(rows) do out[#out + 1] = { item = r.hash, style = r.variant == PLAIN and 0 or r.variant, cat = r.category or 0 } end
        return { ok = true, worn = out }
    end
    local r, why = TriggerServerCallbackAwait({ name = 'solacevi:look', timeout = 6000 }, math.tointeger(tonumber(d.id)) or 0)
    if type(r) ~= 'table' then return { ok = false, why = r == false and 'no' or why or 'read' } end
    return { ok = true, worn = r.worn, model = r.model, body = r.body }
end)
local share = true
RegisterClientCallback('solacevi:mine', function()
    if not share then return false end
    return { worn = wearing(), model = modelOf(me()), body = plainBody(mine) or nil }
end)

-- ---- What the others see ----------------------------------------------------------------------------------------------------------------
-- VI:MP sends everything you have on and puts it on your copy in each of the others' games: the clothes at once, then what has no place of its
-- own (tattoos, makeup, beards) one by one. A menu can't dress a copy, but it can ask the game what the copy has on. So the others' games
-- are asked, and only about pieces the game answers "yes" for on your own ped.
local function using(ped, item) return try(IsMetaPedUsingComponent, ped, item) == true end
call('seen', function()
    local rows, items, dark = try(GetPlayerOutfit), {}, {}  -- as VI:MP last sent it
    if type(rows) ~= 'table' or #rows == 0 then return { ok = false, why = 'read' } end
    if not IsMetaPedUsingComponent or using(me(), 1) then return { ok = false, why = 'missing' } end
    local sent = {}
    for _, r in ipairs(rows) do
        local item = u32(r.hash)
        if item and item ~= 0 and not sent[item] and #items < 64 then
            sent[item] = true
            if using(me(), item) then items[#items + 1] = item else dark[#dark + 1] = item end
        end
    end
    local unsent = {}
    for _, p in ipairs(worn()) do if not sent[p.item] then unsent[#unsent + 1] = p.item end end
    if #items == 0 then return { ok = false, why = 'missing' } end
    local r, why = TriggerServerCallbackAwait({ name = 'solacevi:seen', timeout = 9000 }, items, modelOf(me()))
    if type(r) ~= 'table' then return { ok = false, why = why or 'read' } end
    return { ok = true, asked = #items, dark = dark, unsent = unsent, list = r }
end)
local function copyOf(who, model)  -- that player's copy in this game, or why there is none to look at
    local idx = GetPlayerFromServerId(math.tointeger(tonumber(who)) or 0)
    local ped = idx and idx ~= -1 and GetPlayerPed(idx) or 0
    if not ped or ped == 0 or ped == me() or not DoesEntityExist(ped) then return nil, { far = true } end
    if type(model) == 'string' and modelOf(ped) ~= model then return nil, { other = true } end
    return ped
end
local function lacks(ped, items)
    local off = {}
    for i, item in ipairs(type(items) == 'table' and items or {}) do
        if i > 64 then break end
        if u32(item) and not using(ped, item) then off[#off + 1] = item end
    end
    return off
end
RegisterClientCallback('solacevi:sees', function(who, items, model)
    local ped, no = copyOf(who, model)
    return no or { off = lacks(ped, items) }
end)

-- ---- Hair colour on the others' screens ---------------------------------------------------------------------------------------------------
-- A copy gets its hair colour as a loose piece after its clothes, and the game picks the colour it draws hair in only when it builds a
-- person as a whole. It takes two steps, in this order (tried in the game on December 29: neither does it alone).
-- Way 1: a function of the game that takes six kinds of pieces off a person (likely what's worn on the head) and marks them to be built again.
-- Way 2: something goes on after that. What you wear is sent once more, VI:MP dresses the copy again, and what Way 1 took off is back too.
local function redraw(ped, items)
    local fn = N_0x115d54f1c14fda93
    if type(fn) ~= 'function' then return { missing = true } end
    local had = {}
    for _, item in ipairs(type(items) == 'table' and items or {}) do if #had < 64 and u32(item) and using(ped, item) then had[#had + 1] = item end end
    try(fn, ped)
    Wait(1500)
    if not DoesEntityExist(ped) then return { far = true } end
    return { off = lacks(ped, had) }
end
local redrawnAt = {}
RegisterClientCallback('solacevi:redraws', function(who, items, model, colour)
    local ped, no = copyOf(who, model)
    if no then return no end
    if not u32(colour) or not using(ped, colour) then return { wait = true } end  -- VI:MP is still dressing it
    local now = GetGameTimer()
    if redrawnAt[who] and now - redrawnAt[who] < 3000 then return { wait = true } end
    redrawnAt[who] = now
    return redraw(ped, items)
end)
local function sentOrder()
    local out = {}
    for _, r in ipairs(try(GetPlayerOutfit) or {}) do out[#out + 1] = tostring(r.hash) end
    return table.concat(out, ' '), #out > 0 and out[#out] or ''
end
-- One small piece off and on again puts it last in the list, and a list in another order is sent as a new one.
-- Not a colour if there is anything else: on the copies it would come on loose again, after the rest.
local function sendAgain(id, small, colours)
    if away then return false, 'busy' end
    local before, final = sentOrder()
    local ped, full = me(), worn()
    local pick, best, hold = nil, 0, 0
    local isColour = {}
    for _, x in ipairs(type(colours) == 'table' and colours or {}) do if u32(x) then isColour[u32(x)] = true end end
    for _, x in ipairs(type(small) == 'table' and small or {}) do
        local r = u32(x) and has(full, u32(x))
        local good = r and (isColour[r.item] and 1 or 3) + (tostring(r.item) ~= final and 1 or 0) or 0
        if good > best then pick, best = r, good end
    end
    if not pick then return false, 'small' end
    for _ = 1, 2 do
        if tostring(pick.item) == final then hold = 2500 end  -- the order wouldn't change: off long enough to be sent without it
        away = pick
        local ok, why = asked(3000, id, SetPlayerOutfitPiece, pick.item, pick.style, true)
        if not ok then away = nil return false, why end
        waitFor(1500, nil, function() return not has(worn(), pick.item) end)
        if hold > 0 then waitFor(hold, id, function() return false end) end
        local on
        for _ = 1, 2 do  -- it goes back on whatever else was asked for meanwhile
            if me() ~= ped then away = nil return false, 'newer' end  -- a new body: it gets its look from the page
            if asked(8000, nil, SetPlayerOutfitPiece, pick.item, pick.style, false) then on = waitFor(6000, nil, function() return has(worn(), pick.item) end) end
            if on then break end
        end
        if not on and me() == ped then on = dress(full, nil) and has(worn(), pick.item) end  -- the whole look again, rather than without it
        away = nil
        if not on then return false, 'refused' end
        if hold > 0 or waitFor(2500, id, function() return sentOrder() ~= before end) then break end
        final = tostring(pick.item)
    end
    rebuild(id)
    return true
end
local function everything()
    local out = {}
    for _, p in ipairs(wearing()) do if #out < 64 then out[#out + 1] = p.item end end
    return out
end
change('hair', function(d, id)
    local colour = u32(d.colour)
    if not colour or not has(worn(), colour) then return false, 'colour' end
    if d.me then
        if d.way == 1 then
            local r = redraw(me(), everything())
            if r.missing then return false, 'missing' end
            local rows = {}
            for _, item in ipairs(r.off or {}) do rows[#rows + 1] = item end
            return true, nil, rows
        end
        local all = worn()
        if d.way == 3 and redraw(me(), {}).missing then return false, 'missing' end
        return dress(all, id)  -- your own ped is dressed the same way as your copies
    end
    if d.way == 1 or d.way == 3 then
        local r, why = TriggerServerCallbackAwait({ name = 'solacevi:redraw', timeout = 9000 }, everything(), modelOf(me()), colour)
        if type(r) ~= 'table' then return false, why or 'read' end
        if d.way == 3 then
            for _, x in ipairs(r) do
                if type(x.off) == 'table' then
                    local ok, no = sendAgain(id, d.small, d.colours)
                    if not ok then return false, no end
                    break
                end
            end
            return true, nil, r
        end
        for _, x in ipairs(r) do
            if type(x.off) == 'table' and #x.off > 0 then x.again = sendAgain(id, d.small, d.colours) and true or false break end  -- a piece fell off: dressed again
        end
        return true, nil, r
    end
    return sendAgain(id, d.small, d.colours)
end, ALLOW.Clothes)

-- Both by themselves. You share which hair colours you have on. Each of the others' games waits until your copy has them, does Way 1 on it
-- once, and says so. Then your game does Way 2 once for all of them. A copy is only done again when the colour, the hairstyle or the copy
-- itself is another one, or when the colour went missing on it.
local auto = nil                 -- { c, k, m, r, dark, small }
local function shareHair()
    if LocalPlayer then LocalPlayer.state:set(HAIR, auto and { c = auto.c, k = auto.k, m = auto.m, r = auto.r, dark = auto.dark or nil } or false, true) end
end
local planned, sentAt = nil, -1e9
local function auto2()
    for _ = 1, 240 do if working == 0 and not away then break end Wait(250) end
    if not auto or working > 0 or not alive() then return end
    local ok, why = sendAgain(nil, auto.small, numbers(auto.c))
    sentAt = GetGameTimer()
    if not ok and why ~= 'newer' then print('SolaceVI: your look could not be sent again for your hair color: ' .. tostring(why)) end
    if auto then auto.r = auto.r + 1 shareHair() end
end
if Config.HairForOthers ~= false and ALLOW.Clothes ~= false then
    call('colours', function(d)  -- the page knows which of the pieces are colours, and which small ones can be off for a moment
        local function text(v, needed)
            local out = {}
            for _, x in ipairs(type(v) == 'table' and v or {}) do
                x = u32(x)
                if x and #out < 8 and (not needed or has(wearing(), x)) then out[#out + 1] = string.format('%d', x) end
            end
            table.sort(out)
            return table.concat(out, ' ')
        end
        local c = text(d.colours, true)
        local small = type(d.small) == 'table' and #d.small > 0 and d.small or nil
        if c == '' or not small then
            if auto then auto = nil shareHair() end
            return
        end
        local k, m, r, dark = text(d.styles, true), modelOf(me()), auto and auto.r or 0, false
        for _, x in ipairs(numbers(c)) do if not using(me(), x) then dark = true end end
        local same = auto and auto.c == c and auto.k == k and auto.m == m and auto.dark == dark
        auto = { c = c, k = k, m = m, r = r, dark = dark, small = small }
        if not same then shareHair() end
    end)
    RegisterNetEvent('solacevi:again')
    AddEventHandler('solacevi:again', function()
        if not auto then return end
        local now = GetGameTimer()
        if planned then planned.at = math.min(math.max(planned.at, now + 2000), planned.last) return end  -- more than one of them: once for all
        planned = { at = math.max(now + 2000, sentAt + 8000), last = math.max(now + 6000, sentAt + 8000) }
        CreateThread(function()
            while GetGameTimer() < planned.at do Wait(250) end
            planned = nil
            auto2()
        end)
    end)
    local copies = {}            -- [server id] = { ped, key, r, since, done, still, look, times }
    local fn = N_0x115d54f1c14fda93
    if type(fn) == 'function' then
        hairStep = function(sid, ped, hair, now)
            local c = copies[sid]
            if not hair then if c then copies[sid] = nil end return end
            if not c or c.ped ~= ped or c.key ~= hair.key then c = { ped = ped, key = hair.key, r = hair.r, times = 0 } copies[sid] = c end
            if c.r ~= hair.r then c.r, c.since, c.still = hair.r, nil, now + 12000 end  -- sent again: the pieces come and go for a while
            if c.look and now < c.look then return end
            if c.done and now < c.still then return end
            local on = modelOf(ped) == hair.model
            if on and not hair.dark then
                for _, x in ipairs(hair.colours) do if not using(ped, x) then on = false break end end
                if on and not c.done then for _, x in ipairs(hair.styles) do if not using(ped, x) then on = false break end end end
            end
            if c.done then
                c.look = now + 3000
                if not on and c.times < 3 then c.done, c.look, c.since = nil, nil, nil end  -- it went missing: it comes back loose
                return
            end
            if not on then c.since = nil return end
            c.since = c.since or now
            if now - c.since < (hair.dark and 10000 or 2500) then return end
            try(fn, ped)
            c.done, c.still, c.times = true, now + 45000, c.times + 1
            TriggerServerEvent('solacevi:drawn', sid)
        end
    end
end

-- ---- Saves: kept on the server, so they're there from any PC ---------------------------------------------------------------------------
call('put', function(d)
    if type(d.id) ~= 'string' or type(d.json) ~= 'string' then return { ok = false } end
    if #d.json < 6000 then TriggerServerEvent('solacevi:put', d.id, d.json) else TriggerLatentServerEvent('solacevi:put', 60000, d.id, d.json) end
end)
call('drop', function(d) TriggerServerEvent('solacevi:drop', tostring(d.id or '')) end)
call('last', function(d) if type(d.json) == 'string' then TriggerLatentServerEvent('solacevi:last', 60000, d.json) end end)
call('prefs', function(d)
    if type(d.json) ~= 'string' then return end
    share = d.share ~= false
    TriggerServerEvent('solacevi:prefs', d.json)
end)
call('world', function(d) TriggerServerEvent('solacevi:world', tostring(d.what or ''), tostring(d.value or '')) end)
local function tell(name) RegisterNetEvent('solacevi:' .. name) AddEventHandler('solacevi:' .. name, function(data) send(name, type(data) == 'table' and data or {}) end) end
RegisterNetEvent('solacevi:saves')
AddEventHandler('solacevi:saves', function(d)
    if type(d) ~= 'table' then return end
    host = d.world == true
    ready = true
    send('saves', { looks = d.looks or {}, last = d.last or '', prefs = d.prefs or '', world = host, story = d.story == true, most = d.most })
end)
tell('storyPiece')
call('story', function(d)  -- the host's story mode saves: the answer says how many pieces come
    local r, why = TriggerServerCallbackAwait({ name = 'solacevi:story', timeout = 10000 }, math.tointeger(tonumber(d.have)) or 0)
    return type(r) == 'table' and r or { ok = false, why = why or 'silent' }
end)
tell('kept')
tell('worldNow')

-- ---- Opening, closing, the controller ---------------------------------------------------------------------------------------------------
local function blockGame(on)
    try(SetGameKeyboardBlocked, on)
    try(SetGameMouseBlocked, on)
end
local changedAt = -1000
local function setOpen(on)
    if on == open then return end
    if on and (not page or not alive()) then return end
    open, changedAt = on, GetGameTimer()
    SetNuiFocus(on, on)
    if on then blockGame(true)
    else  -- the key that closed it is still down: the game doesn't get that one (Escape would open its own menu)
        SetTimeout(300, function() if not open then blockGame(false) end end)
    end
    send(on and 'open' or 'close', on and { state = state() } or {})
end
local function toggle()          -- one press, one change, however the key or the button bounces
    if GetGameTimer() - changedAt >= 300 then setOpen(not open) end
end
call('close', function() setOpen(false) end)
RegisterCommand(Config.Command or 'solace', function() setOpen(not open) end, false)  -- from the console; from the chat it comes through the server
RegisterNetEvent('solacevi:open')
AddEventHandler('solacevi:open', function() setOpen(true) end)
RegisterCommand('+solacevi', toggle, false)
RegisterCommand('-solacevi', function() end, false)
RegisterKeyMapping('+solacevi', 'Open SolaceVI', 'keyboard', Config.Key or 'F4')

local PAD = { { 0x1, 'up' }, { 0x2, 'down' }, { 0x4, 'left' }, { 0x8, 'right' }, { 0x1000, 'a' }, { 0x2000, 'b' }, { 0x4000, 'x' }, { 0x8000, 'y' }, { 0x100, 'lb' }, { 0x200, 'rb' } }
local CLOSED_TO_GAME = { 'INPUT_ATTACK', 'INPUT_AIM', 'INPUT_RELOAD', 'INPUT_JUMP', 'INPUT_ENTER', 'INPUT_COVER', 'INPUT_DUCK', 'INPUT_SPRINT', 'INPUT_MELEE_ATTACK', 'INPUT_WEAPON_WHEEL', 'INPUT_PHONE' }
if Config.Controller ~= false and GetGamepadButtons then
    CreateThread(function()
        local was, since, again = 0, {}, {}
        while true do
            Wait(open and 0 or 50)
            local now = try(GetGamepadButtons) or 0
            if not open then
                if now & 0x82 == 0x82 and was & 0x82 ~= 0x82 then toggle() was = now since = {} goto next end
            else
                for _, c in ipairs(CLOSED_TO_GAME) do try(DisableControlAction, 0, c, true) end
                local t = GetGameTimer()
                for _, b in ipairs(PAD) do
                    if now & b[1] ~= 0 then
                        if was & b[1] == 0 then
                            since[b[1]], again[b[1]] = t, t + 380
                            if now & 0x80 == 0 then send('pad', { key = b[2] }) end
                        elseif b[1] <= 0x8 and since[b[1]] and t >= again[b[1]] then
                            again[b[1]] = t + (t - since[b[1]] > 1400 and 45 or 90)  -- held: on, and faster after a while
                            send('pad', { key = b[2], held = true })
                        end
                    else since[b[1]] = nil end
                end
                if now & 0x82 == 0x82 and was & 0x82 ~= 0x82 then toggle() end
                local _, _, rx = try(GetGamepadAxes)
                if rx and math.abs(rx) > 0.25 and alive() and onFoot() then SetEntityHeading(me(), GetEntityHeading(me()) + rx * 0.045) end
            end
            was = now
            ::next::
        end
    end)
end

-- The page is there: it gets who this is, and the server is asked for the saves.
call('ready', function()
    page = true
    TriggerServerEvent('solacevi:hello')
    return { resource = GetCurrentResourceName(), allow = { clothes = ALLOW.Clothes ~= false, peds = ALLOW.Peds ~= false, body = ALLOW.Body ~= false and SetPedBodyShape ~= nil, emotes = ALLOW.Emotes ~= false, copy = ALLOW.CopyPlayers ~= false },
        key = Config.Key or 'F4', version = try(GetResourceMetadata, GetCurrentResourceName(), 'version', 0) or '', state = state() }
end)

-- A new body that isn't one of ours (you came back after dying, or another script gave you one): your look goes back on it.
CreateThread(function()
    settle()
    while true do
        Wait(500)
        local ped = me()
        if ped and ped ~= 0 and GetGameTimer() > quiet then
            local model = modelOf(ped)
            if lastPed == 0 then settle()
            elseif (ped ~= lastPed or model ~= lastModel) and alive() then
                Wait(1500)
                if alive() and GetGameTimer() > quiet then
                    settle()
                    if ready then send('newBody', { state = state() }) end
                end
            end
        end
        if open and not alive() then setOpen(false) end
    end
end)

AddEventHandler('onClientResourceStop', function(name)
    if name ~= GetCurrentResourceName() then return end
    if open then SetNuiFocus(false, false) blockGame(false) end
    for _, idx in ipairs(GetActivePlayers()) do
        local ped = GetPlayerPed(idx)
        if ped and ped ~= 0 then try(ResetPedBody, ped) end
    end
end)
