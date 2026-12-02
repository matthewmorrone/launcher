import json
from pathlib import Path


def apply(enabled, led_root=Path('/sys/class/leds'), state=Path('/run/cardputer-led-state.json')):
    led = led_root / 'ACT'
    if not (led / 'brightness').exists():
        return
    saved = json.loads(state.read_text()) if state.exists() else None
    if enabled:
        if saved is None:
            return
        (led / 'trigger').write_text(saved['trigger'])
        if saved['trigger'] == 'none':
            (led / 'brightness').write_text(saved['brightness'])
        state.unlink()
        return
    if saved is None:
        triggers = (led / 'trigger').read_text().split()
        selected = next((value[1:-1] for value in triggers if value.startswith('[') and value.endswith(']')), 'none')
        saved = {'trigger': selected, 'brightness': (led / 'brightness').read_text().strip()}
        temporary = state.with_suffix('.tmp')
        temporary.write_text(json.dumps(saved))
        temporary.replace(state)
    (led / 'trigger').write_text('none')
    (led / 'brightness').write_text('0')


if __name__ == '__main__':
    apply(not Path('/home/pi/.config/cardputerzero/status-leds-off').exists())
