"""PipeWire nodes published using the installed GStreamer provider."""

from PyQt6.QtCore import QProcess

VOICE = "pajee_focus_microphone"
MIC = "pajee_teams_microphone"
W, H, FPS = 640, 360, 15


def video_provider():
    # gst-launch parses the stream properties as a serialized GstStructure.
    props = r'props, media.class=(string)Video/Source, node.name=(string)pajee_studio_camera, node.description=(string)"Pajee\ Studio\ Camera", node.virtual=(boolean)true, priority.session=(int)1;'
    return [
        "-q",
        "fdsrc",
        "fd=0",
        f"blocksize={W * H * 3}",
        "!",
        "rawvideoparse",
        "format=rgb",
        f"width={W}",
        f"height={H}",
        f"framerate={FPS}/1",
        "!",
        "videoconvert",
        "!",
        "video/x-raw,format=I420",
        "!",
        "queue",
        "leaky=downstream",
        "max-size-buffers=2",
        "max-size-time=0",
        "max-size-bytes=0",
        "!",
        "pipewiresink",
        "mode=provide",
        "sync=false",
        "stream-properties=" + props,
    ]


def microphone_args():
    return [
        "--raw",
        "--device=" + MIC,
        "--format=s16le",
        "--channels=1",
        "--rate=16000",
        "--latency-msec=35",
        "--process-time-msec=16",
    ]


def quit_process(p):
    if p is not None and p.state() != QProcess.ProcessState.NotRunning:
        p.terminate()
        if not p.waitForFinished(1000):
            p.kill()
            p.waitForFinished(1000)
