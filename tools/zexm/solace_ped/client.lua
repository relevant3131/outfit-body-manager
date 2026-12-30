-- /solaceped cs_abel      you're that person, whoever you were before
-- /solaceped              says who you are now
-- For a server of your own: anyone on it can use the command.
local Z = ZexM or SixM  -- the newer name of ZexM's functions, and the older one

local function say(text) print('[solace_ped] ' .. text) end

local busy = false
RegisterCommand('solaceped', function(_, args)
    if not Z or not Z.SetPlayerModel then return say("This ZexM doesn't have the function this needs. Update ZexM and try again.") end
    local model = args and args[1]
    if not model then return say('You are ' .. tostring(Z.GetPlayerModel and Z.GetPlayerModel() or '?') .. '. Type a name after it, like: solaceped cs_abel') end
    if not model:match('^[%w_]+$') or #model > 64 then return say('That is not a model name: ' .. model) end
    if busy then return say('One moment: still changing.') end
    busy = true
    CreateThread(function()
        local ok, why = pcall(Z.SetPlayerModel, model:lower())
        local stop = GetGameTimer() + 15000
        while ok and Z.IsPlayerModelReady and not Z.IsPlayerModelReady() and GetGameTimer() < stop do Wait(100) end
        if not ok then say("ZexM wouldn't make you " .. model .. ': ' .. tostring(why))
        elseif Z.IsPlayerModelReady and not Z.IsPlayerModelReady() then say(model .. " didn't come in time. Check the name and try again.")
        else say('You are ' .. model .. ' now. Walk around for about 15 seconds: what you picked in SolaceVI goes on by itself.') end
        busy = false
    end)
end, false)
