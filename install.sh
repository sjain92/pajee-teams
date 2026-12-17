#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
appdir="$HOME/.local/share/pajee-teams"
entries="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
units="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
icons="${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps"
mkdir -p "$appdir" "$HOME/.local/bin" "$entries" "$units" "$icons"
builddir=$(mktemp -d)
trap 'rm -rf -- "$builddir"' EXIT
python3 -c "import numpy; from PyQt6 import QtMultimedia, QtWidgets"
cmake -S . -B "$builddir" -DCMAKE_BUILD_TYPE=Release
cmake --build "$builddir" --parallel 2
install -m 755 "$builddir/pajee-teams-desktop" "$appdir/pajee-teams-desktop.new"
mv -fT "$appdir/pajee-teams-desktop.new" "$appdir/pajee-teams-desktop"
install -m 644 pajee-teams.svg "$appdir/"
install -m 644 pajee-teams.svg "$icons/"
install -m 755 pajee-teams "$HOME/.local/bin/pajee-teams"
install -m 644 microphone.conf "$appdir/microphone.conf"
sed 's/webrtc.noise_suppression = true/webrtc.noise_suppression = true webrtc.gain_control = true/' microphone.conf > "$appdir/microphone-gain.conf"
install -m 755 mic-start "$appdir/"
install -m 644 diagnostics.js preferred-mic.js portalshare.js screencast.py "$appdir/"
mkdir -p "$appdir/studio"
install -m 644 studio/{studio,video,audio,sound,mediaio}.py studio/human-segmentation.onnx studio/MODEL-LICENSE "$appdir/studio/"
install -m 755 "$builddir/libpajee-segment.so" "$appdir/studio/libpajee-segment.so.new"
mv -fT "$appdir/studio/libpajee-segment.so.new" "$appdir/studio/libpajee-segment.so"
install -m 644 pajee-teams-microphone.service "$units/"
python3 - "$HOME/.local/bin/pajee-teams" "$entries/pajee-teams.desktop" <<'PY'
from pathlib import Path
import sys
binary = sys.argv[1].replace('%', '%%')
for char in ['\\', '"', '`', '$']:
    binary = binary.replace(char, '\\' + char)
binary = '"' + binary.replace('\\', '\\\\') + '"'
Path(sys.argv[2]).write_text(f"""[Desktop Entry]
Type=Application
Name=Pajee Teams
Comment=Teams chat and meetings
Exec={binary} %u
Icon=pajee-teams
Terminal=false
Categories=Network;Chat;VideoConference;
MimeType=x-scheme-handler/msteams;x-scheme-handler/web+msteams;
StartupWMClass=pajee-teams
Actions=Studio;Browser;MicOff;

[Desktop Action Studio]
Name=Open media studio
Exec={binary} --studio

[Desktop Action Browser]
Name=Open signed-in browser
Exec={binary} --browser-window

[Desktop Action MicOff]
Name=Turn off Pajee noise-suppressed microphone
Exec={binary} --mic-off
""")
PY
desktop-file-validate "$entries/pajee-teams.desktop"
update-desktop-database "$entries"
systemctl --user daemon-reload
