"""One KDE portal session for a screen or a window. Frames are sent only to the parent."""
import os
import secrets
import signal
import struct
import sys

import dbus
import gi
from dbus.mainloop.glib import DBusGMainLoop

gi.require_version("Gst", "1.0")
from gi.repository import GLib, Gst

PORTAL = "org.freedesktop.portal.Desktop"
PATH = "/org/freedesktop/portal/desktop"
IFACE = "org.freedesktop.portal.ScreenCast"


def packet(data):
    sys.stdout.buffer.write(struct.pack(">I", len(data)) + data)
    sys.stdout.buffer.flush()


class Screencast:
    def __init__(self):
        self.bus = dbus.SessionBus()
        self.portal = dbus.Interface(self.bus.get_object(PORTAL, PATH), IFACE)
        self.loop = GLib.MainLoop()
        self.session = None
        self.pending = None
        self.pipeline = None
        self.fd = None
        self.exit_code = 0

    def request(self, method, args, options, success):
        token = "pajee" + secrets.token_hex(12)
        sender = self.bus.get_unique_name()[1:].replace(".", "_")
        path = f"{PATH}/request/{sender}/{token}"
        self.pending = path

        def respond(code, results):
            match.remove()
            self.pending = None
            if code:
                self.finish(2 if code == 1 else 3)
                return
            try:
                success(results)
            except (dbus.DBusException, GLib.Error, ValueError, KeyError, IndexError, OSError):
                self.finish(3)

        match = self.bus.add_signal_receiver(respond, "Response", "org.freedesktop.portal.Request",
                                             bus_name=PORTAL, path=path)
        options = dbus.Dictionary(dict(options, handle_token=token), signature="sv")
        actual = method(*args, options)
        if str(actual) != path:
            raise ValueError("Unexpected portal request handle")

    def create(self):
        self.request(self.portal.CreateSession, [], {"session_handle_token": "pajee"+secrets.token_hex(12)}, self.select)

    def select(self, results):
        self.session = dbus.ObjectPath(results["session_handle"])
        self.bus.add_signal_receiver(lambda *_: self.finish(0), "Closed", "org.freedesktop.portal.Session",
                                     bus_name=PORTAL, path=str(self.session))
        # MONITOR | WINDOW in one SelectSources call produces one combined KDE chooser.
        options = {"types": dbus.UInt32(3), "multiple": dbus.Boolean(False)}
        properties = dbus.Interface(self.bus.get_object(PORTAL, PATH), "org.freedesktop.DBus.Properties")
        if int(properties.Get(IFACE, "AvailableCursorModes")) & 2:
            options["cursor_mode"] = dbus.UInt32(2)
        self.request(self.portal.SelectSources, [self.session], options, self.start)

    def start(self, _):
        self.request(self.portal.Start, [self.session, ""], {}, self.stream)

    def stream(self, results):
        node, props = results["streams"][0]
        self.fd = self.portal.OpenPipeWireRemote(self.session, dbus.Dictionary({},signature="sv")).take()
        self.pipeline = Gst.parse_launch(
            "pipewiresrc name=source ! queue leaky=downstream max-size-buffers=1 ! "
            "videorate drop-only=true max-rate=15 ! videoconvert ! videoscale ! "
            "video/x-raw,format=I420,width=(int)[1,1920],height=(int)[1,1080] ! "
            "jpegenc quality=85 ! appsink name=frames emit-signals=true sync=false max-buffers=1 drop=true")
        source = self.pipeline.get_by_name("source")
        source.set_property("fd", self.fd)
        source.set_property("path", str(int(node)))
        self.pipeline.get_by_name("frames").connect("new-sample", self.sample)
        bus = self.pipeline.get_bus()
        bus.add_signal_watch()
        bus.connect("message::error",lambda *_: self.finish(3))
        bus.connect("message::eos",lambda *_: self.finish(0))
        packet(b"window" if int(props.get("source_type",1))==2 else b"monitor")
        if self.pipeline.set_state(Gst.State.PLAYING)==Gst.StateChangeReturn.FAILURE:
            self.finish(3)

    def sample(self, sink):
        sample = sink.emit("pull-sample")
        if sample is None: return Gst.FlowReturn.EOS
        buffer = sample.get_buffer()
        try:
            packet(buffer.extract_dup(0,buffer.get_size()))
        except (BrokenPipeError, OSError):
            GLib.idle_add(self.finish,0)
            return Gst.FlowReturn.EOS
        return Gst.FlowReturn.OK

    def finish(self, code):
        self.exit_code = code
        self.loop.quit()
        return False

    def run(self):
        GLib.unix_signal_add(GLib.PRIORITY_DEFAULT,signal.SIGTERM,self.finish,0)
        try:
            self.create()
            self.loop.run()
        finally:
            if self.pipeline: self.pipeline.set_state(Gst.State.NULL)
            if self.fd is not None: os.close(self.fd)
            for path, interface in [(self.pending,"Request"),(self.session,"Session")]:
                if path:
                    try: self.bus.get_object(PORTAL,path).Close(dbus_interface="org.freedesktop.portal."+interface,timeout=1)
                    except dbus.DBusException: pass
        return self.exit_code


if __name__=="__main__":
    DBusGMainLoop(set_as_default=True)
    Gst.init(None)
    try: sys.exit(Screencast().run())
    except (dbus.DBusException,GLib.Error,OSError,ValueError): sys.exit(3)
