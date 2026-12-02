#!/usr/bin/env python3
"""
Interactive Host Simulator for VxWorks 7 on QEMU (WSL).
Listens on TCP 0.0.0.0:5555. Inside QEMU, VxWorks connects to 10.0.2.2:5555.

Supports two Raj Kamal case studies:
  1. ACVM (Coffee / Chocolate Vending Machine):
       - Send coins (1, 2, 5) or pick item (espresso=5, latte=8, choc=10)
       - Displays live LCD messages sent from VxWorks tasks
  2. ACC (Adaptive Cruise Control):
       - Displays live telemetry from VxWorks ACC tasks
       - Lets you change front-car distance or target speed on the fly
"""

import socket
import threading
import sys


def rx_loop(conn: socket.socket) -> None:
    try:
        while True:
            data = conn.recv(1024)
            if not data:
                print("\n[Host] VxWorks disconnected.")
                break
            for line in data.decode(errors="replace").splitlines():
                print(f"\r[VxWorks] {line}")
            print("> ", end="", flush=True)
    except OSError:
        pass


def run_acvm(conn: socket.socket) -> None:
    print("\n--- ACVM Coffee/Chocolate Vending Machine ---")
    print("Commands: 1 | 2 | 5 (insert coin), espresso | latte | choc (select), q (quit)")
    while True:
        cmd = input("> ").strip().lower()
        if cmd in ("q", "quit"):
            conn.sendall(b"QUIT\n")
            break
        elif cmd in ("1", "2", "5"):
            conn.sendall(f"COIN {cmd}\n".encode())
        elif cmd == "espresso":
            conn.sendall(b"ITEM 5\n")
        elif cmd == "latte":
            conn.sendall(b"ITEM 8\n")
        elif cmd == "choc":
            conn.sendall(b"ITEM 10\n")
        else:
            print("Unknown command. Use: 1, 2, 5, espresso, latte, choc, q")


def run_acc(conn: socket.socket) -> None:
    print("\n--- Adaptive Cruise Control (ACC) ---")
    print("Commands: d <meters> (front car distance), t <kmh> (target speed), q (quit)")
    while True:
        cmd = input("> ").strip().lower()
        if cmd in ("q", "quit"):
            conn.sendall(b"QUIT\n")
            break
        elif cmd.startswith("d "):
            conn.sendall(f"DIST {cmd[2:].strip()}\n".encode())
        elif cmd.startswith("t "):
            conn.sendall(f"TARGET {cmd[2:].strip()}\n".encode())
        else:
            print("Unknown command. Use: d <meters>, t <kmh>, q")


def main() -> None:
    mode = input("Select simulator mode: [1] Vending Machine (ACVM)  [2] Cruise Control (ACC): ").strip()
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("0.0.0.0", 5555))
    srv.listen(1)
    print("[Host] Listening on 0.0.0.0:5555 ... Waiting for VxWorks (connect to 10.0.2.2:5555)...")

    conn, addr = srv.accept()
    print(f"[Host] VxWorks connected from {addr}")
    threading.Thread(target=rx_loop, args=(conn,), daemon=True).start()

    try:
        if mode == "2":
            run_acc(conn)
        else:
            run_acvm(conn)
    finally:
        conn.close()
        srv.close()


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(0)
