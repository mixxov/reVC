"""Генератор синтетических данных Black Russia для проверки br_selftest.

Создаёт кэш BR-подобной структуры:
    cache/
      newcache/
        mesh/
          mesh.bpc      -- ZIP с .mod и .btx
      data/maps/8bit/
        test.IPL        -- IPL с размещениями

.mod собирается так, чтобы br_mod.cpp его распознал и расшифровал:
  заголовок 28 байт (magic 0xAB921033, length, blocks) + зашифрованный TEA
  RW-поток. Ключ variant 0 воспроизводится по алгоритму ModKey.
"""
import os
import struct
import zipfile

MOD_MAGIC = 0xAB921033
MOD_KEY_XOR = 0x12913AFB
MOD_KEY_RAW = (0x6ED9EE7A, 0x930C666B, 0x930E166B, 0x4709EE79)
MOD_HDR = 0x1C
MOD_BLOCK = 0x800
DELTA = 0x9E3779B9


def ror32(x, r):
    return ((x >> r) | (x << (32 - r))) & 0xFFFFFFFF


def mod_key(variant):
    kv = variant % 5
    rv = variant // 5
    rounds = 8 if rv == 0 else (16 if rv == 1 else 32)
    key = []
    for i in range(4):
        t = MOD_KEY_RAW[i]
        if kv == 1:
            k = t
        elif kv == 2:
            k = t ^ MOD_KEY_XOR
        elif kv == 3:
            k = ror32(t, 19)
        elif kv == 4:
            k = ror32(t ^ MOD_KEY_XOR, 13)
        else:
            k = ror32(t ^ MOD_KEY_XOR, 19)
        key.append(k & 0xFFFFFFFF)
    return key, rounds


def tea_encrypt(data, key, rounds):
    """Обратная операция к TeaDecrypt из br_mod.cpp.

    Расшифровка в C++ за один шаг (sum_prev — текущее значение sum):
        v1 -= ((k[2] + (v0 << 4)) ^ (k[3] + (v0 >> 5))) ^ (v0 + sum);
        s2  = sum + v1;          # v1 уже обновлён, sum ещё прежний
        sum -= delta;
        v0 -= ((k[0] + (v1 << 4)) ^ s2) ^ (k[1] + (v1 >> 5));

    Обратимость:
        v0 = v0' + (((k0 + (v1' << 4)) ^ (sum_prev + v1')) ^ (k1 + (v1' >> 5)))
        v1 = v1' + (((k2 + (v0  << 4)) ^ (k3 + (v0  >> 5))) ^ (v0 + sum_prev))

    Шаги идут в обратном порядке, sum_prev на шаге m равен m*delta
    (m = 1..rounds), т.к. при шифровании sum растёт от 0.
    """
    buf = bytearray(data)
    for off in range(0, len(buf) - 8 + 1, 8):
        v0 = struct.unpack_from("<I", buf, off)[0]
        v1 = struct.unpack_from("<I", buf, off + 4)[0]
        for m in range(1, rounds + 1):
            sum_prev = (m * DELTA) & 0xFFFFFFFF
            # v0 восстанавливаем по обновлённому v1
            g = (((key[0] + (v1 << 4)) & 0xFFFFFFFF) ^ ((sum_prev + v1) & 0xFFFFFFFF)) ^ \
                ((key[1] + (v1 >> 5)) & 0xFFFFFFFF)
            v0 = (v0 + g) & 0xFFFFFFFF
            # v1 восстанавливаем по обновлённому v0
            f = (((key[2] + (v0 << 4)) & 0xFFFFFFFF) ^ ((key[3] + (v0 >> 5)) & 0xFFFFFFFF)) ^ \
                ((v0 + sum_prev) & 0xFFFFFFFF)
            v1 = (v1 + f) & 0xFFFFFFFF
        struct.pack_into("<I", buf, off, v0)
        struct.pack_into("<I", buf, off + 4, v1)
    return bytes(buf)


def libid_to_version(libid):
    if libid & 0xFFFF0000:
        return ((((libid >> 14) & 0x3FF00) + 0x30000) | ((libid >> 16) & 0x3F)) & 0xFFFFFFFF
    return (libid << 8) & 0xFFFFFFFF


def make_rw_stream():
    """Минимальный BR RenderWare-поток: CLUMP-чанк с валидным libid.

    Требования br_mod.cpp:
      * LooksLikeRwStream() требует size >= 12 (BR: size без 12-байтного
        заголовка, поэтому тело должно быть не короче 12 байт);
      * id = 0x10 (CLUMP) либо 0x2B (UVANIMDICT);
      * libid -> версия 0x30000..0x3FFFF.
    """
    body = struct.pack("<III", 0x00000001, 0, 0)  # Struct-чанк (пустой)
    size = len(body)
    libid = 0x350  # -> версия 0x35000, попадает в диапазон проверки
    header = struct.pack("<III", 0x10, size, libid)
    return header + body


def make_mod(rw, variant=0):
    """Собирает .mod: 28-байтный заголовок + зашифрованный TEA поток.

    Дешифратор обрабатывает только целые блоки по 0x800 байт и берёт
    limit = min(blocks*0x800, length). Поэтому RW-поток должен быть не
    короче 0x800, иначе первый блок не расшифруется вовсе.
    """
    key, rounds = mod_key(variant)
    padded = rw + b"\x00" * (MOD_BLOCK - len(rw))
    assert len(padded) == MOD_BLOCK
    encrypted = tea_encrypt(padded, key, rounds)

    nblocks = len(encrypted) // MOD_BLOCK
    header = struct.pack("<III", MOD_MAGIC, len(padded), nblocks) + b"\x00" * 16
    assert len(header) == MOD_HDR, len(header)
    return header + encrypted


def make_btx(width=64, height=32, mips=1):
    """KTX1 с 4-байтным префиксом-флагами (как в BR).

    Заголовок KTX1 — ровно 64 байта, идентификатор лежит в его начале.
    Проверяемые br_btx.h поля: endianness=0x04030201 (12), pixelDepth<=1
    (44), numberOfArrayElements=0 (48), numberOfFaces=1 (52),
    numberOfMipmapLevels (56), bytesOfKeyValueData (60).
    """
    ident = bytes([0xAB, 0x4B, 0x54, 0x58, 0x20, 0x31, 0x31, 0xBB, 0x0D, 0x0A, 0x1A, 0x0A])
    h = bytearray(64)
    h[0:12] = ident
    struct.pack_into("<I", h, 12, 0x04030201)     # endianness
    struct.pack_into("<I", h, 16, 0x1401)         # glType = GL_UNSIGNED_BYTE
    struct.pack_into("<I", h, 20, 1)              # glTypeSize
    struct.pack_into("<I", h, 24, 0x1908)         # glFormat = GL_RGBA
    struct.pack_into("<I", h, 28, 0x8058)         # glInternalFormat = GL_RGBA8
    struct.pack_into("<I", h, 32, 0x8058)         # glBaseInternalFormat
    struct.pack_into("<I", h, 36, width)          # pixelWidth
    struct.pack_into("<I", h, 40, height)         # pixelHeight
    struct.pack_into("<I", h, 44, 0)              # pixelDepth
    struct.pack_into("<I", h, 48, 0)              # numberOfArrayElements
    struct.pack_into("<I", h, 52, 1)              # numberOfFaces
    struct.pack_into("<I", h, 56, mips)           # numberOfMipmapLevels
    struct.pack_into("<I", h, 60, 0)              # bytesOfKeyValueData

    payload = bytearray()
    w, hgt = width, height
    for i in range(mips):
        bpp = w * hgt * 4
        payload += struct.pack("<I", bpp)
        payload += bytes((i * 7 + j) & 0xFF for j in range(bpp))
        if i + 1 < mips:
            pad = (4 - (bpp & 3)) & 3
            payload += b"\x00" * pad
        w = max(1, w // 2)
        hgt = max(1, hgt // 2)

    # BR добавляет 4 байта флагов перед контейнером KTX.
    return b"\x00\x00\x00\x01" + bytes(h) + bytes(payload)


IPL = """# test IPL
inst
0, Arz_terN_185, 0, 493.5, 703.1, 12.0, 0.0, 0.0, 0.0, 1.0, 0
1, Arz_terN_186, 0, 600.0, 800.0, 12.0, 0.0, 0.0, 0.0, 1.0, 0
2, Arz_terN_187, 0, 700.0, 900.0, 12.0, 0.0, 0.0, 0.0, 1.0, 0
3, Arz_terN_185, 0, 493.5, 703.1, 12.0, 0.0, 0.0, 0.0, 1.0, 0
end
"""


def selfcheck():
    """Проверяет, что шифрование обратимо дешифровке из br_mod.cpp."""
    import struct as _s

    def ror32(x, r):
        return ((x >> r) | (x << (32 - r))) & 0xFFFFFFFF

    def tea_decrypt(data, key, rounds):
        buf = bytearray(data)
        for off in range(0, len(buf) - 8 + 1, 8):
            v0 = _s.unpack_from("<I", buf, off)[0]
            v1 = _s.unpack_from("<I", buf, off + 4)[0]
            s = (DELTA * rounds) & 0xFFFFFFFF
            for _ in range(rounds):
                v1 = (v1 - (((((key[2] + (v0 << 4)) & 0xFFFFFFFF) ^ ((key[3] + (v0 >> 5)) & 0xFFFFFFFF))
                              ^ ((v0 + s) & 0xFFFFFFFF)))) & 0xFFFFFFFF
                s2 = (s + v1) & 0xFFFFFFFF
                s = (s - DELTA) & 0xFFFFFFFF
                v0 = (v0 - (((((key[0] + (v1 << 4)) & 0xFFFFFFFF) ^ s2)
                              ^ ((key[1] + (v1 >> 5)) & 0xFFFFFFFF)))) & 0xFFFFFFFF
            _s.pack_into("<I", buf, off, v0)
            _s.pack_into("<I", buf, off + 4, v1)
        return bytes(buf)

    ok = True
    for variant in range(15):
        key, rounds = mod_key(variant)
        plain = bytes(range(256)) * 8
        enc = tea_encrypt(plain, key, rounds)
        dec = tea_decrypt(enc, key, rounds)
        if dec != plain:
            print(f"  FAIL variant={variant}: шифрование не обратимо")
            ok = False
    print("  selfcheck TEA:", "OK" if ok else "FAIL")
    return ok


def main():
    print("selfcheck:")
    if not selfcheck():
        raise SystemExit(1)

    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "br_cache")
    root = os.path.normpath(root)
    mesh_dir = os.path.join(root, "newcache", "mesh")
    map_dir = os.path.join(root, "data", "maps", "8bit")
    os.makedirs(mesh_dir, exist_ok=True)
    os.makedirs(map_dir, exist_ok=True)

    rw = make_rw_stream()
    mod = make_mod(rw, variant=0)
    btx = make_btx()

    bpc = os.path.join(mesh_dir, "mesh.bpc")
    with zipfile.ZipFile(bpc, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("Arz_terN_185.mod", mod)
        z.writestr("Arz_terN_186.mod", mod)
        z.writestr("Arz_terN_187.mod", mod)
        z.writestr("Arz_terN_185.btx", btx)

    ipl = os.path.join(map_dir, "test.IPL")
    with open(ipl, "w", newline="\n") as f:
        f.write(IPL)

    print("cache:", root)
    print("  mesh.bpc:", os.path.getsize(bpc), "bytes")
    print("  .mod:", len(mod), "bytes, RW payload:", len(rw))
    print("  .btx:", len(btx), "bytes")
    print("  IPL:", ipl)
    print()
    print("запуск selftest:")
    print(f'  br_selftest.exe "{root}" "<argv3>" "{ipl}"')


if __name__ == "__main__":
    main()
