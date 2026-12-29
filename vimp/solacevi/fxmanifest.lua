-- SolaceVI, the Outfit & Body Manager menu, for VI:MP servers.
-- Copyright (c) 2026 the Outfit & Body Manager authors. MIT License (LICENSE).
fx_version 'cerulean'
game 'common'

name 'SolaceVI'
author 'malviafx & Nate'
description 'Outfit & Body Manager: clothes, full peds, saved looks, body sliders and emotes for everyone on the server'
version '0.1.0'

shared_script 'config.lua'
client_script 'client/main.lua'
server_script 'server/main.lua'

ui_page 'web/index.html'
files {
    'web/index.html',
    'web/style.css',
    'web/codes.js',
    'web/looks.js',
    'web/app.js',
    'web/banner.jpg',
    'web/data/*.js',
    'web/fonts/*.ttf',
    'web/sounds/*.wav',
}
