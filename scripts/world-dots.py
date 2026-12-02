# dots.py LAND.geojson WIDTH STEP OUT_PREFIX: a dotted world map (Miller projection,
# 78N..56S) as one SVG path of zero-length round-capped segments, plus the dots' lon/lat.
import json, math, sys
src, W, step, out = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
LAT_N, LAT_S = 78.0, -56.0
def my(lat): return 1.25 * math.log(math.tan(math.pi / 4 + 0.4 * math.radians(lat)))
Y0, Y1 = my(LAT_N), my(LAT_S)
H = W * (Y0 - Y1) / (2 * math.pi)
def inv(x, y):
    lon = x / W * 360.0 - 180.0
    m = Y0 - y / H * (Y0 - Y1)
    lat = math.degrees((math.atan(math.exp(m / 1.25)) - math.pi / 4) / 0.4)
    return lon, lat
rings = []
for f in json.load(open(src))['features']:
    g = f['geometry']
    polys = [g['coordinates']] if g['type'] == 'Polygon' else g['coordinates']
    for poly in polys:
        for ring in poly:
            xs = [p[0] for p in ring]; ys = [p[1] for p in ring]
            rings.append((ring, min(xs), max(xs), min(ys), max(ys)))
def land(lon, lat):
    inside = False
    for ring, x0, x1, y0, y1 in rings:
        if not (x0 <= lon <= x1 and y0 <= lat <= y1): continue
        j = len(ring) - 1
        for i in range(len(ring)):
            xi, yi = ring[i]; xj, yj = ring[j]
            if (yi > lat) != (yj > lat) and lon < (xj - xi) * (lat - yi) / (yj - yi) + xi:
                inside = not inside
            j = i
    return inside
parts, pts = [], []
y = step / 2
while y < H:
    x = step / 2
    while x < W:
        lon, lat = inv(x, y)
        if land(lon, lat):
            parts.append('M%.1f %.1fh0' % (x, y)); pts.append([round(lon, 2), round(lat, 2)])
        x += step
    y += step
open(out + '.path.txt', 'w').write(''.join(parts))
json.dump({'width': W, 'height': round(H, 1), 'step': step, 'latN': LAT_N, 'latS': LAT_S, 'projection': 'miller', 'dots': pts}, open(out + '.json', 'w'))
print('%d dots, %.0f x %.1f, path %d bytes' % (len(pts), W, H, len(''.join(parts))))
