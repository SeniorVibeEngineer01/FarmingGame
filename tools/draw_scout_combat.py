#!/usr/bin/env python3
"""Hand-draw the scout's close-range blade poses over the supplied scout artwork."""
import argparse
import json
from pathlib import Path

from draw_building_sprites import Drawing
from export_pack_graphics import read_png, project_frame, packed
from pixel_png import png_bytes

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/"assets"/"scout_combat.png"
SIDE=ROOT/"assets"/"scout_side_idle.png"
WIDTH,HEIGHT=48,40
PALETTE={k:tuple(v) for k,v in json.loads((ROOT/"tools"/"character_pixels.json").read_text())["palette"].items()}
PALETTE.update({
    "X": (24,20,44,255), "S": (62,120,143,255), "L": (131,219,218,255),
    "H": (229,255,234,255), "G": (237,184,78,255),
})

# Existing hand-drawn scout poses, aligned to (24,34), with a new short blade.
# Each blade has a hilt, beveled tip and the hand-plotted trail of the slash.
FRONT=(
    (0,(32,24),(39,16),()),
    (7,(32,22),(38,10),()),
    (8,(33,22),(46,20),((39,9),(44,12),(46,17))),
    (6,(31,25),(43,31),((46,24),(45,29),(42,33))),
    (9,(32,25),(39,31),()),
    (3,(32,24),(39,16),()),
)
BACK=(
    (32,(32,24),(37,15),()),
    (40,(33,22),(37,9),()),
    (38,(32,24),(44,18),((37,8),(42,10),(45,14))),
    (40,(33,22),(43,28),((45,21),(45,25),(43,29))),
    (36,(29,24),(36,31),()),
    (33,(32,24),(37,15),()),
)


def frame(body, hand, tip, trail):
    d=Drawing(WIDTH,HEIGHT)
    for y,row in enumerate(body):
        d.rows[y+4][8:40]=list(row)
    hx,hy=hand
    tx,ty=tip
    # A two-pixel blade with a dark rim and a single luminous edge.
    dx=(tx>hx)-(tx<hx)
    dy=(ty>hy)-(ty<hy)
    px,py=-dy,dx
    bx,by=hx+dx*2,hy+dy*2
    d.face("S",(bx+2*px,by+2*py),(tx,ty),(bx-2*px,by-2*py),edge="X")
    d.line("L",(bx,by),(tx-dx,ty-dy))
    d.line("H",(tx-dx,ty-dy),(tx-dx,ty-dy))
    d.line("G",(hx-2*px,hy-2*py),(hx+2*px,hy+2*py))
    d.line("X",(hx-dx,hy-dy),(hx+dx,hy+dy))
    if trail:
        d.line("L",*trail)
        d.line("H",trail[1],trail[2])
    return d.rows


def build():
    poses=json.loads((ROOT/"tools"/"character_pose_pixels.json").read_text())
    sheet=[]
    for group in (FRONT,BACK):
        frames=[frame(poses[i],hand,tip,trail) for i,hand,tip,trail in group]
        for y in range(HEIGHT):
            sheet.append([pixel for f in frames for pixel in f[y]])
    return png_bytes(sheet,palette=PALETTE)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check",action="store_true")
    args=parser.parse_args()
    outputs={OUT:build(),SIDE:packed([project_frame("scout-side-idle","view",i) for i in range(4)],32,32,4)}
    for path,data in outputs.items():
        if args.check:
            if read_png(path)!=read_png(data):
                parser.error(f"{path} differs from its hand-drawn source")
        else:
            path.write_bytes(data)
