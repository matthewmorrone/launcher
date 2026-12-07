from pathlib import Path
import subprocess
import sys

ROOTS = [Path.home() / 'projects/zero-agent/apps',
         Path.home() / '.zeroclaw/agents/zclaw/workspace/apps']

def main():
    page = 0
    while True:
        apps = sorted((p for root in ROOTS for p in root.glob('*.py')), key=lambda p: p.stem)
        pages = max(1, (len(apps) + 5) // 6)
        page = min(page, pages - 1)
        print('\033[2J\033[HMy Apps  %d/%d\n' % (page + 1, pages), flush=True)
        visible = apps[page * 6:(page + 1) * 6]
        if not visible:
            print('Ask Codex or ZClaw to make an app.\nApps appear here automatically.\n')
        for index, path in enumerate(visible, 1):
            print('%d. %s' % (index, path.stem.replace('_', ' ').title()))
        try:
            answer = input('\nNumber / n / p / q > ').strip().lower()
        except (EOFError, KeyboardInterrupt):
            return
        if answer == 'q': return
        if answer == 'n': page = (page + 1) % pages
        elif answer == 'p': page = (page - 1) % pages
        elif answer.isdigit() and 1 <= int(answer) <= len(visible):
            app = visible[int(answer) - 1]
            try:
                subprocess.run([sys.executable, str(app)], cwd=app.parent)
            except KeyboardInterrupt:
                pass

if __name__ == '__main__':
    main()
