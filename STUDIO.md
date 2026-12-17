# Pajee Media Studio

Open **Studio → Open media studio**, use the same action on the KDE launcher, or run `pajee-teams --studio`. Capture and publishing start only after you select them.

## Camera, presentations and sharing

Choose a camera and scene, then **Start camera**. **Person background** composites the foreground over an image or looping video using a local model. **Green screen** uses a chroma key. The native filters provide soft focus, brightness and grayscale. The animated avatar works with the physical camera off. For a document camera, select the corresponding device and choose **Document camera**. **Presenter** overlays your camera on media or on content chosen with **Capture screen or window for Presenter**.

Use **Show presentation window** to preview, add a caption, enable the pen and draw. Share the **Pajee Presentation** window in Teams, or choose **Publish Pajee Studio Camera**, then select that camera in Teams. The virtual camera advertises capture capability while publishing. The studio produces 640×360 at up to 15 fps. Some webcams support only one capture client at a time.

On KDE Wayland, click **Share** in Teams, then choose the screen or window in one KDE chooser and confirm. After the first frame reaches the Teams page, a docked **Sharing preview** shows the outgoing screen or window. Close the preview to hide it while continuing to share, or reopen it from the Teams menu or tray. Use the dock’s float button to move it to another monitor. A full-monitor share includes anything visible on that monitor, including the preview. Cancel closes the request. Stop from Teams, the KDE sharing indicator, or **Teams → Stop desktop sharing**. The default path provides video up to 1920×1080 at 15 fps. For a share with computer audio, enable **Teams → Use Qt sharing picker for computer audio** and open a new meeting window. That compatibility mode uses Qt’s source selection and can show the separate KDE prompts.

## Meeting microphones

Pajee starts the noise-suppressed microphone service on launch. In the native client, **Audio → Prefer noise-suppressed microphone in meetings** applies when Teams uses automatic microphone selection. A microphone selected explicitly in Teams, including the built-in microphone or **Pajee Voice Focus**, takes precedence. The preference applies on the next capture request. Meeting mute, KDE's system default and desktop-audio capture have their own controls.

**Speaking coach** measures voice activity, pauses of at least 1.2 seconds, and clipping. No speech is transcribed or recorded. **Automatic gain** enables WebRTC gain control on the Pajee filtered mic and briefly restarts that virtual source.

For **Voice Focus**, capture eight seconds of yourself speaking alone, then eight seconds of the competing speaker alone. Choose **Publish Pajee Voice Focus**, then select that microphone in Teams. Only spectral templates are saved in the private user-data directory `pajee-voice/`. **Forget voice references** deletes both. This experimental two-speaker filter depends on how similar the voices are and on room conditions.

## Diagnostics and accounts

**Studio → Call diagnostics and feedback** displays available WebRTC packet totals, jitter, round-trip time and estimated outgoing capacity. Reports and optional feedback are saved only when you choose a file. A call without observable WebRTC statistics is reported explicitly.

**Teams → Open account window** gives each local account label an isolated persistent sign-in profile. The original account retains its existing profile. Relaunching an account activates its existing instance. The command-line equivalent is `pajee-teams --account work`.

## Verification and dependencies

The actual avatar traversed the virtual camera and a local Qt WebRTC call at a negotiated 320×180. The collector reported traffic for both peers. Tests checked model foreground detection on a public person photo, green-screen replacement, document-camera passthrough, presenter composition and the visual filters. A second test received nonzero samples from the published Voice Focus microphone. On an 8.8-second held-out overlap of two public LibriSpeech voices, SI-SDR improved by roughly 4.4 dB for each target. Your own meeting audio and devices determine real-call performance.

Studio uses Python, PyQt6 Multimedia, NumPy, FFmpeg, PipeWire and OpenCV. Its bundled 6.2 MB PP-HumanSeg model comes from OpenCV Zoo, SHA-256 `552d8a984054e59b5d773d24b9b12022b22046ceb2bbc4c9aaeaceb36a9ddf24`. Its license is in `studio/MODEL-LICENSE`. [Upstream model](https://github.com/opencv/opencv_zoo/tree/2027dd2f5a8a5746b5d4964900a0465afc6d3a53/models/human_segmentation_pphumanseg)

The approved Arch v4l2loopback DKMS driver provides **Pajee Studio Camera** at `/dev/video42`. The two dedicated settings files are `/etc/modprobe.d/pajee-teams-camera.conf` and `/etc/modules-load.d/pajee-teams-camera.conf`. To reverse this driver setup, stop its publisher and any consumers, remove those two files, then run `sudo modprobe -r v4l2loopback` and `sudo pacman -R v4l2loopback-dkms` if no other virtual camera uses the driver.
