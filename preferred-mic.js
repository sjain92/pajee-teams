// Apply this profile's microphone preference at capture time, including SPA meeting joins.
(() => {
    const hosts = ["teams.cloud.microsoft", "teams.microsoft.com", "teams.live.com"];
    const devices = navigator.mediaDevices;
    if (!devices || location.protocol !== "https:" || !hosts.includes(location.hostname)) return;
    const capture = devices.getUserMedia.bind(devices);
    const preference = {enabled: PAJEE_MIC_ENABLED};
    Object.defineProperty(window, "__pajeeMicPreference", {value: preference});
    const filtered = "Pajee Teams — Noise Suppression";
    const focus = "Pajee Voice Focus";

    function selectsMicrophone(audio) {
        const device = audio.deviceId;
        const requested = [].concat(device?.exact ?? device?.ideal ?? device ?? []);
        return requested.some(id => id && id !== "default" && id !== "communications");
    }

    async function choose() {
        const available = await devices.enumerateDevices();
        return available.find(d => d.kind === "audioinput" && d.label === filtered);
    }

    function onDevice(audio, id) {
        const {deviceId, groupId, advanced, ...rest} = audio === true ? {} : audio;
        const result = {...rest, deviceId: {exact: id}};
        if (advanced) result.advanced = advanced.map(({deviceId, groupId, ...options}) => options);
        return result;
    }

    function canRetry(e) {
        return ["OverconstrainedError", "NotFoundError", "NotReadableError"].includes(e.name);
    }

    devices.getUserMedia = async function(constraints) {
        if (!preference.enabled || !constraints?.audio) return capture(constraints);
        // Screen sharing and camera-only requests have their own selection and permissions.
        if (constraints.audio?.mandatory?.chromeMediaSource || constraints.video?.mandatory?.chromeMediaSource)
            return capture(constraints);
        if (selectsMicrophone(constraints.audio) || constraints.audio.advanced?.some(selectsMicrophone))
            return capture(constraints);
        const target = await choose().catch(() => null);
        if (target) {
            try {
                return await capture({...constraints, audio: onDevice(constraints.audio, target.deviceId)});
            } catch (error) {
                if (!canRetry(error)) throw error;
                return capture(constraints);
            }
        }

        // Device labels can be hidden until permission is granted. Preserve the camera
        // and return the original stream if the preferred microphone cannot be opened.
        const initial = await capture(constraints);
        const old = initial.getAudioTracks()[0];
        if (!old || !preference.enabled || [filtered, focus].includes(old.label)) return initial;
        const revealed = await choose().catch(() => null);
        if (!revealed || old.getSettings().deviceId === revealed.deviceId) return initial;
        let replacement;
        try {
            replacement = await capture({audio: onDevice(constraints.audio, revealed.deviceId)});
        } catch {
            return initial;
        }
        const track = replacement.getAudioTracks()[0];
        if (track && preference.enabled) {
            initial.addTrack(track);
            initial.removeTrack(old);
            old.stop();
        } else {
            replacement.getTracks().forEach(t => t.stop());
        }
        return initial;
    };
})();
