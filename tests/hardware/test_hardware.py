"""Checks libvcpilot against the monitors on this computer. See the README.

Every test puts back the setting it changed.
"""

import time

import pytest
import vcpilot
from vcpilot import Errc, Feature, MonitorKind

SETTLE = 0.5  # seconds a monitor gets to apply a change


def need(monitor, feature):
    if not monitor.supports(feature):
        pytest.skip(f"this monitor has no {feature.name}")


def test_finds_a_monitor():
    assert vcpilot.list_monitors(), "no monitor found"


def test_ids_are_unique_and_repeatable():
    ids = [m.id for m in vcpilot.list_monitors()]
    assert len(set(ids)) == len(ids)
    assert ids == [m.id for m in vcpilot.list_monitors()]


@pytest.mark.parametrize("name", ["brightness", "contrast", "volume"])
def test_percentage_setting(monitor, name):
    need(monitor, Feature[name])
    original = getattr(monitor, name)
    target = original - 10 if original >= 50 else original + 10
    try:
        setattr(monitor, name, target)
        time.sleep(SETTLE)
        # Some monitors have fewer than 100 steps, and laptop panels few levels.
        assert getattr(monitor, name) == pytest.approx(target, abs=5)
        assert getattr(monitor, name) != original
    finally:
        setattr(monitor, name, original)
    time.sleep(SETTLE)
    assert getattr(monitor, name) == pytest.approx(original, abs=1)


def test_input_is_readable(monitor):
    need(monitor, Feature.input)
    assert monitor.input > 0


def test_laptop_panel_refuses_everything_else(monitor):
    if monitor.kind != MonitorKind.built_in:
        pytest.skip("external monitor")
    with pytest.raises(vcpilot.Error) as error:
        monitor.standby()
    assert error.value.code == Errc.not_supported


def test_standby(monitor, request):
    if not request.config.getoption("--power"):
        pytest.skip("needs --power")
    need(monitor, Feature.power)
    monitor.standby()
    try:
        time.sleep(5)
    finally:
        monitor.power_on()
    time.sleep(5)
    if monitor.supports(Feature.brightness):
        assert 0 <= monitor.brightness <= 100, "the monitor did not come back"


def test_full_off(monitor, request):
    if not request.config.getoption("--full-off"):
        pytest.skip("needs --full-off")
    need(monitor, Feature.power)
    try:
        monitor.power_off()
    except vcpilot.Error as error:
        if error.code == Errc.not_supported:
            pytest.skip("this monitor has no full off")
        raise
    time.sleep(5)
    try:
        monitor.power_on()
        time.sleep(5)
        monitor.brightness
    except vcpilot.Error as error:
        pytest.fail(f"software could not wake it, press its power button: {error}")


def test_input_switch(monitor, request):
    target = request.config.getoption("--switch-input")
    if target is None:
        pytest.skip("needs --switch-input")
    need(monitor, Feature.input)
    original = monitor.input
    monitor.input = target
    try:
        time.sleep(5)
    finally:
        monitor.input = original
    time.sleep(5)
    assert monitor.input == original
