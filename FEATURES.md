# Which desktop Teams features can Pajee Teams provide?

This assessment counts the 30 rows in your list. The last row groups 12 settings. Thirteen rows now have local implementations or partial alternatives, including the eleven Studio and account features. Seventeen require capabilities outside the app for the Teams behavior described. See the [Studio guide](STUDIO.md). None of the thirty becomes a Microsoft desktop-only feature simply by installing the Qt shell.

| # | Feature | What this app can deliver |
|---|---|---|
| 1 | Chat or post in another window | **Implemented locally.** Copy the Teams HTTPS link and choose **Teams → Open chat or meeting link in new window**. Each window shares the native sign-in profile. Teams determines whether the link opens on the individual post. |
| 2 | Larger meeting gallery | The service and web renderer determine available streams and layout. Microsoft lists a cap of nine in Chrome/Edge and four in Firefox/Safari. Qt WebEngine has no published Teams guarantee. |
| 3 | Immersive spaces | Requires Microsoft's meeting experience. |
| 4 | Speaker Coach | Local speaking-time, pause and clipping feedback in Studio. |
| 5 | Background effects | Local person segmentation over an image or looping video. |
| 6 | Green screen | Local green-screen replacement. |
| 7 | Filters, soft focus, brightness | Studio brightness, soft focus and grayscale filters. |
| 8 | Avatars | Animated local avatar with idle motion and blinking. |
| 9 | Spatial audio | Positioning individual participants requires separate, identifiable audio streams. The speaker output alone provides a mixed stream. |
| 10 | Voice isolation | Noise suppression and experimental two-reference speaker filtering via Pajee Voice Focus. |
| 11 | High-fidelity music mode | A physical mic or clean input can bypass our filter. Teams still controls the call codec and music transmission mode. |
| 12 | Create and manage breakout rooms | Requires the organizer feature in Teams. |
| 13 | Presenter modes and shared annotations | Presenter mode with camera inset, screen or file content, captions and pen annotation. |
| 14 | Share content from camera | Document-camera scene with camera or shareable window output. |
| 15 | Meeting end-to-end encryption | Requires negotiated support across Teams participants and verification in the meeting. |
| 16 | Automatic mic sensitivity | Optional WebRTC automatic gain on the Pajee noise-suppressed mic. |
| 17 | Join on a second device | Teams controls session handoff and companion behavior. Opening the same URL alone cannot guarantee either. |
| 18 | Emergency help/security desk integration | Depends on Teams Phone emergency routing, location and tenant configuration. |
| 19 | Delegated auto-attendant and queue greetings | Requires authorized Teams Phone administration. A separate admin integration would require tenant approval and the relevant supported interfaces. |
| 20 | Delegated queue membership, opt-in, answered-by and lookup | Requires Teams Phone queue state, entitlements, and delegated roles. |
| 21 | Merge ongoing PSTN calls | Requires Teams Phone call control. |
| 22 | Survivable Branch Appliance | Requires the branch appliance, Direct Routing infrastructure and a supported endpoint. |
| 23 | End-of-call survey, bandwidth and diagnostics | WebRTC connection diagnostics, local notes and optional report export. |
| 24 | Give or take control of a Teams screen share | Requires Teams remote-control signaling and participant permissions. KDE screen capture supplies video only. |
| 25 | Produce/present live events and moderate Q&A | Requires Microsoft's event roles and supported production client. |
| 26 | Organize/present large-audience events | Requires Microsoft's event production features, tenant policy and licensing. Attending is a different role. |
| 27 | Multiple accounts and tenants at once | Separately labeled account windows, notifications and isolated persistent profiles. |
| 28 | Add/delete channel documents as a guest | SharePoint and Teams permissions govern the operation. A separately authorized files integration may be possible where the tenant already grants access. |
| 29 | Cast to a nearby Teams Room | Requires Microsoft's discovery, pairing and room integration. Ordinary screen sharing is available separately. |
| 30 | Desktop-client settings | **Partly implemented locally.** See the twelve settings below. |

Microsoft maintains the [current web client comparison](https://learn.microsoft.com/en-us/microsoftteams/teams-desktop-client-features) and [supported browser list](https://learn.microsoft.com/en-us/microsoftteams/teams-client-web). The local alternatives above are engineering options for this app.

## The twelve desktop settings

| Desktop setting | Status in Pajee Teams |
|---|---|
| Synchronize device buttons | Partial candidate. Linux can handle device events. Exact synchronization with Teams meeting mute requires reliable call-state information. |
| Secondary ringer | Candidate if Teams supplies a reliable incoming-call event. Routing generic notifications to another speaker would also ring for other events. |
| Manage voice and face recognition | Microsoft enrollment requires its own feature and tenant support. Local enrollment would be a separate system. |
| Turn off camera and mic on screen lock | A Linux capture guard is possible. Teams' displayed mute state and selective restoration would need verification. |
| Autostart Teams | Can be added using KDE Autostart. |
| Open in background | Can be added as a start-hidden option. |
| Keep running on close | Available under **Teams → Keep running in tray when closed**. |
| Register as Microsoft 365 chat app | The app handles Linux Teams links. Registration inside Microsoft 365 requires Microsoft's integration. |
| Manage Teams Third-party app API | Requires the Microsoft desktop API. This app's local activation interface only opens Teams windows and links. |
| Preferred browser for links | The signed-in browser fallback is available. Per-link routing preferences could be added. |
| Download location | A native Save dialog lets you choose a location per download. |
| Notifications during Windows Do Not Disturb | KDE manages desktop notification presentation. Windows-specific DND controls do not apply on Linux. |

## Recording agreement and media state

When the organizer's policy requires participant agreement, Teams turns off participant audio, video and content sharing until the participant agrees. Microsoft documents agreement for the meeting and records the consent result. There is no documented attendee-side preference or supported web-client interface for advance blanket consent and automatic restoration of the previous mic/camera combination.

Use the Teams prompt and enable the devices you want active. If only the microphone was live, leave the camera off. A PipeWire mute flag or a video-device activity light cannot reliably tell the app what Teams was transmitting. [Meeting recording options](https://learn.microsoft.com/en-us/microsoftteams/manage-meeting-recording-options) · [Teams policy reference](https://learn.microsoft.com/en-us/microsoftteams/settings-policies-reference)
