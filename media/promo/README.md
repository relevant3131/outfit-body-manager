# Promo images

Artwork for the GitHub page and mod listing sites. The menu and the app are drawn by the mod's own code (the menu
from the menu test build, the app from the real Windows app); the background is drawn artwork, not a game capture.

- `*.png`: 1920 x 1080, for GitHub and full-size galleries.
- `listing/*.jpg`: 1280 x 720, for LibertyCity.net, mods.vc and VIper uploads.
- `thumb/*.jpg`: 640 x 360, for thumbnails and cards.

Rebuild (Linux, needs g++, Pillow, numpy, ImageMagick, xvfb and the Inter font):

```
tests/menu/run.sh                                   # builds the menu objects
g++ -std=c++17 -O1 -DOBM_TEST -DOBM_COMPILE_CHECK -w -Itests/menu/shim-extra -Itests/menu/shim \
    -Imenu/sdk/vicehook/inc -Imenu/engine/src -Imenu/src tools/promo/promo.cpp build/menu-test/obj/*.o -o build/menu-test/promo -lpthread
OBM_TEST_FRAMES=/tmp/promo-frames OBM_TEST_ROOT=/tmp/promo-run/ build/menu-test/promo
xvfb-run -a -s "-screen 0 1280x900x24" python3 tools/promo/app_shot.py /tmp/appp
python3 tools/promo/make_promo.py /tmp/promo-frames /tmp/appp media/promo
```
