# The languages

One file each: `de.po` is German, `fi.po` Finnish, and so on. The in-game menu and the desktop app both read these files.

## Fix a line

Open the file with [Poedit](https://poedit.net) (free) or any text editor. Each text looks like this:

    msgid "Your clothes stay on."
    msgstr "Deine Kleidung bleibt an."

The first line is the English and stays as it is. The second line is yours.

- Keep the marks: `%s` is a name or a word, `%d` a number. If your language needs another order, write `%1$s` for the first and `%2$s`
  for the second. A plain percent sign is written `%%`.
- A `%s` stuck to a word (`%d item%s`) is the English plural's s: leave it out.
- Texts with several `msgstr[...]` lines are for one, a few, many: as many lines as your language has forms.
- Leave a line empty (`msgstr ""`) and it shows in English.
- Keep it about as short as the English: it has to fit in the menu.

**To see it in the game**, put your file in the menu's folder, in a new folder called `languages`: `mods\OutfitBodyManager\languages\de.po`. Its lines win over
the built-in ones. Start the game again. A line that can't be used is named in `ViceHook.log`.

Then send the file on Discord, or change it here on GitHub.

## Add a language

Copy a file, name it after the language's code (`pl.po`), and fill in the lines at the top:

- `Language:` the same code, `X-Name:` what the language calls itself (`Polski`)
- `Plural-Forms:` the language's line from [this list](https://docs.translatehouse.org/projects/localization-guide/en/latest/l10n/pluralforms.html)
- `X-Font: Onest` for Russian letters (Cyrillic); no such line for the others
- `X-Checked: yes` once somebody who speaks it has read all of it. Until then the menu says the language is new.

That's all: a new file is found by itself. The letters have to be in the menu's lettering (`python scripts/languages.py check` says which aren't).

## For who builds the menu

`python scripts/languages.py` lists what it can do: check the files, find new texts, and try every language on every page.
