import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import textwrap

import voice_tools

ROOT = Path.home() / 'projects/zero-agent'
STATE = ROOT / '.session'

def show(text):
    width = max(20, shutil.get_terminal_size((40, 20)).columns - 1)
    for line in str(text).splitlines():
        print(textwrap.fill(line, width=width, replace_whitespace=False) if line else '', flush=True)

def ask(message):
    cmd = [str(Path.home() / '.local/bin/codex'), 'exec', '--ignore-user-config',
           '-c', 'sandbox_mode="workspace-write"', '-c', 'sandbox_workspace_write.network_access=true',
           '-c', 'model_reasoning_effort="low"', '-m', 'gpt-6.2-sol']
    if STATE.exists():
        cmd += ['resume', STATE.read_text().strip()]
    cmd += ['--skip-git-repo-check', '--json', message]
    show('Working...')
    log = ROOT / 'last-error.log'
    replied = False
    answers = []
    with log.open('w') as errors:
        p = subprocess.Popen(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                             stderr=errors, text=True, start_new_session=True)
        try:
            for line in p.stdout:
                try:
                    event = json.loads(line)
                except ValueError:
                    continue
                if event.get('type') == 'thread.started':
                    STATE.write_text(event['thread_id'])
                item = event.get('item', {})
                if event.get('type') == 'item.completed' and item.get('type') == 'agent_message':
                    show(item.get('text', '')); replied = True
                    answers.append(item.get('text', ''))
                elif event.get('type') == 'item.started' and item.get('type') == 'command_execution':
                    show('Running: ' + item.get('command', '')[:160])
                elif event.get('type') in ('error', 'turn.failed'):
                    show(event.get('message') or event.get('error', {}).get('message', 'Request failed'))
            rc = p.wait()
        except KeyboardInterrupt:
            import signal
            os.killpg(p.pid, signal.SIGTERM)
            p.wait()
            show('Stopped.')
            return 130
    if rc and not replied:
        show(log.read_text()[-1500:] or 'Codex failed. Try /new or check Wi-Fi.')
    if not rc and answers:
        voice_tools.speak_reply('\n'.join(answers))
    return rc

def main():
    ROOT.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) > 1:
        return ask(' '.join(sys.argv[1:]))
    show('Codex for Zero\n/mic: voice input  /voice: speech on/off\n/new: fresh chat  /quit: exit')
    while True:
        try:
            message = input('\nYou> ').strip()
        except (EOFError, KeyboardInterrupt):
            return 0
        if message == '/quit': return 0
        if message == '/new':
            STATE.unlink(missing_ok=True); show('New chat.'); continue
        message = voice_tools.handle_command(message)
        if message: ask(message)

if __name__ == '__main__':
    sys.exit(main())
