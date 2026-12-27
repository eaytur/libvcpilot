import pytest
import vcpilot


def pytest_addoption(parser):
    parser.addoption("--power", action="store_true",
                     help="also test standby; every external screen goes dark for a few seconds")
    parser.addoption("--full-off", action="store_true",
                     help="also test full power off; you may need the monitor's button afterwards")
    parser.addoption("--switch-input", type=lambda text: int(text, 0), metavar="CODE",
                     help="also switch external monitors to this input and back, e.g. 0x11 for HDMI 1")


def pytest_report_header(config):
    lines = ["monitors:"]
    for monitor in vcpilot.list_monitors():
        lines.append(f"  {monitor.id}  {monitor.model}  ({monitor.kind.name})")
    return lines


def pytest_generate_tests(metafunc):
    if "monitor" in metafunc.fixturenames:
        monitors = vcpilot.list_monitors()
        metafunc.parametrize("monitor", monitors, ids=[m.id for m in monitors])
