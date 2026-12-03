#!/usr/bin/env python3
"""Prueba T08: 100 comandos GET seguidos deben producir 100 respuestas.

Uso:
    ~/.platformio/penv/bin/python tools/test_100_comandos.py --port /dev/ttyACM0

Variante A: un comando, espera su respuesta, siguiente (100 veces).
Variante B: 20 grupos de 5 comandos en un solo write (el buffer RX es de 128 B,
            un grupo de 5 ocupa 20 B y no lo desborda).
"""
import argparse
import time

import serial


def read_lines(port, count, timeout):
    lines = []
    buf = b""
    end = time.monotonic() + timeout
    while len(lines) < count and time.monotonic() < end:
        buf += port.read(256)
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            text = raw.decode("utf-8", "replace").strip()
            if text:
                lines.append(text)
    return lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()

    ok_a = bad_a = 0
    with serial.Serial(args.port, args.baud, timeout=0.05) as port:
        time.sleep(0.3)
        port.reset_input_buffer()

        t0 = time.monotonic()
        for _ in range(100):
            port.write(b"GET\n")
            got = read_lines(port, 1, 1.0)
            if got and got[0].startswith("OK T="):
                ok_a += 1
            else:
                bad_a += 1
        dt_a = time.monotonic() - t0

        time.sleep(0.3)
        port.reset_input_buffer()
        ok_b = total_b = 0
        t0 = time.monotonic()
        for _ in range(20):
            port.write(b"GET\n" * 5)
            got = read_lines(port, 5, 1.5)
            total_b += 5
            ok_b += sum(1 for line in got if line.startswith("OK T="))
        dt_b = time.monotonic() - t0

    print(f"A) uno por uno : {ok_a}/100 respuestas validas, {bad_a} perdidas, {dt_a:.2f} s")
    print(f"B) 20x5 en rafaga: {ok_b}/{total_b} respuestas validas, {total_b - ok_b} perdidas, {dt_b:.2f} s")
    passed = ok_a == 100 and ok_b == total_b
    print("RESULTADO:", "PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
