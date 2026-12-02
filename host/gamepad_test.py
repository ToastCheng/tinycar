#!/usr/bin/env python3
"""Print live gamepad axes/buttons so you can find the right mapping
for tiny_car_control.py (AXIS_STEER / AXIS_THROTTLE / BRAKE_BUTTONS).

Usage: python3 gamepad_test.py
Move the stick and press buttons; watch which index changes. Ctrl-C to quit.
"""

import sys
import time

import pygame


def main():
    pygame.init()
    pygame.joystick.init()
    if pygame.joystick.get_count() == 0:
        sys.exit("no gamepad found - pair/connect it first")

    for i in range(pygame.joystick.get_count()):
        j = pygame.joystick.Joystick(i)
        j.init()
        print(f"[{i}] {j.get_name()} "
              f"({j.get_numaxes()} axes, {j.get_numbuttons()} buttons)")

    pad = pygame.joystick.Joystick(0)
    print("using joystick 0 - move sticks / press buttons (Ctrl-C to quit)\n")

    try:
        while True:
            pygame.event.pump()
            axes = "  ".join(f"a{i}:{pad.get_axis(i):+.2f}"
                              for i in range(pad.get_numaxes()))
            buttons = " ".join(str(i) for i in range(pad.get_numbuttons())
                               if pad.get_button(i))
            print(f"\r{axes}   buttons: [{buttons}]   ", end="", flush=True)
            time.sleep(0.1)
    except KeyboardInterrupt:
        print("\nbye")


if __name__ == "__main__":
    main()
