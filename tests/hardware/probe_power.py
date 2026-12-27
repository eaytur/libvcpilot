"""Finds out which dark modes a monitor wakes from without its power button.

Run it by hand and stay at the desk: it asks what you see. Usage:

    python tests/hardware/probe_power.py
"""

import sys
import time

import vcpilot

POWER = 0xD6
# States 4 (standby) and 5 (full off) are covered by the hardware tests.
STATES = {2: "MCCS state 2, light sleep", 3: "MCCS state 3, deeper sleep"}
DARK_SECONDS = 8
WAKE_SECONDS = 15


def ask(question):
    while True:
        answer = input(f"  {question} [y/n] ").strip().lower()
        if answer in ("y", "n"):
            return "yes" if answer == "y" else "no"


def attempt(action):
    try:
        action()
        return "ok"
    except vcpilot.Error as error:
        return error.code.name


def listed(monitor):
    return "yes" if monitor.id in [m.id for m in vcpilot.list_monitors()] else "no"


def probe_state(monitor, state):
    input(f"\n{monitor.model}: {STATES[state]}. Move this window to ANOTHER screen, "
          "then press Enter.")
    sent = attempt(lambda: monitor.write_raw_vcp(POWER, state))
    time.sleep(DARK_SECONDS)
    seen = listed(monitor)
    woke = attempt(monitor.power_on)
    time.sleep(WAKE_SECONDS)
    dark = ask("Did the screen go dark?")
    back = ask("Is it on again, without you pressing its button?")
    if back == "no":
        input("  Turn it on with its button, wait for the picture, then press Enter.")
    return (f"{monitor.model} | state {state} | sent: {sent} | dark: {dark} | "
            f"visible to Windows while dark: {seen} | wake command: {woke} | back: {back}")


def probe_signal_loss():
    """Windows stops the video signal, as it does when the PC shuts down."""
    import ctypes

    input("\nAll screens: Windows stops the picture for a few seconds. Do not touch the "
          "mouse or keyboard after you press Enter.")
    time.sleep(1)
    user32 = ctypes.windll.user32
    broadcast, syscommand, monitor_power = 0xFFFF, 0x0112, 0xF170
    user32.PostMessageW(broadcast, syscommand, monitor_power, 2)
    time.sleep(DARK_SECONDS + 7)
    user32.mouse_event(1, 1, 1, 0, 0)  # a tiny mouse move wakes the screens
    time.sleep(WAKE_SECONDS)
    dark = ask("Did all screens go dark?")
    back = ask("Are all screens on again, without you pressing a button?")
    led = input("  What did the power LEDs do while dark (off, on, blinking)? ").strip()
    return f"all screens | no signal | dark: {dark} | back: {back} | LED: {led}"


def main():
    results = []
    for monitor in vcpilot.list_monitors():
        if monitor.kind != vcpilot.MonitorKind.external:
            continue
        for state in STATES:
            results.append(probe_state(monitor, state))
    if sys.platform == "win32":
        results.append(probe_signal_loss())
    print("\n--- copy from here ---")
    print("\n".join(results))


if __name__ == "__main__":
    main()
