#!/usr/bin/env python3
"""Write a bootable USB stick image: GPT, one FAT32 EFI system partition.
The same stick boots both builds: PCs load EFI/BOOT/BOOTX64.EFI, 64-bit ARM machines BOOTAA64.EFI.
If the image already exists, only fumeos itself is replaced: the key, apps and documents stay.
usage: mkusb.py BOOTX64.EFI out.img [BOOTAA64.EFI] [path-on-stick=local-file ...]   (extra files: new images only)
       BOOTX64.EFI may be - for a stick with the ARM build alone."""
import os, struct, sys, uuid, zlib

SEC, DISK, START = 512, 131072, 2048              # 64 MiB stick, 1 MiB alignment
END = DISK - 34                                   # last usable sector
NSEC, RES, NFAT = END - START + 1, 32, 2
FATSZ = (NSEC * 4) // SEC + 1
DATA = RES + NFAT * FATSZ

def entry(name, attr, clus, size=0):
    base, _, ext = name.upper().partition('.')
    raw = name.encode() if name in ('.', '..') else (base.ljust(8) + ext.ljust(3)).encode()
    assert len(raw.ljust(11)) == 11, f'{name}: only 8.3 names'
    return struct.pack('<11sBBBHHHHHHHI', raw.ljust(11), attr, 0, 0, 0, 0x5C21, 0x5C21,
                       clus >> 16, 0, 0x5C21, clus & 0xFFFF, size)

def update(img, leaf, data):                      # swap or add EFI/BOOT/<leaf> in a used image; False if identical
    def need(ok, why):
        if not ok: sys.exit(f'{sys.argv[2]}: {why}. Nothing was changed; delete the file to start a new stick.')
    need(len(img) == DISK * SEC, 'not an image made by this tool')
    v = START * SEC
    bps, spc, res, nfat = struct.unpack_from('<HBHB', img, v + 11)
    fatsz, = struct.unpack_from('<I', img, v + 36)
    root, = struct.unpack_from('<I', img, v + 44)
    need((bps, spc, res, nfat, fatsz) == (SEC, 1, RES, NFAT, FATSZ), 'unexpected disk layout')
    top = NSEC - DATA + 2                         # first cluster number past the end
    fat = list(struct.unpack_from(f'<{top}I', img, v + RES * SEC))
    at = lambda c: v + (DATA + c - 2) * SEC
    def chain(c):
        out = []
        while c & 0x0FFFFFFF < 0x0FFFFFF8:
            c &= 0x0FFFFFFF
            need(2 <= c < top and len(out) < top, 'damaged file table')
            out.append(c); c = fat[c]
        return out
    def find(d, name):                            # -> offset of the directory entry, or of a free one; is it there?
        free = None
        for c in chain(d):
            for o in range(at(c), at(c) + SEC, 32):
                if img[o] in (0, 0xE5): free = free or o
                if img[o] == 0: return free, False
                if img[o:o+11] == name and img[o+11] != 15: return o, True
        return free, False
    def get(d, name):
        o, there = find(d, name); need(there, 'fumeos is not on it'); return o
    first = lambda o: struct.unpack_from('<H', img, o + 20)[0] << 16 | struct.unpack_from('<H', img, o + 26)[0]
    boot = first(get(first(get(root, b'EFI        ')), b'BOOT       '))
    e, there = find(boot, leaf.replace('.EFI', '').ljust(8).encode() + b'EFI')
    if not there:                                 # a stick from before this machine had a build: add it
        need(leaf != 'BOOTX64.EFI', 'fumeos is not on it'); need(e is not None, 'no room in EFI/BOOT')
        img[e:e+32] = entry(leaf, 0x20, 0)
    old = chain(first(e)) if first(e) else []; size, = struct.unpack_from('<I', img, e + 28)
    if old and b''.join(img[at(c):at(c) + SEC] for c in old)[:size] == data: return False
    n = -(-len(data) // SEC)
    use = old[:n] + [c for c in range(2, top) if not fat[c] & 0x0FFFFFFF][:max(0, n - len(old))]
    need(len(use) == n, 'the stick is full')
    for c in old: fat[c] = 0
    for c, nxt in zip(use, use[1:] + [0x0FFFFFFF]): fat[c] = nxt
    for i, c in enumerate(use): img[at(c):at(c) + SEC] = data[i*SEC:(i+1)*SEC].ljust(SEC, b'\0')
    struct.pack_into('<H', img, e + 20, use[0] >> 16); struct.pack_into('<H', img, e + 26, use[0] & 0xFFFF)
    struct.pack_into('<I', img, e + 28, len(data))
    for i in range(NFAT): struct.pack_into(f'<{top}I', img, v + (RES + i * FATSZ) * SEC, *fat)
    struct.pack_into('<II', img, v + SEC + 488, 0xFFFFFFFF, 0xFFFFFFFF)   # free count: unknown
    return True

def save(img):                                    # whole or not at all
    tmp = sys.argv[2] + '.new'
    with open(tmp, 'wb') as f: f.write(img); f.flush(); os.fsync(f.fileno())
    os.replace(tmp, sys.argv[2])

builds = {'BOOTX64.EFI': sys.argv[1]} if sys.argv[1] != '-' else {}
if sys.argv[3:] and '=' not in sys.argv[3]: builds['BOOTAA64.EFI'] = sys.argv.pop(3)

if os.path.exists(sys.argv[2]) and not sys.argv[3:]:
    img, changed = bytearray(open(sys.argv[2], 'rb').read()), False
    for leaf, src in builds.items(): changed |= update(img, leaf, open(src, 'rb').read())
    if changed: save(img); print(f'{sys.argv[2]}: fumeos updated; key, apps and documents kept')
    sys.exit()

files = {f'EFI/BOOT/{leaf}': open(src, 'rb').read() for leaf, src in builds.items()}
for a in sys.argv[3:]:
    name, src = a.split('=', 1)
    files[name] = open(src, 'rb').read()

vol, fat = bytearray(NSEC * SEC), [0x0FFFFFF8, 0x0FFFFFFF]

def store(data):                                  # -> first cluster (one sector each)
    n, first = max(1, -(-len(data) // SEC)), len(fat)
    off = (DATA + first - 2) * SEC
    vol[off:off + len(data)] = data
    fat.extend(range(first + 1, first + n)); fat.append(0x0FFFFFFF)
    return first

tree = {}
for path, data in files.items():
    *dirs, leaf = path.split('/')
    d = tree
    for p in dirs: d = d.setdefault(p, {})
    d[leaf] = data

def mkdir(node, parent, me=None):
    root = me == 2
    if not root:
        me = store(b'')
    out = b'' if root else entry('.', 0x10, me) + entry('..', 0x10, parent)
    for name, v in node.items():
        out += entry(name, 0x10, mkdir(v, 0 if root else me)) if isinstance(v, dict) \
            else entry(name, 0x20, store(v), len(v))
    assert len(out) <= SEC
    off = (DATA + me - 2) * SEC
    vol[off:off + len(out)] = out
    return me

store(b''); mkdir(tree, 0, 2)                     # cluster 2 is the root directory

bpb = struct.pack('<3s8sHBHBHHBHHHIIIHHIHH12xBBBI11s8s', b'\xEB\x58\x90', b'MSWIN4.1', SEC, 1, RES,
                  NFAT, 0, 0, 0xF8, 0, 63, 255, START, NSEC, FATSZ, 0, 0, 2, 1, 6,
                  0x80, 0, 0x29, 0x66756D65, b'FUMEOS     ', b'FAT32   ')
boot = bpb.ljust(510, b'\0') + b'\x55\xAA'
info = (b'RRaA'.ljust(484, b'\0') + struct.pack('<4sII', b'rrAa', 0xFFFFFFFF, 0xFFFFFFFF)).ljust(508, b'\0') + b'\0\0\x55\xAA'
for s, b in ((0, boot), (1, info), (6, boot), (7, info)): vol[s*SEC:(s+1)*SEC] = b
table = struct.pack(f'<{len(fat)}I', *fat)
for i in range(NFAT):
    o = (RES + i * FATSZ) * SEC
    vol[o:o + len(table)] = table

ESP = uuid.UUID('C12A7328-F81F-11D2-BA4B-00A0C93EC93B').bytes_le
part = struct.pack('<16s16sQQQ72s', ESP, uuid.uuid4().bytes_le, START, END, 0, 'fumeos'.encode('utf-16le'))
parts, disk_id = part.ljust(128 * 128, b'\0'), uuid.uuid4().bytes_le

def header(me, other, at):
    f = lambda crc: struct.pack('<8sIIIIQQQQ16sQIII', b'EFI PART', 0x10000, 92, crc, 0, me, other,
                                34, END, disk_id, at, 128, 128, zlib.crc32(parts))
    return f(zlib.crc32(f(0))).ljust(SEC, b'\0')

img = bytearray(DISK * SEC)
img[446:462] = struct.pack('<B3sB3sII', 0, b'\0\2\0', 0xEE, b'\xFF\xFF\xFF', 1, DISK - 1)
img[510:512] = b'\x55\xAA'
img[SEC:2*SEC] = header(1, DISK - 1, 2)
img[2*SEC:2*SEC+len(parts)] = parts
img[START*SEC:START*SEC+len(vol)] = vol
img[(DISK-33)*SEC:(DISK-33)*SEC+len(parts)] = parts
img[(DISK-1)*SEC:] = header(DISK - 1, 1, DISK - 33)
save(img)
