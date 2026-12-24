"""Makes a player's mods folder data (saved outfits, bodies, characters, poses, scenes, themes, settings) the way the
app code of one version writes it, for test_rollback_real.ps1.   python seed.py <that version's source> <folder>"""
import sys, json, time
from pathlib import Path
wt, out = Path(sys.argv[1]), Path(sys.argv[2])
sys.path.insert(0, str(wt/"app"))
import omcore as o
d = out/"mods/OutfitBodyManager"; lib = o.Library(d/"library")
real = o.decode([l for l in (wt/"app/omcore.py").read_text("utf-8").splitlines() if "real_both, real_body = decode(" in l][0].split('decode("')[1].split('"')[0])
rb = o.decode([l for l in (wt/"app/omcore.py").read_text("utf-8").splitlines() if "real_both, real_body = decode(" in l][0].split('decode("')[2].split('"')[0])
SZ="SKEL_L_Thigh:1.100,1.200;SKEL_R_Thigh:1.100,1.200"
items=[]
items.append(o.Item(kind=o.OUTFITS,name="Beach Day",who="lucia",outfit=real.outfit,folder="Summer",pinned=True,face_of="cs_valentina"))
items.append(o.Item(kind=o.OUTFITS,name="Clothes Only",who="lucia",outfit="only:clothes,"+real.outfit))
items.append(o.Item(kind=o.BODIES,name="Tall",who="lucia",shape={**rb.shape,"sizes":SZ,"size":98.2,"face":{"nose_w":50,"lip_f":-20,"brow_u":10}},folder="Mine"))
items.append(o.Item(kind=o.BOTH,name="Whole Look",who="lucia",outfit=real.outfit,shape={**real.shape,"sizes":SZ,"size":97.5},folder="Mine",pinned=True))
src=(wt/"app/omcore.py").read_text("utf-8")
import re
for k in ("pose","scene","theme"):
    m=re.search(r'"%s": "((?:POSE|SCENE|THEME)1-[^"]+)"'%k,src)
    items.append(o.decode(m.group(1)))
codes={}
for i in items:
    s=lib.add(i); codes[s.kind+"/"+s.file]=o.encode(s)
(out/"codes.json").write_text(json.dumps(codes))
ini={
"settings.ini":"accent=2\nmenu_side=1\nslots_moved=1\nopen_pad_hold=128\nmenu_size=110\nsome_newer_setting=7\n",
"keep_on.ini":"keep_on_jason=\nkeep_on_lucia=0:beach-day.json\n","theme.ini":"custom=1\nname=Vice Pink\naccent=FF3EA5\npanel=1E0F26\nheader=\ntext=FFE0EE\nopacity=92\nround=120\n",
"director.ini":"pose_speed=1.5\nmove_speed=2\nlead_sizes_lucia="+SZ+"\n","game_slots.ini":"12345678_9ABCDEF0=1\n","faces.ini":"keep_on_load=1\n",
"haircolour.ini":"","body_layers.ini":"","snow_feet.off":"","bodyshape.ini":"lucia.size=98\nlucia.face.nose_w=50\nlucia.body.belly=20\n"}
for k,v in ini.items(): (d/k).write_text(v)
