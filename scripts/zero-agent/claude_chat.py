import json
import os
from pathlib import Path
import signal
import subprocess
import sys

from codex_chat import show
import voice_tools

ROOT = Path.home() / 'projects/zero-agent'
STATE = ROOT / '.claude-session'

def ask(message):
    cmd = [str(Path.home() / '.local/bin/claude'), '--print', '--verbose',
           '--output-format', 'stream-json', '--model', 'sonnet', '--effort', 'low',
           '--permission-mode', 'acceptEdits', '--allowedTools', 'Read,Write,Edit,Glob,Grep,Bash(python3:*)']
    if STATE.exists():
        cmd += ['--resume', STATE.read_text().strip()]
    cmd += ['--', message]
    env = os.environ.copy()
    env.update({'DISABLE_AUTOUPDATER': '1', 'CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC': '1'})
    show('Working...')
    replied = False
    answers = []
    log = ROOT / 'claude-last-error.log'
    with log.open('w') as errors:
        p = subprocess.Popen(cmd, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                             stdout=subprocess.PIPE, stderr=errors, text=True, start_new_session=True)
        try:
            for line in p.stdout:
                try: event = json.loads(line)
                except ValueError: continue
                if event.get('type') == 'system' and event.get('subtype') == 'init':
                    STATE.write_text(event['session_id'])
                elif event.get('type') == 'assistant':
                    for part in event.get('message', {}).get('content', []):
                        if part.get('type') == 'text':
                            show(part.get('text', '')); replied = True
                            answers.append(part.get('text', ''))
                        elif part.get('type') == 'tool_use':
                            show('Using: ' + part.get('name', 'tool'))
                elif event.get('type') == 'result':
                    if not replied or event.get('is_error'):
                        show(event.get('result') or '\n'.join(event.get('errors', [])) or 'Request failed.')
                        if not event.get('is_error'):
                            answers.append(event.get('result', ''))
                    if event.get('permission_denials'):
                        show('Some tools need permission. Ask for a file edit or a Python app test.')
            rc = p.wait()
        except KeyboardInterrupt:
            os.killpg(p.pid, signal.SIGTERM); p.wait(); show('Stopped.'); return 130
    if rc and not replied:
        show(log.read_text()[-1500:] or 'Claude failed. Check login and Wi-Fi.')
    if not rc and answers:
        voice_tools.speak_reply('\n'.join(answers))
    return rc

def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) > 1: return ask(' '.join(sys.argv[1:]))
    show('Claude for Zero\n/mic: voice input  /voice: speech on/off\n/new: fresh chat  /quit: exit')
    while True:
        try: message = input('\nYou> ').strip()
        except (EOFError, KeyboardInterrupt): return 0
        if message == '/quit': return 0
        if message == '/new':
            STATE.unlink(missing_ok=True); show('New chat.'); continue
        message = voice_tools.handle_command(message)
        if message: ask(message)

if __name__ == '__main__':
    sys.exit(main())
