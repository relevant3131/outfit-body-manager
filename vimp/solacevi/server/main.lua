-- SolaceVI for VI:MP, on the server: keeps each player's saved looks (by who they are, so they're there next time), passes on
-- what somebody wears when they allow it, and changes the weather and the time for those who may. MIT License.

local MOST = math.max(1, math.min(2000, math.tointeger(tonumber(Config.MostLooks)) or 400))
local MOST_BYTES = 120000

local function who(src)
    local id = GetPlayerIdentifierByType(src, 'license')
    if type(id) ~= 'string' or id == '' then return nil end
    return (id:gsub('^license:', ''):gsub('[^%w_%-]', ''))
end
local function lookKey(id, look) return 'look:' .. id .. ':' .. look end
local function keysOf(prefix)
    local out, h = {}, StartFindKvp(prefix)
    if not h or h == -1 then return out end
    while true do
        local k = FindKvp(h)
        if not k or k == '' then break end
        out[#out + 1] = k
    end
    EndFindKvp(h)
    return out
end

-- Nobody floods the disk: so many writes a minute each.
local spent = {}
local function may(src, cost)
    local now, s = GetGameTimer(), spent[src]
    if not s or now - s.at > 60000 then s = { at = now, n = 0 } spent[src] = s end
    s.n = s.n + cost
    return s.n <= 900
end
AddEventHandler('playerDropped', function() spent[source] = nil end)

local function isHost(src)
    local ip = tostring(GetPlayerEndpoint(src) or '')
    return ip:match('^127%.') ~= nil or ip:match('^%[?::ffff:127%.') ~= nil or ip:match('^%[?::1%]?') ~= nil
end
local function mayWorld(src)
    local w = Config.World or 'host'
    if w == 'everyone' then return true end
    if w == 'nobody' then return false end
    return isHost(src) or IsPlayerAceAllowed(src, 'solacevi.world') or IsPlayerAceAllowed(src, 'command.worldweather')
end

-- ---- The host's own story mode saves ----
-- The start file (or the desktop app) copies them into this resource's story folder. That folder isn't in the manifest, so no player's
-- game ever gets it; they go to one person only, when they open the folder in the menu, and nothing here writes to them.
local STORY, KINDS = Config.StoryMode, { 'outfits', 'both', 'bodies' }
if STORY == nil or STORY == true then STORY = 'me' end
local function mayStory(src)
    if (STORY ~= 'me' and STORY ~= 'pc') or not isHost(src) then return false end
    if STORY == 'pc' then return true end
    local id, owner = who(src), GetResourceKvpString('story:owner')
    if not id then return false end
    if type(owner) ~= 'string' or owner == '' then owner = id SetResourceKvp('story:owner', id) end
    return owner == id
end
local story, storyNo = {}, 0      -- as last read, and a number that changes with it
local function readStory()
    local now, same, n = {}, true, 0
    for set = 1, 9 do
        for _, kind in ipairs(KINDS) do
            local key = set .. '-' .. kind
            local text = LoadResourceFile(GetCurrentResourceName(), 'story/' .. key .. '.json')
            if type(text) == 'string' and text ~= '' and #text <= 32000000 then now[key], n = text, n + 1 end
            if now[key] ~= story[key] then same = false end
        end
    end
    if not same or storyNo == 0 then story, storyNo = now, storyNo + 1 end
    return n
end
local STORY_PIECE = 200000
RegisterServerCallback('solacevi:story', function(src, have)
    if not mayStory(src) or not may(src, 20) then return { ok = false } end
    local n = readStory()
    if have == storyNo then return { ok = true, v = storyNo, same = true } end
    local out = {}
    for set = 1, 9 do
        for _, kind in ipairs(KINDS) do
            local text, at = story[set .. '-' .. kind], 1
            while text and at <= #text do  -- cut at the ends of lines, never inside a letter
                local to = #text
                if to - at >= STORY_PIECE then to = text:find('\n', at + STORY_PIECE, true) or to end
                out[#out + 1] = { kind = kind, set = set, text = text:sub(at, to) }
                at = to + 1
            end
        end
    end
    local v = storyNo
    CreateThread(function()
        for i, p in ipairs(out) do
            TriggerLatentClientEvent('solacevi:storyPiece', src, 4000000, { v = v, i = i, of = #out, kind = p.kind, set = p.set, text = p.text })
            if i % 8 == 0 then Wait(100) end
        end
    end)
    return { ok = true, v = v, of = #out, files = n }
end)

RegisterNetEvent('solacevi:hello')
AddEventHandler('solacevi:hello', function()
    local src = source
    if not may(src, 40) then return end
    local id = who(src)
    local looks = {}
    if id then
        for _, k in ipairs(keysOf('look:' .. id .. ':')) do
            local v = GetResourceKvpString(k)
            if v then looks[#looks + 1] = { id = k:sub(#('look:' .. id .. ':') + 1), json = v } end
        end
    end
    TriggerLatentClientEvent('solacevi:saves', src, 400000, {
        looks = looks, last = id and GetResourceKvpString('last:' .. id) or '', prefs = id and GetResourceKvpString('prefs:' .. id) or '', world = mayWorld(src), story = mayStory(src), most = MOST,
    })
end)

local function goodJson(s, most)
    if type(s) ~= 'string' or #s > most then return false end
    local ok, v = pcall(json.decode, s)
    return ok and type(v) == 'table'
end
RegisterNetEvent('solacevi:put')
AddEventHandler('solacevi:put', function(look, text)
    local src = source
    local id = who(src)
    local function kept(ok, why) TriggerClientEvent('solacevi:kept', src, { id = look, ok = ok, why = why }) end
    if type(look) ~= 'string' or not look:match('^[%w]+$') or #look > 40 then return end
    if not id then return kept(false, 'who') end
    if not may(src, 1) then return kept(false, 'fast') end
    if not goodJson(text, MOST_BYTES) then return kept(false, 'big') end
    local key = lookKey(id, look)
    if not GetResourceKvpString(key) and #keysOf('look:' .. id .. ':') >= MOST then return kept(false, 'full') end
    SetResourceKvp(key, text)
    kept(true)
end)
RegisterNetEvent('solacevi:drop')
AddEventHandler('solacevi:drop', function(look)
    local id = who(source)
    if id and type(look) == 'string' and look:match('^[%w]+$') and #look <= 40 and may(source, 1) then DeleteResourceKvp(lookKey(id, look)) end
end)
for name, most in pairs({ last = MOST_BYTES, prefs = 4000 }) do
    RegisterNetEvent('solacevi:' .. name)
    AddEventHandler('solacevi:' .. name, function(text)
        local id = who(source)
        if id and may(source, 1) and goodJson(text, most) then SetResourceKvp(name .. ':' .. id, text) end
    end)
end

-- What another player wears: their own game says, and only if they allow it.
RegisterServerCallback('solacevi:look', function(src, target)
    target = math.tointeger(tonumber(target))
    if (Config.Allow or {}).CopyPlayers == false or not target or target == src or not GetPlayerName(target) or not may(src, 5) then return false end
    local r = TriggerClientCallbackAwait({ name = 'solacevi:mine', timeout = 4000 }, target)
    if r == false then return false end  -- they said no
    if type(r) ~= 'table' or type(r.worn) ~= 'table' then return nil, 'read' end
    local out = {}
    for i, p in ipairs(r.worn) do
        if i > 64 then break end
        local item, style, cat = math.tointeger(p.item), math.tointeger(p.style), math.tointeger(p.cat)
        if item and style and cat then out[#out + 1] = { item = item, style = style, cat = cat } end
    end
    return { worn = out, model = type(r.model) == 'string' and r.model:match('^%x+$') and r.model or '', body = type(r.body) == 'table' and r.body or nil }
end)

-- What the others see of a player: each of their games looks at its own copy (8 of them at most).
local function askOthers(what, src, items, model, colour)
    if type(items) ~= 'table' or #items == 0 or #items > 64 or type(model) ~= 'string' or not model:match('^%x+$') or #model > 16 or not may(src, 20) then return nil, 'read' end
    for _, v in ipairs(items) do if math.type(v) ~= 'integer' or v <= 0 or v > 0xFFFFFFFF then return nil, 'read' end end
    local out, waiting = {}, 0
    for _, id in ipairs(GetPlayers()) do
        id = math.tointeger(tonumber(id))
        if id and id ~= src and #out < 8 then
            local row = { name = GetPlayerName(id) or 'Player' }
            out[#out + 1], waiting = row, waiting + 1
            TriggerClientCallback({ name = what, timeout = 5000 }, id, function(r)
                waiting = waiting - 1
                if type(r) ~= 'table' then return end
                row.far, row.other, row.wait, row.missing = r.far == true or nil, r.other == true or nil, r.wait == true or nil, r.missing == true or nil
                if type(r.off) == 'table' then
                    row.off = {}
                    for i, v in ipairs(r.off) do if i <= 64 and math.type(v) == 'integer' then row.off[i] = v end end
                end
            end, src, items, model, colour)
        end
    end
    for _ = 1, 110 do if waiting <= 0 then break end Wait(50) end
    return out
end
RegisterServerCallback('solacevi:seen', function(src, items, model) return askOthers('solacevi:sees', src, items, model) end)
-- And each has the game draw it again (the client's Way 1). Only ever a player's own copies.
RegisterServerCallback('solacevi:redraw', function(src, items, model, colour)
    if (Config.Allow or {}).Clothes == false or math.type(colour) ~= 'integer' or colour <= 0 or colour > 0xFFFFFFFF then return nil, 'read' end
    return askOthers('solacevi:redraws', src, items, model, colour)
end)

-- A game has marked its copy of a player to be drawn again: that player's own game is told to send their look once more.
local told = {}
RegisterNetEvent('solacevi:drawn')
AddEventHandler('solacevi:drawn', function(target)
    local src = source
    target = math.tointeger(tonumber(target))
    if Config.HairForOthers == false or (Config.Allow or {}).Clothes == false or not target or target == src or not GetPlayerName(target) or not may(src, 5) then return end
    local key, now = src .. ':' .. target, GetGameTimer()
    if told[key] and now - told[key] < 5000 then return end
    told[key] = now
    TriggerClientEvent('solacevi:again', target)
end)
AddEventHandler('playerDropped', function()
    local a, b = '^' .. source .. ':', ':' .. source .. '$'
    for k in pairs(told) do if k:match(a) or k:match(b) then told[k] = nil end end
end)

local WEATHER = '^[a-z][a-z0-9_]*$'
RegisterNetEvent('solacevi:world')
AddEventHandler('solacevi:world', function(what, value)
    local src = source
    if not mayWorld(src) or not may(src, 2) or type(value) ~= 'string' or #value > 40 then return end
    if what == 'weather' and value:match(WEATHER) then
        SetConvar('vimp_weather_blend', '8')
        SetConvar('vimp_weather', value)
    elseif what == 'time' then
        local h, m = value:match('^(%d%d?):(%d%d)$')
        if not h or tonumber(h) > 23 or tonumber(m) > 59 then return end
        SetConvar('vimp_time', string.format('%02d:%02d', tonumber(h), tonumber(m)))
    elseif what == 'freeze' then
        SetConvar('vimp_time_scale', value == 'on' and '0' or '2000')
    else return end
    TriggerClientEvent('solacevi:worldNow', src, { what = what, value = value })
end)

-- /solace in the chat.
RegisterCommand(Config.Command or 'solace', function(src) if src and src ~= 0 then TriggerClientEvent('solacevi:open', src) end end, false)
