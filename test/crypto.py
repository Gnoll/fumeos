"""Check src/crypto.inc against hashlib and the `cryptography` package."""
import hashlib, hmac, os, random, struct, subprocess, sys
from cryptography.hazmat.primitives import hashes, serialization as ser
from cryptography.hazmat.primitives.asymmetric import ec, x25519, utils
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
ARM = sys.argv[1:] == ['arm']
if ARM: subprocess.run('python3 tools/arm.py test/crypto.asm /tmp/ct --base 0x400000 -i ../src/ && chmod +x /tmp/ct', shell=True, check=True)
else: subprocess.run('nasm -f bin -i src/ -o /tmp/ct test/crypto.asm && chmod +x /tmp/ct', shell=True, check=True)
p = subprocess.Popen(['qemu-aarch64' if ARM else 'qemu-x86_64', '/tmp/ct'], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
def call(op, n, head=b'', data=b''):
    p.stdin.write((struct.pack('<II', op, n) + head).ljust(256, b'\0') + data.ljust(768, b'\0')); p.stdin.flush()
    r = p.stdout.read(64); assert len(r) == 64, f'op {op} crashed ({p.wait()})'; return r
bad = 0
def eq(what, a, b):
    global bad
    if a != b: bad += 1; print('FAIL', what, a.hex() if isinstance(a, bytes) else a, b.hex() if isinstance(b, bytes) else b)
for n in [0, 1, 3, 55, 56, 63, 64, 65, 111, 112, 119, 127, 128, 129, 240, 300, 700]:
    d = os.urandom(n)
    eq(f'sha256 {n}', call(1, n, b'', d)[:32], hashlib.sha256(d).digest()); eq(f'sha384 {n}', call(2, n, b'', d)[:48], hashlib.sha384(d).digest())
for i in range(40):
    k, o = x25519.X25519PrivateKey.generate(), x25519.X25519PrivateKey.generate().public_key()
    eq('x25519', call(3, 0, k.private_bytes_raw() + o.public_bytes_raw())[:32], k.exchange(o))
for k, u, r in (('a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4', 'e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c', 'c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552'),
                ('4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d', 'e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493', '95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957')):
    eq('x25519 rfc7748', call(3, 0, bytes.fromhex(k + u))[:32].hex(), r)
for u in (0, 1, 2**255 - 20): eq('x25519 low order -> 0', call(3, 0, os.urandom(32) + u.to_bytes(32, 'little'))[:32], bytes(32))
for i in range(60):
    c, curve, w = [(0, ec.SECP256R1(), 32), (1, ec.SECP384R1(), 48)][i % 2]
    H, h = [(hashlib.sha256, hashes.SHA256()), (hashlib.sha384, hashes.SHA384())][i // 2 % 2]
    k = ec.generate_private_key(curve); m = os.urandom(50); dg = H(m).digest(); sig = k.sign(m, ec.ECDSA(h))
    xy = k.public_key().public_bytes(ser.Encoding.X962, ser.PublicFormat.UncompressedPoint)[1:]
    v = lambda dg, xy, sig: call(4, len(dg), struct.pack('<II', c, len(sig)) + dg.ljust(48, b'\0') + xy, sig)[0]
    flip = lambda b, j: b[:j] + bytes([b[j] ^ (1 << random.randrange(8))]) + b[j+1:]
    eq('ecdsa good', v(dg, xy, sig), 0); eq('ecdsa bad hash', v(flip(dg, random.randrange(32)), xy, sig), 1)
    eq('ecdsa bad sig', v(dg, xy, flip(sig, len(sig) - 1 - random.randrange(30))), 1); eq('ecdsa bad key', v(dg, flip(xy, random.randrange(2*w)), sig), 1)
    r, s = utils.decode_dss_signature(sig)
    N = [0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551, 0xffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973][c]
    for a, b in ((0, s), (r, 0), (0, 0), (N, s), (r, N), (r + N, s), (r, s + N)): eq('ecdsa range', v(dg, xy, utils.encode_dss_signature(a, b)), 1)
    eq('ecdsa high-s', v(dg, xy, utils.encode_dss_signature(r, N - s)), 0); eq('ecdsa truncated', v(dg, xy, sig[:-1]), 1)
for n in [0, 1, 15, 16, 17, 63, 64, 65, 128, 500, 768] * 3:
    k, nn, aad, d = os.urandom(32), os.urandom(12), os.urandom(5), (b'\xff' * n if random.random() < .3 else os.urandom(n))
    ct = ChaCha20Poly1305(k).encrypt(nn, d, aad); r = call(5, n, k + nn + aad, d)
    eq(f'aead tag {n}', r[:16], ct[-16:]); eq('aead ct', r[16:64][:n], ct[:-16][:48])
s, c = os.urandom(32), os.urandom(32)
eq('hkdf label', call(6, 0, s + c)[:32], hmac.digest(s, b'\0\x20\x09tls13 key\x20' + c + b'\1', 'sha256'))
print('FAILED' if bad else 'ok   crypto primitives' + (' (ARM)' if ARM else '')); sys.exit(bad > 0)
