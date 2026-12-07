import argparse
import array
import json
from pathlib import Path
import time
import wave

ROOT = Path(__file__).resolve().parent
MODELS = ROOT / 'voice-models'

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('operation', choices=['speak', 'transcribe'])
    parser.add_argument('audio')
    args = parser.parse_args()
    started = time.monotonic()
    if args.operation == 'speak':
        import sys
        from piper import PiperVoice
        voice = PiperVoice.load(str(MODELS / 'en_US-lessac-low.onnx'))
        with wave.open(args.audio, 'wb') as output:
            voice.synthesize_wav(sys.stdin.read(), output)
        result = {'audio': args.audio}
    else:
        from vosk import Model, KaldiRecognizer, SetLogLevel
        SetLogLevel(-1)
        model = Model(str(MODELS / 'vosk-model-small-en-us-0.15'))
        with wave.open(args.audio, 'rb') as audio:
            if (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()) != (1, 2, 16000):
                raise ValueError('Recognition requires mono 16-bit 16 kHz WAV audio')
            recognizer = KaldiRecognizer(model, 16000)
            texts = []
            samples = array.array('h', audio.readframes(audio.getnframes()))
            peak = max(map(abs, samples), default=0)
            gain = min(16.0, 16000 / max(1, peak)) if peak < 16000 else 1.0
            normalized = array.array('h', (round(x * gain) for x in samples)).tobytes()
            for offset in range(0, len(normalized), 8000):
                data = normalized[offset:offset + 8000]
                if recognizer.AcceptWaveform(data):
                    texts.append(json.loads(recognizer.Result()).get('text', ''))
            texts.append(json.loads(recognizer.FinalResult()).get('text', ''))
        result = {'text': ' '.join(t for t in texts if t).strip(), 'input_gain': round(gain, 2)}
    result['seconds'] = round(time.monotonic() - started, 2)
    print(json.dumps(result), flush=True)

if __name__ == '__main__':
    main()
