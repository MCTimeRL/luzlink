#!/usr/bin/env python3
"""LuzLink relay (S1.10, docs/verbinden.md): the way of last resort, on a machine you run yourself.

    python relay.py                  UDP port 27400, all IPv4 interfaces
    python relay.py --port 4000

Both players put its address into settings\\LuzLink.ini of the host, [net] relay=host:port; the host's invite code then
carries it. It only passes datagrams between the two that signed in to the same room. What it sees: their addresses, the
size and timing of packets, and the connection setup (player names and versions). The game data is encrypted end to end.
Standard library only.
"""
import argparse
import socket
import sys
import time

MAGIC_AT = slice(1, 5)
HELLO_SIZE = 24                  # [0x15][magic u32][1][role][paired][room 16]
RELAY_HELLO = 0x15
HOST, GUEST, JOINED = 0, 1, 2

IDLE_S = 60                      # a player unheard this long is forgotten
TAKEOVER_S = 10                  # a place in a room can only be taken over once its owner is this quiet
MAX_ROOMS = 64
MAX_ROOMS_PER_IP = 4


class Relay:
    def __init__(self, magic=None, clock=time.monotonic):
        self.clock = clock
        self.magic = magic       # learnt from the first hello when not given
        self.rooms = {}          # room -> {role: address}
        self.peers = {}          # address -> [room, role, last heard]

    def expire(self):
        now = self.clock()
        for addr, (room, role, seen) in list(self.peers.items()):
            if now - seen > IDLE_S:
                self.drop(addr)

    def drop(self, addr):
        room, role, _ = self.peers.pop(addr)
        members = self.rooms.get(room, {})
        if members.get(role) == addr:
            del members[role]
        if not members:
            self.rooms.pop(room, None)

    def hello(self, data, addr):
        """Signs ADDR in. The answer to send back, or None."""
        role, room = data[6], data[8:]
        if role not in (HOST, GUEST):
            return None
        now = self.clock()
        holder = self.rooms.get(room, {}).get(role)
        if holder and holder != addr:
            if now - self.peers[holder][2] < TAKEOVER_S:
                return None
            self.drop(holder)
        if addr in self.peers and self.peers[addr][:2] != [room, role]:
            self.drop(addr)
        if room not in self.rooms:
            mine = {r for r, members in self.rooms.items() for a in members.values() if a[0] == addr[0]}
            if len(self.rooms) >= MAX_ROOMS or len(mine) >= MAX_ROOMS_PER_IP:
                return None
        self.rooms.setdefault(room, {})[role] = addr
        self.peers[addr] = [room, role, now]
        paired = 1 if len(self.rooms[room]) == 2 else 0
        return data[:6] + bytes([JOINED, paired]) + room

    def handle(self, data, addr):
        """(datagram, address) to send, or None."""
        if len(data) == HELLO_SIZE and data[0] == RELAY_HELLO and data[5] == 1:
            if self.magic is None:
                self.magic = data[MAGIC_AT]
            if data[MAGIC_AT] != self.magic:
                return None
            answer = self.hello(data, addr)
            return (answer, addr) if answer else None
        entry = self.peers.get(addr)
        if not entry:
            return None
        entry[2] = self.clock()
        other = self.rooms[entry[0]].get(GUEST if entry[1] == HOST else HOST)
        return (data, other) if other else None


def main():
    parser = argparse.ArgumentParser(description="LuzLink relay")
    parser.add_argument("--port", type=int, default=27400, help="UDP port (0: any free one)")
    parser.add_argument("--bind", default="0.0.0.0", help="address to listen on")
    args = parser.parse_args()
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((args.bind, args.port))
    sock.settimeout(1.0)
    print("LuzLink relay on UDP port %d" % sock.getsockname()[1], flush=True)
    relay = Relay()
    pairs = 0
    try:
        while True:
            try:
                data, addr = sock.recvfrom(65535)
            except socket.timeout:
                relay.expire()
                continue
            except ConnectionResetError:  # Windows: an earlier datagram met a closed port
                continue
            out = relay.handle(data, addr)
            if out:
                try:
                    sock.sendto(*out)
                except OSError:
                    pass
            relay.expire()
            now_pairs = sum(1 for members in relay.rooms.values() if len(members) == 2)
            if now_pairs != pairs:
                pairs = now_pairs
                print("rooms: %d, paired: %d" % (len(relay.rooms), pairs), flush=True)
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())
