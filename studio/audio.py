import os
import subprocess
import time
from pathlib import Path

import numpy as np
from mediaio import VOICE, microphone_args, quit_process
from PyQt6.QtCore import QProcess
from PyQt6.QtWidgets import (
    QCheckBox,
    QLabel,
    QMessageBox,
    QProgressBar,
    QPushButton,
    QVBoxLayout,
    QWidget,
)
from sound import HOP, RATE, ROOT, Coach, Focus, save_reference

GAIN = (
    Path(os.environ.get("XDG_CONFIG_HOME") or Path.home() / ".config")
    / "pajee-teams"
    / "automatic-gain"
)


class Audio(QWidget):
    def __init__(self):
        super().__init__()
        layout = QVBoxLayout(self)
        self.gain = QCheckBox("Automatic gain on the Pajee noise-suppressed microphone")
        self.gain.setChecked(GAIN.is_file())
        self.gain.toggled.connect(self.change_gain)
        layout.addWidget(self.gain)
        self.level = QProgressBar()
        self.level.setFormat("Microphone level %p%")
        layout.addWidget(self.level)
        self.status = QLabel(
            "Start a local speaking session to measure activity, pauses and clipping."
        )
        self.status.setWordWrap(True)
        layout.addWidget(self.status)
        self.buttons = []
        self.reader = None
        self.writer = None
        self.bridge = None
        self.action = None
        for text, action in [
            ("Start speaking coach", "coach"),
            ("Learn my voice · 8 seconds", "target"),
            ("Learn competing voice · 8 seconds", "other"),
            ("Publish Pajee Voice Focus", "focus"),
        ]:
            b = QPushButton(text)
            b.clicked.connect(lambda _, a=action: self.start(a))
            self.buttons.append(b)
            layout.addWidget(b)
        self.stop_button = QPushButton("Stop microphone session")
        self.stop_button.clicked.connect(self.stop)
        layout.addWidget(self.stop_button)
        forget = QPushButton("Forget voice references")
        forget.clicked.connect(self.forget)
        self.buttons.append(forget)
        layout.addWidget(forget)
        self.description = QLabel(
            "Voice Focus learns two solo voices and attenuates the competing one. Select Pajee Voice Focus in Teams while publishing. Only local spectral templates are saved."
        )
        self.description.setWordWrap(True)
        layout.addWidget(self.description)
        layout.addStretch()
        self.set_busy(False)

    def set_busy(self, active):
        for b in self.buttons:
            b.setEnabled(not active)
        self.gain.setEnabled(not active)
        self.stop_button.setEnabled(active)

    def change_gain(self, on):
        try:
            GAIN.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
            if on:
                GAIN.touch(mode=0o600)
            else:
                GAIN.unlink(missing_ok=True)
            subprocess.run(
                ["systemctl", "--user", "restart", "pajee-teams-microphone.service"],
                check=True,
                timeout=6,
            )
            self.status.setText("Microphone restarted with the selected gain setting.")
        except (OSError, subprocess.SubprocessError) as exc:
            self.status.setText(str(exc))

    def forget(self):
        if (
            QMessageBox.question(
                self, "Forget voices", "Remove both saved voice references?"
            )
            != QMessageBox.StandardButton.Yes
        ):
            return
        for role in ("target", "other"):
            (ROOT / (role + ".npy")).unlink(missing_ok=True)
        self.status.setText("Both voice references removed.")

    def start(self, action):
        if self.action:
            return
        try:
            if action == "focus":
                self.focus = Focus(
                    *(
                        np.load(ROOT / (r + ".npy"), allow_pickle=False)
                        for r in ("target", "other")
                    )
                )
            self.action = action
            self.coach = Coach()
            self.buffer = bytearray()
            self.reference = []
            self.frames = 0
            if action == "focus":
                self.bridge = self.process(
                    "pw-loopback",
                    [
                        "--channels",
                        "1",
                        "--channel-map",
                        "[ MONO ]",
                        "--latency",
                        "20",
                        "--capture-props",
                        'media.class=Audio/Sink node.name=pajee_focus_feed node.description="Pajee Voice Focus Feed" node.virtual=true priority.session=1',
                        "--playback-props",
                        f'media.class=Audio/Source node.name={VOICE} node.description="Pajee Voice Focus" node.virtual=true priority.session=1',
                    ],
                )
                for _ in range(30):
                    if (
                        subprocess.run(
                            ["pactl", "get-sink-volume", "pajee_focus_feed"],
                            check=False,
                            capture_output=True,
                            timeout=2,
                        ).returncode
                        == 0
                    ):
                        break
                    time.sleep(0.05)
                else:
                    raise RuntimeError(
                        "PipeWire did not publish the Voice Focus audio path."
                    )
                self.writer = self.process(
                    "pacat",
                    [
                        "--playback",
                        "--raw",
                        "--device=pajee_focus_feed",
                        "--format=s16le",
                        "--rate=16000",
                        "--channels=1",
                        "--latency-msec=40",
                        "--process-time-msec=16",
                    ],
                )
            self.reader = QProcess(self)
            self.reader.readyReadStandardOutput.connect(self.read)
            self.reader.finished.connect(self.ended)
            self.reader.start("parec", microphone_args())
            if not self.reader.waitForStarted(1500):
                raise RuntimeError(self.reader.errorString())
            self.set_busy(True)
            self.status.setText(
                "Listening…"
                if action != "focus"
                else "Publishing the filtered microphone."
            )
        except FileNotFoundError:
            self.stop()
            self.status.setText(
                "Learn both voices first. Each person should speak alone during their sample."
            )
        except (OSError, RuntimeError, ValueError) as exc:
            self.stop()
            self.status.setText(str(exc))

    def process(self, cmd, args):
        proc = QProcess(self)
        proc.finished.connect(self.ended)
        proc.start(cmd, args)
        if not proc.waitForStarted(1500):
            proc.deleteLater()
            raise RuntimeError(proc.errorString())
        return proc

    def ended(self, *_):
        if self.action and self.sender() in (self.reader, self.writer, self.bridge):
            self.stop()
            self.status.setText(
                "Audio stream ended. Check the microphone and PipeWire service."
            )

    def read(self):
        if not self.reader or not self.action:
            return
        self.buffer.extend(bytes(self.reader.readAllStandardOutput()))
        while self.action and len(self.buffer) >= HOP * 2:
            block = (
                np.frombuffer(bytes(self.buffer[: HOP * 2]), dtype="<i2").astype("f")
                / 32768
            )
            del self.buffer[: HOP * 2]
            level = self.coach.add(block)
            self.frames += 1
            if self.frames % 12 == 0:
                self.level.setValue(
                    int(
                        np.clip(
                            (20 * np.log10(max(level, 1e-5)) + 60) * 100 / 60, 0, 100
                        )
                    )
                )
                if self.action == "coach":
                    self.status.setText(self.coach.summary())
                elif self.action in ("target", "other"):
                    self.status.setText(
                        f"Learning {self.action} voice · {self.frames * HOP / RATE:.1f} / 8 seconds"
                    )
            if self.action in ("target", "other"):
                self.reference.append(block)
                if self.frames * HOP >= 8 * RATE:
                    try:
                        save_reference(self.action, np.concatenate(self.reference))
                        message = "Local voice template saved. Audio samples discarded."
                    except (ValueError, OSError) as exc:
                        message = str(exc)
                    self.stop()
                    self.status.setText(message)
            elif self.action == "focus":
                output = self.focus.process(block)
                if self.writer.bytesToWrite() < RATE // 4:
                    self.writer.write(
                        (np.clip(output, -1, 0.9999) * 32768).astype("<i2").tobytes()
                    )

    def stop(self):
        if self.action == "coach":
            self.status.setText(self.coach.summary())
        elif self.action:
            self.status.setText("Microphone session stopped.")
        self.action = None
        reader, writer, bridge = self.reader, self.writer, self.bridge
        self.reader = self.writer = self.bridge = None
        for proc in (reader, writer, bridge):
            quit_process(proc)
            if proc:
                proc.deleteLater()
        self.reference = []
        self.buffer = bytearray()
        self.focus = None
        self.level.setValue(0)
        self.set_busy(False)
