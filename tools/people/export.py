# Turns Microsoft Rocketbox avatars and animations (MIT license) into the small files in people/.
# Run with a Python that has bpy, numpy and Pillow:  python export.py ROCKETBOX_FOLDER OUTPUT_FOLDER [name ...]
import os, struct, sys
import bpy
import numpy as np
from PIL import Image, ImageDraw
from mathutils import Matrix

SRC, OUT, ONLY = sys.argv[1], sys.argv[2], sys.argv[3:]
BONES = ['Pelvis', 'Spine', 'Spine1', 'Spine2', 'Neck', 'Head']
for s in 'LR':
    BONES += [s + ' ' + n for n in ('Clavicle', 'UpperArm', 'Forearm', 'Hand', 'Finger2', 'Finger21')]
for s in 'LR':
    BONES += [s + ' ' + n for n in ('Thigh', 'Calf', 'Foot', 'Toe0')]
PARENT = [-1, 0, 1, 2, 3, 4, 3, 6, 7, 8, 9, 10, 3, 12, 13, 14, 15, 16, 0, 18, 19, 20, 0, 22, 23, 24]
G = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], float)  # Blender's axes to the game's: y up, facing +z

# name in the game: folder, skin tone (red, green, blue factors), clothes: hue-preserving factors for the body
TAN = (.90, .78, .68)
DEEP = (.80, .66, .55)
HEAD = 'Adults/Male_Adult_10'  # the player: the body of one avatar in a black leather jacket, the head of another
PEOPLE = [
    ('player', 'Adults/Male_Adult_12', None),
    ('m1', 'Adults/Male_Adult_02', TAN), ('m2', 'Adults/Male_Adult_06', TAN), ('m3', 'Adults/Male_Adult_08', DEEP),
    ('m4', 'Adults/Male_Adult_09', TAN), ('m5', 'Adults/Male_Adult_10', DEEP), ('m6', 'Adults/Male_Adult_15', (.92, .84, .78)),
    ('m7', 'Adults/Male_Adult_17', (.96, .92, .88)), ('m8', 'Professions/Business_Male_06', DEEP),
    ('m9', 'Professions/Wood_Male_01', (.95, .90, .86)), ('m10', 'Adults/Male_Adult_13', TAN),
    ('f1', 'Adults/Female_Adult_05', TAN), ('f2', 'Adults/Female_Adult_06', TAN), ('f3', 'Adults/Female_Adult_10', TAN),
    ('f4', 'Adults/Female_Adult_09', TAN), ('f5', 'Adults/Female_Adult_14', DEEP),
]
BARE = ('m2', 'm3', 'm4')  # short sleeves
ANIMS = [('idle', 'static/m_idle_breathe_01', 0), ('walk', 'xy/m_walk_neutral', 1), ('run', 'xy/m_run_neutral', 1),
         ('sprint', 'xy/m_run_fast_01', 1), ('fidle', 'static/f_idle_neutral_01', 0), ('fwalk', 'xy/f_walk_neutral', 1),
         ('frun', 'xy/f_run_neutral', 1), ('sit', 'static/m_sit_chair_idle_neutral_01', 0),
         ('phone', 'static/m_cell_phone_talk_01', 0), ('look', 'static/m_idle_look_around_01', 0)]


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
    mesh = [o for o in bpy.data.objects if o.type == 'MESH']
    return arm, mesh[0] if mesh else None


def rot(m):  # the rotation part, without scale, in the game's axes
    r = G @ np.array(m)[:3, :3]
    return r / np.linalg.norm(r, axis=0)


def pos(m):
    return G @ np.array(m)[:3, 3]


def quat(r):
    q = Matrix(r.tolist()).to_quaternion()
    return np.array([q.x, q.y, q.z, q.w])


def group(name):  # which kept bone a vertex group goes to
    n = name.replace('Bip01 ', '')
    if n in BONES: return BONES.index(n)
    for s in 'LR':
        if n.startswith(s + ' Finger'):
            f = n[len(s) + 7:]
            if f[0] == '0': return BONES.index(s + ' Hand')
            return BONES.index(s + (' Finger2' if len(f) == 1 else ' Finger21'))
        if n.startswith(s + ' Toe'): return BONES.index(s + ' Toe0')
    return BONES.index('Head') if n not in ('Bip01', 'Footsteps') else 0


def dxt1(rgb, alpha=None):  # rows of 4x4 blocks: two 565 colours and sixteen 2-bit choices
    h, w, _ = rgb.shape
    b = rgb.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(np.float32)
    m = b.mean(1, keepdims=True); d = b - m
    axis = np.ones((len(b), 3), np.float32) * [.6, .7, .4]
    for _ in range(4):
        axis = np.einsum('nij,ni->nj', d, np.einsum('nij,nj->ni', d, axis)); axis /= np.linalg.norm(axis, axis=1, keepdims=True) + 1e-6
    t = np.einsum('nij,nj->ni', d, axis); lo, hi = t.min(1), t.max(1); k = (hi - lo) / 16
    c = [np.clip(m[:, 0] + axis * x[:, None], 0, 255) for x in (hi - k, lo + k)]
    p = [((np.round(x[:, 0] / 255 * 31).astype(int) << 11) | (np.round(x[:, 1] / 255 * 63).astype(int) << 5) | np.round(x[:, 2] / 255 * 31).astype(int)) for x in c]
    un = lambda v: np.stack([(v >> 11) * 255 / 31, ((v >> 5) & 63) * 255 / 63, (v & 31) * 255 / 31], 1).astype(np.float32)
    a, z = np.maximum(*p), np.minimum(*p)
    if alpha is None:
        ca, cz = un(a), un(z); pal = np.stack([ca, cz, (2 * ca + cz) / 3, (ca + 2 * cz) / 3], 1)
    else:
        a, z = z, a; ca, cz = un(a), un(z); pal = np.stack([ca, cz, (ca + cz) / 2], 1)
    i = ((b[:, :, None] - pal[:, None]) ** 2).sum(3).argmin(2)
    if alpha is not None:
        al = alpha.reshape(h // 4, 4, w // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16); i[al < 110] = 3
    i[(a == z)] = 0 if alpha is None else i[(a == z)]
    bits = (i.astype(np.uint32) << (np.arange(16, dtype=np.uint32) * 2)).sum(1).astype(np.uint32)
    o = np.empty(len(b), np.dtype([('a', '<u2'), ('b', '<u2'), ('i', '<u4')])); o['a'], o['b'], o['i'] = a, z, bits
    return o.tobytes()


def image(folder, part, size):
    f = [x for x in sorted(os.listdir(folder)) if x.lower().endswith('_%s_color.tga' % part)]
    if not f: return None
    im = Image.open(os.path.join(folder, f[0]))
    return im.convert('RGBA' if part == 'opacity' else 'RGB').resize((size, size), Image.LANCZOS)


def skin(px):  # how much each pixel looks like skin, 0 to 1
    r, g, b = px[..., 0], px[..., 1], px[..., 2]
    ok = (r > g) & (g > b * .95) & (r - b > 18) & (r > 55) & (r - g < 95)
    return ok.astype(np.float32)


def uvmask(tris, uv, keep, size):
    im = Image.new('L', (size, size)); d = ImageDraw.Draw(im)
    for t in np.nonzero(keep)[0]:
        q = [(uv[k][0] * size, (1 - uv[k][1]) * size) for k in tris[t]]
        d.polygon(q, fill=255, outline=255)
    return np.asarray(im).astype(np.float32) / 255


def leather(px, m, white):  # denim to black leather
    l = px @ [.3, .55, .15] / 255
    k = m * (1 - white)
    copper = (px[..., 0] > px[..., 2] + 25) & (l > .25)
    n = np.clip((l - .06) * 1.15, 0, 1)
    c = np.stack([.050 + .46 * n ** 1.5, .044 + .42 * n ** 1.5, .042 + .40 * n ** 1.5], -1) * 255
    c[copper] = np.stack([l * 1.5 * 255] * 3, -1)[copper].clip(0, 220)
    return px * (1 - k[..., None]) + c * k[..., None]


def surface(mesh, arm):  # corner positions, normals, uvs, materials and weights
    me = mesh.data; W = np.array(mesh.matrix_world); names = [group(g.name) for g in mesh.vertex_groups]
    me.calc_loop_triangles()
    co = np.array([v.co for v in me.vertices]); co = (np.c_[co, np.ones(len(co))] @ W.T)[:, :3] @ G.T
    wt = np.zeros((len(co), len(BONES)))
    for v in me.vertices:
        for g in v.groups: wt[v.index, names[g.group]] += g.weight
    N3 = G @ W[:3, :3]; N3 = N3 / np.linalg.norm(N3, axis=0)
    nr = np.array([l.normal for l in me.loops]) if not hasattr(me, 'corner_normals') else np.array([c.vector for c in me.corner_normals])
    nr = nr @ N3.T
    uv = np.array([d.uv for d in me.uv_layers[0].data]); vi = np.array([l.vertex_index for l in me.loops])
    tri = np.array([t.loops for t in me.loop_triangles]); mat = np.array([t.material_index for t in me.loop_triangles])
    kind = [next((k for k in ('body', 'head', 'opacity') if m.name.endswith(k)), '') for m in me.materials]
    return co, wt, nr, uv, vi, tri, np.array([kind[m] for m in mat])


def pack(co, wt, nr, uv, vi, tri, kinds, wide):
    out = b''; parts = []; keys = {}; rows = []
    def add(l, k):
        u, v = uv[l]
        if k != 'opacity': u = u * .5 + (.5 if k == 'head' else 0)
        w = wt[vi[l]]; best = np.argsort(-w)[:3]; ww = w[best] / max(w[best].sum(), 1e-6)
        b = np.round(ww * 255).astype(int); b[0] += 255 - b.sum()
        n = nr[l] / max(np.linalg.norm(nr[l]), 1e-6)
        key = (tuple(np.round(co[vi[l]] * 8000).astype(int)), tuple(np.round(n * 24).astype(int)), round(u, 4), round(v, 4), k == 'opacity')
        if key not in keys:
            keys[key] = len(rows)
            rows.append(struct.pack('<3h3bx2H3B3B', *np.clip(np.round(co[vi[l]] * 8000), -32767, 32767).astype(int), *np.round(n * 127).astype(int),
                                    int(np.clip(u, 0, 1) * 65535), int(np.clip(1 - v, 0, 1) * 65535), *best.astype(int), *b))
        return keys[key]
    for hair in (False, True):
        ix = [add(l, kinds[t]) for t in range(len(tri)) if kinds[t] and (kinds[t] == 'opacity') == hair for l in tri[t]]
        parts.append(ix)
    return struct.pack('<3i', len(rows), len(parts[0]), len(parts[1])) + b''.join(rows) + np.array(parts[0] + parts[1], '<u2').tobytes(), len(rows), [len(p) // 3 for p in parts]


def avatar(folder):  # skeleton and three levels of detail
    arm, mesh = load(os.path.join(SRC, 'Assets/Avatars', folder, 'Export', folder.split('/')[1] + '.fbx'))
    AW = np.array(arm.matrix_world); bone = {b.name.replace('Bip01 ', ''): AW @ np.array(b.matrix_local) for b in arm.data.bones}
    levels = [surface(mesh, arm)]
    for x in mesh.modifiers:
        if x.type == 'ARMATURE': x.show_viewport = False
    full = mesh.data
    for ratio in (.32, .09):
        m = mesh.modifiers.new('d', 'DECIMATE'); m.ratio = ratio
        dg = bpy.context.evaluated_depsgraph_get()
        mesh.data, new = full, bpy.data.meshes.new_from_object(mesh.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        mesh.modifiers.remove(m); mesh.data = new; levels.append(surface(mesh, arm)); mesh.data = full
    return [(rot(bone[b]), pos(bone[b])) for b in BONES], levels


def swap(a, b, move):  # the body of one level with the head and hair of another
    co, wt, nr, uv, vi, tri, kinds = a; c2, w2, n2, u2, v2, t2, k2 = b
    ka, kb = kinds == 'body', k2 != 'body'
    return (np.r_[co, c2 + move], np.r_[wt, w2], np.r_[nr, n2], np.r_[uv, u2], np.r_[vi, v2 + len(co)],
            np.r_[tri[ka], t2[kb] + len(nr)], np.r_[kinds[ka], k2[kb]])


def person(name, folder, tone):
    size = 1024 if name == 'player' else 512
    bind, levels = avatar(folder)
    if name == 'player':
        bind2, other = avatar(HEAD); n = BONES.index('Neck')
        levels = [swap(a, b, bind[n][1] - bind2[n][1]) for a, b in zip(levels, other)]
    tex = os.path.join(SRC, 'Assets/Avatars', folder, 'Textures')
    face = os.path.join(SRC, 'Assets/Avatars', HEAD, 'Textures') if name == 'player' else tex
    body, head, hair = (image(tex if p == 'body' else face, p, z) for p, z in (('body', size), ('head', size), ('opacity', 256)))
    co, wt, nr, uv, vi, tri, kinds = levels[0]
    dom = wt[vi[tri]].sum(1).argmax(1); B = BONES.index
    arm = ('Hand', 'Finger', 'Forearm', 'UpperArm') if name in BARE else ('Hand', 'Finger')
    hands = np.isin(dom, [i for i, b in enumerate(BONES) if any(k in b for k in arm) or b in ('Neck', 'Head', 'L Foot', 'R Foot', 'L Toe0', 'R Toe0')])
    bp, hp = np.asarray(body).astype(np.float32), np.asarray(head).astype(np.float32)
    if name == 'player':  # his own jacket
        m = uvmask(tri, uv, kinds == 'body', size); y, x = np.mgrid[0:size, 0:size] / size
        m *= ((y > .43) & (y < .825) & ((x < .315) | (x > .69))) | ((y > .08) & (y < .87) & (x > .325) & (x < .665)) | (y > .905) & (x > .26) & (x < .72)
        lum = bp.mean(-1); sat = bp.max(-1) - bp.min(-1)
        jeans = m < .5
        hand = skin(bp) * uvmask(tri, uv, hands & (kinds == 'body'), size)
        bp *= 1 + (np.array([1.22, 1.16, 1.12]) - 1) * hand[..., None] * (lum < 130)[..., None]
        blue = jeans & (y < .42) & ((x < .285) | (x > .705))
        bp = np.where(blue[..., None], bp * [.50, .54, .60], bp)  # darker jeans
        bp = leather(bp, m, np.clip((lum - 165) / 40, 0, 1) * (sat < 32))
        hp *= 1 + (np.array(TAN) * [1.0, .98, .96] - 1) * skin(hp)[..., None]
    else:
        f = np.array(tone, np.float32); k = skin(bp) * uvmask(tri, uv, hands & (kinds == 'body'), size)
        bp *= 1 + (f - 1) * k[..., None]; hp *= 1 + (f - 1) * skin(hp)[..., None]
    atlas = np.concatenate([bp, hp], 1).clip(0, 255)
    with open(os.path.join(OUT, name + '.ppl'), 'wb') as f:
        f.write(b'PPL1' + struct.pack('<i', len(BONES)))
        for r, p in bind: f.write(struct.pack('<7f', *quat(r), *p))
        info = []
        for s in levels:
            blob, nv, nt = pack(*s, size); f.write(blob); info.append((nv, nt))
        f.write(struct.pack('<2i', atlas.shape[1], atlas.shape[0]) + dxt1(atlas))
        if hair is None: f.write(struct.pack('<2i', 0, 0))
        else:
            h = np.asarray(hair).astype(np.float32); f.write(struct.pack('<2i', 256, 256) + dxt1(h[..., :3], h[..., 3]))
    print('@@', name, info, os.path.getsize(os.path.join(OUT, name + '.ppl')) // 1024, 'KB height %.2f' % co[:, 1].max())


def motions():
    out = struct.pack('<i', len(ANIMS)); fps = 30
    for name, path, moves in ANIMS:
        arm, _ = load(os.path.join(SRC, 'Assets/Animations/all_animations_max_motextr_' + path + '.max.fbx'))
        sc = bpy.context.scene; act = max((a for a in bpy.data.actions if a.name.startswith('Bip01|')), key=lambda a: a.frame_range[1])
        a, b = int(act.frame_range[0]), int(act.frame_range[1]); step = 1 if moves else 3
        if not moves: b = min(b, a + 240)
        R, T = [], []
        for fr in range(a, b + 1, step):
            sc.frame_set(fr); W = np.array(arm.matrix_world)
            ms = [W @ np.array(arm.pose.bones['Bip01 ' + n].matrix) for n in BONES]
            R.append([rot(m) for m in ms]); T.append(pos(ms[0]))
        R, T = np.array(R), np.array(T); n = len(R)
        thigh = np.array(arm.matrix_world) @ np.array(arm.data.bones['Bip01 L Thigh'].matrix_local)
        go = T[-1] - T[0]; go[1] = 0; dist = float(np.linalg.norm(go))
        # turn so that the body walks, or faces, along +z
        left = np.array(R)[:, 0] ; side = None
        if moves: yaw = np.arctan2(go[0], go[2])
        else:
            hips = [pos(np.array(arm.matrix_world) @ np.array(arm.pose.bones['Bip01 %s Thigh' % s].matrix)) for s in 'LR']
            d = hips[0] - hips[1]; yaw = np.arctan2(-d[2], d[0])
        c, s_ = np.cos(-yaw), np.sin(-yaw); Y = np.array([[c, 0, s_], [0, 1, 0], [-s_, 0, c]])
        R[:, 0] = R[:, 0]; T = T @ Y.T; Rw = np.einsum('ij,nbjk->nbik', Y, R)
        t = np.linspace(0, 1, n)[:, None]
        T[:, [0, 2]] -= T[0, [0, 2]] + (T[-1, [0, 2]] - T[0, [0, 2]]) * t if moves else T[:, [0, 2]].mean(0)
        if moves: T[:, [0, 2]] -= T[:, [0, 2]].mean(0)
        if moves: n -= 1  # the last frame repeats the first
        secs = (b - a) / fps
        out += name.encode().ljust(8, b'\0') + struct.pack('<i2f', n, secs, dist / secs)
        for i in range(n):
            out += struct.pack('<3h', *np.round(T[i] * 8000).astype(int))
            for k, p in enumerate(PARENT):
                r = Rw[i, k] if p < 0 else Rw[i, p].T @ Rw[i, k]; q = quat(r)
                out += struct.pack('<4h', *np.round(q / np.linalg.norm(q) * 32767).astype(int))
        print('@@', name, n, 'frames %.2f s %.2f m/s' % (secs, dist / secs), 'pelvis %.2f..%.2f' % (T[:, 1].min(), T[:, 1].max()), 'yaw %.2f' % yaw)
    open(os.path.join(OUT, 'motions.bin'), 'wb').write(b'MOT1' + out)


os.makedirs(OUT, exist_ok=True)
if not ONLY or 'motions' in ONLY: motions()
for p in PEOPLE:
    if not ONLY or p[0] in ONLY: person(*p)
