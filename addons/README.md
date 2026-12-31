# The list of add-ons

`list.json` is what the SolaceVI app shows under **Settings > Add-ons > Get More**. The app reads it from the `main` branch, so a change here reaches every player's app within a few minutes, with no new version of SolaceVI. Only people who can write to this repository can change it.

## Put an add-on on it

1. Put the add-on's zip on a release of its own GitHub page. In the zip: one `.asi`, and at most one folder beside it with everything else. No other programs.
2. Try it before anybody sees it. Make a folder `addons-to-try` in `mods\SolaceVI`, with the zip and a `list.json` in it. While that folder is there, the app shows that list and no other.
3. Let the script write the entry, and copy it into `list.json`:

```
python app/addons.py entry ShorterSkirts-1.1.0.zip --id shorter-skirts --name "Shorter Skirts" --author relevant3131 --version 1.1.0 --needs 2.0.1 --page https://github.com/relevant3131/shorter-skirts --download https://github.com/relevant3131/shorter-skirts/releases/download/v1.1.0/ShorterSkirts-1.1.0.zip --about "Makes the Pleated Mini Skirt as short as you like." --makes "Shorter Skirts/log.txt" "Shorter Skirts/options.ini"
```

4. Look through the list: `python app/addons.py check addons/list.json --online`. GitHub does the same with every push.

| In an entry | What it is |
| --- | --- |
| `id` | The id in the add-on itself. It never changes |
| `about` | One or two short lines. `en` has to be there. `de`, `es`, `fi`, `fr` and `ru` can be |
| `needs` | The oldest SolaceVI it works with. Someone with an older one is asked to update first |
| `download`, `size`, `sha256`, `files` | The zip and every file in it, with their SHA-256. The script fills them in |
| `makes` | Files the add-on makes while you play, like its log. They go when it's uninstalled |

**An update** is the same entry with the new version, download, size and SHA-256. **To take one off the list**, delete its entry. Players who have it keep it.

## What the app does with it

- It puts in exactly the zip on the list. If a single byte is different, it uses nothing of it
- It never writes outside the add-on's own `.asi` and folder, and never over SolaceVI or ViceHook
- An update keeps the settings a player changed (`.ini` files), and waits until the game is closed
- Uninstall deletes the add-on's own files. Saved looks, other mods and files the player put there stay
