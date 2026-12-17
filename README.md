# Pajee Teams for Arch Linux and EndeavourOS

Pajee Teams is an unofficial desktop wrapper for Microsoft Teams. It opens the Teams web app in a native Qt 6 window and integrates with PipeWire, desktop notifications, and the Wayland screen-sharing portal. It includes a media studio for microphone processing and camera effects.

## Install

Use a graphical user session with PipeWire, its PulseAudio compatibility service, and a desktop portal backend for your desktop environment. On KDE Plasma the backend package is `xdg-desktop-portal-kde`. Install the build and runtime dependencies on an up-to-date system:

```sh
sudo pacman -Syu --needed base-devel git cmake qt6-webengine qt6-webchannel qt6-multimedia-ffmpeg opencv python-pyqt6 python-numpy python-dbus python-gobject python-gstreamer ffmpeg desktop-file-utils pipewire pipewire-audio pipewire-pulse libpulse xdg-desktop-portal gst-plugin-pipewire gst-plugins-base gst-plugins-good
git clone https://github.com/sjain92/pajee-teams.git
cd pajee-teams
./install.sh
```

Run the installer as your desktop user. Open **Pajee Teams** from the application menu and complete Microsoft sign-in inside the window. For a local installation check, run `~/.local/bin/pajee-teams --doctor`.

## Update

Quit Pajee Teams from its **Teams** menu, close Media Studio, and run `./update.sh` from the cloned repository. The script fast-forwards the checkout and rebuilds the per-user installation. Your account profiles live outside the checkout. See the [change history](CHANGELOG.md).

## Media Studio and meeting defaults

Open **Studio → Open media studio** for local video and audio effects. The native app can prefer **Pajee Teams — Noise Suppression** when Teams uses automatic microphone selection. A device selected explicitly in Teams takes precedence. On KDE Wayland, the native app requests one chooser containing screens and windows. See [Studio setup, account windows and diagnostics](STUDIO.md).

## Desktop controls

- **Teams → Open chat or meeting link in new window** opens a copied Teams HTTPS link using the same native account. The desktop entry also accepts Teams protocol links.
- **Teams → Keep running in tray when closed** keeps the main window available from the tray. **Quit Pajee Teams** exits the desktop app.
- **Teams → Open signed-in browser** uses the earlier isolated browser profile. The same action is available from the KDE launcher context menu or with `pajee-teams --browser-window`. The launcher can use Edge, Chrome or Brave when installed. The native and browser profiles have separate sign-ins.
- Microsoft sign-in and popups show the destination host in the window title. The native app handles Qt security-key discovery, account selection, PIN challenges, retries and cancellation. Choose **Cancel passkey** to return to the options Microsoft offers. Some platform passkeys and enterprise authentication methods require a supported browser.
- The launcher starts the **Pajee Teams — Noise Suppression** service and uses it as the PulseAudio default for the browser fallback. The filter uses KDE's default physical input and can suspend while idle. Use the Teams meeting mute button to silence or resume your microphone. The **Audio** menu also lets you start or stop the filter manually. The native app automatically allows combined camera and microphone requests from `teams.cloud.microsoft`. Other camera and microphone requests and notification requests show permission prompts. Select a source in the screen-share picker and a target location in the download dialog.
- Native data stays in the named Qt WebEngine profile in the user data directory. The earlier browser session stays under `~/.config/pajee-teams/`. Both can contain private account data. Source code and installation files contain neither session.

See [feature-by-feature availability and recording consent](FEATURES.md) for the 30 requested Microsoft desktop feature groups.

## Uninstall this app

Close the native and browser app windows. The commands below remove the installed app and audio helper. The sign-in profiles are preserved.

```sh
systemctl --user stop pajee-teams-microphone.service
rm -f ~/.local/bin/pajee-teams
rm -rf -- ~/.local/share/pajee-teams
rm -f "${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/pajee-teams-microphone.service"
rm -f "${XDG_DATA_HOME:-$HOME/.local/share}/applications/pajee-teams.desktop"
rm -f "${XDG_DATA_HOME:-$HOME/.local/share}/icons/hicolor/scalable/apps/pajee-teams.svg"
systemctl --user daemon-reload
update-desktop-database "${XDG_DATA_HOME:-$HOME/.local/share}/applications"
```
