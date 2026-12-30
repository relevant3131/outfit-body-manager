import sys, os
sys.path.insert(0, 'src/app')
import tkinter as tk, tkinter.font as tkfont
import outfit_manager as m
m.load_letters(); r = tk.Tk(); m.pick_fonts(r); r.iconbitmap(default=m.carried("assets/icon.ico"))
print("fonts:", m.FONT, "|", m.FONT_SEMI); print(tkfont.Font(font=(m.FONT, 10)).actual(), tkfont.Font(font=m.semi(10)).actual())
print("widths", tkfont.Font(family=m.FONT, size=20).measure("Outfit Body Manager"), tkfont.Font(family="Segoe UI", size=20).measure("Outfit Body Manager"))
assert m.FONT == "Sora Medium" and m.FONT_SEMI == "Sora"
r.destroy()
