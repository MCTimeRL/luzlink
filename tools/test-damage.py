"""Automated two-process UDP tests for S5.5 (Nahkampf & Takedowns) and S5.6 (Treffer & Schaden, S5.7 Killed, S5.9 FF).

Tests over real encrypted loopback UDP (always binding a free ephemeral port 0):
1. `damage_npc_and_ff_lan` & `damage_npc_and_ff_loss15`:
   - Friendly Fire OFF defense-in-depth (blocked on sender AND forged hit blocked on host receiver).
   - Same-tick shotgun pellet aggregation (`agg >= 1`) + 2.0x NPC headshot -> Host kills NPC (`hp=0`) and emits
     reliable S5.7 `DamageOp::Killed` -> Guest confirms NPC death (`killed=1`, `kills_rx >= 1`).
   - Host enables Friendly Fire (`FriendlyFireSync`) -> Guest accepts & hits Host -> Host deducts 6-zone armour
     (`arm == 20`, `partApp >= 1`).
   - CSV column alignment & `ev_dmg_in/out` counts verified.
2. `melee_and_takedown_sync`:
   - Guest sends `Ev::Melee` (`Strike` + `Takedown`) and `Msg::AimOrMelee` (`StateKey = 8`) -> Host receives
     both (`melee_rx >= 2`, `td_rx >= 1`, `st_rx >= 1`, `peerM=1`).
   - CSV column alignment & `melee_in/out`, `ev_melee_in/out` counts verified.

Usage: python -I tools/test-damage.py [build_dir]
"""
import csv
import os
import re
import socket
import subprocess
import sys
import tempfile
import time


def free_udp_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def find_fakepeer(root: str, build_dir: str) -> str:
    cand = os.path.join(root, build_dir, "Release", "fakepeer.exe")
    if os.path.isfile(cand):
        return cand
    raise FileNotFoundError(f"fakepeer.exe not found at {cand}")


def parse_last_combat(text: str) -> dict:
    matches = re.findall(
        r"combat npc=(\d+) hp=(\d+) killed=(\d+) ff=(\d+) hits=(\d+)/(\d+) agg=(\d+) ffBlk=(\d+) "
        r"npcApp=(\d+) partApp=(\d+) kills=(\d+)/(\d+) arm=(-?\d+) melee=(\d+)/(\d+) td=(\d+)/(\d+) "
        r"st=(\d+)/(\d+) peerM=(\d+)",
        text,
    )
    if not matches:
        return {}
    m = matches[-1]
    return {
        "npc": int(m[0]),
        "hp": int(m[1]),
        "killed": int(m[2]),
        "ff": int(m[3]),
        "hits_tx": int(m[4]),
        "hits_rx": int(m[5]),
        "agg": int(m[6]),
        "ffBlk": int(m[7]),
        "npcApp": int(m[8]),
        "partApp": int(m[9]),
        "kills_tx": int(m[10]),
        "kills_rx": int(m[11]),
        "arm": int(m[12]),
        "melee_tx": int(m[13]),
        "melee_rx": int(m[14]),
        "td_tx": int(m[15]),
        "td_rx": int(m[16]),
        "st_tx": int(m[17]),
        "st_rx": int(m[18]),
        "peerM": int(m[19]),
    }


def check_csv(path: str, label: str, side: str, required_min: dict) -> None:
    with open(path, newline="", encoding="utf-8") as f:
        rows = list(csv.reader(f))
    assert len(rows) >= 2, f"[{label}] {side} CSV empty"
    hdr = rows[0]
    totals = {}
    for col in required_min:
        assert col in hdr, f"[{label}] {side} CSV missing column {col}"
        totals[col] = 0
    for r in rows[1:]:
        assert len(r) == len(hdr), f"[{label}] {side} CSV column mismatch: {len(r)} vs {len(hdr)}"
        for col in required_min:
            totals[col] += int(r[hdr.index(col)])
    for col, min_val in required_min.items():
        assert totals[col] >= min_val, f"[{label}] {side} CSV {col}={totals[col]} < {min_val}"


def run_damage_test(exe: str, label: str, loss_pct: int) -> None:
    port = free_udp_port()
    secs = "8" if loss_pct > 0 else "6"
    extra = ["--net", "dsl", "--loss", str(loss_pct), "--seed", "5561"] if loss_pct > 0 else []
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "damage", "--seconds", secs, "--verbose",
             "--netlog", h_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "damage", "--seconds", secs, "--verbose",
             "--netlog", g_csv] + extra,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        h_out, _ = p_host.communicate(timeout=20)
        g_out, _ = p_guest.communicate(timeout=20)
        assert p_host.returncode == 0, f"[{label}] host rc={p_host.returncode}\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest rc={p_guest.returncode}\n{g_out}"

        hs = parse_last_combat(h_out)
        gs = parse_last_combat(g_out)
        assert hs and gs, f"[{label}] missing combat summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"

        # S5.9 Friendly Fire defense-in-depth: blocked on sender AND forged hit blocked on host receiver.
        assert gs["ffBlk"] >= 1, f"[{label}] guest did not block FF while OFF: {gs}"
        assert hs["ffBlk"] >= 1, f"[{label}] host did not block forged FF hit while OFF: {hs}"

        # S5.6 + S5.7: aggregated shotgun headshot kills shared NPC and confirms Killed on Guest.
        assert gs["agg"] >= 1, f"[{label}] guest did not aggregate same-tick pellets: {gs}"
        assert hs["npcApp"] >= 1 and hs["hp"] == 0 and hs["killed"] == 1 and hs["kills_tx"] >= 1, (
            f"[{label}] host did not kill NPC & emit S5.7 Killed: {hs}"
        )
        assert gs["killed"] == 1 and gs["kills_rx"] >= 1, (
            f"[{label}] guest did not receive S5.7 Killed confirmation: {gs}"
        )

        # S5.9 FriendlyFireSync -> Partner hit deducts 6-zone torso armour (50 -> 20).
        assert hs["ff"] == 1 and gs["ff"] == 1, f"[{label}] FriendlyFireSync not active on both: h={hs} g={gs}"
        assert hs["partApp"] >= 1 and hs["arm"] == 20, f"[{label}] host partner 6-zone armour not deducted: {hs}"

        check_csv(h_csv, label, "host", {"ev_dmg_in": 2, "ev_dmg_out": 2})
        check_csv(g_csv, label, "guest", {"ev_dmg_in": 2, "ev_dmg_out": 2})
        print(f"PASS {label}: npc={hs['npc']} hp={hs['hp']} kills={hs['kills_tx']}/{gs['kills_rx']} "
              f"ffBlk={hs['ffBlk']}/{gs['ffBlk']} arm={hs['arm']}")


def run_melee_test(exe: str) -> None:
    label = "melee_and_takedown_sync"
    port = free_udp_port()
    with tempfile.TemporaryDirectory() as tmp:
        h_csv = os.path.join(tmp, "host.csv")
        g_csv = os.path.join(tmp, "guest.csv")
        p_host = subprocess.Popen(
            [exe, "--listen", "--port", str(port), "--scenario", "melee", "--seconds", "6", "--verbose",
             "--net", "dsl", "--loss", "15", "--seed", "5551", "--netlog", h_csv],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        time.sleep(0.25)
        p_guest = subprocess.Popen(
            [exe, "--host", "127.0.0.1", "--port", str(port), "--scenario", "melee", "--seconds", "6", "--verbose",
             "--net", "dsl", "--loss", "15", "--seed", "5552", "--netlog", g_csv],
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
        )
        h_out, _ = p_host.communicate(timeout=20)
        g_out, _ = p_guest.communicate(timeout=20)
        assert p_host.returncode == 0, f"[{label}] host rc={p_host.returncode}\n{h_out}"
        assert p_guest.returncode == 0, f"[{label}] guest rc={p_guest.returncode}\n{g_out}"

        hs = parse_last_combat(h_out)
        gs = parse_last_combat(g_out)
        assert hs and gs, f"[{label}] missing combat summary\nHOST:\n{h_out}\nGUEST:\n{g_out}"

        assert gs["melee_tx"] >= 2 and gs["td_tx"] >= 1, f"[{label}] guest melee tx too low: {gs}"
        assert hs["melee_rx"] >= 2 and hs["td_rx"] >= 1, f"[{label}] host melee rx too low: {hs}"
        assert hs["st_rx"] >= 1 and hs["peerM"] == 1, f"[{label}] host did not receive AimOrMelee state: {hs}"

        check_csv(h_csv, label, "host", {"ev_melee_in": 2, "melee_in": 1})
        check_csv(g_csv, label, "guest", {"ev_melee_out": 2, "melee_out": 1})
        print(f"PASS {label}: melee={gs['melee_tx']}/{hs['melee_rx']} td={gs['td_tx']}/{hs['td_rx']} "
              f"state={gs['st_tx']}/{hs['st_rx']}")


def main() -> int:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s56"
    exe = find_fakepeer(root, build_dir)
    run_damage_test(exe, "damage_npc_and_ff_lan", 0)
    run_damage_test(exe, "damage_npc_and_ff_loss15", 15)
    run_melee_test(exe)
    print("test-damage.py: ALL PASSED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
