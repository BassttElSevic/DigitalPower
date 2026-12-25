"""Load or install only the FreeRTOS panel firmware. Never sends a power command."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "mp2984-6v-cv"))
import run as cv
from run import board

# SHA-256 of the full 16 KiB first sector, including erased padding.
KNOWN_SECTORS = {
    "1bbedbb922e3d4008143b1e4f4be74dccd0c87d8a6e075fe64ef5c93f0049a77",  # main + board tests
    "ffff0d9c0f05e1e0c731c65022bff449b7e01ccd9f36b5a287c3d4f569d7fb4d",  # encoder color wheel
    "448768d9742b0dca5019afbd23c191743cb15450365564b3edbb26378312b900",  # ws-pride
    "71aedc1eff460f09a0f0feaf15bd96da5466ab061619eeafd7cdeb8f30e5d72f",  # panel only
    "e78e2bbd86dfbcbcf15ed5d09e2953598c3166a958a5207d941a76fcf78bf8f8",  # all peripheral APIs
    "3568119eae7545428455b2bf0230b157ca6e1e892be73f729f83e5413d8c45c4",  # 5976d46
}
BLANK = b"\xff" * board.SECTOR_SIZE
LCD_IMAGE_SIZE = 64 * 1024  # Core/sram.ld IMAGE, ending before RAM at 0x20018000.


def image(name):
    if name not in ("panel", "panel-lcd", "panel-flash"):
        raise ValueError("Panel images only")
    base = board.BASE if name == "panel-flash" else cv.BASE
    path = HERE / "build" / name
    data = path.with_suffix(".bin").read_bytes()
    elf = path.with_suffix(".elf")
    with tempfile.TemporaryDirectory() as temp:
        copy = Path(temp) / "export.bin"
        subprocess.run(["arm-none-eabi-objcopy", "-O", "binary", elf, copy], check=True)
        if copy.read_bytes() != data:
            raise RuntimeError("Panel ELF and binary differ")
    symbols = subprocess.check_output(["arm-none-eabi-nm", elf], text=True)
    lookup = {parts[2]: int(parts[0], 16) for line in symbols.splitlines()
              if len(parts := line.split()) == 3 and parts[1] in ("T", "t")}
    forbidden = ("MP2984_", "INA236_", "I2C", "Power_", "Telemetry_", "power_task")
    if name == "panel-flash":
        reachable = subprocess.check_output(["arm-none-eabi-nm", HERE / "build/panel-reachable.elf"], text=True)
        if any(word in reachable for word in forbidden) or "power_task" in symbols:
            raise RuntimeError("Power task or power call reachable from panel")
        required = set((HERE / "Config/flash_api.txt").read_text("ascii").split())
        required.update(("main", "App_Init", "scan_task", "panel_task", "Panel_Apply", "Panel_Show"))
        missing = required - lookup.keys()
        if missing:
            raise RuntimeError(f"Missing functions: {missing}")
    elif any(word in symbols for word in forbidden) or b"CV6" in data:
        raise RuntimeError("Unexpected power code in panel image")
    limit = LCD_IMAGE_SIZE if name == "panel-lcd" else board.SECTOR_SIZE
    if not 256 < len(data) <= limit or len(data) % 4 or b"PANEL_RTOS" not in data:
        raise RuntimeError("Not a panel image")
    vectors = struct.unpack_from("<54I", data)
    if vectors[0] != 0x20040000:
        raise RuntimeError("Wrong stack top")
    handlers = [(1, "Reset_Handler"), (11, "vPortSVCHandler"), (14, "xPortPendSVHandler"),
                (15, "xPortSysTickHandler"), (53, "USART1_IRQHandler")]
    if name == "panel-lcd":
        if "lcd_task" not in lookup:
            raise RuntimeError("Missing lcd_task")
        handlers.append((16 + 15, "DMA1_Stream4_IRQHandler"))  # DMA1_Stream4_IRQn = 15
    for i, handler in handlers:
        pc = vectors[i]
        if not (pc & 1 and base < pc < base + len(data) and pc - 1 == lookup.get(handler)):
            raise RuntimeError(f"Wrong {handler} vector")
    print(name, len(data), hashlib.sha256(data).hexdigest(), flush=True)
    return data


def read_known_sector(port, target):
    board.reset(port)
    board.identify(port)
    before = board.read_flash(port, board.SECTOR_SIZE)
    if before != target and hashlib.sha256(before).hexdigest() not in KNOWN_SECTORS:
        raise RuntimeError("Not the expected ws-pride or panel firmware. No overwrite.")
    return before


def flash(port, data, before):
    target = data.ljust(board.SECTOR_SIZE, b"\xff")
    if before == target:
        print("Sector already matches the verified image")
        return
    port.timeout = 5
    board.command(port, 0x44)
    board.send_ack(port, board.checked(struct.pack(">HH", 0, 0)))
    port.timeout = 1
    if board.read_flash(port, board.SECTOR_SIZE) != BLANK:
        raise RuntimeError("Sector 0 blank check failed")
    for n in reversed(range(0, len(data), 256)):
        block = data[n:n + 256]
        board.command(port, 0x31)
        board.send_ack(port, board.checked(struct.pack(">I", board.BASE + n)))
        board.send_ack(port, board.checked(bytes([len(block) - 1]) + block))
    if board.read_flash(port, board.SECTOR_SIZE) != target:
        raise RuntimeError("Flash readback failed")
    print("Full sector 0 verified", flush=True)


def monitor(port, reports=5, *, lcd=False):
    port.timeout = 1.25
    start = time.monotonic()
    last = None
    count = 0
    spi_ok = art_ready = False
    last_frames = None
    advances = 0
    while time.monotonic() - start < reports + 4:
        line = port.read_until(b"\n", size=128)
        if not line:
            continue
        print(f"+{time.monotonic()-start:.3f}s {line!r}", flush=True)
        if b"ERROR" in line:
            raise RuntimeError("Device error")
        if lcd and line.rstrip() == b"LCD SPI OK":
            spi_ok = True
        elif lcd and line.rstrip() == b"ART READY":
            art_ready = True
        elif lcd and line.startswith(b"ART "):
            phase, frames = map(int, line.split()[1:])
            if not (0 <= phase < 30 and 0 <= frames < 2**32):
                raise RuntimeError("Invalid art status")
            if last_frames is not None:
                if frames <= last_frames:
                    raise RuntimeError("Art frame counter stalled or reset")
                advances += 1
            last_frames = frames
        elif line.startswith(b"PANEL "):
            effect, level, lost, errors, scans = map(int, line.split()[1:])
            if not (0 <= effect <= 3 and 0 <= level <= 100 and lost == errors == 0):
                raise RuntimeError("Panel status failure")
            if last is not None and not 980 <= (scans - last) % 2**32 <= 1020:
                raise RuntimeError("Unexpected input scan cadence")
            last = scans
            count += 1
        else:
            continue
        if count >= reports and (not lcd or (spi_ok and art_ready and advances >= 2)):
            return
    if lcd and count >= reports:
        raise RuntimeError(f"Incomplete LCD startup: SPI OK={spi_ok}, ART READY={art_ready}, advances={advances}")
    raise RuntimeError("No continuous panel heartbeat")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("action", choices=("check", "ram", "lcd", "flash", "reset", "monitor"))
    ap.add_argument("--port")
    args = ap.parse_args()
    if args.action == "check":
        for name in ("panel", "panel-lcd", "panel-flash"):
            image(name)
        return
    if cv.ACTIVE.exists():
        raise RuntimeError("Active CV6 session. Refusing access.")
    name = board.select_port(args.port)
    print(name, args.action, flush=True)
    if args.action in ("reset", "monitor"):
        with board.open_port(name, 115200, "N") as port:
            if args.action == "reset":
                board.reset(port)
            monitor(port)
        return
    data = image({"ram": "panel", "lcd": "panel-lcd", "flash": "panel-flash"}[args.action])
    with board.open_port(name, 57600, "E") as port:
        if args.action == "flash":
            before = read_known_sector(port, data.ljust(board.SECTOR_SIZE, b"\xff"))
            flash(port, data, before)
            board.command(port, 0x21)
            board.send_ack(port, board.checked(struct.pack(">I", board.BASE)))
            port.baudrate = 115200
            port.parity = "N"
        else:
            cv.load_sram(port, data)
        monitor(port, lcd=args.action == "lcd")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"ERROR: {exc}")
