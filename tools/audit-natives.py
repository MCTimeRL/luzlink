#!/usr/bin/env python3
"""LuzLink static + disassembly native auditor (S12.10 / OV-14 / OV-17).

Scans all plugin/*.cpp and plugin/*.h files, extracts every GTA VI native call
(NAMESPACE::FUNC, lh::invoke<...>(...), and nativeExists(...)), validates
against the GTA VI 1.0.2.1 blacklist (docs/richtlinien.md §4), cross-checks
against ../luzhook/src/native_table.inc and ../luzhook/sdk/inc/natives.h, and
runs an in-process Capstone x86-64 disassembly audit (depth 2 + tail calls)
using ../luzhook/tools/native_handler.py on game_scarlett_master.exe.

Usage:
    python -I tools/audit-natives.py
    python -I tools/audit-natives.py --risky
    python -I tools/audit-natives.py --dump 0x44C7D18B3358FD04
    python -I tools/audit-natives.py --json build/hardening/native-audit.json
"""

from __future__ import annotations

import argparse
import collections
import json
import pathlib
import re
import sys
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Set, Tuple

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGIN_DIR = ROOT / "plugin"
DEFAULT_LUZHOOK = ROOT.parent / "luzhook"
DEFAULT_EXE = ROOT.parent.parent / "game" / "game_scarlett_master.exe"

# ---------------------------------------------------------------------------
# GTA VI 1.0.2.1 Blacklist (docs/richtlinien.md §4 & native-quellen.md §2.A)
# ---------------------------------------------------------------------------

BLACKLIST_NAMES: Dict[str, str] = {
    "_GET_VEHICLE_STEERING_ANGLE": "OV-14: unguarded NULL deref after 0x04EC2D10 -> spinlock [0x0AAD44E0] leak + 30.8s watchdog crash",
    "CLEAR_PED_LAST_DAMAGE_BONE": "OV-14: wrong alias in 1.0.2.1 (= _CLEAR_PED_PATH_PROFILE_OVERRIDE)",
    "_IS_PED_CURRENT_WEAPON_SILENCED": "OV-14: wrong alias in 1.0.2.1 (= _IS_PED_CURRENT_WEAPON_HOLSTERED)",
    "IS_THIS_MODEL_A_CAR": "richtlinien §4: wrong alias in 1.0.2.1 (= _IS_THIS_MODEL_A_BUS)",
    "GET_VEHICLE_COLOURS": "richtlinien §4: wrong alias (= _GET_VEHICLE_DIMENSIONS, stack smasher!)",
    "GET_NUMBER_OF_VEHICLE_COLOURS": "richtlinien §4: forbidden GTA V colour native",
    "SET_VEHICLE_LIVERY": "richtlinien §4: forbidden GTA V livery native (use mod items)",
    "SET_VEHICLE_EXTRA": "richtlinien §4: forbidden GTA V extra native",
    "_IS_DIRTY": "richtlinien §4: forbidden surface native",
    "_IS_COVERED_IN_BLOOD": "richtlinien §4: forbidden surface native",
    "_IS_BLOODY": "richtlinien §4: forbidden surface native",
    "_FORCE_SPAWN_PERSCHAR_ASYNC": "richtlinien §4: 0-delegate crash at 0x50008 (T30)",
    "VI_REQUEST_PED_OUTFIT_ASYNC": "richtlinien §4: async delegate crash risk",
    "_SET_PERSCHAR_OUTFIT": "richtlinien §4: mutates story PERSCHAR directly",
    "_SET_ACTIVE_PERSCHAR_OUTFIT_HASH": "richtlinien §4: mutates story PERSCHAR directly",
    "_BLIP_SET_TEXT": "richtlinien §4: requires RAGE managed string, C-string crashes",
    "_GET_DOOR_FROM_HASH": "native-quellen §2.A: bulk loop lock-fault risk",
    "_GET_OBJECT_FROM_DOOR_HASH": "native-quellen §2.A: bulk loop lock-fault risk",
    "SET_VEHICLE_STEER_BIAS": "S12.10: unguarded 0x04EC2D10 NULL deref under [0x0AAD44E0] spinlock (steering disabled)",
    "_GET_DOOR_FROM_ENTITY": "S12.10: unguarded 0x135EE10 NULL deref under [0x0AAD44E0] spinlock (use ecs::getDoorFromEntitySafe)",
    "GET_VEHICLE_DIRT_LEVEL": "S12.10: unguarded 0x4EC8C40 NULL deref under [0x0AAD44E0] spinlock (use ecs::readVehicleDirtLevelSafe)",
    "_GET_CURRENT_VEHICLE_ITEM": "S12.10: unguarded 0x4E68150 NULL deref under [0x0AAD44E0] spinlock (use ecs::readCurrentVehicleItemSafe)",
    "_IS_PED_A_COP": "S12.10: unguarded 0x4E59150 NULL deref under [0x0AAD44E0] spinlock (use ecs::isPedACopSafe)",
    "IS_PED_DUCKING": "1.0.2.1 audit: wrong alias (= _IS_PED_EFFECT_ACTIVE, reads ped effect table)",
}

BLACKLIST_HASHES: Dict[int, str] = {
    0x44C7D18B3358FD04: "OV-14: _GET_VEHICLE_STEERING_ANGLE -> spinlock [0x0AAD44E0] leak + 30.8s watchdog crash",
    0x1611B03C7B2551EE: "S12.10: SET_VEHICLE_STEER_BIAS -> unguarded 0x04EC2D10 spinlock leak risk",
    0x00D31BCE46639701: "S12.10: _GET_DOOR_FROM_ENTITY -> unguarded 0x135EE10 spinlock leak risk (use ecs::getDoorFromEntitySafe)",
    0x08DEC77710F86AAA: "S12.10: GET_VEHICLE_DIRT_LEVEL -> unguarded 0x4EC8C40 spinlock leak risk (use ecs::readVehicleDirtLevelSafe)",
    0xDE8970004F3DF5DE: "S12.10: _GET_CURRENT_VEHICLE_ITEM -> unguarded 0x4E68150 spinlock leak risk (use ecs::readCurrentVehicleItemSafe)",
    0xCC532654BF7AE433: "S12.10: _IS_PED_A_COP -> unguarded 0x4E59150 spinlock leak risk (use ecs::isPedACopSafe)",
    0x26C0AF4224E79DC5: "S12.10: phantom non-existent _IS_LAW_ENFORCEMENT_VEHICLE hash (use 0x1A222320871FDED3)",
    0x064415A6A2C000A3: "S12.10: phantom non-existent _IS_PED_A_COP hash (use ecs::isPedACopSafe)",
    0x3CDC5451252F7504: "native-quellen §2.A: misnamed SET_PLAYER_INVINCIBLE (= SET_POLICE_IGNORE_PLAYER)",
    0x2142081B5B71B7FE: "native-quellen §2.A: misnamed FREEZE_ENTITY_POSITION (= _SET_CARRIABLE_PICKUP_LIGHT)",
    0x011502588BA7C4E6: "native-quellen §2.A: misnamed GET_PED_IN_VEHICLE_SEAT (= GET_LAST_PED_IN_VEHICLE_SEAT)",
    0xB24186B0315E971B: "native-quellen §2.A: misnamed IS_VEHICLE_SEAT_FREE (use 0x355B131B1FAD3E4E)",
    0x8D3BF9249A7145EE: "native-quellen §2.A: misnamed HAS_MODEL_LOADED (use 0x622A2E49ED7C4747)",
    0x4A3A181499F79EF6: "1.0.2.1 audit: misnamed IS_PED_DUCKING (= _IS_PED_EFFECT_ACTIVE)",
}

# Natives that MUST receive full 64-bit model / IPL / door hashes (never truncated to 32-bit Hash).
REQUIRE_U64_ARG0: Set[str] = {
    "IS_MODEL_VALID",
    "IS_MODEL_IN_CDIMAGE",
    "REQUEST_MODEL",
    "HAS_MODEL_LOADED",
    "SET_MODEL_AS_NO_LONGER_NEEDED",
    "IS_IPL_ACTIVE_HASH",
    "REQUEST_IPL_HASH",
    "REMOVE_IPL_HASH",
}

# Spinlock / helper RVAs in GTA VI 1.0.2.1 (build 1794606036).
RVA_SPINLOCK_ACQUIRE = 0x4B40
RVA_SPINLOCK_RELEASE = 0x4D9DAB0
RVA_SPINLOCK_GLOBAL = 0x0AAD44E0
RVA_ENTITY_RESOLVE = 0x00D35050
RVA_ECS_VEHICLE_COMP = 0x04EC2D10


@dataclass
class NativeMeta:
    hash_id: int
    canonical: str
    namespace: str
    params_sig: str
    ret_sig: str
    confidence: str
    aliases: List[str] = field(default_factory=list)
    cpp_params: str = ""
    cpp_ret: str = ""
    rva: int = 0


@dataclass
class CallSite:
    file: str
    line: int
    expr: str
    kind: str  # "wrapper", "invoke", "exists"
    name_used: str
    namespace_used: str
    hash_id: Optional[int]
    raw_line: str


@dataclass
class DisasmFindings:
    rva: int = 0
    locks_spinlock: bool = False
    releases_spinlock: bool = False
    calls_entity_resolve: bool = False
    calls_ecs_comp: bool = False
    unguarded_derefs: List[str] = field(default_factory=list)
    aligned_simd_writes: List[str] = field(default_factory=list)
    multicell_ret_writes: List[str] = field(default_factory=list)
    u64_arg_reads: List[int] = field(default_factory=list)
    managed_array_hints: List[str] = field(default_factory=list)
    this_frame_globals: List[str] = field(default_factory=list)
    callee_count: int = 0
    error: str = ""


# ---------------------------------------------------------------------------
# Parse LuzHook native_table.inc + natives.h
# ---------------------------------------------------------------------------

def load_native_db(luzhook_dir: pathlib.Path) -> Tuple[
    Dict[int, NativeMeta],
    Dict[Tuple[str, str], int],
    Dict[str, int],
    Set[str],
]:
    inc_path = luzhook_dir / "src" / "native_table.inc"
    hdr_path = luzhook_dir / "sdk" / "inc" / "natives.h"
    json_path = luzhook_dir / "data" / "natives-1794606036.json"

    by_hash: Dict[int, NativeMeta] = {}
    by_ns_name: Dict[Tuple[str, str], int] = {}
    by_name: Dict[str, int] = {}
    namespaces: Set[str] = set()

    # 1. Parse native_table.inc: {0x...ull, "NAME", "sig", "ret", "conf"},
    re_inc = re.compile(
        r'\{0x([0-9A-Fa-f]+)ull,\s*"([^"]+)",\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)"\}'
    )
    for line in inc_path.read_text(encoding="utf-8").splitlines():
        m = re_inc.search(line)
        if not m:
            continue
        h = int(m.group(1), 16)
        name, psig, rsig, conf = m.group(2), m.group(3), m.group(4), m.group(5)
        if h not in by_hash:
            by_hash[h] = NativeMeta(
                hash_id=h, canonical=name, namespace="", params_sig=psig, ret_sig=rsig, confidence=conf
            )
        else:
            if not conf.startswith("alias of "):
                by_hash[h].canonical = name
                by_hash[h].confidence = conf
            if name != by_hash[h].canonical and name not in by_hash[h].aliases:
                by_hash[h].aliases.append(name)
        by_name.setdefault(name, h)

    # 2. Parse natives.h for exact namespace::name -> hash and C++ parameter types.
    cur_ns = ""
    re_ns = re.compile(r"^namespace\s+([A-Z0-9_]+)\s*\{")
    re_invoke = re.compile(
        r"static\s+inline\s+([A-Za-z0-9_:* ]+?)\s+([A-Za-z0-9_]+)\(([^)]*)\)\s*\{[^}]*lh::invoke<[^>]+>\(0x([0-9A-Fa-f]+)ull"
    )
    re_alias = re.compile(
        r"static\s+inline\s+([A-Za-z0-9_:* ]+?)\s+([A-Za-z0-9_]+)\(([^)]*)\)\s*\{\s*(?:return\s+)?([A-Za-z0-9_]+)\("
    )
    alias_pending: List[Tuple[str, str, str, str, str]] = []
    for line in hdr_path.read_text(encoding="utf-8").splitlines():
        m_ns = re_ns.match(line)
        if m_ns:
            cur_ns = m_ns.group(1)
            namespaces.add(cur_ns)
            continue
        if line.startswith("}"):
            cur_ns = ""
            continue
        if not cur_ns:
            continue
        m_inv = re_invoke.search(line)
        if m_inv:
            ret_t, fname, params, hex_h = m_inv.group(1).strip(), m_inv.group(2), m_inv.group(3).strip(), m_inv.group(4)
            h = int(hex_h, 16)
            by_ns_name[(cur_ns, fname)] = h
            by_name[fname] = h
            meta = by_hash.get(h)
            if meta is None:
                meta = NativeMeta(h, fname, cur_ns, "", "", "unknown")
                by_hash[h] = meta
            meta.namespace = cur_ns
            meta.cpp_params = params
            meta.cpp_ret = ret_t
            continue
        m_al = re_alias.search(line)
        if m_al:
            alias_pending.append((cur_ns, m_al.group(2), m_al.group(4), m_al.group(3).strip(), m_al.group(1).strip()))

    for ns, alias_name, target_name, _params, _ret in alias_pending:
        h = by_ns_name.get((ns, target_name)) or by_name.get(target_name)
        if h is not None:
            by_ns_name[(ns, alias_name)] = h
            by_name.setdefault(alias_name, h)
            if h in by_hash and alias_name not in by_hash[h].aliases and alias_name != by_hash[h].canonical:
                by_hash[h].aliases.append(alias_name)

    # 3. Enrich with RVA from data/natives-1794606036.json.
    if json_path.exists():
        raw = json.loads(json_path.read_text(encoding="utf-8")).get("natives", {})
        items = raw.items() if isinstance(raw, dict) else raw
        for _n, v in items:
            h = int(v["id"], 16)
            rva = int(v["rva"], 16) if v.get("rva") else 0
            if h in by_hash:
                by_hash[h].rva = rva

    # Populate hash blacklist from named blacklist entries too.
    for bname, reason in BLACKLIST_NAMES.items():
        if bname in by_name:
            # Note: only add hash if it isn't a harmless alias whose canonical name is safe!
            # For CLEAR_PED_LAST_DAMAGE_BONE / _IS_PED_CURRENT_WEAPON_SILENCED / IS_THIS_MODEL_A_CAR,
            # the underlying hash belongs to a DIFFERENT real native; block by name strictly, and
            # block by hash only for genuinely crashing/wrong-ABI hashes.
            if bname in ("_GET_VEHICLE_STEERING_ANGLE", "GET_VEHICLE_COLOURS", "_FORCE_SPAWN_PERSCHAR_ASYNC",
                         "VI_REQUEST_PED_OUTFIT_ASYNC", "_SET_PERSCHAR_OUTFIT", "_SET_ACTIVE_PERSCHAR_OUTFIT_HASH"):
                BLACKLIST_HASHES.setdefault(by_name[bname], reason)

    return by_hash, by_ns_name, by_name, namespaces


# ---------------------------------------------------------------------------
# C++ source scanner (strips comments and string literals cleanly)
# ---------------------------------------------------------------------------

def strip_comments_and_strings(src: str) -> str:
    """Replace comments and string/char literals with spaces, preserving newlines."""
    out: List[str] = []
    i = 0
    n = len(src)
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            out.append("  ")
            i += 2
            while i < n and src[i] != "\n":
                out.append(" ")
                i += 1
        elif c == "/" and nxt == "*":
            out.append("  ")
            i += 2
            while i < n:
                if src[i] == "*" and i + 1 < n and src[i + 1] == "/":
                    out.append("  ")
                    i += 2
                    break
                out.append("\n" if src[i] == "\n" else " ")
                i += 1
        elif c in ('"', "'"):
            q = c
            out.append(" ")
            i += 1
            while i < n:
                if src[i] == "\\" and i + 1 < n:
                    out.append("\n" if src[i + 1] == "\n" else "  ")
                    i += 2
                    continue
                ch = src[i]
                out.append("\n" if ch == "\n" else " ")
                i += 1
                if ch == q:
                    break
        else:
            out.append(c)
            i += 1
    return "".join(out)


def scan_plugin_sources(
    plugin_dir: pathlib.Path,
    namespaces: Set[str],
    by_ns_name: Dict[Tuple[str, str], int],
    by_name: Dict[str, int],
) -> Tuple[List[CallSite], List[str]]:
    calls: List[CallSite] = []
    abi_warnings: List[str] = []

    re_const = re.compile(r"\b(?:constexpr\s+)?uint64_t\s+([A-Za-z_][A-Za-z0-9_]*)\s*=\s*0x([0-9A-Fa-f]+)[uU]*[lL]*\s*;")
    re_ns_call = re.compile(r"\b([A-Z][A-Z0-9_]+)::([A-Za-z_][A-Za-z0-9_]*)\s*\(")
    re_invoke = re.compile(r"\blh::invoke\s*<([^>]+)>\s*\(\s*(0x[0-9A-Fa-f]+[uUlL]*|[A-Za-z_][A-Za-z0-9_]*)")
    re_exists = re.compile(r"\bnativeExists\s*\(\s*(0x[0-9A-Fa-f]+[uUlL]*|[A-Za-z_][A-Za-z0-9_]*)\s*\)")

    files = sorted(list(plugin_dir.glob("*.cpp")) + list(plugin_dir.glob("*.h")))
    for path in files:
        raw_text = path.read_text(encoding="utf-8", errors="replace")
        raw_lines = raw_text.splitlines()
        clean_text = strip_comments_and_strings(raw_text)
        clean_lines = clean_text.splitlines()
        rel = path.relative_to(ROOT).as_posix()

        # Gather local uint64_t hash constants in this file.
        consts: Dict[str, int] = {}
        for m in re_const.finditer(clean_text):
            consts[m.group(1)] = int(m.group(2), 16)

        for lineno, line in enumerate(clean_lines, 1):
            raw_line = raw_lines[lineno - 1].strip() if lineno - 1 < len(raw_lines) else ""

            # 1. NAMESPACE::FUNC(...)
            for m in re_ns_call.finditer(line):
                ns, fn = m.group(1), m.group(2)
                if ns not in namespaces:
                    continue
                h = by_ns_name.get((ns, fn)) or by_name.get(fn)
                calls.append(CallSite(rel, lineno, f"{ns}::{fn}", "wrapper", fn, ns, h, raw_line))

                # Source ABI check: 64-bit model/IPL wrapper called directly instead of lh::invoke(..., uint64_t)
                if fn in REQUIRE_U64_ARG0 or fn == "GET_CLOSEST_OBJECT_OF_TYPE":
                    abi_warnings.append(
                        f"{rel}:{lineno}: {ns}::{fn} has unsafe natives.h ABI (32-bit Hash / Entity arg) — use lh::invoke!"
                    )

                # Source ABI check: START_SCRIPT_FIRE arg 3 must be 0
                if fn == "START_SCRIPT_FIRE":
                    args_str = line[m.end():]
                    parts = [p.strip() for p in args_str.split(")")[0].split(",")]
                    if len(parts) >= 3 and parts[2] not in ("0", "FALSE", "false", "0u", "0ull"):
                        abi_warnings.append(
                            f"{rel}:{lineno}: START_SCRIPT_FIRE arg 3 is '{parts[2]}' (must be 0; managed pointer crash)"
                        )

            # 2. lh::invoke<T>(hash_or_const, ...)
            for m in re_invoke.finditer(line):
                token = m.group(2)
                h: Optional[int] = None
                if token.lower().startswith("0x"):
                    h = int(re.sub(r"[uUlL]+$", "", token), 16)
                elif token in consts:
                    h = consts[token]
                calls.append(CallSite(rel, lineno, f"lh::invoke<{m.group(1).strip()}>({token})", "invoke", token, "", h, raw_line))

            # 3. nativeExists(hash_or_const)
            for m in re_exists.finditer(line):
                token = m.group(1)
                h = None
                if token.lower().startswith("0x"):
                    h = int(re.sub(r"[uUlL]+$", "", token), 16)
                elif token in consts:
                    h = consts[token]
                calls.append(CallSite(rel, lineno, f"nativeExists({token})", "exists", token, "", h, raw_line))

        # Check pointer outputs passed via reinterpret_cast<uint64_t>(&var) or reinterpret_cast<Any>(&var)
        # Ensure local variable declarations use alignas(16) or are Entity (16-byte struct) or array >= 16 B.
        re_ptr_arg = re.compile(r"reinterpret_cast<\s*(?:uint64_t|Any|uintptr_t)\s*>\s*\(\s*&([A-Za-z_][A-Za-z0-9_]*)\s*\)")
        for lineno, line in enumerate(clean_lines, 1):
            for m in re_ptr_arg.finditer(line):
                var = m.group(1)
                # Look back up to 20 lines for declaration of `var`
                ctx = "\n".join(clean_lines[max(0, lineno - 21):lineno])
                has_align16 = bool(
                    re.search(rf"alignas\s*\(\s*16\s*\)[^;\n]*\b{re.escape(var)}\b", ctx)
                    or re.search(rf"struct\s+alignas\s*\(\s*16\s*\)[^{{]*\{{[^}}]*\}}\s*{re.escape(var)}\b", ctx, re.S)
                )
                is_entity = bool(re.search(rf"\b(?:Entity|Ped|Vehicle|Object|Vector3|Vec3)\s+{re.escape(var)}\b", ctx))
                is_member = var.endswith("_") or f".{var}" in line
                if not has_align16 and not is_entity and not is_member:
                    abi_warnings.append(
                        f"{rel}:{lineno}: pointer output '&{var}' without alignas(16) (check vmovaps/16B write safety)"
                    )

    return calls, abi_warnings


# ---------------------------------------------------------------------------
# Confidence classification
# ---------------------------------------------------------------------------

def is_corroborated_or_better(conf: str) -> bool:
    if not conf:
        return False
    c = conf.lower()
    if c == "corroborated":
        return True
    if c.startswith("verified"):
        return True
    if c in ("rage.tools hash-proven", "hash-proven"):
        return True
    return False


# ---------------------------------------------------------------------------
# In-process x86-64 Disassembly Analyzer (reusing luzhook/tools/native_handler.py)
# ---------------------------------------------------------------------------

def analyze_handler_disasm(game, rva: int, max_depth: int = 2) -> DisasmFindings:
    import capstone

    f = DisasmFindings(rva=rva)
    if not rva:
        f.error = "no RVA"
        return f

    visited: Set[Tuple[int, int]] = set()
    SKIP_HELPERS = {
        RVA_SPINLOCK_ACQUIRE,
        RVA_SPINLOCK_RELEASE,
    }

    def disasm_func(addr: int, limit: int) -> List:
        """Disassemble a function linearly (stopping after ret/int3 only once past branch targets, up to limit)."""
        raw = game.bytes_at(addr, limit * 15)
        insns = []
        max_branch = addr
        for ins in game.cs.disasm(raw, addr):
            insns.append(ins)
            if ins.mnemonic == "int3":
                break
            # Track forward local jumps inside this function so early-return blocks don't truncate disassembly.
            if ins.mnemonic.startswith("j") and ins.operands and ins.operands[0].type == capstone.x86.X86_OP_IMM:
                tgt = ins.operands[0].imm
                if addr < tgt < addr + 0x1200:
                    if tgt > max_branch:
                        max_branch = tgt
            if ins.mnemonic == "ret" and ins.address >= max_branch:
                break
            if ins.mnemonic == "jmp" and len(insns) == 1:
                t = game.target(ins)
                if t is not None and game.text_lo <= t < game.text_hi:
                    return disasm_func(t, limit)
            if len(insns) >= limit:
                break
        return insns

    def inspect(addr: int, depth: int, in_spinlock: bool) -> None:
        key = (addr, depth)
        if key in visited:
            return
        visited.add(key)

        limit = 160 if depth == 0 else (90 if depth == 1 else 50)
        insns = disasm_func(addr, limit)
        held_lock = in_spinlock

        # Track whether `rax` currently holds an UNCHECKED return pointer from a call.
        rax_unchecked_from: Optional[Tuple[int, int]] = None  # (call_site_addr, callee_rva)
        reg_aliases: Dict[str, Tuple[int, int]] = {}  # reg -> same unchecked origin

        for idx, ins in enumerate(insns):
            mnem = ins.mnemonic
            ops = ins.op_str
            rip_tgt = game.rip_ref(ins)
            tgt = game.target(ins)

            # Spinlock tracking
            if rip_tgt == RVA_SPINLOCK_GLOBAL:
                held_lock = True
                f.locks_spinlock = True
            if mnem == "call" and tgt == RVA_SPINLOCK_ACQUIRE:
                held_lock = True
                f.locks_spinlock = True
                rax_unchecked_from = None
                reg_aliases.clear()
                continue
            if mnem in ("call", "jmp") and tgt == RVA_SPINLOCK_RELEASE:
                f.releases_spinlock = True
                held_lock = False
                rax_unchecked_from = None
                reg_aliases.clear()
                continue
            if mnem == "call" and tgt == RVA_ENTITY_RESOLVE:
                f.calls_entity_resolve = True
            if mnem == "call" and tgt == RVA_ECS_VEHICLE_COMP:
                f.calls_ecs_comp = True

            # *_THIS_FRAME RIP global writes
            if rip_tgt is not None and rip_tgt != RVA_SPINLOCK_GLOBAL and mnem.startswith(("mov", "vmov", "or", "and", "add")):
                if ops.startswith(("dword ptr [rip", "qword ptr [rip", "byte ptr [rip", "xmmword ptr [rip")):
                    gstr = f"0x{rip_tgt:X} ({mnem} {ops})"
                    if gstr not in f.this_frame_globals and len(f.this_frame_globals) < 6:
                        f.this_frame_globals.append(gstr)

            # Aligned 16-byte SIMD writes to non-stack pointers (vmovaps / movaps)
            if mnem in ("vmovaps", "movaps") and "ptr [" in ops:
                dst = ops.split(",")[0]
                if "ptr [" in dst and "rsp" not in dst and "rbp" not in dst and "rip" not in dst:
                    hint = f"0x{ins.address:X}: {mnem} {ops}"
                    if hint not in f.aligned_simd_writes:
                        f.aligned_simd_writes.append(hint)

            # Return-buffer multi-cell writes at depth 0 (ctx+8 is return ptr; usually loaded into rax/rdx)
            if depth == 0 and mnem in ("vmovups", "vmovaps", "movups", "movaps") and "ptr [" in ops:
                dst = ops.split(",")[0]
                if "ptr [" in dst and "rsp" not in dst and "rbp" not in dst:
                    # Check if previous 3 instructions loaded `[rsi + 8]` or `[rbx + 8]` (return ptr)
                    prev = " | ".join(f"{x.mnemonic} {x.op_str}" for x in insns[max(0, idx - 4):idx])
                    if "+ 8]" in prev:
                        hint = f"0x{ins.address:X}: {mnem} {ops}"
                        if hint not in f.multicell_ret_writes:
                            f.multicell_ret_writes.append(hint)

            # 64-bit arg reads at depth 0: Native args are at [args_ptr + 8*i]
            if depth == 0 and mnem == "mov" and "qword ptr [" in ops:
                m_arg = re.search(r"qword ptr \[(?:rax|rcx|rdx|r8|r9|r10|r11)(?:\s*\+\s*0x([0-9a-f]+)|\s*\+\s*(\d+))?\]", ops)
                if m_arg:
                    off = int(m_arg.group(1), 16) if m_arg.group(1) else (int(m_arg.group(2)) if m_arg.group(2) else 0)
                    if off % 8 == 0 and off <= 0x80:
                        prev = " | ".join(f"{x.mnemonic} {x.op_str}" for x in insns[max(0, idx - 3):idx])
                        if "qword ptr [rsi]" in prev or "qword ptr [rbx]" in prev or "qword ptr [rcx]" in prev:
                            slot = off // 8
                            if slot not in f.u64_arg_reads:
                                f.u64_arg_reads.append(slot)

            # Managed array/string hints (+0x28 inline data or +0x10 stride alongside +0x08 count)
            if "+ 0x28]" in ops and any("+ 8]" in x.op_str or "+ 0x10]" in x.op_str for x in insns[max(0, idx - 8):min(len(insns), idx + 8)]):
                hint = f"0x{ins.address:X}: {mnem} {ops}"
                if hint not in f.managed_array_hints and len(f.managed_array_hints) < 4:
                    f.managed_array_hints.append(hint)

            # NULL-check tracking for return pointers in rax
            if mnem in ("test", "cmp", "or") and (
                ops.startswith("rax, rax") or ops.startswith("rax, 0")
                or any(ops.startswith(f"{r}, {r}") or ops.startswith(f"{r}, 0") for r in list(reg_aliases.keys()))
            ):
                if ops.startswith("rax"):
                    rax_unchecked_from = None
                    reg_aliases.clear()
                else:
                    rname = ops.split(",")[0].strip()
                    reg_aliases.pop(rname, None)
                    if not reg_aliases:
                        rax_unchecked_from = None
                continue

            # Check if an unchecked rax (or alias) is dereferenced right now!
            if held_lock and (rax_unchecked_from is not None or reg_aliases):
                # Memory operand dereferencing rax or an alias register
                mem_regs = re.findall(r"\[([a-z0-9]+)", ops)
                if mnem != "lea":
                    for mr in mem_regs:
                        origin = rax_unchecked_from if mr == "rax" else reg_aliases.get(mr)
                        if origin is not None:
                            csite, callee = origin
                            msg = (
                                f"d{depth} 0x{ins.address:X}: unguarded deref [{mr}...] "
                                f"after call 0x{callee:X} @ 0x{csite:X} ({mnem} {ops})"
                            )
                            if msg not in f.unguarded_derefs and len(f.unguarded_derefs) < 8:
                                f.unguarded_derefs.append(msg)
                            # Clear so we don't spam every subsequent field read on the same pointer
                            if mr == "rax":
                                rax_unchecked_from = None
                            reg_aliases.pop(mr, None)

                # Track `mov rXX, rax` aliasing (like `04AAA774 mov rcx, rax; jmp 0x54943e0`!)
                if mnem == "mov" and "," in ops:
                    dst, src = [p.strip() for p in ops.split(",", 1)]
                    if src == "rax" and rax_unchecked_from is not None and "[" not in dst:
                        reg_aliases[dst] = rax_unchecked_from
                    elif src in reg_aliases and "[" not in dst:
                        reg_aliases[dst] = reg_aliases[src]
                    elif dst == "rax" and "rax" not in src:
                        rax_unchecked_from = None
                    elif dst in reg_aliases:
                        reg_aliases.pop(dst, None)

            # Follow direct calls and tail-call jmps (outside current function body)
            is_tail_jmp = (
                mnem == "jmp"
                and tgt is not None
                and game.text_lo <= tgt < game.text_hi
                and (tgt < addr or tgt > addr + 0x1200)
                and tgt != RVA_SPINLOCK_RELEASE
            )
            if (mnem == "call" or is_tail_jmp) and tgt is not None and game.text_lo <= tgt < game.text_hi:
                # If tail-calling with unchecked rcx from previous call (exact OV-14 pattern!)
                if is_tail_jmp and held_lock and "rcx" in reg_aliases:
                    csite, callee = reg_aliases["rcx"]
                    # Check if target dereferences rcx immediately without test rcx, rcx
                    sub = disasm_func(tgt, 24)
                    guards_rcx = False
                    derefs_rcx = False
                    for si in sub[:12]:
                        if si.mnemonic in ("test", "cmp") and (
                            si.op_str.startswith("rcx, rcx") or si.op_str.startswith("rcx, 0")
                        ):
                            guards_rcx = True
                            break
                        if si.mnemonic != "lea" and "[rcx" in si.op_str:
                            derefs_rcx = True
                            break
                        if si.mnemonic == "mov" and si.op_str.startswith("rcx,") and "rcx" not in si.op_str.split(",")[1]:
                            break
                    if derefs_rcx and not guards_rcx:
                        msg = (
                            f"d{depth} 0x{ins.address:X}: TAIL-JMP 0x{tgt:X} derefs unguarded rcx "
                            f"from call 0x{callee:X} @ 0x{csite:X} (OV-14 pattern!)"
                        )
                        if msg not in f.unguarded_derefs:
                            f.unguarded_derefs.append(msg)

                if tgt not in SKIP_HELPERS:
                    f.callee_count += 1
                    # Recurse into helper if within depth budget
                    if depth < max_depth:
                        inspect(tgt, depth + 1, held_lock)
                    # After a call returns, rax may be a nullable pointer if callee returned a pointer.
                    if mnem == "call":
                        rax_unchecked_from = (ins.address, tgt)
                        reg_aliases.clear()
                continue

            # Branches / returns reset linear taint conservatively
            if mnem in ("ret", "jmp") or (mnem.startswith("j") and mnem != "jmp"):
                # Don't wipe on conditional jump if we just saw test/cmp (already handled);
                # on unconditional jmp or ret clear state.
                if mnem in ("ret", "jmp"):
                    rax_unchecked_from = None
                    reg_aliases.clear()

    inspect(rva, 0, False)
    return f


# ---------------------------------------------------------------------------
# Main CLI
# ---------------------------------------------------------------------------

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--luzhook", type=pathlib.Path, default=DEFAULT_LUZHOOK)
    ap.add_argument("--exe", type=pathlib.Path, default=DEFAULT_EXE)
    ap.add_argument("--no-disasm", action="store_true", help="Skip Capstone PE disassembly")
    ap.add_argument("--depth", type=int, default=2, help="Disassembly call depth (default: 2)")
    ap.add_argument("--risky", action="store_true", help="Print detailed table of all < corroborated natives")
    ap.add_argument("--all", action="store_true", help="Print all used natives")
    ap.add_argument("--dump", help="Dump full depth-2 disassembly for one native name or 0xHASH")
    ap.add_argument("--json", type=pathlib.Path, help="Write full audit report as JSON")
    ap.add_argument("--strict-abi", action="store_true", help="Fail exit code on source ABI warnings too")
    args = ap.parse_args()

    by_hash, by_ns_name, by_name, namespaces = load_native_db(args.luzhook)

    # Load native_handler.py Game class if executable exists
    game = None
    if not args.no_disasm and args.exe.exists():
        sys.path.insert(0, str(args.luzhook / "tools"))
        import native_handler  # type: ignore

        game = native_handler.Game(str(args.exe))

    if args.dump:
        if game is None:
            sys.exit(f"Cannot disassemble: executable not found at {args.exe}")
        label, rva = game.find(args.dump)
        v = game.natives.get(label)
        if v:
            print(f"{label}  id {v['id']}  {v['namespace']}  handler {rva:08X}  args {v['args']} {v.get('params')}  ret {v.get('ret')}  {v['confidence']}")
        game.show(rva, 160, args.depth)
        return 0

    calls, abi_warnings = scan_plugin_sources(PLUGIN_DIR, namespaces, by_ns_name, by_name)

    # Aggregate unique invoked natives vs exists-only hashes
    invoked_by_hash: Dict[int, List[CallSite]] = collections.defaultdict(list)
    exists_only: Dict[int, List[CallSite]] = collections.defaultdict(list)
    unresolved: List[CallSite] = []
    blacklist_hits: List[str] = []

    for c in calls:
        if c.kind != "exists":
            if c.name_used in BLACKLIST_NAMES:
                blacklist_hits.append(f"{c.file}:{c.line}: {c.expr} — {BLACKLIST_NAMES[c.name_used]}")
            if c.hash_id is not None and c.hash_id in BLACKLIST_HASHES:
                blacklist_hits.append(f"{c.file}:{c.line}: {c.expr} (0x{c.hash_id:016X}) — {BLACKLIST_HASHES[c.hash_id]}")
        if c.hash_id is None:
            unresolved.append(c)
        elif c.kind == "exists":
            exists_only[c.hash_id].append(c)
        else:
            invoked_by_hash[c.hash_id].append(c)

    # Separate corroborated+ vs < corroborated
    risky_hashes: List[int] = []
    safe_conf_hashes: List[int] = []
    this_frame_hashes: List[int] = []

    for h in sorted(invoked_by_hash.keys()):
        meta = by_hash.get(h)
        conf = meta.confidence if meta else "UNKNOWN"
        cname = meta.canonical if meta else f"0x{h:016X}"
        if "THIS_FRAME" in cname:
            this_frame_hashes.append(h)
        if is_corroborated_or_better(conf):
            safe_conf_hashes.append(h)
        else:
            risky_hashes.append(h)

    # Run disassembly audit across ALL invoked hashes
    disasm_map: Dict[int, DisasmFindings] = {}
    if game is not None:
        for h in sorted(invoked_by_hash.keys()):
            meta = by_hash.get(h)
            rva = meta.rva if meta else 0
            if not rva:
                # Try lookup by hex in native_handler
                for _n, v in game.natives.items():
                    if int(v["id"], 16) == h and v.get("rva"):
                        rva = int(v["rva"], 16)
                        break
            disasm_map[h] = analyze_handler_disasm(game, rva, max_depth=args.depth)

    # Optional YSC 1.0.2.1 confirmed list cross-check (docs/research/ysc-confirmed-natives-1.0.2.1.json)
    ysc_path = ROOT / "docs" / "research" / "ysc-confirmed-natives-1.0.2.1.json"
    ysc_unconfirmed: List[int] = []
    ysc_confirmed_hashes: Set[int] = set()
    if ysc_path.exists():
        ysc_raw = json.loads(ysc_path.read_text(encoding="utf-8")).get("natives_by_rva", {})
        ysc_confirmed_hashes = {int(v["id"], 16) for v in ysc_raw.values() if isinstance(v, dict) and v.get("id")}
        ysc_unconfirmed = [h for h in sorted(invoked_by_hash.keys()) if h not in ysc_confirmed_hashes]

    # Summary output
    print("=== LuzLink Native Audit (S12.10 / OV-14 / OV-17) ===")
    print(f"Scanned plugin files:      {len(list(PLUGIN_DIR.glob('*.cpp')) + list(PLUGIN_DIR.glob('*.h')))}")
    print(f"Total call sites:          {len([c for c in calls if c.kind != 'exists'])} (+ {len([c for c in calls if c.kind == 'exists'])} nativeExists)")
    print(f"Unique invoked hashes:     {len(invoked_by_hash)}")
    print(f"  >= corroborated:         {len(safe_conf_hashes)}")
    print(f"  <  corroborated (risky): {len(risky_hashes)}")
    if ysc_confirmed_hashes:
        print(f"  YSC-confirmed 1.0.2.1:   {len(invoked_by_hash) - len(ysc_unconfirmed)} / {len(invoked_by_hash)}")
    print(f"  *_THIS_FRAME natives:    {len(this_frame_hashes)}")
    print(f"Unresolved call sites:     {len(unresolved)}")
    print(f"Blacklist hits:            {len(blacklist_hits)}")
    print(f"Source ABI warnings:       {len(abi_warnings)}")
    print(f"Disassembly analyzed:      {len(disasm_map)} (depth={args.depth}, exe={'OK' if game else 'SKIPPED'})")

    if ysc_unconfirmed:
        print("\n[FAIL] INVOKED HASHES NOT IN YSC-CONFIRMED LIST:")
        for h in ysc_unconfirmed:
            print(f"  - 0x{h:016X}")

    if blacklist_hits:
        print("\n[FAIL] BLACKLIST HITS (docs/richtlinien.md §4):")
        for hit in blacklist_hits:
            print(f"  - {hit}")

    if unresolved:
        print("\n[WARN] UNRESOLVED CALL SITES:")
        for u in unresolved:
            print(f"  - {u.file}:{u.line}: {u.expr}")

    if abi_warnings:
        print("\n[WARN] SOURCE ABI CHECKS:")
        for w in abi_warnings:
            print(f"  - {w}")

    # Report disassembly findings on risky natives + any critical findings on all natives
    ecs_hits = [h for h, df in disasm_map.items() if df.calls_ecs_comp]
    aligned_hits = [h for h, df in disasm_map.items() if df.aligned_simd_writes]
    multicell_hits = [h for h, df in disasm_map.items() if df.multicell_ret_writes]
    unguarded_risky = [h for h in risky_hashes if h in disasm_map and disasm_map[h].unguarded_derefs]
    unguarded_all = [h for h, df in disasm_map.items() if df.unguarded_derefs]

    print(f"\nDisassembly summary:")
    print(f"  Spinlock [0x0AAD44E0] callers: {sum(1 for df in disasm_map.values() if df.locks_spinlock)} / {len(disasm_map)}")
    print(f"  ECS comp lookup (0x04EC2D10):  {len(ecs_hits)}")
    print(f"  Unguarded deref hints (risky): {len(unguarded_risky)} (all: {len(unguarded_all)})")
    print(f"  Aligned SIMD ptr writes:       {len(aligned_hits)}")
    print(f"  Multi-cell ret writes:         {len(multicell_hits)}")

    if args.risky or args.all:
        target_list = sorted(invoked_by_hash.keys()) if args.all else risky_hashes
        title = "ALL INVOKED NATIVES" if args.all else f"NATIVES BELOW 'corroborated' ({len(risky_hashes)})"
        print(f"\n--- {title} ---")
        for h in target_list:
            meta = by_hash.get(h)
            sites = invoked_by_hash[h]
            cname = meta.canonical if meta else "UNKNOWN"
            ns = meta.namespace if meta else "?"
            conf = meta.confidence if meta else "UNKNOWN"
            used_names = sorted({s.name_used for s in sites})
            files = sorted({f"{s.file}:{s.line}" for s in sites})
            df = disasm_map.get(h)
            flags = []
            if df:
                if df.locks_spinlock:
                    flags.append("LOCK")
                if df.calls_ecs_comp:
                    flags.append("ECS_04EC2D10")
                if df.unguarded_derefs:
                    flags.append(f"UNGUARDED({len(df.unguarded_derefs)})")
                if df.aligned_simd_writes:
                    flags.append("VMOVAPS_PTR")
                if df.multicell_ret_writes:
                    flags.append("MULTICELL_RET")
                if df.managed_array_hints:
                    flags.append("MANAGED_ARR")
                if df.this_frame_globals:
                    flags.append("THIS_FRAME_WR")
            alias_note = ""
            if meta and any(u != cname and not u.startswith("0x") and not u.startswith("k") for u in used_names):
                alias_note = f" [called as {','.join(used_names)}]"
            print(f"0x{h:016X} | {ns:10} | {cname:44}{alias_note} | {conf:32} | {' '.join(flags)}")
            print(f"    files: {', '.join(files[:6])}{' ...' if len(files) > 6 else ''}")
            if df and df.unguarded_derefs:
                for u in df.unguarded_derefs[:3]:
                    print(f"    ! {u}")
            if df and df.aligned_simd_writes:
                for a in df.aligned_simd_writes[:2]:
                    print(f"    * SIMD: {a}")
            if df and df.multicell_ret_writes:
                for mc in df.multicell_ret_writes[:2]:
                    print(f"    * RET:  {mc}")

    if this_frame_hashes:
        print(f"\n--- *_THIS_FRAME NATIVES ({len(this_frame_hashes)}) ---")
        for h in this_frame_hashes:
            meta = by_hash.get(h)
            df = disasm_map.get(h)
            cname = meta.canonical if meta else f"0x{h:016X}"
            globs = ", ".join(df.this_frame_globals) if df and df.this_frame_globals else "(none detected)"
            print(f"  0x{h:016X} {cname:52} -> {globs}")

    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        payload = {
            "summary": {
                "unique_invoked": len(invoked_by_hash),
                "corroborated_or_better": len(safe_conf_hashes),
                "below_corroborated": len(risky_hashes),
                "blacklist_hits": len(blacklist_hits),
                "abi_warnings": len(abi_warnings),
                "unresolved": len(unresolved),
            },
            "blacklist_hits": blacklist_hits,
            "abi_warnings": abi_warnings,
            "natives": [],
        }
        for h in sorted(invoked_by_hash.keys()):
            meta = by_hash.get(h)
            sites = invoked_by_hash[h]
            df = disasm_map.get(h)
            payload["natives"].append({
                "hash": f"0x{h:016X}",
                "namespace": meta.namespace if meta else "",
                "canonical": meta.canonical if meta else "",
                "confidence": meta.confidence if meta else "UNKNOWN",
                "corroborated": is_corroborated_or_better(meta.confidence if meta else ""),
                "used_names": sorted({s.name_used for s in sites}),
                "aliases": meta.aliases if meta else [],
                "cpp_params": meta.cpp_params if meta else "",
                "cpp_ret": meta.cpp_ret if meta else "",
                "rva": f"0x{meta.rva:08X}" if meta and meta.rva else "",
                "sites": [f"{s.file}:{s.line}" for s in sites],
                "disasm": {
                    "locks_spinlock": df.locks_spinlock if df else False,
                    "releases_spinlock": df.releases_spinlock if df else False,
                    "calls_entity_resolve": df.calls_entity_resolve if df else False,
                    "calls_ecs_comp": df.calls_ecs_comp if df else False,
                    "unguarded_derefs": df.unguarded_derefs if df else [],
                    "aligned_simd_writes": df.aligned_simd_writes if df else [],
                    "multicell_ret_writes": df.multicell_ret_writes if df else [],
                    "u64_arg_reads": df.u64_arg_reads if df else [],
                    "managed_array_hints": df.managed_array_hints if df else [],
                    "this_frame_globals": df.this_frame_globals if df else [],
                },
            })
        args.json.write_text(json.dumps(payload, indent=2), encoding="utf-8")
        print(f"\nWrote JSON report: {args.json}")

    fail = len(blacklist_hits) > 0 or len(unresolved) > 0 or len(ysc_unconfirmed) > 0 or (args.strict_abi and len(abi_warnings) > 0)
    return 1 if fail else 0


if __name__ == "__main__":
    raise SystemExit(main())
