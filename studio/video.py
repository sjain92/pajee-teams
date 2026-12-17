import ctypes
import math
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from mediaio import FPS, H, W, quit_process, video_provider
from PyQt6.QtCore import QPointF, QProcess, QRect, Qt, QTimer, QUrl
from PyQt6.QtGui import QColor, QGuiApplication, QImage, QPainter, QPen, QPixmap
from PyQt6.QtMultimedia import (
    QCamera,
    QMediaCaptureSession,
    QMediaDevices,
    QMediaPlayer,
    QScreenCapture,
    QVideoSink,
)
from PyQt6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QFileDialog,
    QFormLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QPushButton,
    QVBoxLayout,
    QWidget,
)

ROOT = Path(__file__).resolve().parent
RGB = QImage.Format.Format_RGB888


def pixels(image):
    image = image.convertToFormat(RGB)
    pointer = image.constBits()
    pointer.setsize(image.sizeInBytes())
    return (
        np.frombuffer(pointer, dtype=np.uint8)
        .reshape(image.height(), image.bytesPerLine())[:, : 3 * image.width()]
        .reshape(image.height(), image.width(), 3)
        .copy()
    )


def picture(arr):
    arr = np.ascontiguousarray(arr, dtype=np.uint8)
    return QImage(arr.data, arr.shape[1], arr.shape[0], arr.strides[0], RGB).copy()


def fit(image):
    scaled = image.scaled(
        W,
        H,
        Qt.AspectRatioMode.KeepAspectRatioByExpanding,
        Qt.TransformationMode.SmoothTransformation,
    )
    return scaled.copy((scaled.width() - W) // 2, (scaled.height() - H) // 2, W, H)


def segment(frame):
    lib = ctypes.CDLL(str(ROOT / "libpajee-segment.so"))
    ptr = ctypes.c_void_p
    lib.pajee_mask.argtypes = [ctypes.c_char_p, ptr, ctypes.c_int, ctypes.c_int, ptr]
    mask = np.empty(frame.shape[:2], dtype=np.uint8)
    if lib.pajee_mask(
        bytes(ROOT / "human-segmentation.onnx"),
        frame.ctypes.data,
        W,
        H,
        mask.ctypes.data,
    ):
        raise ValueError("The local segmentation model could not process this frame.")
    return mask[:, :, None]


class Surface(QLabel):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Pajee Presentation")
        self.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.setStyleSheet("background:#171a20")
        self.resize(W, H)
        self.layer = QImage(W, H, QImage.Format.Format_ARGB32_Premultiplied)
        self.layer.fill(Qt.GlobalColor.transparent)
        self.draw_enabled = False
        self.last = None

    def point(self, e):
        scale = min(self.width() / W, self.height() / H)
        return QPointF(
            (e.position().x() - (self.width() - W * scale) / 2) / scale,
            (e.position().y() - (self.height() - H * scale) / 2) / scale,
        )

    def mousePressEvent(self, e):
        if self.draw_enabled and e.button() == Qt.MouseButton.LeftButton:
            self.last = self.point(e)

    def mouseMoveEvent(self, e):
        if self.last is not None:
            p = QPainter(self.layer)
            p.setRenderHint(QPainter.RenderHint.Antialiasing)
            p.setPen(
                QPen(
                    QColor("#ffbf47"), 4, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap
                )
            )
            point = self.point(e)
            p.drawLine(self.last, point)
            p.end()
            self.last = point

    def mouseReleaseEvent(self, e):
        self.last = None


class Video(QWidget):
    def __init__(self):
        super().__init__()
        layout = QVBoxLayout(self)
        form = QFormLayout()
        layout.addLayout(form)
        self.devices = QMediaDevices(self)
        self.device = QComboBox()
        self.devices.videoInputsChanged.connect(self.refresh)
        self.refresh()
        form.addRow("Camera", self.device)
        self.mode = QComboBox()
        self.mode.addItems(
            [
                "Camera",
                "Person background",
                "Green screen",
                "Animated avatar",
                "Document camera",
                "Presenter",
            ]
        )
        form.addRow("Scene", self.mode)
        self.effect = QComboBox()
        self.effect.addItems(["Natural", "Grayscale", "Soft focus", "Brighter"])
        form.addRow("Filter", self.effect)
        self.title = QLineEdit()
        form.addRow("Presenter caption", self.title)
        self.surface = Surface()
        controls = QHBoxLayout()
        layout.addLayout(controls)
        self.capture = QPushButton("Start camera")
        self.capture.setCheckable(True)
        self.capture.toggled.connect(self.capture_camera)
        controls.addWidget(self.capture)
        bg = QPushButton("Choose image or video…")
        bg.clicked.connect(self.choose_background)
        controls.addWidget(bg)
        self.screen_button = QPushButton("Capture screen or window for Presenter…")
        self.screen_button.setCheckable(True)
        layout.addWidget(self.screen_button)
        self.screen = QScreenCapture(self)
        self.screen_session = QMediaCaptureSession(self)
        self.screen_sink = QVideoSink(self)
        self.screen_session.setScreenCapture(self.screen)
        self.screen_session.setVideoSink(self.screen_sink)
        self.screen_sink.videoFrameChanged.connect(self.screen_frame)
        self.screen_button.toggled.connect(self.toggle_screen)
        self.screen.errorOccurred.connect(self.screen_error)
        self.shared_frame = None
        self.preview = QPushButton("Show presentation window")
        self.preview.clicked.connect(self.surface.show)
        layout.addWidget(self.preview)
        self.pen = QCheckBox("Draw on the presentation window")
        self.pen.toggled.connect(lambda on: setattr(self.surface, "draw_enabled", on))
        layout.addWidget(self.pen)
        clear = QPushButton("Clear annotations")
        clear.clicked.connect(
            lambda: self.surface.layer.fill(Qt.GlobalColor.transparent)
        )
        layout.addWidget(clear)
        self.publish = QPushButton("Publish Pajee Studio Camera")
        self.publish.setCheckable(True)
        self.publish.toggled.connect(self.publish_video)
        layout.addWidget(self.publish)
        self.status = QLabel(
            "Share the Pajee Presentation window, or publish and select Pajee Studio Camera in Teams."
        )
        self.status.setWordWrap(True)
        layout.addWidget(self.status)
        layout.addStretch()
        self.camera = None
        self.session = QMediaCaptureSession(self)
        self.sink = QVideoSink(self)
        self.session.setVideoSink(self.sink)
        self.sink.videoFrameChanged.connect(self.camera_frame)
        self.player = QMediaPlayer(self)
        self.movie = QVideoSink(self)
        self.player.setVideoSink(self.movie)
        self.player.setLoops(QMediaPlayer.Loops.Infinite.value)
        self.movie.videoFrameChanged.connect(self.movie_frame)
        self.player.errorOccurred.connect(
            lambda *_: self.status.setText(self.player.errorString())
        )
        self.background = QImage(W, H, RGB)
        self.background.fill(QColor("#284866"))
        self.raw = None
        self.received = 0.0
        self.output = None
        self.worker = ThreadPoolExecutor(max_workers=1)
        self.future = None
        self.mask = None
        self.last_mask = 0.0
        self.mode.currentTextChanged.connect(self.reset_mask)
        self.timer = QTimer(self)
        self.timer.timeout.connect(self.render)
        self.timer.start(round(1000 / FPS))

    def refresh(self):
        previous = self.device.currentData()
        self.device.clear()
        for dev in QMediaDevices.videoInputs():
            if "Pajee" not in dev.description():
                self.device.addItem(dev.description(), bytes(dev.id()))
        if previous is not None and self.device.findData(previous) >= 0:
            self.device.setCurrentIndex(self.device.findData(previous))

    def toggle_screen(self, on):
        self.shared_frame = None
        if on:
            self.mode.setCurrentText("Presenter")
            self.screen.setScreen(QGuiApplication.primaryScreen())
            self.screen.start()
        else:
            self.screen.stop()

    def screen_error(self, _, message):
        self.status.setText(message)
        self.screen_button.setChecked(False)

    def screen_frame(self, frame):
        if self.screen_button.isChecked() and frame.isValid():
            image = frame.toImage()
            if not image.isNull():
                self.shared_frame = fit(image)

    def reset_mask(self):
        if self.mode.currentText() != "Presenter":
            self.screen_button.setChecked(False)
        self.mask = None
        self.last_mask = 0.0
        if self.future:
            self.future.cancel()
        self.future = None

    def camera_frame(self, frame):
        if self.camera and frame.isValid():
            image = frame.toImage()
            if not image.isNull():
                self.raw = fit(image)
                self.received = time.monotonic()

    def movie_frame(self, frame):
        if self.player.source().isEmpty():
            return
        image = frame.toImage()
        if not image.isNull():
            self.background = fit(image)

    def capture_camera(self, on):
        self.raw = None
        self.reset_mask()
        if self.camera:
            self.camera.stop()
            self.session.setCamera(None)
            self.camera.deleteLater()
            self.camera = None
        self.device.setEnabled(not on)
        self.capture.setText("Stop camera" if on else "Start camera")
        if on:
            dev = next(
                (
                    x
                    for x in QMediaDevices.videoInputs()
                    if bytes(x.id()) == self.device.currentData()
                ),
                None,
            )
            if not dev:
                self.capture.setChecked(False)
                self.status.setText("Connect a physical camera and select it.")
                return
            self.camera = QCamera(dev, self)
            self.session.setCamera(self.camera)
            self.camera.errorOccurred.connect(lambda _, s: self.status.setText(s))
            self.camera.start()

    def choose_background(self):
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Presentation image or video",
            "",
            "Media (*.png *.jpg *.jpeg *.webp *.mp4 *.mkv *.webm *.mov)",
        )
        if not path:
            return
        self.player.stop()
        self.player.setSource(QUrl())
        image = QImage(path)
        if not image.isNull():
            self.background = fit(image)
        else:
            self.player.setSource(QUrl.fromLocalFile(path))
            self.player.play()

    def publish_video(self, on):
        if on:
            self.output = QProcess(self)
            self.output.finished.connect(self.output_closed)
            # Only write to our explicitly named loopback device.
            driver = next(
                (
                    p.parent.name
                    for p in Path("/sys/class/video4linux").glob("video*/name")
                    if p.read_text().strip() == "Pajee Studio Camera"
                    and p.parent.resolve().parent
                    == Path("/sys/devices/virtual/video4linux")
                    and (p.parent / "max_openers").is_file()
                ),
                None,
            )
            if driver:
                self.output.start(
                    "ffmpeg",
                    [
                        "-hide_banner",
                        "-loglevel",
                        "error",
                        "-f",
                        "rawvideo",
                        "-pixel_format",
                        "rgb24",
                        "-video_size",
                        f"{W}x{H}",
                        "-framerate",
                        str(FPS),
                        "-i",
                        "pipe:0",
                        "-pix_fmt",
                        "yuyv422",
                        "-f",
                        "v4l2",
                        "/dev/" + driver,
                    ],
                )
            else:
                self.output.start("gst-launch-1.0", video_provider())
            if not self.output.waitForStarted(1500):
                self.status.setText(self.output.errorString())
                self.publish.setChecked(False)
                return
            self.status.setText(
                "Publishing. Select Pajee Studio Camera in Teams, or share the presentation window."
            )
            self.publish.setText("Stop publishing camera")
        else:
            current = self.output
            self.output = None
            quit_process(current)
            if current:
                current.deleteLater()
            self.publish.setText("Publish Pajee Studio Camera")

    def output_closed(self, *_):
        if self.output is self.sender():
            self.status.setText("Camera publisher stopped. Check the PipeWire session.")
            self.publish.setChecked(False)

    def compose(self):
        mode = self.mode.currentText()
        frame = self.raw if time.monotonic() - self.received < 1.5 else None
        image = self.background.copy()
        if mode == "Animated avatar":
            p = QPainter(image)
            p.setRenderHint(QPainter.RenderHint.Antialiasing)
            dy = round(5 * math.sin(time.monotonic() * 2))
            p.setPen(Qt.PenStyle.NoPen)
            p.setBrush(QColor("#675ad0"))
            p.drawEllipse(218, 195 + dy, 204, 190)
            p.setBrush(QColor("#f4ba83"))
            p.drawEllipse(252, 64 + dy, 136, 150)
            p.setBrush(QColor("#312f44"))
            for x in (285, 343):
                p.drawEllipse(x, 124 + dy, 12, 3 if time.monotonic() % 4 < 0.18 else 13)
            p.setPen(QPen(QColor("#85483c"), 4))
            p.drawArc(301, 147 + dy, 44, 36, 200 * 16, 135 * 16)
            p.end()
        elif mode == "Presenter":
            if self.shared_frame is not None:
                image = self.shared_frame.copy()
            if frame:
                p = QPainter(image)
                p.drawImage(QRect(W - 174, H - 108, 160, 90), frame)
                p.end()
        elif frame:
            if mode in ("Person background", "Green screen"):
                src = pixels(frame)
                if mode == "Green screen":
                    r, g, b = src.astype(np.int16).transpose(2, 0, 1)
                    mask = np.clip((42 - (g - np.maximum(r, b))) * 7, 0, 255).astype(
                        np.uint8
                    )[:, :, None]
                else:
                    if self.future and self.future.done():
                        try:
                            self.mask = self.future.result()
                        except (OSError, ValueError, RuntimeError) as exc:
                            self.status.setText(str(exc))
                        self.future = None
                    if self.future is None and time.monotonic() - self.last_mask > 0.16:
                        self.last_mask = time.monotonic()
                        self.future = self.worker.submit(segment, src)
                    mask = self.mask
                if mask is not None:
                    mix = mask.astype("f") / 255
                    image = picture(src * mix + pixels(image) * (1 - mix))
            else:
                image = frame.copy()
        elif mode in ("Camera", "Document camera"):
            image.fill(QColor("#171a20"))
        effect = self.effect.currentText()
        if effect == "Grayscale":
            image = image.convertToFormat(
                QImage.Format.Format_Grayscale8
            ).convertToFormat(RGB)
        elif effect == "Soft focus":
            image = image.scaled(
                240, 135, transformMode=Qt.TransformationMode.SmoothTransformation
            ).scaled(W, H, transformMode=Qt.TransformationMode.SmoothTransformation)
        elif effect == "Brighter":
            image = picture(
                np.minimum(pixels(image).astype(np.uint16) * 5 // 4 + 8, 255)
            )
        p = QPainter(image)
        if self.title.text():
            p.fillRect(0, H - 38, W, 38, QColor(15, 20, 30, 200))
            p.setPen(Qt.GlobalColor.white)
            p.drawText(
                QRect(12, H - 38, W - 24, 38),
                Qt.AlignmentFlag.AlignVCenter,
                self.title.text(),
            )
        p.drawImage(0, 0, self.surface.layer)
        p.end()
        return image

    def render(self):
        if not (self.surface.isVisible() or self.output):
            return
        image = self.compose()
        if self.surface.isVisible():
            self.surface.setPixmap(
                QPixmap.fromImage(image).scaled(
                    self.surface.size(),
                    Qt.AspectRatioMode.KeepAspectRatio,
                    Qt.TransformationMode.SmoothTransformation,
                )
            )
        if self.output and self.output.bytesToWrite() < W * H * 3:
            self.output.write(pixels(image).tobytes())

    def stop(self):
        self.timer.stop()
        self.screen_button.setChecked(False)
        self.capture.setChecked(False)
        self.publish.setChecked(False)
        self.player.stop()
        self.surface.close()
        self.worker.shutdown(wait=True, cancel_futures=True)
