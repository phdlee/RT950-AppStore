"""mkicon.py - icon.png, a glyph (white on transparent, drawn in icon_fg on icon_bg by the radio; 800 B in the package):
a speech bubble with JS8 cut out of it and two signal arcs"""
from PIL import Image, ImageDraw, ImageFont
S = 640; im = Image.new('L', (S, S), 0); d = ImageDraw.Draw(im)
d.rounded_rectangle([20, 150, 520, 500], 110, fill=255)                       # the bubble
d.polygon([(110, 470), (70, 610), (250, 490)], fill=255)                      # its tail
for r, w in ((150, 46), (250, 46)):                                           # signal arcs, top right
    d.arc([620 - r, 20 - r + 0, 620 + r, 20 + r], 90, 180, fill=255, width=w)
try: f = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', 250)
except OSError: f = ImageFont.load_default()
d.text((270, 330), 'JS8', font=f, fill=0, anchor='mm')                       # cut out
o = Image.new('RGBA', (S, S), (255, 255, 255, 0)); o.putalpha(im); o.save('icon.png')
