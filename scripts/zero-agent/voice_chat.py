import asyncio
import json
from pathlib import Path
from urllib.parse import urlencode

import codex_chat
import claude_chat
import voice_tools

def ask_zclaw(message):
    import websockets
    async def chat():
        config = Path.home() / '.zeroclaw/zclaw_ui.tsv'
        settings = dict(line.split('\t', 1) for line in config.read_text().splitlines())
        query = urlencode({'agent': settings['agent_alias'], 'token': settings['bearer_token'],
                           'session_id': 'zero-voice-chat', 'name': 'Voice Chat'})
        async with websockets.connect('ws://127.0.0.1:42617/ws/chat?' + query,
                                      subprotocols=['zeroclaw.v1']) as ws:
            await ws.send(json.dumps({'type': 'message', 'content': message}))
            while True:
                event = json.loads(await asyncio.wait_for(ws.recv(), 900))
                if event.get('type') == 'approval_request':
                    codex_chat.show(event.get('tool', 'Tool') + ': ' + event.get('arguments_summary', ''))
                    decision = input('Allow? y / n > ').strip().lower()
                    await ws.send(json.dumps({'type': 'approval_response',
                                              'request_id': event['request_id'],
                                              'decision': 'approve' if decision == 'y' else 'deny'}))
                elif event.get('type') == 'done':
                    return event.get('full_response', '')
                elif event.get('type') == 'error':
                    raise RuntimeError(event.get('message', 'ZClaw request failed'))
    codex_chat.show('Working...')
    response = asyncio.run(chat())
    codex_chat.show(response)
    voice_tools.speak_reply(response)

def main():
    agents = {'1': ('Codex', codex_chat.ask), '2': ('Claude', claude_chat.ask),
              '3': ('ZClaw', ask_zclaw)}
    while True:
        codex_chat.show('Voice Chat\n1. Codex\n2. Claude\n3. ZClaw\nq. Exit')
        try: choice = input('Agent [1]> ').strip() or '1'
        except (EOFError, KeyboardInterrupt): return
        if choice == 'q': return
        if choice not in agents: continue
        name, ask = agents[choice]
        wake_mode = False
        codex_chat.show(name + '\nEnter records; Enter again stops.\n/wake on: listen for Zero\nEnter cancels wake listening.\n/agent: switch  /voice: speech\n/quit: exit')
        while True:
            try:
                if wake_mode:
                    message = voice_tools.wake_listen()
                    if message is None:
                        wake_mode = False
                        continue
                    if not message: continue
                else:
                    message = input('\nYou> ').strip()
                if message == '/wake on':
                    wake_mode = True
                    continue
                if message == '/wake off':
                    wake_mode = False
                    continue
                if message == '/agent': break
                if message == '/quit': return
                message = voice_tools.handle_command(message or '/mic')
                if message: ask(message)
            except (EOFError, KeyboardInterrupt): return
            except Exception as error:
                wake_mode = False
                codex_chat.show('Request failed: ' + str(error))

if __name__ == '__main__':
    main()
