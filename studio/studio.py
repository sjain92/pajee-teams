import os

os.environ["OPENBLAS_NUM_THREADS"] = "1"
os.environ["OMP_NUM_THREADS"] = "1"
import sys

from audio import Audio
from PyQt6.QtCore import QLockFile, QStandardPaths
from PyQt6.QtWidgets import QApplication, QMainWindow, QMessageBox, QTabWidget
from video import Video


class Studio(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("Pajee Media Studio")
        self.video = Video()
        self.audio = Audio()
        tabs = QTabWidget()
        tabs.addTab(self.video, "Video and presentation")
        tabs.addTab(self.audio, "Microphone and coaching")
        self.setCentralWidget(tabs)
        self.resize(540, 520)

    def closeEvent(self, event):
        self.video.stop()
        self.audio.stop()
        event.accept()
        QApplication.quit()


if __name__ == "__main__":
    app = QApplication(sys.argv)
    lock = QLockFile(
        QStandardPaths.writableLocation(QStandardPaths.StandardLocation.RuntimeLocation)
        + "/pajee-media-studio.lock"
    )
    if not lock.tryLock():
        QMessageBox.information(
            None, "Pajee Media Studio", "The media studio is already open."
        )
        sys.exit(0)
    window = Studio()
    window.show()
    sys.exit(app.exec())
