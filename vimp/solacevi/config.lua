-- SolaceVI for VI:MP. Everything here can stay as it is.
Config = {
    -- The key that opens the menu. VI:MP itself uses F2, F3, F8, F11, T and N, and the game's own layer F5 to F10.
    Key = 'F4',
    -- With a controller: press the right stick and D-pad down together.
    Controller = true,
    -- Typing /solace in the chat opens the menu too.
    Command = 'solace',

    -- Which parts of the menu your players have.
    Allow = {
        Clothes = true,     -- clothes, hair, makeup, tattoos
        Peds = true,        -- turning into somebody else
        Body = true,        -- body sliders and height
        Emotes = true,
        CopyPlayers = true, -- wearing what another player has on (that player can say no in their own Settings)
    },
    -- Hair colors show for friends too: their game draws you again after you pick one. Your own look is sent once more for it,
    -- so a small piece may blink. false switches it off.
    HairForOthers = true,

    -- Weather and time are the same for everyone on the server. 'host': only the person whose PC runs the server, and
    -- anyone given  add_ace identifier.license:... solacevi.world allow  in server.cfg. 'everyone' or 'nobody' work too.
    World = 'host',

    -- The Story Mode folder in My Looks: the outfits and characters saved in story mode on the PC that runs this server. They are
    -- private, so only 'me' gets them: the first person who joins from this PC. 'pc': anyone who joins from this PC (with a
    -- tunnel app like playit that can be your friends too). false: nobody.
    StoryMode = 'me',

    -- How many looks each player can save on this server.
    MostLooks = 400,
}
