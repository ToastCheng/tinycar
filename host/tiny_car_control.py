#!/usr/bin/env python3
"""tiny_car host controller: gamepad -> UDP -> ESP32-S3 car.

Setup:
  1. Power on the car; it starts a WiFi AP: SSID "tiny_car", password "tinycar123"
  2. Connect this computer to that WiFi
  3. Pair/connect the gamepad (Joy-Con via Bluetooth, DualSense via USB or Bluetooth)
  4. pip3 install pygame
  5. python3 tiny_car_control.py

Controls (default):
  Left stick: forward/back = throttle, left/right = steering
  Any brake button (cross / L1 / R1): stop
  Ctrl-C: stop and exit

The script sends a command every 50 ms; the car stops the motors by itself
if no command arrives within 500 ms (wireless fail-safe).
"""

import socket
import sys
import time

import pygame

CAR_IP = "192.168.4.1"   # ESP32-S3 SoftAP default address
CAR_PORT = 3333

SEND_PERIOD_S = 0.05     # command rate: 20 Hz
DEADZONE = 0.15          # ignore stick drift below this
TURN_GAIN = 0.6          # how strongly the stick X axis steers

AXIS_STEER = 0           # left stick X
AXIS_THROTTLE = 1        # left stick Y (up is negative on most controllers)
BRAKE_BUTTONS = {0, 4, 5}  # cross (DualSense), L1, R1; adjust for your gamepad


def apply_deadzone(v):
    return 0.0 if abs(v) < DEADZONE else v


def mix(steer, throttle):
    """Arcade mix: one stick controls both throttle and steering."""
    left = throttle + steer * TURN_GAIN
    right = throttle - steer * TURN_GAIN
    peak = max(1.0, abs(left), abs(right))   # normalize if over 100%
    return round(left / peak * 100), round(right / peak * 100)


def main():
    pygame.init()
    pygame.joystick.init()
    if pygame.joystick.get_count() == 0:
        sys.exit("no gamepad found - pair/connect it first")

    pad = pygame.joystick.Joystick(0)
    pad.init()
    print(f"gamepad: {pad.get_name()} "
          f"({pad.get_numaxes()} axes, {pad.get_numbuttons()} buttons)")
    print(f"sending to {CAR_IP}:{CAR_PORT} - Ctrl-C to quit")

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

    def send(cmd):
        sock.sendto(cmd.encode(), (CAR_IP, CAR_PORT))

    try:
        while True:
            pygame.event.pump()

            steer = apply_deadzone(pad.get_axis(AXIS_STEER))
            throttle = apply_deadzone(-pad.get_axis(AXIS_THROTTLE))

            if any(pad.get_button(b) for b in BRAKE_BUTTONS):
                send("STOP")
            else:
                left, right = mix(steer, throttle)
                send(f"D {left} {right}")

            time.sleep(SEND_PERIOD_S)
    except KeyboardInterrupt:
        pass
    finally:
        send("STOP")
        print("\nstopped, bye")


if __name__ == "__main__":
    main()
