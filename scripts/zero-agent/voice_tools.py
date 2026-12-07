import json
import array
import os
from pathlib import Path
import re
import select
import signal
import subprocess
import sys
import tempfile
import time
import wave

ROOT = Path(__file__).resolve().parent
WORKER = [str(ROOT / 'voice-env/bin/python'), str(ROOT / 'voice_worker.py')]
SETTINGS = ROOT / '.voice-settings.json'
CACHE = Path.home() / '.cache/zero-voice'

def enabled():
    if not SETTINGS.exists(): return False
    try: return bool(json.loads(SETTINGS.read_text()).get('speak', False))
    except (ValueError, OSError) as error:
        print('Voice settings error:', error, flush=True)
        return False

def set_enabled(value):
    SETTINGS.write_text(json.dumps({'speak': bool(value)}))

def run_worker(operation, audio, text=None):
    env = os.environ.copy()
    env.update({'OMP_NUM_THREADS': '1', 'OPENBLAS_NUM_THREADS': '1'})
    p = subprocess.Popen(WORKER + [operation, str(audio)], stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                         start_new_session=True, env=env)
    try:
        output, errors = p.communicate(text, timeout=180)
    except (KeyboardInterrupt, subprocess.TimeoutExpired):
        os.killpg(p.pid, signal.SIGTERM)
        try: p.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            os.killpg(p.pid, signal.SIGKILL); p.communicate()
        raise
    if p.returncode:
        raise RuntimeError(errors[-1200:] or 'Speech model failed')
    return json.loads(output)

def cache_directory():
    CACHE.mkdir(parents=True, exist_ok=True, mode=0o700)
    return CACHE

def speak(text):
    mute = subprocess.run(['pactl', 'get-sink-mute', '@DEFAULT_SINK@'], capture_output=True, text=True)
    if mute.returncode:
        raise RuntimeError(mute.stderr.strip() or 'Speaker status unavailable')
    if 'yes' in mute.stdout:
        raise RuntimeError('Speaker is muted. Unlock or unmute the device.')
    text = re.sub(r'```.*?```', ' Code is shown on screen. ', text, flags=re.S)
    text = re.sub(r'\[([^\]]+)\]\([^)]+\)', r'\1', text)
    text = re.sub(r'[`*#]', '', text).strip()
    if not text: return
    if len(text) > 1800:
        print('Reading the first part; full reply is on screen.', flush=True)
        text = text[:1800]
    with tempfile.TemporaryDirectory(dir=cache_directory()) as folder:
        audio = Path(folder) / 'reply.wav'
        print('Preparing speech... Ctrl+C stops.', flush=True)
        run_worker('speak', audio, text)
        p = subprocess.Popen(['paplay', '--client-name=Zero Voice', str(audio)],
                             stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                             text=True, start_new_session=True)
        try:
            _, errors = p.communicate(timeout=180)
            if p.returncode: raise RuntimeError(errors.strip() or 'Speaker playback failed')
        except (KeyboardInterrupt, subprocess.TimeoutExpired):
            os.killpg(p.pid, signal.SIGTERM); p.communicate(); raise

def record(audio, seconds=None):
    raw = Path(str(audio) + '.raw')
    command = ['parec', '--device=alsa_input.platform-sound.stereo-fallback',
               '--rate=48000', '--format=s16le', '--channels=2', '--raw']
    with raw.open('wb') as output:
        p = subprocess.Popen(command, stdout=output, stderr=subprocess.PIPE,
                             start_new_session=True)
        try:
            print('Opening microphone...', flush=True)
            startup_deadline = time.monotonic() + 10
            while raw.stat().st_size < 1920:
                if p.poll() is not None:
                    raise RuntimeError(p.stderr.read().decode() or 'Microphone stopped')
                if time.monotonic() > startup_deadline:
                    raise RuntimeError('Microphone did not deliver audio')
                time.sleep(.05)
            print('Recording. Enter stops (max 30s).', flush=True)
            deadline = time.monotonic() + (seconds if seconds is not None else 30)
            while time.monotonic() < deadline:
                if p.poll() is not None:
                    raise RuntimeError(p.stderr.read().decode() or 'Microphone stopped')
                interval = min(.2, max(0, deadline - time.monotonic()))
                if seconds is None:
                    ready, _, _ = select.select([sys.stdin], [], [], interval)
                    if ready:
                        if not sys.stdin.readline(): raise EOFError('Recording cancelled')
                        break
                else:
                    time.sleep(interval)
        finally:
            if p.poll() is None: os.killpg(p.pid, signal.SIGTERM)
            p.communicate(timeout=5)
    data = raw.read_bytes()
    raw.unlink()
    if len(data) < 19200: raise RuntimeError('Recording was too short')
    samples = array.array('h', data[:len(data) // 4 * 4])[::2]
    mono = array.array('h', (sum(samples[i:i+3]) // len(samples[i:i+3])
                             for i in range(0, len(samples), 3)))
    with wave.open(str(audio), 'wb') as wav:
        wav.setnchannels(1); wav.setsampwidth(2); wav.setframerate(16000)
        wav.writeframes(mono.tobytes())

def listen():
    with tempfile.TemporaryDirectory(dir=cache_directory()) as folder:
        audio = Path(folder) / 'input.wav'
        record(audio)
        print('Recognizing speech...', flush=True)
        text = run_worker('transcribe', audio)['text']
    if not text:
        print('No speech recognized.', flush=True)
        return ''
    print('Heard: ' + text, flush=True)
    correction = input('Enter sends; retype to edit; /cancel: ').strip()
    return '' if correction == '/cancel' else correction or text

def wake_listen():
    env = os.environ.copy()
    env.update({'OMP_NUM_THREADS': '1', 'OPENBLAS_NUM_THREADS': '1'})
    with tempfile.TemporaryDirectory(dir=cache_directory()) as folder:
        audio = Path(folder) / 'command.wav'
        with (Path(folder) / 'wake-error.log').open('w+') as errors:
            command = [str(ROOT / 'voice-env/bin/python'), str(ROOT / 'wake_worker.py'),
                       '--output', str(audio)]
            p = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=errors,
                                 stdin=subprocess.DEVNULL, text=True, env=env, start_new_session=True)
            print('Loading wake detector. Enter cancels.', flush=True)
            recorded = False
            try:
                while True:
                    ready, _, _ = select.select([p.stdout, sys.stdin], [], [], .2)
                    if sys.stdin in ready:
                        typed = sys.stdin.readline().strip()
                        return typed or None
                    if p.stdout in ready:
                        line = p.stdout.readline()
                        if not line:
                            if p.poll() is not None: break
                            continue
                        event = json.loads(line)
                        if event.get('event') == 'ready':
                            print('Say "' + event.get('phrase', 'Zero') + '"; Enter cancels.', flush=True)
                        elif event.get('event') == 'detected':
                            print('Wake word heard. Speak now (8 seconds).', flush=True)
                        elif event.get('event') == 'recorded':
                            recorded = True
                    if p.poll() is not None: break
                if p.wait() or not recorded:
                    errors.seek(0)
                    raise RuntimeError(errors.read()[-1200:] or 'Wake detector ended without a recording')
            finally:
                if p.poll() is None:
                    os.killpg(p.pid, signal.SIGTERM)
                    try: p.wait(timeout=5)
                    except subprocess.TimeoutExpired: os.killpg(p.pid, signal.SIGKILL); p.wait()
            print('Recognizing command...', flush=True)
            text = run_worker('transcribe', audio)['text']
    if not text:
        print('No speech recognized.', flush=True)
        return ''
    print('Heard: ' + text, flush=True)
    correction = input('Enter sends; retype to edit; /cancel: ').strip()
    return '' if correction == '/cancel' else correction or text

def handle_command(message):
    if message == '/wake':
        try: return wake_listen() or ''
        except (KeyboardInterrupt, EOFError): print('Wake listening cancelled.', flush=True)
        except Exception as error: print('Wake detector failed:', error, flush=True)
        return ''
    if message == '/mic':
        try: return listen()
        except (KeyboardInterrupt, EOFError): print('Recording cancelled.', flush=True)
        except Exception as error: print('Voice input failed:', error, flush=True)
        return ''
    if message in ('/voice', '/voice on', '/voice off'):
        value = not enabled() if message == '/voice' else message.endswith('on')
        set_enabled(value)
        print('Spoken replies ' + ('on' if value else 'off'), flush=True)
        return ''
    if message.startswith('/say '):
        try: speak(message[5:])
        except KeyboardInterrupt: print('Speech stopped.', flush=True)
        except Exception as error: print('Speech failed:', error, flush=True)
        return ''
    return message

def speak_reply(text):
    if enabled():
        try: speak(text)
        except KeyboardInterrupt: print('Speech stopped.', flush=True)
        except Exception as error: print('Speech failed:', error, flush=True)

def main():
    print('Voice Tools\n1. Record and transcribe\n2. Read text aloud\nq. Exit')
    while True:
        try: choice = input('\nChoice> ').strip()
        except (EOFError, KeyboardInterrupt): return
        if choice == 'q': return
        if choice == '1':
            text = handle_command('/mic')
            if text: print('Transcript: ' + text, flush=True)
        elif choice == '2':
            handle_command('/say ' + input('Text> '))

if __name__ == '__main__':
    main()
