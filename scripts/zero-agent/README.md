# Cardputer Zero on-device agents

Installed on Matt's Cardputer Zero on 2026-11-27.

- ZClaw UI: `/usr/share/APPLaunch/bin/ZClaw`
- ZeroClaw 0.8.2: `~/.zeroclaw/bin/zeroclaw`, enabled user service `zeroclaw.service`, loopback gateway port 42617.
- Codex CLI 0.172.0 and matching code-mode host, exec server, and bubblewrap: `~/.local/bin/`.
- Both use ChatGPT subscription authentication with model `gpt-6.2-sol`. Credentials are private device files, never part of this source directory.
- Codex screen: `/usr/bin/python3 /home/pi/projects/zero-agent/codex_chat.py`; `/new` starts a fresh chat and `/quit` exits. Conversation state is stored in the workspace's `.session` file.
- My Apps: `/usr/bin/python3 /home/pi/projects/zero-agent/workshop.py`. Discovers top-level Python scripts under both agent workspaces' `apps` directories.

Workspaces:

- Codex: `/home/pi/projects/zero-agent`
- ZClaw: `/home/pi/.zeroclaw/agents/zclaw/workspace`

Ask either agent to create `apps/<name>.py`. My Apps discovers it without root permissions. Plain terminal apps use the launcher's existing terminal renderer; native framebuffer GUI apps need their own device-compatible UI implementation.

The Codex wrapper uses a workspace-write sandbox with network access. ZClaw uses its supervised risk profile and presents write/tool approvals on its keyboard UI.

Validation: both providers returned a live response; both agents created and read back `connection-check.txt`. ZClaw's actual framebuffer showed its ready chat screen. Python wrapper syntax and My Apps discovery/exit were checked on the device. ZClaw created device_status.py; syntax, execution, and My Apps discovery passed.

Do not replace the launcher or boot files when updating these helpers. Install the two desktop entries under `/usr/share/APPLaunch/applications/` and keep the Python helpers together in the Codex workspace. Install DEVICE_AGENTS.md as AGENTS.md in each agent workspace, and place device_status.py in the ZClaw workspace apps directory. The terminal launcher runs Python explicitly; scripts do not need shebangs.

## Claude

Claude Code 2.1.295 runs natively on the Zero with its Claude Pro subscription login. The Claude launcher calls claude_chat.py in the same workspace as Codex, so apps created under apps/ appear in My Apps. CLAUDE.md is installed from DEVICE_AGENTS.md. Conversation state uses .claude-session; /new clears it. The wrapper accepts file edits and allows Python test commands without disabling all permission checks. Credentials stay in the device’s private ~/.claude directory and are not included here.

## Local English voice

Voice Chat offers Codex, Claude, or ZClaw. Enter starts microphone capture; Enter stops (30 second limit). Review the transcript before sending. /agent switches backends. /voice toggles spoken replies, shared across the wrappers. Codex and Claude also accept /mic and /say <text>. Voice Tools provides standalone dictation and read-aloud.

TTS uses Piper 1.8.0 with en_US-lessac-low; STT uses Vosk 0.3.45 with vosk-model-small-en-us-0.15. Dependencies are isolated in voice-env; models live in voice-models and are not checked into Git. Both engines run in short-lived subprocesses to release memory before agent requests. Speech processing has no API calls. Agent requests still require internet and use the existing subscriptions. Temporary microphone recordings are deleted after transcription.

Capture uses the ES8389 PipeWire input at 48 kHz stereo, selects its left channel and downsamples to 16 kHz mono, with bounded gain normalization for recognition. Playback uses paplay and respects system mute. The app waits for microphone samples before showing Recording. Test timings were about 13 seconds for speech synthesis and 11–18 seconds for recognition, including model loading.

## Wake word: Zero

In Voice Chat choose an agent, then enter /wake on. Wait for the ready prompt and say Zero. It records the following 8 seconds, unloads the detector, and asks you to review the transcript before sending. After the reply and playback, listening restarts. Enter cancels listening and returns to typed input; /wake off disables it. Leaving Voice Chat stops microphone listening. The shared /wake command provides one wake-triggered input in Codex and Claude.

The default engine is PocketSphinx 5.1.1 with its bundled English acoustic model. No custom neural training or API calls are needed. Keyword spotting uses zero at threshold 1e-20; a second search compares the candidate with similar words and number words and accepts only zero. The detector uses the existing gated 160 ms audio pipeline and 1.6 seconds of recent audio for verification. A silent pacat stream keeps the ES8389 audio clock running while listening; it does not change volume or mute settings. Readiness requires nonzero microphone samples. The older Jarvis ONNX engine remains optional with --engine jarvis.

Install wake-requirements.txt into voice-env; NumPy is already provided by the voice environment. Temporary audio is private and deleted after transcription. There is no boot-time or background microphone service.

Validation: synthesized Zero triggered; the unrelated fox sentence and Hero/Cereal/Sarah controls did not. A real speaker-to-microphone recording of synthesized Zero triggered, and the live detector started its command recording. Device syntax, UI prompt, and Enter cancellation passed. This is a limited synthetic-speaker test, not a validation of Matt’s own voice or all false-trigger conditions. Dictation accuracy remains a separate limitation.

The final 20-second live microphone benchmark, including the silent clock stream, used 4.2 percent of one CPU core for the detector (about 1.05 percent of the quad-core CPU) and peaked at 58.8 MiB RSS. Media-service CPU is not included in the detector process figure. Results are in /home/pi/zero-final-benchmark.log. A separate parent-termination test verified that closing the app stops the detector, microphone, and clock stream through a Linux parent-death signal. Battery life has not been measured; the device was charging.
