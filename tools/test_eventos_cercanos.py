#!/usr/bin/env python3
"""Prueba de concurrencia: comandos enviados juntos y una condicion limite.

Uso:
    python3 tools/test_eventos_cercanos.py --port /dev/ttyACM0

La rafaga se escribe en un solo syscall: el MCU recibe tres lineas seguidas
sin tiempo para terminar una antes de que llegue la siguiente.
"""
import argparse
import time

import serial


def read_until(serial_port, expected_count, timeout):
    lines = []
    marks = []
    start = time.monotonic()
    deadline = start + timeout
    while len(lines) < expected_count and time.monotonic() < deadline:
        chunk = serial_port.read(256)
        if not chunk:
            continue
        text = chunk.decode("utf-8", "replace")
        for raw in text.splitlines():
            line = raw.strip()
            if line:
                lines.append(line)
                marks.append(time.monotonic() - start)
    return lines, marks


def show(title, lines, marks):
    print(f"\n{title}")
    for mark, line in zip(marks, lines):
        print(f"  [{mark:7.4f} s] {line}")
    return lines


def main():
    parser = argparse.ArgumentParser(description="Prueba de eventos cercanos por UART")
    parser.add_argument("--port", default="/dev/ttyACM0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--timeout", type=float, default=2.0)
    args = parser.parse_args()

    passed = True
    with serial.Serial(args.port, args.baud, timeout=0.05) as port:
        time.sleep(0.3)
        port.reset_input_buffer()

        # Caso A: tres eventos casi simultaneos en el bus.
        t0 = time.monotonic()
        port.write(b"SET TH 20\nMUTE\nGET\n")
        lines, marks = read_until(port, 3, args.timeout)
        print(f"Rafaga enviada en un solo write: 22 bytes en {time.monotonic() - t0:.6f} s")
        lines = show("Respuestas:", lines, marks)

        expected = ["OK TH=20", "OK MUTE=1", "TH=20 ST=ALARM"]
        for fragment in expected:
            if not any(fragment in line for line in lines):
                print(f"FALLO: falta '{fragment}'")
                passed = False
        if any("ERR " in line for line in lines):
            print("FALLO: aparecio ERR en la rafaga")
            passed = False

        # Caso B: valor fuera de rango no debe alterar el umbral.
        time.sleep(0.2)
        port.reset_input_buffer()
        port.write(b"SET TH 80\nGET\n")
        lines, _ = read_until(port, 2, args.timeout)
        lines = show("Condicion limite:", lines, [0.0] * len(lines))
        if not any("ERR RANGE" in line for line in lines):
            print("FALLO: SET TH 80 no devolvio ERR RANGE")
            passed = False
        if not any("TH=20" in line for line in lines):
            print("FALLO: el umbral cambio con un valor invalido")
            passed = False

    print("\nRESULTADO:", "PASS" if passed else "FAIL")
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
