#!/usr/bin/env python3
"""Check the pixelart MCP exports against the game's sprite atlas layouts."""
import argparse
import re
from dataclasses import dataclass

from export_pack_graphics import ASSETS, ROOT, ROLES, extract, read_png

MACHINES = ('brummfels', 'bee', 'dragonfly')
FIXED = ('flower', 'camp', 'friends', 'swim')
SHEETS = (*FIXED, *ROLES, 'rose', 'eclipse', *MACHINES)
# Keep in step with FigureAnimations::Texture. Trimmed poses need headroom
# for helmets and exhausts, but feet and the pivot of every clip stay put.
SIDE, ABOVE = 6, 8


@dataclass(frozen=True)
class Cell:
    role: str
    direction: int
    clip: int
    frame: int
    x: int
    y: int
    w: int
    h: int
    px: int
    py: int


def cells(sheet):
    if sheet in FIXED:
        if sheet == 'swim':
            for i, role in enumerate(ROLES):
                for d in range(5):
                    for f in range(7):
                        yield Cell(role, d, i*5+d, f, f*32, (i*5+d)*32, 32, 32, 16, 28)
        elif sheet == 'friends':
            for i, role in enumerate(ROLES[:5]):
                for f in range(12):
                    yield Cell(role, 2, i, f, f*64, i*64, 64, 64, 32, 56)
        else:
            for i, role in enumerate(ROLES[:1] if sheet == 'flower' else ROLES[1:]):
                for d in range(6):
                    for f in range(13):
                        yield Cell(role, d, i*6+d, f, (i//4*13+f)*64, (i%4*6+d)*64, 64, 64, 32, 56)
        return
    header = (ROOT / 'src/engine/view/roster_timing.h').read_text(encoding='utf-8')
    counts = {name: 1 + ends.count(',') for name, ends in re.findall(r'int (timing\d+)\[\]\{([^}]+)', header)}
    section = header.split(' '+sheet+'{"assets/roster_', 1)[1].split('}}};', 1)[0]
    role = {'rose': 'hero', 'eclipse': 'marshal'}.get(sheet, sheet)
    for i, line in enumerate(section.splitlines()[1:]):
        fields = line.strip().strip('{},').split(', ')
        top, cols, w, h, px, py = map(int, fields[:6])
        d = 0 if role in MACHINES else i//(2 if sheet in ('rose', 'eclipse') else 8)
        for f in range(counts[fields[6]]):
            yield Cell(role, d, i, f, (f%cols)*w, top+(f//cols)*h, w, h, px, py)


def atlas(name, size=None):
    image = read_png(ASSETS / f"{name}.png")
    if size and image[:2] != size:
        raise ValueError(f"{name} has size {image[:2]}, expected {size}")
    return image


def check_distinct(label, views):
    sprites = [b"".join(rows) for rows in views]
    if not all(any(s[3::4]) for s in sprites):
        raise ValueError(f"Missing art for {label}")
    if len(set(sprites)) != len(sprites):
        raise ValueError(f"Repeated level for {label}")


def fixed_region(sheet, cell):
    # Source cells above describe the original archive. Shipped level sheets
    # instead store a world pixel per texel and keep shared pivots per role.
    role = ROLES.index(cell.role)
    if sheet == 'friends':
        return cell.x, cell.y, 64
    if sheet == 'flower':
        return cell.frame*90, cell.direction*90, 90
    if sheet == 'swim':
        col, row = role % 3*7 + cell.frame, role // 3*5 + cell.direction
        return col*53, row*53, 45 if not role else 53 if role == 8 else 36
    pose = cell.direction*13 + cell.frame
    if role == 8:
        return pose % 19*106, 1460 + pose // 19*106, 106
    index = (role-1)*78 + pose
    return index % 28*73, index // 28*73, 73


def has_planted_boot(rows, ground):
    # A sole must span at least four pixels and connect to the body, even
    # when the other foot is off the ground. Allow diagonal pixel edges.
    strip = [row[3::4] for row in rows[ground-15:ground]]
    sole = strip[-1]
    toes = [x for x in range(len(sole)-3) if sole[x:x+4] == b"\xff"*4]
    pending = [(x, len(strip)-1) for x in toes]
    seen = set(pending)
    while pending:
        x, y = pending.pop()
        if y == 0:
            return True
        for v in range(y-1, min(len(strip), y+2)):
            for u in range(max(0, x-1), min(len(sole), x+2)):
                if strip[v][u] and (u, v) not in seen:
                    seen.add((u, v))
                    pending.append((u, v))
    return False


def fixed_roster(sheet):
    dimensions = {'flower': (1170, 540), 'camp': (2044, 1990), 'friends': (768, 384), 'swim': (1113, 795)}
    base = atlas("roster_" + sheet)
    levels = [atlas(f"roster_{sheet}_{rank}", dimensions[sheet]) for rank in (1, 2, 3)]
    cracks = None
    if sheet == 'camp':
        cracks, stride = atlas("marshal_cracks_native", (1378, 636)), 106
    elif sheet == 'swim':
        cracks, stride = atlas("marshal_swim_cracks_native", (371, 265)), 53
    for cell in cells(sheet):
        x, y, side = fixed_region(sheet, cell)
        original = extract(base, cell.x, cell.y, cell.w, cell.h)
        occupied = any(b"".join(original)[3::4])
        variants = [extract(image, x, y, side, side) for image in levels]
        if occupied:
            check_distinct(f"{sheet} {cell}", variants)
        for rank, rows in enumerate(variants, 1):
            if occupied and sheet in ('flower', 'camp') and cell.direction < 5 and 1 <= cell.frame <= 6:
                ground = {'hero': 79, 'marshal': 93}.get(cell.role, 64)
                if not has_planted_boot(rows, ground):
                    raise ValueError(f"No planted boot in {sheet} level {rank} {cell}")
            alpha = b"".join(rows)[3::4]
            if any(alpha) != occupied or not set(alpha) <= {0, 255}:
                raise ValueError(f"Unexpected coverage in {sheet} {cell}")
        if cracks and cell.role == 'marshal':
            mask = extract(cracks, cell.frame*stride, cell.direction*stride, stride, stride)
            if any(b"".join(mask)[3::4]) != occupied:
                raise ValueError(f"Missing or stray crack art for {sheet} {cell}")


def roster(sheet):
    if sheet in FIXED:
        return fixed_roster(sheet)
    base = atlas("roster_" + sheet)
    layout = list(cells(sheet))
    side, above = SIDE, ABOVE
    permille = (1000 if sheet in MACHINES else 1400 if sheet in ('hero', 'rose')
                else 1653 if sheet in ('marshal', 'eclipse') else 1140)

    def pixels(n):
        return (n*permille+500)//1000

    rows = {}
    width = height = 0
    for c in layout:
        w, h = pixels(c.w+2*side), pixels(c.h+above)
        if c.y not in rows:
            rows[c.y] = height
            height += h
        width = max(width, (c.x//c.w+1)*w)
    levels = [atlas(f"roster_{sheet}_{rank}", (width, height)) for rank in (1, 2, 3)]
    for c in layout:
        original = extract(base, c.x, c.y, c.w, c.h)
        w, h = pixels(c.w+2*side), pixels(c.h+above)
        variants = [extract(image, c.x//c.w*w, rows[c.y], w, h) for image in levels]
        if not any(b"".join(original)[3::4]):
            if any(any(b"".join(rows)[3::4]) for rows in variants):
                raise ValueError(f"Unexpected art in unused slot {sheet} {c}")
            continue
        padding = bytes(4*side)
        padded = [bytes(4*(c.w+2*side))]*above + [padding+r+padding for r in original]
        check_distinct(f"{sheet} {c}", [padded, *variants])


def bee_shots():
    # At full recoil the lens touches the projectile cut. Test the same small
    # region relative to both pivots, independent of atlas packing and padding.
    for sheet, first in (("bee", 6), ("volley", 2)):
        image = atlas("roster_" + sheet)
        for c in cells(sheet):
            if c.clip == first and 36 <= c.frame <= 40:
                region = (18, -6, 2, 14)
            elif c.clip == first+1 and c.frame == 23:
                region = (13, -8, 1, 7)
            else:
                continue
            x, y, w, h = region
            pixels = extract(image, c.x+c.px+x, c.y+c.py+y, w, h)
            if any(b"".join(pixels)[3::4]) != (sheet == "bee"):
                raise ValueError(f"Bee lens must stay with its owner in {sheet} {c}")


def check_upgrade_steps(label, levels):
    # Compare the same animation phase. Ignore faint tint shifts and transparent padding.
    previous = None
    for level, rows in enumerate(levels, 1):
        sprite = b"".join(rows)
        if previous is not None:
            area = changed = 0
            for i in range(0, len(sprite), 4):
                if not (sprite[i+3] or previous[i+3]):
                    continue
                area += 1
                if sprite[i+3] != previous[i+3] or any(abs(sprite[j]-previous[j]) >= 38 for j in range(i, i+3)):
                    changed += 1
            if changed * 20 < area:
                raise ValueError(f"{label} levels {level-1} and {level} differ on less than 5% of visible pixels")
        previous = sprite


def village():
    walls = atlas("village_walls", (448, 252))
    blocks = [extract(walls, i % 7 * 64, i // 7 * 84, 64, 84) for i in range(21)]
    check_distinct("wall levels and ruin", blocks)
    check_upgrade_steps("wall", blocks[:20])
    hut = atlas("village_builder_hut", (576, 1200))
    huts = [extract(hut, frame*72, rank*60, 72, 60) for rank in range(20) for frame in range(8)]
    check_distinct("builder hut", huts)
    check_upgrade_steps("builder hut", huts[::8])
    pins = atlas("tactical_pins", (84, 12))
    check_distinct("map symbols", [extract(pins, i * 12, 0, 12, 12) for i in range(7)])
    for story in ("escape", "awakening", "pardon"):
        previous, openings = None, []
        for page in range(10):
            sheet = atlas(f"village_{story}_{page}", (1920, 1200))
            for cell in range(20):
                frame = extract(sheet, cell % 4 * 480, cell // 4 * 240, 480, 240)
                if cell == 0 and page % 2 == 0:
                    openings.append(frame)
                if b"".join(frame)[3::4].count(255) != 480 * 240:
                    raise ValueError(f"Uncovered pixels in {story} page {page} cell {cell}")
                if previous == frame:
                    raise ValueError(f"Repeated frame in {story} page {page} cell {cell}")
                previous = frame
        check_distinct(f"opening frames of each shot in {story}", openings)
    buildings = atlas("village_motion", (2784, 3120))
    # Native frame and padded slot in VillageLevelsArt::cells order.
    slots = ((0, 0, 102, 91, 104, 92), (0, 92, 76, 63, 78, 64),
             (78, 92, 69, 54, 96, 64), (104, 0, 68, 87, 70, 92))
    for kind, (dx, dy, w, h, slot_w, slot_h) in enumerate(slots):
        for enemy in (0, 1):
            views = []
            for rank in range(20):
                for frame in range(8):
                    x = 174*(8*enemy+frame) + dx
                    y = 156*rank + dy
                    tile = extract(buildings, x, y, slot_w, slot_h)
                    if any(any(line[(w if j<h else 0)*4+3::4]) for j, line in enumerate(tile)):
                        raise ValueError(f"Building outside renderer bounds at {x},{y}")
                    views.append(extract(buildings, x, y, w, h))
            check_distinct(f"building {kind} side {enemy}", views)
            check_upgrade_steps(f"building {kind} side {enemy}", views[::8])
    depot = atlas("village_depot", (1296, 1360))
    doors = [extract(depot, col*81, rank*68, 81, 68) for rank in range(20) for col in range(16)]
    check_distinct("ore depot", doors)
    for side in range(2):
        check_upgrade_steps(f"ore depot side {side}", doors[8*side::16])
    if any(door[-1][x*4:x*4+4] != bytes((170, 174, 175, 255)) for door in doors for x in (37, 43)):
        raise ValueError("Depot rails do not meet the track")
    posts = atlas("village_posts", (1024, 1920))
    shops = [extract(posts, (i%16)*64, (i//16)*64, 64, 64) for i in range(60*8)]
    check_distinct("trade buildings", shops)
    for kind in range(3):
        check_upgrade_steps(f"trade building {kind}", shops[8*kind::24])
    for name, size, columns, count in (("village_trade", (600, 169), 12, 36),
                                       ("mine_cart", (256, 544), 8, 136)):
        cell = size[0]//columns
        levels = 20 if name == "mine_cart" else 3
        images = [atlas(f"{name}_{level}", size) for level in range(1, levels+1)]
        for i in range(count):
            check_distinct(f"{name} frame {i}",
                           [extract(image, i%columns*cell, i//columns*cell, cell, cell) for image in images])
        if name == "mine_cart":
            for level, image in enumerate(images, 1):
                for view in range(32):
                    check_distinct(f"cart {level} view {view}",
                                   [extract(image, view%8*32, (view//8+4*load)*32, 32, 32) for load in range(4)])
        if name == "village_trade":
            for level, image in enumerate(images, 1):
                for row in range(3):
                    for action, start, end in (("walk", 0, 8), ("idle", 8, 10), ("stall", 10, 12)):
                        check_distinct(f"trader {level} row {row} {action}",
                                       [extract(image, f*cell, row*cell, cell, cell) for f in range(start, end)])
            for i in range(4):
                check_distinct(f"cargo {i}", [extract(image, i*19, 150, 19, 19) for image in images])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("group", choices=("village", "roster"))
    if parser.parse_args().group == "village":
        village()
    else:
        bee_shots()
        for name in SHEETS:
            roster(name)
