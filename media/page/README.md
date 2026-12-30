# Pictures of the GitHub page

The menu is drawn by its own code (the menu's test build), the app and Setup are pictures of the real windows on Windows. What's behind them is drawn artwork, not the game. The banner is HannaMalviaFX's.

Make them again (Linux, needs g++ and Pillow):

```
git apply tools/promo/captures.patch                 # more pages to keep; take it out again after
SVI_TEST_FRAMES=/tmp/frames tests/menu/run.sh        # keeps the pages it draws
python3 tools/promo/make_page.py /tmp/frames tools/promo/app-pictures /tmp/out
```

`/tmp/out/page` are these, `/tmp/out/sites` are the ones with words on them for the mod sites.
