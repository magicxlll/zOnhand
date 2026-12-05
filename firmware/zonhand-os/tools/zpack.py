#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Host compiler, validator, Ed25519 signer, and installer for zOnhand .zpk packs.

Format: ZPK1 (little-endian flat container, zero nested paths, zero runtime alloc)
  Header (320 bytes):
    0..4     magic[4]       = b"ZPK1"
    4..6     uint16         schema_ver (1)
    6..8     uint16         flags (bit0: IP_PASSED, bit1: SIGNED_ED25519, bit2: RLE_2BPP)
    8..10    uint16         item_count (1..32)
    10..12   uint16         sprite_dim (64)
    12..16   uint32         header_bytes (320)
    16..20   uint32         table_bytes (item_count * 256)
    20..24   uint32         payload_bytes
    24..64   pack_id[40]    ASCII
    64..88   ns[24]         ASCII (never "core*")
    88..104  version[16]    ASCII ("1.0.0")
    104..152 title_vi[48]   UTF-8
    152..176 key_id[24]     ASCII ("zonhand-pack-2026-v1")
    176..208 sha256[32]     SHA-256(header[0..176] || item_table || payload)
    208..272 sig[64]        Ed25519(priv, b"ZPK1-SIGN-V1" || sha256)
    272..320 reserved[48]   zeros

  Item Record (256 bytes x item_count):
    0..44    id[44]         ASCII ([a-z0-9_.-], never "core*")
    44..92   name_vi[48]    UTF-8
    92..188  desc_vi[96]    UTF-8
    188..228 unlock_rule[40] ASCII
    228      uint8          rarity (0..4)
    229      uint8          category (0..5)
    230      uint8          param_code (0..255)
    231      uint8          format_bpp (2)
    232..236 uint32         rle_offset (relative to payload start)
    236..240 uint32         rle_len (1..2048)
    240..256 reserved[16]   zeros
"""
from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
import re
import secrets
import shutil
import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True

REPO_ROOT = Path(__file__).resolve().parents[3]
EXPANSION_DIR = REPO_ROOT / "design-preview" / "badges-expansion-108"
CATALOG_108_PATH = EXPANSION_DIR / "catalog_108.json"
DEFAULT_KEY_PATH = Path.home() / ".zonhand-keys" / "pack_signing_ed25519.seed"
DEFAULT_DIST_DIR = REPO_ROOT / "content-packs" / "dist"

ZPK_MAGIC = b"ZPK1"
ZPK_SCHEMA_VER = 1
ZPK_HEADER_BYTES = 320
ZPK_ITEM_BYTES = 256
ZPK_MAX_ITEMS = 32
ZPK_MAX_FILE_BYTES = 256 * 1024
ZPK_MAX_RLE_BYTES = 2048

ZPK_FLAG_IP_PASSED = 1 << 0
ZPK_FLAG_SIGNED_ED25519 = 1 << 1
ZPK_FLAG_RLE_2BPP = 1 << 2

HEADER_STRUCT = struct.Struct("<4sHHHHIII40s24s16s48s24s32s64s48s")
ITEM_STRUCT = struct.Struct("<44s48s96s40sBBBBII16s")
assert HEADER_STRUCT.size == ZPK_HEADER_BYTES, HEADER_STRUCT.size
assert ITEM_STRUCT.size == ZPK_ITEM_BYTES, ITEM_STRUCT.size

SAFE_ID_RE = re.compile(r"^[a-z0-9][a-z0-9_.-]{1,42}$")

RARITY_MAP = {
    "Common": 0,
    "Thường": 0,
    "Fine": 1,
    "Tinh": 1,
    "Rare": 2,
    "Hiếm": 2,
    "Heirloom": 3,
    "Di sản": 3,
    "Unique": 4,
    "Độc bản": 4,
}

COLLECTION_SPECS = [
    {
        "pack_id": "books.genres.v1",
        "filename": "books.genres.v1.zpk",
        "ns": "books.genres",
        "theme_id": "theme_book_genres",
        "category": 0,
        "version": "1.0.0",
        "title_vi": "Kệ Sách Thể Loại",
        "summary_vi": "24 huy hiệu đọc trọn thể loại từ Văn học đến Triết học.",
        "unlock_mode": "genre",
    },
    {
        "pack_id": "rituals.core.v1",
        "filename": "rituals.core.v1.zpk",
        "ns": "rituals",
        "theme_id": "theme_reading_rituals",
        "category": 1,
        "version": "1.0.0",
        "title_vi": "Nghi Thức Đọc",
        "summary_vi": "16 huy hiệu thói quen đọc khuya, ban mai, đọc bền & đọc chậm.",
        "unlock_mode": "ritual",
    },
    {
        "pack_id": "arcana.orig.v1",
        "filename": "arcana.orig.v1.zpk",
        "ns": "arcana",
        "theme_id": "theme_original_arcana",
        "category": 2,
        "version": "1.0.0",
        "title_vi": "Kho Lưu Trữ Huyền Ảo",
        "summary_vi": "16 bảo vật huyền ảo nguyên bản mang tinh thần văn chương.",
        "unlock_mode": "arcana",
    },
    {
        "pack_id": "magic.kit.v1",
        "filename": "magic.kit.v1.zpk",
        "ns": "magic",
        "theme_id": "theme_magic_kit",
        "category": 3,
        "version": "1.0.0",
        "title_vi": "Bộ Vật Phẩm Ma Thuật",
        "summary_vi": "12 vật phẩm khóa ma thuật, kẹp trang & đèn lồng sưu tập.",
        "unlock_mode": "magic",
    },
    {
        "pack_id": "landmarks.vn.v1",
        "filename": "landmarks.vn.v1.zpk",
        "ns": "landmarks.vn",
        "theme_id": "theme_vietnam_landmarks",
        "category": 4,
        "version": "1.0.0",
        "title_vi": "Địa Danh Việt Nam",
        "summary_vi": "20 tem di sản kiến trúc và danh thắng Việt Nam thu nhỏ.",
        "unlock_mode": "landmark_vn",
    },
    {
        "pack_id": "landmarks.world.v1",
        "filename": "landmarks.world.v1.zpk",
        "ns": "landmarks.world",
        "theme_id": "theme_world_landmarks",
        "category": 5,
        "version": "1.0.0",
        "title_vi": "Địa Danh Thế Giới",
        "summary_vi": "20 tem kiến trúc kinh điển thế giới trên giấy mực.",
        "unlock_mode": "landmark_world",
    },
]

# ---------------------------------------------------------------------------
# Pure-Python RFC 8032 Ed25519 (zero external deps, verified against RFC 8032)
# ---------------------------------------------------------------------------
_P = (1 << 255) - 19
_L = (1 << 252) + 27742317777372353535851937790883648493
_D = (-121665 * pow(121666, _P - 2, _P)) % _P
_I = pow(2, (_P - 1) // 4, _P)


def _xrecover(y: int) -> int:
    xx = (y * y - 1) * pow(_D * y * y + 1, _P - 2, _P)
    x = pow(xx, (_P + 3) // 8, _P)
    if (x * x - xx) % _P != 0:
        x = (x * _I) % _P
    if x % 2 != 0:
        x = _P - x
    return x


_BY = (4 * pow(5, _P - 2, _P)) % _P
_BX = _xrecover(_BY)
_B = (_BX % _P, _BY % _P)


def _ed_add(P: tuple[int, int, int, int], Q: tuple[int, int, int, int]) -> tuple[int, int, int, int]:
    X1, Y1, Z1, T1 = P
    X2, Y2, Z2, T2 = Q
    A = ((Y1 - X1) * (Y2 - X2)) % _P
    B = ((Y1 + X1) * (Y2 + X2)) % _P
    C = (T1 * 2 * _D * T2) % _P
    D = (Z1 * 2 * Z2) % _P
    E = (B - A) % _P
    F = (D - C) % _P
    G = (D + C) % _P
    H = (B + A) % _P
    return ((E * F) % _P, (G * H) % _P, (F * G) % _P, (E * H) % _P)


def _ed_double(P: tuple[int, int, int, int]) -> tuple[int, int, int, int]:
    return _ed_add(P, P)


def _ed_scalarmult(P: tuple[int, int, int, int], e: int) -> tuple[int, int, int, int]:
    Q = (0, 1, 1, 0)
    while e > 0:
        if e & 1:
            Q = _ed_add(Q, P)
        P = _ed_double(P)
        e >>= 1
    return Q


def _to_ext(pt: tuple[int, int]) -> tuple[int, int, int, int]:
    x, y = pt
    return (x, y, 1, (x * y) % _P)


def _encode_point(P: tuple[int, int, int, int]) -> bytes:
    X, Y, Z, _ = P
    zi = pow(Z, _P - 2, _P)
    x = (X * zi) % _P
    y = (Y * zi) % _P
    out = bytearray(y.to_bytes(32, "little"))
    out[31] |= (x & 1) << 7
    return bytes(out)


def _decode_point(enc: bytes) -> tuple[int, int, int, int]:
    if len(enc) != 32:
        raise ValueError("Invalid point length")
    y = int.from_bytes(enc, "little") & ((1 << 255) - 1)
    if y >= _P:
        raise ValueError("Point y >= P")
    sign = (enc[31] >> 7) & 1
    u = (y * y - 1) % _P
    v = (_D * y * y + 1) % _P
    x = (u * pow(v, 3, _P) * pow((u * pow(v, 7, _P)) % _P, (_P - 5) // 8, _P)) % _P
    if (v * x * x) % _P != u:
        x = (x * _I) % _P
        if (v * x * x) % _P != u:
            raise ValueError("Invalid Ed25519 curve point")
    if x == 0 and sign:
        raise ValueError("Invalid zero x with sign bit")
    if (x & 1) != sign:
        x = _P - x
    return (x, y, 1, (x * y) % _P)


def _secret_expand(seed: bytes) -> tuple[int, bytes]:
    if len(seed) != 32:
        raise ValueError("Ed25519 seed must be 32 bytes")
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def ed25519_pubkey(seed: bytes) -> bytes:
    a, _ = _secret_expand(seed)
    return _encode_point(_ed_scalarmult(_to_ext(_B), a))


def ed25519_sign(seed: bytes, msg: bytes) -> bytes:
    a, prefix = _secret_expand(seed)
    A = _encode_point(_ed_scalarmult(_to_ext(_B), a))
    r = int.from_bytes(hashlib.sha512(prefix + msg).digest(), "little") % _L
    R = _encode_point(_ed_scalarmult(_to_ext(_B), r))
    h = int.from_bytes(hashlib.sha512(R + A + msg).digest(), "little") % _L
    S = (r + h * a) % _L
    return R + S.to_bytes(32, "little")


def ed25519_verify(sig: bytes, msg: bytes, pubkey: bytes) -> bool:
    if len(sig) != 64 or len(pubkey) != 32:
        return False
    try:
        A = _decode_point(pubkey)
        R = _decode_point(sig[:32])
    except ValueError:
        return False
    S = int.from_bytes(sig[32:], "little")
    if S >= _L:
        return False
    h = int.from_bytes(hashlib.sha512(sig[:32] + pubkey + msg).digest(), "little") % _L
    lhs = _ed_scalarmult(_to_ext(_B), S)
    rhs = _ed_add(R, _ed_scalarmult(A, h))
    # Compare _encode_point(lhs) == _encode_point(rhs) (canonical)
    return _encode_point(lhs) == _encode_point(rhs)


def _self_test_ed25519() -> None:
    # RFC 8032 Section 7.1 TEST 1
    seed = bytes.fromhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60")
    exp_pk = bytes.fromhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a")
    exp_sig = bytes.fromhex(
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"
    )
    pk = ed25519_pubkey(seed)
    assert pk == exp_pk, f"pk mismatch: {pk.hex()}"
    sig = ed25519_sign(seed, b"")
    assert sig == exp_sig, f"sig mismatch: {sig.hex()}"
    assert ed25519_verify(sig, b"", pk)
    bad = bytearray(sig)
    bad[0] ^= 1
    assert not ed25519_verify(bytes(bad), b"", pk)


# ---------------------------------------------------------------------------
# UTF-8 helpers & SVG rasterizer adapter
# ---------------------------------------------------------------------------

def _pack_utf8_fixed(text: str, size: int) -> bytes:
    """Trim string at character + word boundary so UTF-8 fits strictly inside size-1 bytes."""
    raw = text.strip().encode("utf-8")
    if len(raw) < size:
        return raw.ljust(size, b"\x00")
    s = text.strip()
    while len(s.encode("utf-8")) > size - 4 and " " in s:
        s = s.rsplit(" ", 1)[0].rstrip(",.;:- ")
    while len((s + "...").encode("utf-8")) >= size and s:
        s = s[:-1]
    out = (s + "...").encode("utf-8") if s else b""
    return out[: size - 1].ljust(size, b"\x00")


def _pack_ascii_fixed(text: str, size: int) -> bytes:
    b = text.encode("ascii")
    if len(b) >= size:
        raise ValueError(f"ASCII field exceeds {size - 1} bytes: {text!r}")
    return b.ljust(size, b"\x00")


def _c_str(raw: bytes) -> str:
    return raw.split(b"\x00", 1)[0].decode("utf-8", errors="replace")


def _load_rasterizer():
    mod_path = REPO_ROOT / "design-preview" / "badges-100" / "build_preview.py"
    spec = importlib.util.spec_from_file_location("badges_core_build_preview", mod_path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Cannot load {mod_path}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _load_seed(key_path: Path) -> bytes:
    if not key_path.is_file():
        raise FileNotFoundError(
            f"Signing seed not found at {key_path}. Run `zpack.py keygen --out {key_path}` first."
        )
    txt = key_path.read_text(encoding="utf-8").strip()
    seed = bytes.fromhex(txt)
    if len(seed) != 32:
        raise ValueError(f"Expected 32-byte hex seed in {key_path}")
    return seed


def cmd_keygen(args: argparse.Namespace) -> int:
    _self_test_ed25519()
    out = Path(args.out).expanduser()
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.is_file() and not args.force:
        seed = _load_seed(out)
    else:
        seed = secrets.token_bytes(32)
        out.write_text(seed.hex() + "\n", encoding="utf-8")
        os.chmod(out, 0o600)
    pk = ed25519_pubkey(seed)
    c_arr = ", ".join(f"0x{b:02X}u" for b in pk)
    print(f"key_path: {out.name} (mode 0600)")
    print(f"pubkey_hex: {pk.hex()}")
    print(f"pubkey_c: {{ {c_arr} }}")
    return 0


def build_pack_bytes(spec: dict, items: list[dict], seed: bytes | None, raster_mod) -> tuple[bytes, dict]:
    if not (1 <= len(items) <= ZPK_MAX_ITEMS):
        raise ValueError(f"Invalid item count {len(items)} for {spec['pack_id']}")
    ns = spec["ns"]
    if ns == "core" or ns.startswith("core.") or ns.startswith("core_"):
        raise ValueError(f"Forbidden core namespace: {ns}")

    table_buf = bytearray()
    payload_buf = bytearray()
    seen_ids: set[str] = set()

    for idx, item in enumerate(items):
        iid = item["id"]
        if not SAFE_ID_RE.match(iid) or iid.startswith("core_"):
            raise ValueError(f"Unsafe or reserved item id: {iid!r}")
        if iid in seen_ids:
            raise ValueError(f"Duplicate item id: {iid!r}")
        seen_ids.add(iid)

        svg_path = EXPANSION_DIR / item["svg_relpath"]
        img64 = raster_mod.rasterize_svg(svg_path, 64)
        raw_2bpp, _ = raster_mod.to_2bpp_packed_and_img(img64)
        rle = raster_mod.packbits_rle(raw_2bpp)
        if not (1 <= len(rle) <= ZPK_MAX_RLE_BYTES):
            raise ValueError(f"Unexpected RLE size {len(rle)} for {iid}")

        rle_off = len(payload_buf)
        payload_buf.extend(rle)

        rarity = RARITY_MAP[item["rarity"]]
        rule_ref = item.get("unlock_rule_ref", "pack.progress_gate")
        row = ITEM_STRUCT.pack(
            _pack_ascii_fixed(iid, 44),
            _pack_utf8_fixed(item["name"], 48),
            _pack_utf8_fixed(item["unlock_story"], 96),
            _pack_ascii_fixed(rule_ref, 40),
            rarity,
            spec["category"],
            idx,
            2,  # 2bpp PackBits RLE 64x64
            rle_off,
            len(rle),
            b"\x00" * 16,
        )
        table_buf.extend(row)

    flags = ZPK_FLAG_IP_PASSED | ZPK_FLAG_RLE_2BPP
    if seed is not None:
        flags |= ZPK_FLAG_SIGNED_ED25519

    pre_hash_hdr = struct.pack(
        "<4sHHHHIII40s24s16s48s24s",
        ZPK_MAGIC,
        ZPK_SCHEMA_VER,
        flags,
        len(items),
        64,
        ZPK_HEADER_BYTES,
        len(table_buf),
        len(payload_buf),
        _pack_ascii_fixed(spec["pack_id"], 40),
        _pack_ascii_fixed(spec["ns"], 24),
        _pack_ascii_fixed(spec["version"], 16),
        _pack_utf8_fixed(spec["title_vi"], 48),
        _pack_ascii_fixed("zonhand-pack-2026-v1", 24),
    )
    assert len(pre_hash_hdr) == 176
    digest = hashlib.sha256(pre_hash_hdr + table_buf + payload_buf).digest()
    sig = ed25519_sign(seed, b"ZPK1-SIGN-V1" + digest) if seed is not None else (b"\x00" * 64)
    blob = pre_hash_hdr + digest + sig + (b"\x00" * 48) + table_buf + payload_buf
    if len(blob) > ZPK_MAX_FILE_BYTES:
        raise ValueError(f"Pack {spec['pack_id']} exceeds {ZPK_MAX_FILE_BYTES} B cap: {len(blob)}")

    manifest_entry = {
        "pack_id": spec["pack_id"],
        "filename": spec["filename"],
        "namespace": spec["ns"],
        "version": spec["version"],
        "title_vi": spec["title_vi"],
        "summary_vi": spec["summary_vi"],
        "category": spec["category"],
        "unlock_mode": spec["unlock_mode"],
        "item_count": len(items),
        "bytes": len(blob),
        "payload_bytes": len(payload_buf),
        "sha256": digest.hex(),
        "sig_hex": sig.hex(),
        "key_id": "zonhand-pack-2026-v1",
        "ip_review_passed": True,
        "download_path": f"/api/eink/packs/{spec['filename']}",
    }
    return bytes(blob), manifest_entry


def validate_pack_bytes(blob: bytes, pubkey: bytes | None = None) -> dict:
    if len(blob) < ZPK_HEADER_BYTES or len(blob) > ZPK_MAX_FILE_BYTES:
        raise ValueError(f"File size out of bounds: {len(blob)}")
    unpacked = HEADER_STRUCT.unpack_from(blob, 0)
    (
        magic,
        schema_ver,
        flags,
        item_count,
        sprite_dim,
        header_bytes,
        table_bytes,
        payload_bytes,
        raw_pack_id,
        raw_ns,
        raw_ver,
        raw_title,
        raw_key_id,
        digest,
        sig,
        _reserved,
    ) = unpacked

    if magic != ZPK_MAGIC:
        raise ValueError(f"Bad magic: {magic!r}")
    if schema_ver != ZPK_SCHEMA_VER or header_bytes != ZPK_HEADER_BYTES:
        raise ValueError("Unsupported schema_ver or header_bytes")
    if sprite_dim != 64 or not (1 <= item_count <= ZPK_MAX_ITEMS):
        raise ValueError("Unsupported sprite_dim or item_count")
    if not (flags & ZPK_FLAG_IP_PASSED):
        raise ValueError("IP review flag not set")
    if table_bytes != item_count * ZPK_ITEM_BYTES:
        raise ValueError("Mismatched table_bytes")
    expected_len = header_bytes + table_bytes + payload_bytes
    if expected_len != len(blob):
        raise ValueError(f"File length mismatch: header declares {expected_len}, actual {len(blob)}")

    pack_id = _c_str(raw_pack_id)
    ns = _c_str(raw_ns)
    if ns == "core" or ns.startswith("core.") or ns.startswith("core_"):
        raise ValueError(f"Forbidden core namespace override: {ns}")

    table_slice = blob[header_bytes : header_bytes + table_bytes]
    payload_slice = blob[header_bytes + table_bytes :]
    calc_digest = hashlib.sha256(blob[:176] + table_slice + payload_slice).digest()
    if calc_digest != digest:
        raise ValueError("SHA-256 checksum mismatch")

    if pubkey is not None:
        if not (flags & ZPK_FLAG_SIGNED_ED25519):
            raise ValueError("Pack is unsigned")
        if not ed25519_verify(sig, b"ZPK1-SIGN-V1" + digest, pubkey):
            raise ValueError("Ed25519 signature verification failed")

    seen: set[str] = set()
    items = []
    for i in range(item_count):
        rec = ITEM_STRUCT.unpack_from(table_slice, i * ZPK_ITEM_BYTES)
        iid = _c_str(rec[0])
        if not SAFE_ID_RE.match(iid) or iid.startswith("core_"):
            raise ValueError(f"Invalid item id at slot {i}: {iid!r}")
        if iid in seen:
            raise ValueError(f"Duplicate item id: {iid}")
        seen.add(iid)
        rarity, cat, pcode, fmt_bpp, rle_off, rle_len = rec[4], rec[5], rec[6], rec[7], rec[8], rec[9]
        if rarity > 4 or cat > 5 or fmt_bpp != 2:
            raise ValueError(f"Invalid item enum at {iid}")
        if not (1 <= rle_len <= ZPK_MAX_RLE_BYTES) or rle_off + rle_len > payload_bytes:
            raise ValueError(f"RLE bounds out of range at {iid}")
        items.append(
            {
                "id": iid,
                "name_vi": _c_str(rec[1]),
                "desc_vi": _c_str(rec[2]),
                "unlock_rule": _c_str(rec[3]),
                "rarity": rarity,
                "category": cat,
                "param_code": pcode,
                "rle_offset": rle_off,
                "rle_len": rle_len,
            }
        )

    return {
        "pack_id": pack_id,
        "ns": ns,
        "version": _c_str(raw_ver),
        "title_vi": _c_str(raw_title),
        "key_id": _c_str(raw_key_id),
        "flags": flags,
        "item_count": item_count,
        "payload_bytes": payload_bytes,
        "sha256": digest.hex(),
        "items": items,
    }


def cmd_build(args: argparse.Namespace) -> int:
    _self_test_ed25519()
    seed = _load_seed(Path(args.key).expanduser())
    pk = ed25519_pubkey(seed)
    out_dir = Path(args.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    catalog_108 = json.loads(CATALOG_108_PATH.read_text(encoding="utf-8"))
    raster_mod = _load_rasterizer()

    target_specs = (
        COLLECTION_SPECS
        if args.all
        else [s for s in COLLECTION_SPECS if s["pack_id"] == args.pack or s["theme_id"] == args.pack]
    )
    if not target_specs:
        raise SystemExit(f"Unknown pack selector: {args.pack!r}")

    packs_meta: list[dict] = []
    seen_global_ids: set[str] = set()
    total_bytes = 0
    total_items = 0

    for spec in target_specs:
        items = [x for x in catalog_108 if x["theme_id"] == spec["theme_id"]]
        blob, entry = build_pack_bytes(spec, items, seed, raster_mod)
        parsed = validate_pack_bytes(blob, pubkey=pk)
        for it in parsed["items"]:
            if it["id"] in seen_global_ids:
                raise ValueError(f"Cross-pack duplicate item id: {it['id']}")
            seen_global_ids.add(it["id"])

        dest = out_dir / spec["filename"]
        dest.write_bytes(blob)
        packs_meta.append(entry)
        total_bytes += len(blob)
        total_items += len(items)
        print(
            f"[zpack] built {dest.name}: {len(items)} items, {len(blob)} B "
            f"(payload={entry['payload_bytes']} B, sha256={entry['sha256'][:16]}...)"
        )

    catalog_doc = {
        "schema_ver": ZPK_SCHEMA_VER,
        "key_id": "zonhand-pack-2026-v1",
        "pubkey_hex": pk.hex(),
        "total_packs": len(packs_meta),
        "total_items": total_items,
        "total_bytes": total_bytes,
        "packs": packs_meta,
    }
    catalog_path = out_dir / "catalog.json"
    catalog_path.write_text(json.dumps(catalog_doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"[zpack] wrote {catalog_path} ({total_packs_str(packs_meta)} total={total_bytes} B / {total_bytes / 1024:.2f} KiB)")
    return 0


def total_packs_str(packs: list[dict]) -> str:
    return f"{len(packs)} packs, {sum(p['item_count'] for p in packs)} items,"


def cmd_validate(args: argparse.Namespace) -> int:
    _self_test_ed25519()
    pk = None
    if args.pubkey:
        pk = bytes.fromhex(args.pubkey.strip())
    elif args.catalog and Path(args.catalog).is_file():
        pk = bytes.fromhex(json.loads(Path(args.catalog).read_text(encoding="utf-8"))["pubkey_hex"])
    elif DEFAULT_KEY_PATH.is_file():
        pk = ed25519_pubkey(_load_seed(DEFAULT_KEY_PATH))

    for p_str in args.files:
        p = Path(p_str)
        info = validate_pack_bytes(p.read_bytes(), pubkey=pk)
        print(
            f"[OK] {p.name}: pack_id={info['pack_id']} ns={info['ns']} ver={info['version']} "
            f"items={info['item_count']} sha256={info['sha256'][:16]}... sig={'VERIFIED' if pk else 'SKIPPED'}"
        )
    return 0


def cmd_inspect(args: argparse.Namespace) -> int:
    p = Path(args.file)
    info = validate_pack_bytes(p.read_bytes(), pubkey=None)
    print(json.dumps({k: v for k, v in info.items() if k != "items"}, ensure_ascii=False, indent=2))
    print(f"--- items ({len(info['items'])}) ---")
    for idx, it in enumerate(info["items"]):
        print(
            f"  [{idx:02d}] {it['id']} | rar={it['rarity']} | rule={it['unlock_rule']} "
            f"| rle={it['rle_len']}B@{it['rle_offset']} | {it['name_vi']}"
        )
    return 0


def cmd_sign(args: argparse.Namespace) -> int:
    _self_test_ed25519()
    seed = _load_seed(Path(args.key).expanduser())
    pk = ed25519_pubkey(seed)
    p = Path(args.file)
    raw = bytearray(p.read_bytes())
    info = validate_pack_bytes(bytes(raw), pubkey=None)
    flags = info["flags"] | ZPK_FLAG_SIGNED_ED25519
    struct.pack_into("<H", raw, 6, flags)
    digest = hashlib.sha256(bytes(raw[:176]) + bytes(raw[ZPK_HEADER_BYTES:])).digest()
    sig = ed25519_sign(seed, b"ZPK1-SIGN-V1" + digest)
    raw[176:208] = digest
    raw[208:272] = sig
    p.write_bytes(bytes(raw))
    validate_pack_bytes(bytes(raw), pubkey=pk)
    print(f"[zpack] signed {p.name} (pubkey={pk.hex()[:16]}..., sha256={digest.hex()[:16]}...)")
    return 0


def cmd_install(args: argparse.Namespace) -> int:
    src = Path(args.file)
    target_dir = Path(args.target)
    pk = bytes.fromhex(args.pubkey.strip()) if args.pubkey else None
    info = validate_pack_bytes(src.read_bytes(), pubkey=pk)
    packs_dir = target_dir / ".zonhand" / "packs"
    packs_dir.mkdir(parents=True, exist_ok=True)
    tmp = packs_dir / f".{info['pack_id']}.tmp"
    dest = packs_dir / f"{info['pack_id']}.zpk"
    shutil.copyfile(src, tmp)
    os.replace(tmp, dest)
    print(f"[zpack] installed {dest} ({info['item_count']} items)")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(prog="zpack.py", description="zOnhand Content Pack CLI")
    sub = ap.add_subparsers(dest="cmd", required=True)

    sp_kg = sub.add_parser("keygen", help="Generate Ed25519 signing seed outside repo")
    sp_kg.add_argument("--out", default=str(DEFAULT_KEY_PATH))
    sp_kg.add_argument("--force", action="store_true")
    sp_kg.set_defaults(func=cmd_keygen)

    sp_b = sub.add_parser("build", help="Compile SVG+catalog into signed .zpk packs")
    sp_b.add_argument("--all", action="store_true")
    sp_b.add_argument("--pack", default="")
    sp_b.add_argument("--out", default=str(DEFAULT_DIST_DIR))
    sp_b.add_argument("--key", default=str(DEFAULT_KEY_PATH))
    sp_b.set_defaults(func=cmd_build)

    for name in ("validate", "verify"):
        sp_v = sub.add_parser(name, help="Validate & verify .zpk structure, SHA-256, Ed25519")
        sp_v.add_argument("files", nargs="+")
        sp_v.add_argument("--pubkey", default="")
        sp_v.add_argument("--catalog", default=str(DEFAULT_DIST_DIR / "catalog.json"))
        sp_v.set_defaults(func=cmd_validate)

    sp_i = sub.add_parser("inspect", help="Inspect .zpk header and item table")
    sp_i.add_argument("file")
    sp_i.set_defaults(func=cmd_inspect)

    sp_s = sub.add_parser("sign", help="(Re)sign a .zpk pack with Ed25519")
    sp_s.add_argument("file")
    sp_s.add_argument("--key", default=str(DEFAULT_KEY_PATH))
    sp_s.set_defaults(func=cmd_sign)

    sp_inst = sub.add_parser("install", help="Validate & install .zpk into simulated SD/.zonhand/packs")
    sp_inst.add_argument("file")
    sp_inst.add_argument("--target", required=True, help="SD mount root (writes to <target>/.zonhand/packs/)")
    sp_inst.add_argument("--pubkey", default="")
    sp_inst.set_defaults(func=cmd_install)

    args = ap.parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
