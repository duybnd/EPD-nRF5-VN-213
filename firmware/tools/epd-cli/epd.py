#!/usr/bin/env python3
# /// script
# requires-python = ">=3.9"
# dependencies = ["bleak>=0.22", "pillow>=10"]
# ///
"""Control an nRF5-ePaper tag from the command line over Bluetooth LE.

    epd.py scan
    epd.py info  [-d 2CD5]
    epd.py send photo.jpg [-d 2CD5] [--fit cover|contain|stretch] [--rotate 90] [--preview out.png]
    epd.py mode calendar|calendar_lunar|clock|clock12h|random [-d 2CD5]
    epd.py set [--lang vi|en|zh] [--lunar on|off] [--flip on|off] [--week-start sun|mon]
    epd.py clear

The computer must be within Bluetooth range of the tag, and nothing else (the web page,
a phone) may be connected to it. Run with `uv run epd.py ...` or `pip install bleak pillow`.
"""
import argparse
import asyncio
import sys
import time

SERVICE = "62750001-d828-918d-fb46-b6c11c675aec"
CHAR = "62750002-d828-918d-fb46-b6c11c675aec"
VERSION_CHAR = "62750003-d828-918d-fb46-b6c11c675aec"
NAME_PREFIX = "NRF_EPD_"

CMD_INIT, CMD_CLEAR, CMD_REFRESH = 0x01, 0x02, 0x05
CMD_SET_TIME, CMD_SET_WEEK_START, CMD_SET_GUI, CMD_WRITE_IMG = 0x20, 0x21, 0x22, 0x30

# model id -> (width, height, colours) as the panel is addressed (not as it is mounted)
MODELS = {
    0x40: (128, 250, "bw"), 0x41: (128, 250, "bwr"),
    0x01: (400, 300, "bw"), 0x03: (400, 300, "bwr"), 0x04: (400, 300, "bw"), 0x02: (400, 300, "bwr"),
    0x11: (648, 480, "bw"), 0x10: (648, 480, "bwr"),
    0x06: (800, 480, "bw"), 0x07: (800, 480, "bwr"),
    0x0A: (880, 528, "bw"), 0x0B: (880, 528, "bwr"),
}
LANGS = {"vi": 0, "en": 1, "zh": 2}
PALETTES = {"bw": [(0, 0, 0), (255, 255, 255)], "bwr": [(0, 0, 0), (255, 255, 255), (255, 0, 0)]}


def log(*args):
    print(*args, file=sys.stderr, flush=True)


# ---------------------------------------------------------------- image

def prepare_image(path, size, colors, fit="cover", rotate=0, dither=True, contrast=1.0):
    """Return a palette image of exactly `size` (the panel's own orientation)."""
    from PIL import Image, ImageEnhance, ImageOps

    width, height = size
    img = ImageOps.exif_transpose(Image.open(path))
    if img.mode in ("RGBA", "LA", "P"):
        img = img.convert("RGBA")
        img = Image.alpha_composite(Image.new("RGBA", img.size, "white"), img)
    img = img.convert("RGB")

    # the picture is laid out for the screen as it is looked at, then turned into panel orientation
    view = (height, width) if rotate in (90, 270) else (width, height)
    if fit == "cover":
        img = ImageOps.fit(img, view, Image.LANCZOS)
    elif fit == "contain":
        img = ImageOps.pad(img, view, Image.LANCZOS, color="white")
    else:
        img = img.resize(view, Image.LANCZOS)
    if contrast != 1.0:
        img = ImageEnhance.Contrast(img).enhance(contrast)
    if rotate:
        img = img.rotate(rotate, expand=True)

    palette = PALETTES[colors]
    pal_img = Image.new("P", (1, 1))
    flat = [c for rgb in palette for c in rgb]
    pal_img.putpalette(flat + flat[:3] * (256 - len(palette)))
    return img.quantize(palette=pal_img, dither=Image.FLOYDSTEINBERG if dither else Image.NONE)


def to_planes(pal_img, colors):
    """Pack into the 1-bit planes the firmware takes: black plane (0 = black), red plane (0 = red)."""
    width, height = pal_img.size
    row = (width + 7) // 8
    black = bytearray(b"\xff" * (row * height))
    red = bytearray(b"\xff" * (row * height))
    px = pal_img.load()
    for y in range(height):
        for x in range(width):
            v = px[x, y]
            if v == 0:
                black[y * row + x // 8] &= ~(0x80 >> (x % 8)) & 0xFF
            elif v == 2:
                red[y * row + x // 8] &= ~(0x80 >> (x % 8)) & 0xFF
    return bytes(black), (bytes(red) if colors == "bwr" else None)


def rle_chunks(data, max_chunk):
    """Same encoding as html/js/rle.js; every chunk holds whole codes."""
    max_lit = min(max_chunk - 1, 128)
    codes, i, n = [], 0, len(data)
    while i < n:
        run = 1
        while i + run < n and run < 130 and data[i + run] == data[i]:
            run += 1
        if run >= 3:
            codes.append(bytes([0x80 | (run - 3), data[i]]))
            i += run
        else:
            start = i
            while i < n and i - start < max_lit:
                if i + 2 < n and data[i] == data[i + 1] == data[i + 2]:
                    break
                i += 1
            codes.append(bytes([i - start - 1]) + data[start:i])
    chunks, cur = [], b""
    for code in codes:
        if cur and len(cur) + len(code) > max_chunk:
            chunks.append(cur)
            cur = b""
        cur += code
    if cur:
        chunks.append(cur)
    return chunks


# ---------------------------------------------------------------- bluetooth

class Tag:
    def __init__(self, client, name):
        self.client, self.name = client, name
        self.config = b""
        self.mtu, self.rle, self.gui, self.partial, self.random = 20, False, False, False, False
        self._n = 0

    def _on_notify(self, _handle, data):
        data = bytes(data)
        self._n += 1
        if self._n == 1:
            self.config = data
            return
        msg = data.decode("ascii", "replace")
        if msg.startswith("mtu="):
            self.mtu = int(msg[4:].split()[0])
            self.rle = "rle=1" in msg
        elif msg.startswith("gui="):
            self.gui, self.partial = "gui=1" in msg, "pr=1" in msg
            self.random = "r=1" in msg

    async def start(self):
        await self.client.start_notify(CHAR, self._on_notify)
        await self.write(CMD_INIT)
        await asyncio.sleep(1.0)  # config, mtu, time and capability messages

    async def write(self, cmd, data=b"", response=True):
        await self.client.write_gatt_char(CHAR, bytes([cmd]) + bytes(data), response=response)

    @property
    def model(self):
        return self.config[7] if len(self.config) > 7 else None

    async def write_plane(self, data, red, progress):
        chunk = self.mtu - 2
        chunks = rle_chunks(data, chunk) if self.rle else None
        use_rle = bool(chunks) and sum(map(len, chunks)) < len(data)
        if not use_rle:
            chunks = [data[i:i + chunk] for i in range(0, len(data), chunk)]
        for i, part in enumerate(chunks):
            if self.rle:
                head = (0x01 if red else 0x00) | (0x02 if i == 0 else 0) | (0x04 if use_rle else 0)
            else:  # firmware before RLE support
                head = (0x00 if red else 0x0F) | (0x00 if i == 0 else 0xF0)
            # an acknowledged write now and then keeps the tag's buffer from overflowing
            await self.write(CMD_WRITE_IMG, bytes([head]) + part, response=(i % 20 == 19 or i == len(chunks) - 1))
            progress(i + 1, len(chunks))

    async def set_time(self, mode):
        now = int(time.time())
        tz = round(-time.timezone / 3600) if not time.localtime().tm_isdst else round(-time.altzone / 3600)
        await self.write(CMD_SET_TIME, now.to_bytes(4, "big") + bytes([tz & 0xFF, mode]))


async def find(device):
    from bleak import BleakScanner

    want = device.upper() if device else None

    def match(d, adv):
        name = d.name or adv.local_name or ""
        if not name.startswith(NAME_PREFIX):
            return False
        return want is None or name.upper() in (want, NAME_PREFIX + want) or d.address.upper() == want

    found = await BleakScanner.find_device_by_filter(match, timeout=20)
    if not found:
        sys.exit(f"No tag found{' matching ' + device if device else ''}. Is it in range and not connected elsewhere?")
    return found


async def connect(device):
    from bleak import BleakClient

    dev = await find(device)
    log(f"Connecting to {dev.name} ...")
    client = BleakClient(dev, timeout=30)
    await client.connect()
    tag = Tag(client, dev.name)
    await tag.start()
    return tag


# ---------------------------------------------------------------- commands

async def cmd_scan(args):
    from bleak import BleakScanner

    found = await BleakScanner.discover(timeout=args.timeout, return_adv=True)
    rows = [(d.name or adv.local_name, adv.rssi, d.address) for d, adv in found.values()
            if (d.name or adv.local_name or "").startswith(NAME_PREFIX)]
    for name, rssi, address in sorted(rows):
        print(f"{name}\t{rssi} dBm\t{address}")
    if not rows:
        log("No tag found.")


async def cmd_info(args):
    tag = await connect(args.device)
    try:
        try:
            version = bytes(await tag.client.read_gatt_char(VERSION_CHAR))
            ver = f"{version[0] >> 4}.{version[0] & 15}" if len(version) in (1, 4) else version.decode("ascii", "replace")
        except Exception:
            ver = "unknown"
        c = tag.config
        print(f"name:      {tag.name}")
        print(f"firmware:  {ver}")
        print(f"config:    {c.hex()}")
        if tag.model is not None:
            size = MODELS.get(tag.model)
            print(f"model id:  0x{tag.model:02x}" + (f" ({size[0]}x{size[1]} {size[2]})" if size else ""))
        if len(c) > 12:
            print(f"mode:      {({1: 'calendar', 2: 'clock', 3: 'random', 4: 'clock12h', 5: 'calendar_lunar'}).get(c[11], 'picture')}")
            print(f"week start: {'monday' if c[12] == 1 else 'sunday'}")
        print(f"mtu:       {tag.mtu}   rle: {tag.rle}   display options: {tag.gui}   partial refresh: {tag.partial}")
    finally:
        await tag.client.disconnect()


def resolve_panel(args, tag):
    known = MODELS.get(tag.model) if tag and tag.gui else None
    if args.size:
        w, h = (int(v) for v in args.size.lower().split("x"))
    elif known:
        w, h = known[0], known[1]
    else:
        sys.exit("The tag's firmware does not say which panel it has; pass --size, e.g. --size 128x250")
    colors = args.colors or (known[2] if known else "bwr")
    return (w, h), colors


async def cmd_send(args):
    tag = None
    if not (args.preview and args.size):
        tag = await connect(args.device)
    try:
        size, colors = resolve_panel(args, tag)
        rotate = args.rotate
        if rotate is None:  # a landscape picture on a portrait panel, or the reverse
            rotate = 90 if size[0] < size[1] else 0
        img = prepare_image(args.image, size, colors, args.fit, rotate, not args.no_dither, args.contrast)
        if args.preview:
            img.convert("RGB").rotate(-rotate, expand=True).save(args.preview)
            log(f"Preview written to {args.preview}")
            if tag is None:
                return
        black, red = to_planes(img, colors)

        def progress(i, total, label=["black"]):
            print(f"\r{label[0]} plane {i}/{total}   ", end="", file=sys.stderr, flush=True)

        start = time.time()
        await tag.write(CMD_INIT)
        await tag.write_plane(black, False, progress)
        if red is not None:
            progress.__defaults__[0][0] = "red"
            await tag.write_plane(red, True, progress)
        await tag.write(CMD_REFRESH)
        log(f"\nSent in {time.time() - start:.1f}s; the screen is refreshing.")
        await asyncio.sleep(args.wait)
    finally:
        if tag:
            await tag.client.disconnect()


async def cmd_mode(args):
    tag = await connect(args.device)
    try:
        if args.mode == "random" and not tag.random:
            sys.exit("This firmware has no random mode.")
        await tag.set_time({"calendar": 1, "calendar_lunar": 5, "clock": 2, "random": 3, "clock12h": 4}[args.mode])
        log(f"Time set, {args.mode} mode; the screen is refreshing.")
        await asyncio.sleep(args.wait)
    finally:
        await tag.client.disconnect()


async def cmd_set(args):
    tag = await connect(args.device)
    try:
        c = tag.config
        if args.week_start:
            await tag.write(CMD_SET_WEEK_START, [1 if args.week_start == "mon" else 0])
        if args.lang or args.lunar or args.flip:
            if not tag.gui:
                sys.exit("This firmware has no display options (language, lunar, flip).")
            lang = LANGS[args.lang] if args.lang else (c[13] if len(c) > 13 and c[13] <= 2 else 0)
            lunar = (args.lunar == "on") if args.lunar else (len(c) <= 14 or c[14] != 0)
            flip = (args.flip == "on") if args.flip else (len(c) > 15 and c[15] == 1)
            await tag.write(CMD_SET_GUI, [lang, int(lunar), int(flip)])
        log("Done.")
        await asyncio.sleep(args.wait)
    finally:
        await tag.client.disconnect()


async def cmd_clear(args):
    tag = await connect(args.device)
    try:
        await tag.write(CMD_CLEAR)
        log("Clearing the screen.")
        await asyncio.sleep(args.wait)
    finally:
        await tag.client.disconnect()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="cmd", required=True)

    def add(name, func, help):
        p = sub.add_parser(name, help=help)
        p.set_defaults(func=func)
        if name != "scan":
            p.add_argument("-d", "--device", help="tag name, its last 4 characters, or address (default: the first found)")
            p.add_argument("--wait", type=float, default=3, help="seconds to stay connected afterwards")
        return p

    p = add("scan", cmd_scan, "list tags in range")
    p.add_argument("--timeout", type=float, default=8)
    add("info", cmd_info, "show the tag's firmware and settings")
    p = add("send", cmd_send, "show a picture")
    p.add_argument("image")
    p.add_argument("--fit", choices=["cover", "contain", "stretch"], default="cover")
    p.add_argument("--rotate", type=int, choices=[0, 90, 180, 270], help="default: 90 on a portrait panel, else 0")
    p.add_argument("--size", help="panel size as it is addressed, e.g. 128x250")
    p.add_argument("--colors", choices=["bw", "bwr"])
    p.add_argument("--contrast", type=float, default=1.0)
    p.add_argument("--no-dither", action="store_true")
    p.add_argument("--preview", metavar="PNG", help="write what will be shown; with --size nothing is sent")
    p = add("mode", cmd_mode, "set the time and switch to calendar or clock")
    p.add_argument("mode", choices=["calendar", "calendar_lunar", "clock", "clock12h", "random"])
    p = add("set", cmd_set, "change display options")
    p.add_argument("--lang", choices=list(LANGS))
    p.add_argument("--lunar", choices=["on", "off"])
    p.add_argument("--flip", choices=["on", "off"])
    p.add_argument("--week-start", choices=["sun", "mon"])
    add("clear", cmd_clear, "clear the screen")

    args = parser.parse_args()
    try:
        asyncio.run(args.func(args))
    except KeyboardInterrupt:
        sys.exit(130)


if __name__ == "__main__":
    main()
