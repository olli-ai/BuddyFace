#!/usr/bin/env python3
"""Play the phone: send a made-up trip to a kit in drive mode, from a computer.

    pip install bleak
    python tools/nav_sim.py                 # finds the kit by its service
    python tools/nav_sim.py --name ESP32-…  # when there is more than one
    python tools/nav_sim.py --drop          # vanish in the middle of the trip
    python tools/nav_sim.py --dry-run       # print the packets, no Bluetooth

Hold BTN2 for 3 seconds first, and disconnect the phone: the kit takes one
connection at a time. The packets follow docs/navigation.md; this script is not the Buddy
Nav app, and passing here does not prove the app sends the same.
"""
import argparse
import asyncio
import struct

SERVICE = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"

# seconds to stay, arrow, distance to it, time left, distance left, arrival, street
TRIP = [
    (4, "straight", "650 m", "14 min", "5,2 km", "10:45", "Nguyễn Huệ"),
    (3, "right", "300 m", "13 min", "4,8 km", "10:45", "Rẽ phải vào Lê Lợi"),
    (4, "right", "80 m", "12 min", "4,5 km", "10:45", "Rẽ phải vào Lê Lợi"),
    (4, "left", "1.2 km", "11 min", "4,4 km", "10:46", "Đường Nguyễn Thị Minh Khai về hướng Cầu Sài Gòn"),
    (4, "left", "50 m", "4 min", "1,1 km", "10:46", "Điện Biên Phủ"),
    (4, None, "Sắp đến nơi", "1 min", "40 m", "10:46", "Trường Đại học Bách khoa"),
]


def packet(cmd, body, kind=0xFE):
    rest = bytes([kind, cmd]) + body
    return b"\xab" + struct.pack(">H", len(rest)) + rest


def picture(kind):
    """48x48, one bit a dot, most significant first."""
    def dot(x, y):
        if kind == "left":
            x = 47 - x
        if kind == "straight":
            return (21 <= x < 27 and 16 <= y < 44) or (4 <= y < 18 and abs(x - 23.5) <= (y - 3) * 0.8)
        return ((12 <= x < 18 and 18 <= y < 44) or (14 <= y < 20 and 12 <= x < 32)
                or (30 <= x < 44 and abs(y - 17) <= (44 - x) * 0.8))
    out = bytearray(288)
    for i in range(48 * 48):
        if dot(i % 48, i // 48):
            out[i >> 3] |= 0x80 >> (i & 7)
    return bytes(out)


def step_packets(step):
    _, arrow, title, left, dist, eta, street = step
    bits = picture(arrow) if arrow else b""
    crc = sum((i + 1) * b for i, b in enumerate(bits)) & 0xFFFFFFFF
    texts = b"".join(t.encode() + b"\0" for t in (title, left, dist, eta, street, ""))
    out = [packet(0xEF, bytes([0x80, bool(arrow), 1]) + struct.pack(">I", crc) + texts)]
    for part in range(3 if arrow else 0):
        out.append(packet(0xEE, bytes([0, part]) + struct.pack(">I", crc) + bits[part * 96:part * 96 + 96]))
    return out


def pieces(p):
    """20 bytes, then a counter and 19: what fits the smallest Bluetooth packet."""
    yield p[:20]
    for n, at in enumerate(range(20, len(p), 19)):
        yield bytes([n]) + p[at:at + 19]


async def play(args):
    from bleak import BleakClient, BleakScanner

    def ours(d, adv):
        if args.name:
            return (adv.local_name or d.name) == args.name
        return SERVICE in adv.service_uuids

    print("looking for the kit...")
    dev = await BleakScanner.find_device_by_filter(ours, timeout=20)
    if not dev:
        raise SystemExit("not found. Is it in drive mode, and is the phone disconnected?")
    async with BleakClient(dev) as c:
        print("connected to", dev.name)

        async def send(p):
            for b in pieces(p):
                await c.write_gatt_char(RX, b, response=False)
                await asyncio.sleep(0.02)

        await send(packet(0xCA, bytes([0, 0, 1])))
        await asyncio.sleep(4)
        for i, step in enumerate(TRIP):
            if args.drop and i == 3:
                print("leaving without a goodbye")
                return
            print(step[2], "|", step[6])
            for p in step_packets(step):
                await send(p)
            await asyncio.sleep(step[0])
        await send(packet(0xEF, bytes([0x00, 0, 1])))
        print("trip over")
        await asyncio.sleep(2)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--name")
    ap.add_argument("--drop", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    if args.dry_run:
        for step in TRIP:
            for p in step_packets(step):
                for b in pieces(p):
                    print(b.hex())
        return
    asyncio.run(play(args))


if __name__ == "__main__":
    main()
