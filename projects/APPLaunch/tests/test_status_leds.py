import importlib.util
import json
from pathlib import Path
import tempfile

path = Path(__file__).resolve().parents[1] / 'APPLaunch/leds/cardputer-leds.py'
spec = importlib.util.spec_from_file_location('cardputer_leds', path)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as temporary:
    root = Path(temporary)
    led = root / 'ACT'
    led.mkdir()
    (led / 'trigger').write_text('none [actpwr] mmc0')
    (led / 'brightness').write_text('255')
    rail = root / 'ext_5v_out'
    rail.mkdir()
    (rail / 'brightness').write_text('1')
    state = root / 'state.json'
    module.apply(False, root, state)
    assert (led / 'brightness').read_text() == '0'
    assert (led / 'trigger').read_text() == 'none'
    module.apply(False, root, state)
    assert json.loads(state.read_text())['trigger'] == 'actpwr'
    module.apply(True, root, state)
    assert (led / 'trigger').read_text() == 'actpwr'
    assert not state.exists()
    assert (rail / 'brightness').read_text() == '1'
    module.apply(False, root / 'missing', state)
    assert not state.exists()
print('LED off/on, saved trigger, missing hardware, and power-output isolation passed')
