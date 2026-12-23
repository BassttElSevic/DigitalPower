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

OLD_PANEL_SECTOR = "71aedc1eff460f09a0f0feaf15bd96da5466ab061619eeafd7cdeb8f30e5d72f"
LED_SHA = "b5f05cfd50ec2d2197461b0b328da81218bf32d8c3a305ed7761d9c0c80359d4"
BLANK = b"\xff" * board.SECTOR_SIZE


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
    forbidden = ("MP2984_", "INA236_", "I2C", "Power_", "Telemetry_", "power_task")
    if name == "panel-flash":
        reachable = subprocess.check_output(["arm-none-eabi-nm", HERE / "build/panel-reachable.elf"], text=True)
        if any(word in reachable for word in forbidden) or "power_task" in symbols:
            raise RuntimeError("Power task or power call reachable from panel")
        required = {"I2C_Init", "MP2984_EnableCV6", "MP2984_Disable", "MP2984_ConfigureCV6",
                    "INA236_Init", "INA236_CurrentUa", "Power_HoldCV6", "Power_GetData",
                    "Telemetry_Session", "scan_task", "panel_task"}
        defined = {line.split()[-1] for line in symbols.splitlines() if len(line.split()) == 3}
        if required - defined:
            raise RuntimeError(f"Missing functions: {required - defined}")
    elif any(word in symbols for word in forbidden) or b"CV6" in data:
        raise RuntimeError("Unexpected power code in panel image")
    if not 256 < len(data) <= board.SECTOR_SIZE or len(data) % 4 or b"PANEL_RTOS" not in data:
        raise RuntimeError("Not a panel image")
    vectors = struct.unpack_from("<54I", data)
    if vectors[0] != 0x20040000:
        raise RuntimeError("Wrong stack top")
    lookup = {line.split()[-1]: int(line.split()[0], 16) for line in symbols.splitlines()
              if len(line.split()) == 3}
    for i, handler in ((1, "Reset_Handler"), (11, "vPortSVCHandler"), (14, "xPortPendSVHandler"),
                       (15, "xPortSysTickHandler"), (53, "USART1_IRQHandler")):
        pc = vectors[i]
        if not (pc & 1 and base < pc < base + len(data) and pc - 1 == lookup[handler]):
            raise RuntimeError(f"Wrong {handler} vector")
    print(name, len(data), hashlib.sha256(data).hexdigest(), flush=True)
    return data


def read_known_sector(port, target):
    board.reset(port)
    board.identify(port)
    before = board.read_flash(port, board.SECTOR_SIZE)
    old = (HERE.parent / "ws-pride/build/led.bin").read_bytes()
    if hashlib.sha256(old).hexdigest() != LED_SHA:
        raise RuntimeError("Old ws-pride image has changed")
    if (before not in (old.ljust(board.SECTOR_SIZE, b"\xff"), target)
            and hashlib.sha256(before).hexdigest() != OLD_PANEL_SECTOR):
        raise RuntimeError("Not the expected ws-pride or panel firmware. No overwrite.")
    return before


def flash(port, data, before):
    target = data.ljust(board.SECTOR_SIZE, b"\xff")
    if before == target:
        print("Sector already matches the verified image")
        return
    folder = HERE / "backup"
    folder.mkdir(exist_ok=True)
    backup = folder / f"sector0-before-{time.time_ns()}.bin"
    with backup.open("xb") as f:
        f.write(before)
    if backup.read_bytes() != before:
        raise RuntimeError("Backup verification failed")
    print("Original verified:", backup, flush=True)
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


def monitor(port, reports=5):
    port.timeout = 1.25
    start = time.monotonic()
    last = None
    count = 0
    while time.monotonic() - start < reports + 4:
        line = port.read_until(b"\n", size=128)
        if not line:
            continue
        print(f"+{time.monotonic()-start:.3f}s {line!r}", flush=True)
        if b"ERROR" in line:
            raise RuntimeError("Device error")
        if not line.startswith(b"PANEL "):
            continue
        effect, level, lost, errors, scans = map(int, line.split()[1:])
        if not (0 <= effect <= 2 and 0 <= level <= 100 and lost == errors == 0):
            raise RuntimeError("Panel status failure")
        if last is not None and not 980 <= (scans - last) % 2**32 <= 1020:
            raise RuntimeError("Unexpected input scan cadence")
        last = scans
        count += 1
        if count >= reports:
            return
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
        monitor(port)


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, subprocess.CalledProcessError) as exc:
        sys.exit(f"ERROR: {exc}")
