#!/usr/bin/env python3
import argparse, time
import serial

def main():
    ap = argparse.ArgumentParser(description="Test UART commands for proyecto_final")
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--cmd", action="append", default=[], help="Command to send, repeatable")
    ap.add_argument("--timeout", type=float, default=1.0)
    args = ap.parse_args()
    cmds = args.cmd or ["GET"]
    with serial.Serial(args.port, args.baud, timeout=args.timeout) as p:
        time.sleep(0.3)
        p.reset_input_buffer()
        for c in cmds:
            p.write((c + "\n").encode())
            time.sleep(0.3)
            out = b""
            end = time.time() + args.timeout
            while time.time() < end:
                chunk = p.read(256)
                if chunk:
                    out += chunk
                    end = time.time() + 0.15
            print(f"> {c}")
            print(out.decode("utf-8", "replace").strip())

if __name__ == "__main__":
    main()
