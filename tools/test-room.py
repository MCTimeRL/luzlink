#!/usr/bin/env python3
"""S1.11 on one PC: two fakepeers meet under a six-digit room code (docs/raeume.md).

    python tools\\test-room.py build\\rooms

A small stand-in for a BitTorrent DHT node runs on the loopback (get_peers, announce_peer with implied_port); nothing
leaves this PC. Every port is one the system picks. Cases: the same code meets (key verified, friend secret handed
over); another code never meets; a friend hosting is seen online and joined by invite code over the friends' line;
under another secret nobody is seen.
"""
import os
import socket
import sys
import tempfile
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import importlib.util

_spec = importlib.util.spec_from_file_location("verbinden", os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                                                          "test-verbinden.py"))
verbinden = importlib.util.module_from_spec(_spec)
sys.argv = sys.argv[:2]
_spec.loader.exec_module(verbinden)


def bdecode(data, i=0):
    c = data[i:i + 1]
    if c == b"i":
        end = data.index(b"e", i)
        return int(data[i + 1:end]), end + 1
    if c == b"l":
        i, out = i + 1, []
        while data[i:i + 1] != b"e":
            v, i = bdecode(data, i)
            out.append(v)
        return out, i + 1
    if c == b"d":
        i, out = i + 1, {}
        while data[i:i + 1] != b"e":
            k, i = bdecode(data, i)
            v, i = bdecode(data, i)
            out[k] = v
        return out, i + 1
    colon = data.index(b":", i)
    n = int(data[i:colon])
    return data[colon + 1:colon + 1 + n], colon + 1 + n


def bencode(v):
    if isinstance(v, int):
        return b"i%de" % v
    if isinstance(v, bytes):
        return b"%d:%s" % (len(v), v)
    if isinstance(v, list):
        return b"l" + b"".join(bencode(x) for x in v) + b"e"
    return b"d" + b"".join(bencode(k) + bencode(v[k]) for k in sorted(v)) + b"e"


class Dht:
    """One DHT node that knows every peer announced to it."""
    def __init__(self):
        self.peers, self.queries, self.announces = {}, [], 0
        self.id = os.urandom(20)
        self.lock = threading.Lock()
        self.at = verbinden.serve(verbinden.udp(), self.answer)

    def answer(self, data, addr):
        try:
            msg, _ = bdecode(data)
        except (ValueError, IndexError):
            return None
        if not isinstance(msg, dict) or msg.get(b"y") != b"q":
            return None
        q, a, t = msg.get(b"q"), msg.get(b"a", {}), msg.get(b"t", b"")
        with self.lock:
            self.queries.append(q)
            r = {b"id": self.id}
            if q == b"get_peers":
                ih = a.get(b"info_hash", b"")
                r[b"token"] = b"tokn"
                r[b"nodes"] = b""
                found = self.peers.get(ih, [])
                if found:
                    r[b"values"] = [socket.inet_aton(ip) + port.to_bytes(2, "big") for ip, port in found]
            elif q == b"announce_peer":
                if a.get(b"token") != b"tokn":
                    return bencode({b"t": t, b"y": b"e", b"e": [203, b"bad token"]})
                port = addr[1] if a.get(b"implied_port") == 1 else a.get(b"port", 0)
                lst = self.peers.setdefault(a.get(b"info_hash", b""), [])
                if (addr[0], port) not in lst:
                    lst.append((addr[0], port))
                self.announces += 1
            elif q not in (b"ping", b"find_node"):
                return bencode({b"t": t, b"y": b"e", b"e": [204, b"method unknown"]})
        return bencode({b"t": t, b"y": b"r", b"r": r})


def test_same_code(case, dht):
    host = case.host("--room", "482913", "--dht", dht.at, seconds=14)
    host.wait_for(r"room 482 913 open")
    host.wait_for(r"invite code LZ-")
    guest = case.guest("--room", "482 913", "--dht", dht.at, seconds=12)
    guest.wait_for(r"room found: the host answered from 127\.0\.0\.1:\d+")
    verbinden.talked(host, guest, "(LAN|VPN|Direct)")
    host.wait_for(r"friend: hello from fakepeer, secret sent")
    guest.wait_for(r"friend: secret received")
    assert dht.announces >= 1, "the host never announced"


def test_other_code(case, dht):
    host = case.host("--room", "111111", "--dht", dht.at, seconds=9)
    host.wait_for(r"invite code LZ-")
    guest = case.guest("--room", "222222", "--dht", dht.at, seconds=6)
    out = guest.end()
    assert "room found" not in out and "connected via" not in out, out
    host.stop()


SECRET = "42" * 32


def test_friend_hosting(case, dht):
    host = case.host("--friend-secret", SECRET, "--dht", dht.at, seconds=16)
    host.wait_for(r"invite code LZ-")
    guest = case.guest("--friend-secret", SECRET, "--dht", dht.at, seconds=14)
    guest.wait_for(r"friend: hosting", seconds=12)
    host.wait_for(r"friend: (online|joining)")
    guest.wait_for(r"friend: invite code received")
    host.wait_for(r"friend: asked for the invite code")
    verbinden.talked(host, guest, "(LAN|VPN|Direct)")
    host.wait_for(r"friend: playing")


def test_friend_other_secret(case, dht):
    host = case.host("--friend-secret", SECRET, "--dht", dht.at, seconds=9)
    host.wait_for(r"invite code LZ-")
    guest = case.guest("--friend-secret", "43" * 32, "--dht", dht.at, seconds=7)
    out = guest.end()
    assert "friend: " not in out.replace("friends: online", ""), out
    assert "connected via" not in out, out
    host.stop()


def main():
    if not os.path.exists(verbinden.PEER):
        print("no fakepeer at", verbinden.PEER)
        return 1
    failed = 0
    for test in (test_same_code, test_other_code, test_friend_hosting, test_friend_other_secret):
        with tempfile.TemporaryDirectory() as folder:
            case = verbinden.Case(folder)
            dht = Dht()
            try:
                test(case, dht)
                print("ok   ", test.__name__)
            except AssertionError as e:
                failed += 1
                print("FAIL ", test.__name__, "\n", e)
            finally:
                case.close()
    print("test-room: %d failed" % failed if failed else "test-room: all passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
