"""List the vector paths of an SVG made by pdftocairo, in page coordinates (points), with their style and bounding box.
Usage: python3 -I svgpaths.py file.svg [x0 y0 x1 y1]   (only paths whose box lies inside the region)"""
import sys, re, math
import xml.etree.ElementTree as ET


def mul(a, b):
    return [a[0]*b[0] + a[2]*b[1], a[1]*b[0] + a[3]*b[1], a[0]*b[2] + a[2]*b[3], a[1]*b[2] + a[3]*b[3],
            a[0]*b[4] + a[2]*b[5] + a[4], a[1]*b[4] + a[3]*b[5] + a[5]]


def parse_transform(t):
    m = [1, 0, 0, 1, 0, 0]
    for name, args in re.findall(r'(\w+)\s*\(([^)]*)\)', t or ''):
        v = [float(x) for x in re.split(r'[ ,]+', args.strip()) if x]
        if name == 'matrix':
            n = v
        elif name == 'translate':
            n = [1, 0, 0, 1, v[0], v[1] if len(v) > 1 else 0]
        elif name == 'scale':
            n = [v[0], 0, 0, v[1] if len(v) > 1 else v[0], 0, 0]
        else:
            continue
        m = mul(m, n)
    return m


def apply(m, x, y):
    return (m[0]*x + m[2]*y + m[4], m[1]*x + m[3]*y + m[5])


def path_points(d):
    toks = re.findall(r'[MLCZHVmlczhv]|-?\d*\.?\d+(?:e-?\d+)?', d)
    i, cmd, cx, cy, sx, sy, subpaths, cur = 0, None, 0.0, 0.0, 0.0, 0.0, [], []

    def num():
        nonlocal i
        v = float(toks[i])
        i += 1
        return v

    while i < len(toks):
        t = toks[i]
        if re.match(r'[A-Za-z]', t):
            cmd = t
            i += 1
        if cmd is None:
            i += 1
            continue
        if cmd in 'Zz':
            cur.append((sx, sy))
            subpaths.append(cur)
            cur = []
            cx, cy = sx, sy
            cmd = None
            continue
        if cmd in 'Mm':
            x, y = num(), num()
            if cmd == 'm':
                x += cx
                y += cy
            if cur:
                subpaths.append(cur)
            cur = [(x, y)]
            cx, cy, sx, sy = x, y, x, y
            cmd = 'L' if cmd == 'M' else 'l'
        elif cmd in 'Ll':
            x, y = num(), num()
            if cmd == 'l':
                x += cx
                y += cy
            cur.append((x, y))
            cx, cy = x, y
        elif cmd in 'Hh':
            x = num()
            x = x + cx if cmd == 'h' else x
            cur.append((x, cy))
            cx = x
        elif cmd in 'Vv':
            y = num()
            y = y + cy if cmd == 'v' else y
            cur.append((cx, y))
            cy = y
        elif cmd in 'Cc':
            p = [num() for _ in range(6)]
            if cmd == 'c':
                p = [p[0] + cx, p[1] + cy, p[2] + cx, p[3] + cy, p[4] + cx, p[5] + cy]
            x0, y0 = cx, cy
            for k in range(1, 9):
                s = k / 8
                x = (1-s)**3*x0 + 3*(1-s)**2*s*p[0] + 3*(1-s)*s*s*p[2] + s**3*p[4]
                y = (1-s)**3*y0 + 3*(1-s)**2*s*p[1] + 3*(1-s)*s*s*p[3] + s**3*p[5]
                cur.append((x, y))
            cx, cy = p[4], p[5]
        else:
            i += 1
    if cur:
        subpaths.append(cur)
    return subpaths


def walk(el, m, out, style):
    tag = el.tag.split('}')[-1]
    if tag in ('defs', 'symbol', 'clipPath', 'mask'):
        return
    m2 = mul(m, parse_transform(el.get('transform')))
    st = dict(style)
    for k in ('stroke', 'fill', 'stroke-width', 'stroke-dasharray'):
        if el.get(k) is not None:
            st[k] = el.get(k)
    if el.get('style'):
        for kv in el.get('style').split(';'):
            if ':' in kv:
                k, v = kv.split(':', 1)
                st[k.strip()] = v.strip()
    if tag == 'path' and el.get('d'):
        subs = [[apply(m2, x, y) for x, y in sp] for sp in path_points(el.get('d'))]
        sw = float(st.get('stroke-width', 1)) * math.sqrt(abs(m2[0]*m2[3] - m2[1]*m2[2]))
        out.append({'subpaths': subs, 'stroke': st.get('stroke'), 'fill': st.get('fill'), 'sw': sw,
                    'dash': st.get('stroke-dasharray')})
    for ch in el:
        walk(ch, m2, out, st)


def load(path):
    root = ET.parse(path).getroot()
    out = []
    walk(root, [1, 0, 0, 1, 0, 0], out, {})
    return out


def box(p):
    pts = [q for sp in p['subpaths'] for q in sp]
    if not pts:
        return None
    xs, ys = [q[0] for q in pts], [q[1] for q in pts]
    return (min(xs), min(ys), max(xs), max(ys))


if __name__ == '__main__':
    paths = load(sys.argv[1])
    region = [float(v) for v in sys.argv[2:6]] if len(sys.argv) >= 6 else None
    for n, p in enumerate(paths):
        b = box(p)
        if b is None:
            continue
        if region and not (b[0] >= region[0] and b[1] >= region[1] and b[2] <= region[2] and b[3] <= region[3]):
            continue
        npts = sum(len(sp) for sp in p['subpaths'])
        print(f"{n:4d} pts={npts:4d} sub={len(p['subpaths']):3d} stroke={p['stroke']} fill={p['fill']} "
              f"sw={p['sw']:.2f} dash={p['dash']} box=({b[0]:.1f},{b[1]:.1f})-({b[2]:.1f},{b[3]:.1f})")
