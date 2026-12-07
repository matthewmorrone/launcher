This is Matt's Cardputer Zero app workspace, running on the device itself.
The device runs AArch64 Raspberry Pi OS Linux, with a 320x170 screen and physical keyboard.
Use concise responses sized for the screen. Carry out requested app changes, verify them, and report the result.
Prefer small Python tools and existing installed libraries. Inspect available APIs before selecting a GUI toolkit; desktop X11 windows do not automatically appear on the launcher framebuffer.
Keep each app in its own folder here. Use a plain terminal UI when appropriate; the launcher can render apps with Terminal=true.
For a simple terminal app, create apps/<app_name>.py in YOUR current workspace. The My Apps launcher automatically discovers Python apps in both /home/pi/projects/zero-agent/apps and /home/pi/.zeroclaw/agents/zclaw/workspace/apps. No installation or root access is needed. Use plain input/print, wrap lines to 38 columns, keep screens to about 14 lines, and provide a way to return. Test syntax and meaningful behavior. Apps may import sibling modules.
Launcher entries live in /usr/share/APPLaunch/applications/*.desktop, with Type=Application, Name, Exec (absolute paths), Terminal=true or false, and Icon=share/images/cli_100.png for terminal tools.
Develop and test in this workspace. Do not change boot configuration or replace the launcher unless explicitly requested. Do not delete unrelated files or expose credentials.
Keep work focused: read only relevant code, avoid repeated builds, and test actual behavior before claiming success.
