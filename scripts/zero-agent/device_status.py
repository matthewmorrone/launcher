#!/usr/bin/env python3
"""Device status for the Cardputer Zero terminal."""

import os
import socket
import textwrap
import time


def uptime_text():
    try:
        with open("/proc/uptime", encoding="ascii") as uptime_file:
            seconds = int(float(uptime_file.readline().split()[0]))
    except (OSError, ValueError, IndexError, OverflowError):
        return "unavailable"

    days, seconds = divmod(seconds, 86400)
    hours, seconds = divmod(seconds, 3600)
    minutes, seconds = divmod(seconds, 60)
    clock = f"{hours:02d}:{minutes:02d}:{seconds:02d}"
    return f"{days}d {clock}" if days else clock


def free_disk_text():
    try:
        stats = os.statvfs("/")
    except OSError:
        return "unavailable"

    free = stats.f_bavail * stats.f_frsize
    units = ("B", "KiB", "MiB", "GiB", "TiB", "PiB")
    unit = 0
    while free >= 1024 and unit < len(units) - 1:
        free /= 1024
        unit += 1
    return f"{free:.1f} {units[unit]}" if unit else f"{free} B"


def main():
    while True:
        print("\x1b[2J\x1b[HDevice Status\n")
        print(textwrap.fill(f"Host: {socket.gethostname()}", width=38,
                            subsequent_indent="      "))
        print(f"Uptime: {uptime_text()}")
        print(f"Free disk (/): {free_disk_text()}")
        print("Local time: " + time.strftime("%Y-%m-%d %H:%M:%S"))
        print("\nr: refresh  q / Enter: exit")

        while True:
            try:
                choice = input("> ").strip().lower()
            except (EOFError, KeyboardInterrupt):
                print()
                return
            if choice in ("q", ""):
                return
            if choice == "r":
                break


if __name__ == "__main__":
    main()
