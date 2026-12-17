const hosts = ["teams.microsoft.com", "teams.cloud.microsoft", "teams.live.com"];
if (location.protocol !== "https:" || !hosts.includes(location.hostname) || !navigator.mediaDevices) return;
const media = navigator.mediaDevices;
const nativeShare = media.getDisplayMedia?.bind(media);
if (!nativeShare) return;
if (window !== window.top) {
    // Teams sometimes invokes capture from a same-origin meeting frame.
    try {
        if (top.location.origin === location.origin) {
            media.getDisplayMedia = options => top.navigator.mediaDevices.getDisplayMedia(options);
        }
    } catch { /* Cross-origin frames keep Chromium's normal permission flow. */ }
    return;
}
let channel;
function portal() {
    if (!channel) channel = new Promise((resolve, reject) => {
        if (!window.qt?.webChannelTransport) { reject(new Error("Desktop bridge unavailable")); return; }
        new QWebChannel(qt.webChannelTransport, c => resolve(c.objects.portal));
    });
    return channel;
}
let current;
function release(session, error, tellPortal) {
    if (current !== session) return;
    current = undefined;
    if (session.onFrame) session.api.frame.disconnect(session.onFrame);
    if (session.onEnd) session.api.ended.disconnect(session.onEnd);
    if (tellPortal) session.api.stop(session.id);
    for (const [track, stop] of session.tracks) {
        stop();
        track.dispatchEvent(new Event("ended"));
    }
    session.tracks.clear();
    if (session.ctx) session.ctx.clearRect(0, 0, session.canvas.width, session.canvas.height);
    session.reject?.(error);
}
function watchTrack(session, track, surface) {
    const stop = track.stop.bind(track);
    const clone = track.clone.bind(track);
    const settings = track.getSettings.bind(track);
    session.tracks.set(track, stop);
    track.getSettings = () => ({...settings(), displaySurface: surface, logicalSurface: true});
    track.clone = () => watchTrack(session, clone(), surface);
    track.stop = () => {
        stop();
        session.tracks.delete(track);
        if (!session.tracks.size) release(session, new DOMException("Sharing ended", "AbortError"), true);
    };
    return track;
}
function watchStream(stream) {
    stream.clone = () => watchStream(new MediaStream(stream.getTracks().map(track => track.clone())));
    return stream;
}
media.getDisplayMedia = async function(options = {}) {
    if (options.video === false) throw new TypeError("Display capture requires video");
    if (!navigator.userActivation.isActive) throw new DOMException("Click Share to start", "InvalidStateError");
    if (current) throw new DOMException("A share request is already active", "InvalidStateError");
    // Native Qt capture remains available from the app menu for computer-audio sharing.
    const session = {id: crypto.randomUUID(), tracks: new Map()};
    current = session;
    try {
        session.api = await portal();
        if (current !== session) throw new DOMException("Request cancelled", "AbortError");
        return await new Promise((resolve, reject) => {
            session.reject = reject;
            session.canvas = document.createElement("canvas");
            session.ctx = session.canvas.getContext("2d", {alpha:false});
            session.onEnd = (id, reason) => {
                if (id !== session.id) return;
                const name = reason === "cancelled" ? "NotAllowedError" : "AbortError";
                release(session, new DOMException("Desktop sharing "+reason, name), false);
            };
            session.onFrame = async (id, surface, encoded) => {
                if (id !== session.id) return;
                let bitmap;
                try {
                    const raw = Uint8Array.fromBase64 ? Uint8Array.fromBase64(encoded)
                        : Uint8Array.from(atob(encoded), ch => ch.charCodeAt(0));
                    bitmap = await createImageBitmap(new Blob([raw], {type:"image/jpeg"}));
                    if (current !== session) return;
                    if (session.canvas.width !== bitmap.width || session.canvas.height !== bitmap.height) {
                        session.canvas.width = bitmap.width;
                        session.canvas.height = bitmap.height;
                    }
                    if (!session.stream) {
                        session.stream = watchStream(session.canvas.captureStream(15));
                        const track = watchTrack(session, session.stream.getVideoTracks()[0], surface);
                        track.contentHint = "detail";
                    }
                    session.ctx.drawImage(bitmap, 0, 0);
                    if (session.reject) {
                        session.reject = undefined;
                        resolve(session.stream);
                    }
                } catch {
                    release(session, new DOMException("Could not render the selected source","NotReadableError"), true);
                } finally {
                    bitmap?.close();
                    if (current === session) session.api.received(id);
                }
            };
            session.api.ended.connect(session.onEnd);
            session.api.frame.connect(session.onFrame);
            session.api.begin(session.id, ok => {
                if (!ok) release(session, new DOMException("Desktop sharing unavailable","NotReadableError"), false);
            });
        });
    } catch(error) {
        if (current === session) current = undefined;
        throw error;
    }
};
window.addEventListener("pagehide", () => {
    if (current?.api) release(current, new DOMException("Page closed","AbortError"), true);
});
