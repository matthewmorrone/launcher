import argparse
import json
from pathlib import Path
import resource
import select
import subprocess
import sys
import time
import wave
from collections import deque
import os
import signal
import ctypes

if sys.platform.startswith('linux'):
    parent_pid = os.getppid()
    if parent_pid == 1:
        raise SystemExit('Wake listener has no parent application')
    def parent_stopped(signum, frame):
        raise SystemExit(143)
    signal.signal(signal.SIGTERM, parent_stopped)
    if ctypes.CDLL(None, use_errno=True).prctl(1, signal.SIGTERM, 0, 0, 0):
        raise OSError(ctypes.get_errno(), 'Cannot bind wake listener to its parent')
    if os.getppid() != parent_pid:
        raise SystemExit(143)

import numpy as np

ROOT = Path(__file__).resolve().parent
FRAME = 2560

class ZeroKeywordModel:
    def __init__(self):
        from pocketsphinx import Decoder
        self.decoder = Decoder(lm=None, kws_threshold=1e-20, samprate=16000, loglevel='ERROR')
        self.decoder.add_keyphrase('wake', 'zero')
        grammar = '#JSGF V1.0; grammar verify; public <word> = zero | hero | cereal | sarah | sierra | siri | hello | hey | no | one | two | three | four | five | six | seven | eight | nine | ten;'
        self.decoder.add_fsg('verify', self.decoder.parse_jsgf(grammar))
        self.decoder.activate_search('wake')
        self.decoder.start_utt()
        self.recent = deque(maxlen=10)

    def reset(self):
        self.decoder.end_utt()
        self.decoder.activate_search('wake')
        self.decoder.start_utt()
        self.recent.clear()

    def predict(self, frame):
        audio = frame.tobytes()
        self.recent.append(audio)
        self.decoder.process_raw(audio, False, False)
        hyp = self.decoder.hyp()
        if hyp is None or 'zero' not in hyp.hypstr.split():
            return {'zero': 0.0}
        self.decoder.end_utt()
        self.decoder.activate_search('verify')
        self.decoder.start_utt()
        self.decoder.process_raw(b''.join(self.recent), False, True)
        self.decoder.end_utt()
        verified = self.decoder.hyp()
        detected = verified is not None and verified.hypstr.strip() == 'zero'
        self.decoder.activate_search('wake')
        self.decoder.start_utt()
        return {'zero': float(detected)}

class EnergyGatedDetector:
    def __init__(self, model):
        self.model = model
        self.history = deque(maxlen=5)
        self.remaining = 0
        self.active = False
        self.noise = 120.0

    def predict(self, frame):
        self.history.append(frame.copy())
        rms = float(np.sqrt(np.mean(frame.astype(np.float32) ** 2)))
        speech = rms > max(480, self.noise * 2.5)
        if speech:
            self.remaining = max(1, int(2 * 16000 / FRAME))
        elif self.remaining:
            self.remaining -= 1
        else:
            self.active = False
            self.noise = .98 * self.noise + .02 * min(rms, 480)
            return 0.0
        if not self.active:
            self.model.reset()
            self.active = True
            return max(prediction(self.model, item) for item in self.history)
        return prediction(self.model, frame)

def emit(event, **fields):
    print(json.dumps({'event': event, **fields}), flush=True)

def load_model(engine):
    if engine == 'zero': return ZeroKeywordModel()
    from openwakeword.model import Model
    folder = ROOT / 'wake-models'
    return Model(wakeword_models=[str(folder / 'hey_jarvis_v0.1.onnx')],
                 inference_framework='onnx', ncpu=1,
                 melspec_model_path=str(folder / 'melspectrogram.onnx'),
                 embedding_model_path=str(folder / 'embedding_model.onnx'))

def prediction(model, audio):
    return max(float(v) for v in model.predict(audio).values())

def metrics(started, cpu_started):
    elapsed = time.monotonic() - started
    return {'seconds': round(elapsed, 2),
            'cpu_percent_one_core': round(100 * (time.process_time() - cpu_started) / max(.001, elapsed), 1),
            'peak_rss_mib': round(resource.getrusage(resource.RUSAGE_SELF).ru_maxrss / 1024, 1)}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--benchmark', type=float)
    parser.add_argument('--test-wav')
    parser.add_argument('--listen-seconds', type=float)
    parser.add_argument('--output')
    parser.add_argument('--threshold', type=float, default=.5)
    parser.add_argument('--gain', type=float, default=8)
    parser.add_argument('--engine', choices=['zero', 'jarvis'], default='zero')
    parser.add_argument('--record-seconds', type=float, default=8)
    args = parser.parse_args()
    model = load_model(args.engine)
    detector = EnergyGatedDetector(model)
    if args.test_wav:
        with wave.open(args.test_wav) as wav:
            if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, 16000):
                raise ValueError('Wake test needs mono 16-bit 16 kHz WAV')
            audio = np.frombuffer(wav.readframes(wav.getnframes()), dtype=np.int16)
        audio = np.concatenate([np.zeros(16000, dtype=np.int16), audio, np.zeros(16000, dtype=np.int16)])
        scores = []
        for offset in range(0, len(audio), FRAME):
            chunk = audio[offset:offset + FRAME]
            if len(chunk) < FRAME: chunk = np.pad(chunk, (0, FRAME - len(chunk)))
            scores.append(detector.predict(chunk))
        emit('test', engine=args.engine, peak_score=round(max(scores), 4),
             score_kind='binary' if args.engine == 'zero' else 'confidence',
             detected=max(scores) >= args.threshold)
        return
    if args.benchmark:
        frame = np.zeros(FRAME, dtype=np.int16)
        started, cpu_started = time.monotonic(), time.process_time()
        step_times = []
        interval = FRAME / 16000
        for i in range(max(1, int(args.benchmark / interval))):
            step = time.monotonic(); detector.predict(frame)
            step_times.append(time.monotonic() - step)
            pause = started + (i + 1) * interval - time.monotonic()
            if pause > 0: time.sleep(pause)
        emit('benchmark', **metrics(started, cpu_started),
             mean_frame_ms=round(1000 * float(np.mean(step_times)), 2),
             max_frame_ms=round(1000 * max(step_times), 2))
        return
    if not args.output and not args.listen_seconds: raise ValueError('--output is required for microphone listening')
    mic = subprocess.Popen(['parec', '--device=alsa_input.platform-sound.stereo-fallback',
                            '--rate=48000', '--format=s16le', '--channels=2', '--raw'],
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    clock = None
    if args.engine == 'zero':
        try:
            with open('/dev/zero', 'rb') as silence:
                clock = subprocess.Popen(['pacat', '--playback', '--raw', '--format=s16le',
                                          '--rate=48000', '--channels=2'], stdin=silence,
                                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception:
            mic.terminate(); mic.communicate(timeout=5)
            raise
    byte_count = FRAME * 3 * 2 * 2
    buffer = bytearray()
    command_audio = []
    detected_at = None
    ready = False
    started, cpu_started = time.monotonic(), time.process_time()
    try:
        while True:
            if not ready and time.monotonic() - started > 15:
                raise RuntimeError('Microphone did not deliver usable audio')
            if clock is not None and clock.poll() is not None:
                raise RuntimeError('Audio clock stream stopped')
            if ready and args.listen_seconds and time.monotonic() - started >= args.listen_seconds:
                emit('live_benchmark', **metrics(started, cpu_started))
                return
            readable, _, _ = select.select([mic.stdout], [], [], 1)
            if not readable:
                if mic.poll() is not None: raise RuntimeError(mic.stderr.read().decode() or 'Microphone stopped')
                if not ready and time.monotonic() - started > 15: raise RuntimeError('Microphone startup timed out')
                continue
            data = mic.stdout.read1(byte_count)
            if not data: raise RuntimeError('Microphone stream closed')
            buffer.extend(data)
            while len(buffer) >= byte_count:
                raw = bytes(buffer[:byte_count]); del buffer[:byte_count]
                samples = np.frombuffer(raw, dtype=np.int16).reshape(-1, 2)[:, 0]
                mono = np.mean(samples.astype(np.float32).reshape(-1, 3), axis=1)
                frame = np.clip(mono * args.gain, -32768, 32767).astype(np.int16)
                if not ready:
                    if time.monotonic() - started < 1 or not np.any(np.abs(mono) > 4):
                        continue
                    ready = True
                    started, cpu_started = time.monotonic(), time.process_time()
                    emit('ready', phrase='Zero' if args.engine == 'zero' else 'Hey Jarvis')
                if detected_at is None:
                    score = detector.predict(frame)
                    if score >= args.threshold and not args.listen_seconds:
                        detected_at = time.monotonic()
                        emit('detected', score=round(score, 4), **metrics(started, cpu_started))
                else:
                    command_audio.append(frame.tobytes())
                    if time.monotonic() - detected_at >= args.record_seconds:
                        with wave.open(args.output, 'wb') as wav:
                            wav.setnchannels(1); wav.setsampwidth(2); wav.setframerate(16000)
                            wav.writeframes(b''.join(command_audio))
                        emit('recorded', audio=args.output)
                        return
    finally:
        mic.terminate()
        try: mic.communicate(timeout=5)
        except subprocess.TimeoutExpired: mic.kill(); mic.communicate()
        if clock is not None:
            clock.terminate()
            try: clock.wait(timeout=5)
            except subprocess.TimeoutExpired: clock.kill(); clock.wait()

if __name__ == '__main__':
    try: main()
    except KeyboardInterrupt: sys.exit(130)
