#!/usr/bin/env python3
"""Offline S13 Discord IPC Named-Pipe integration test (zero Discord installation required).

Simulates Discord's local Windows Named Pipe (\\.\pipe\luzlink-test-discord-<pid>-<n>), drives fakepeer --scenario discord,
and verifies:
  1. HANDSHAKE -> READY -> SUBSCRIBE (ACTIVITY_JOIN & ACTIVITY_JOIN_REQUEST)
  2. SET_ACTIVITY with status_display_type, Jason Duval small_image, private party [1,2] + S1.10 LZ-... secrets.join
  3. ACTIVITY_JOIN_REQUEST -> SEND_ACTIVITY_JOIN_INVITE (accept) & CLOSE_ACTIVITY_REQUEST (decline)
  4. ACTIVITY_JOIN -> rejects junk secret, accepts valid LZ-... secret and emits DISCORD_AUTO_JOIN
  5. Connected live activity [2,2] with wanted stars (gtavi_chase) omits secrets.join when full
  6. Clean SET_ACTIVITY: null clear frame sent on exit
"""
import ctypes
from ctypes import wintypes
import json
import os
import struct
import subprocess
import sys
import threading
import time

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

PIPE_ACCESS_DUPLEX = 0x00000003
PIPE_TYPE_BYTE = 0x00000000
PIPE_READMODE_BYTE = 0x00000000
PIPE_WAIT = 0x00000000
INVALID_HANDLE_VALUE = ctypes.c_void_p(-1).value
ERROR_PIPE_CONNECTED = 535

kernel32.CreateNamedPipeW.argtypes = [
    wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
    wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID
]
kernel32.CreateNamedPipeW.restype = wintypes.HANDLE
kernel32.ConnectNamedPipe.argtypes = [wintypes.HANDLE, wintypes.LPVOID]
kernel32.ConnectNamedPipe.restype = wintypes.BOOL
kernel32.ReadFile.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
kernel32.ReadFile.restype = wintypes.BOOL
kernel32.WriteFile.argtypes = [wintypes.HANDLE, wintypes.LPCVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
kernel32.WriteFile.restype = wintypes.BOOL
kernel32.FlushFileBuffers.argtypes = [wintypes.HANDLE]
kernel32.FlushFileBuffers.restype = wintypes.BOOL
kernel32.DisconnectNamedPipe.argtypes = [wintypes.HANDLE]
kernel32.DisconnectNamedPipe.restype = wintypes.BOOL
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
kernel32.CloseHandle.restype = wintypes.BOOL


def read_exact(handle, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = ctypes.create_string_buffer(n - len(buf))
        got = wintypes.DWORD(0)
        ok = kernel32.ReadFile(handle, chunk, n - len(buf), ctypes.byref(got), None)
        if not ok or got.value == 0:
            return None
        buf.extend(chunk.raw[:got.value])
    return bytes(buf)


def read_frame(handle):
    hdr = read_exact(handle, 8)
    if not hdr:
        return None, None
    op, length = struct.unpack("<II", hdr)
    if length > 65536:
        raise RuntimeError(f"oversize IPC frame: {length}")
    payload = read_exact(handle, length)
    if payload is None:
        return None, None
    return op, json.loads(payload.decode("utf-8"))


def write_frame(handle, op, obj):
    raw = json.dumps(obj, separators=(",", ":")).encode("utf-8")
    pkt = struct.pack("<II", op, len(raw)) + raw
    written = wintypes.DWORD(0)
    ok = kernel32.WriteFile(handle, pkt, len(pkt), ctypes.byref(written), None)
    if not ok or written.value != len(pkt):
        raise RuntimeError("WriteFile failed on mock Discord pipe")
    kernel32.FlushFileBuffers(handle)


def run_case_host_accept_and_direct_join(fakepeer_exe):
    pipe_name = f"\\\\.\\pipe\\luzlink-test-discord-{os.getpid()}-1"
    hpipe = kernel32.CreateNamedPipeW(
        pipe_name, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        1, 65536, 65536, 5000, None
    )
    if hpipe == INVALID_HANDLE_VALUE:
        raise RuntimeError(f"CreateNamedPipeW failed: {ctypes.get_last_error()}")

    results = {"errors": [], "frames": []}
    proc_box = {}

    def server():
        try:
            ok = kernel32.ConnectNamedPipe(hpipe, None)
            if not ok and ctypes.get_last_error() != ERROR_PIPE_CONNECTED:
                raise RuntimeError("ConnectNamedPipe failed")

            # 1. Expect HANDSHAKE (op=0)
            op, hs = read_frame(hpipe)
            results["frames"].append((op, hs))
            assert op == 0, f"expected opcode 0 Handshake, got {op}"
            assert hs.get("v") == 1 and len(str(hs.get("client_id", ""))) >= 17, f"bad handshake: {hs}"

            # 2. Send READY
            write_frame(hpipe, 1, {
                "cmd": "DISPATCH", "evt": "READY",
                "data": {"v": 1, "user": {"id": "111222333444555666", "username": "host_vc", "global_name": "Host VC"}}
            })

            # 3. Expect SUBSCRIBE(ACTIVITY_JOIN), SUBSCRIBE(ACTIVITY_JOIN_REQUEST), and initial SET_ACTIVITY
            subs = set()
            invite_secret = None
            for _ in range(8):
                op, msg = read_frame(hpipe)
                if msg is None:
                    break
                results["frames"].append((op, msg))
                if msg.get("cmd") == "SUBSCRIBE":
                    subs.add(msg.get("evt"))
                elif msg.get("cmd") == "SET_ACTIVITY":
                    act = msg["args"]["activity"]
                    assert act is not None, "expected non-null initial SET_ACTIVITY"
                    assert act.get("status_display_type") == 1, f"bad status_display_type: {act}"
                    assert act["assets"].get("small_image") == "char_jason", f"bad small_image: {act}"
                    assert act["party"]["size"] == [1, 2] and act["party"]["privacy"] == 0, f"bad party: {act}"
                    assert "buttons" not in act, "buttons must not coexist with secrets"
                    invite_secret = act["secrets"]["join"]
                    assert invite_secret.startswith("LZ-"), f"bad join secret: {invite_secret}"
                    break
            assert "ACTIVITY_JOIN" in subs and "ACTIVITY_JOIN_REQUEST" in subs, f"missing subscribes: {subs}"
            assert invite_secret, "did not receive SET_ACTIVITY with secrets.join"

            # 4. Fire ACTIVITY_JOIN_REQUEST -> expect SEND_ACTIVITY_JOIN_INVITE
            write_frame(hpipe, 1, {
                "cmd": "DISPATCH", "evt": "ACTIVITY_JOIN_REQUEST",
                "data": {"user": {"id": "555666777888999000", "username": "lucia_p", "global_name": "Lucia P."}}
            })
            op, reply = read_frame(hpipe)
            results["frames"].append((op, reply))
            assert op == 1 and reply.get("cmd") == "SEND_ACTIVITY_JOIN_INVITE", f"expected accept invite, got {reply}"
            assert reply["args"]["user_id"] == "555666777888999000", f"wrong user_id: {reply}"

            # 5. Fire invalid ACTIVITY_JOIN secret (must be rejected), then valid LZ-... secret
            write_frame(hpipe, 1, {
                "cmd": "DISPATCH", "evt": "ACTIVITY_JOIN",
                "data": {"secret": "INVALID-JUNK-SECRET; rm -rf"}
            })
            time.sleep(0.1)
            write_frame(hpipe, 1, {
                "cmd": "DISPATCH", "evt": "ACTIVITY_JOIN",
                "data": {"secret": invite_secret}
            })

            # 6. Expect clean SET_ACTIVITY: null clear frame before pipe close
            saw_clear = False
            for _ in range(6):
                op, msg = read_frame(hpipe)
                if msg is None:
                    break
                results["frames"].append((op, msg))
                if msg.get("cmd") == "SET_ACTIVITY" and msg["args"].get("activity") is None:
                    saw_clear = True
                    break
            assert saw_clear, "did not receive clean SET_ACTIVITY: null on exit"
            results["invite_secret"] = invite_secret
        except Exception as exc:
            results["errors"].append(str(exc))
        finally:
            kernel32.DisconnectNamedPipe(hpipe)
            kernel32.CloseHandle(hpipe)

    t = threading.Thread(target=server, daemon=True)
    t.start()
    time.sleep(0.05)

    proc = subprocess.run(
        [fakepeer_exe, "--scenario", "discord", "--discord-pipe", pipe_name,
         "--discord-action", "accept", "--discord-exit-on-join", "--seconds", "10"],
        capture_output=True, text=True, timeout=15
    )
    t.join(timeout=5)
    assert not results["errors"], f"Case 1 server errors: {results['errors']}\nstdout:\n{proc.stdout}"
    assert proc.returncode == 0, f"Case 1 fakepeer failed rc={proc.returncode}\nstdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
    assert f"DISCORD_AUTO_JOIN {results['invite_secret']}" in proc.stdout, f"missing DISCORD_AUTO_JOIN:\n{proc.stdout}"
    assert "badsec=1" in proc.stdout and "joins=1" in proc.stdout and "acc=1" in proc.stdout, f"unexpected summary:\n{proc.stdout}"
    print("  [PASS] Case 1: HANDSHAKE -> READY -> SUBSCRIBE -> SET_ACTIVITY([1,2]+LZ-...) -> Ask-to-Join Accept -> Direct-Join (reject junk + accept valid) -> Clear")


def run_case_connected_chase_and_decline(fakepeer_exe):
    pipe_name = f"\\\\.\\pipe\\luzlink-test-discord-{os.getpid()}-2"
    hpipe = kernel32.CreateNamedPipeW(
        pipe_name, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        1, 65536, 65536, 5000, None
    )
    if hpipe == INVALID_HANDLE_VALUE:
        raise RuntimeError(f"CreateNamedPipeW failed: {ctypes.get_last_error()}")

    results = {"errors": []}

    def server():
        try:
            ok = kernel32.ConnectNamedPipe(hpipe, None)
            if not ok and ctypes.get_last_error() != ERROR_PIPE_CONNECTED:
                raise RuntimeError("ConnectNamedPipe failed")

            op, hs = read_frame(hpipe)
            assert op == 0 and hs.get("v") == 1
            write_frame(hpipe, 1, {
                "cmd": "DISPATCH", "evt": "READY",
                "data": {"v": 1, "user": {"id": "777888999000111222", "username": "jason_vc"}}
            })

            saw_chase = False
            for _ in range(8):
                op, msg = read_frame(hpipe)
                if msg is None:
                    break
                if msg.get("cmd") == "SET_ACTIVITY":
                    act = msg["args"]["activity"]
                    assert act is not None
                    assert act["party"]["size"] == [2, 2], f"expected full party [2,2]: {act}"
                    assert "secrets" not in act, f"full party must omit secrets.join: {act}"
                    assert act["assets"]["large_image"] == "gtavi_chase", f"expected gtavi_chase: {act}"
                    assert "Auf der Flucht" in act["details"] and "★★★☆☆☆" in act["details"], f"bad chase details: {act}"
                    saw_chase = True
                    break
            assert saw_chase, "did not receive connected chase SET_ACTIVITY"

            # Fire ACTIVITY_JOIN_REQUEST -> expect CLOSE_ACTIVITY_REQUEST (decline)
            write_frame(hpipe, 1, {
                "cmd": "DISPATCH", "evt": "ACTIVITY_JOIN_REQUEST",
                "data": {"user": {"id": "999888777666555444", "username": "stranger"}}
            })
            op, reply = read_frame(hpipe)
            assert op == 1 and reply.get("cmd") == "CLOSE_ACTIVITY_REQUEST", f"expected decline, got {reply}"
            assert reply["args"]["user_id"] == "999888777666555444"

            # Wait for clean clear on timeout exit
            saw_clear = False
            for _ in range(6):
                op, msg = read_frame(hpipe)
                if msg is None:
                    break
                if msg.get("cmd") == "SET_ACTIVITY" and msg["args"].get("activity") is None:
                    saw_clear = True
                    break
            assert saw_clear, "expected clean SET_ACTIVITY: null on exit"
        except Exception as exc:
            results["errors"].append(str(exc))
        finally:
            kernel32.DisconnectNamedPipe(hpipe)
            kernel32.CloseHandle(hpipe)

    t = threading.Thread(target=server, daemon=True)
    t.start()
    time.sleep(0.05)

    proc = subprocess.run(
        [fakepeer_exe, "--scenario", "discord", "--discord-pipe", pipe_name,
         "--discord-action", "decline", "--discord-connected", "--seconds", "2"],
        capture_output=True, text=True, timeout=15
    )
    t.join(timeout=5)
    assert not results["errors"], f"Case 2 server errors: {results['errors']}\nstdout:\n{proc.stdout}"
    assert proc.returncode == 0, f"Case 2 fakepeer failed rc={proc.returncode}\nstdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
    assert "dec=1" in proc.stdout, f"expected dec=1 in summary:\n{proc.stdout}"
    print("  [PASS] Case 2: Connected [2,2] Police Chase (3/6 stars, no secrets) -> Ask-to-Join Decline -> Clear")


def main():
    build_dir = sys.argv[1] if len(sys.argv) > 1 else "build/s13"
    repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    fakepeer = os.path.join(repo, build_dir, "Release", "fakepeer.exe")
    if not os.path.exists(fakepeer):
        print(f"ERROR: missing {fakepeer}")
        return 2
    print(f"Testing S13 Discord Named-Pipe IPC against {fakepeer} (no Discord required)...")
    run_case_host_accept_and_direct_join(fakepeer)
    run_case_connected_chase_and_decline(fakepeer)
    print("ALL PASSED (test-discord.py)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
