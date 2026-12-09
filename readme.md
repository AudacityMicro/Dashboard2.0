# Dashboard2.0

**[T-Watch Ultra firmware](watch/README.md)** — standalone watch UI, alarms, settings, and power management.

**[Download Android APK](https://github.com/AudacityMicro/Dashboard2.0/releases/latest/download/Dashboard-2.0.apk)**

**[Download Windows widget](https://github.com/AudacityMicro/Dashboard2.0/releases/latest/download/Dashboard-Windows.zip)** · [Windows setup and build instructions](windows/README.md)

[Release downloads and checksums](https://github.com/AudacityMicro/Dashboard2.0/releases/latest) · [Installation and Google Drive setup](DASHBOARD.md) · [Agent setup](AGENT_BOARD.md)

[Website](https://audacitymicro.github.io/Dashboard2.0/) · [Privacy policy](https://audacitymicro.github.io/Dashboard2.0/privacy.html) · [Terms](https://audacitymicro.github.io/Dashboard2.0/terms.html)

Install the APK on your Android phone and select **Dashboard** as your Home app.
Local captures and tasks work offline; Google Drive sync
requires the one-time OAuth setup described in the setup guide.

A Kvaesitso-based Android launcher with offline text, optional offline English voice transcripts,
camera capture and image/file uploads
and queued Google Drive synchronization. Its main tab includes Markdown agent updates and an
offline to-do list backed by separate agent/phone Drive files. See [DASHBOARD.md](DASHBOARD.md) for setup,
OAuth registration, data format, build/test commands and current limits.

### Voice recording options

Open **Settings → Voice recordings**:

- **Transcript only:** recognize English on the phone and upload a `.txt` transcript plus capture metadata. Original audio stays on the phone. Failed/no-speech conversion never uploads audio; use Retry in Capture inbox.
- **Audio only:** skip transcription and upload the original recording bytes plus metadata, with no transcript text.
- **Audio and transcript** (default): upload the original recording and, when recognition succeeds, a separate `.txt` transcript plus metadata.

All options save the original recording locally first and work offline. The choice is saved per recording when recording starts (or audio is imported); changing Settings applies to future recordings. Upload retries keep stable file IDs. Existing queued captures retain the prior audio-and-transcript behavior. Local recordings remain in app-private storage and are excluded from Android backup. These settings do not connect or share Google accounts.

The source below is the original upstream project documentation. Dashboard retains
Kvaesitso's GPL-3.0 license and attribution; it is an independent customization.

---

# Kvaesitso

<img src="https://raw.githubusercontent.com/MM2-0/Kvaesitso/main/assets/icons/ic_launcher.png" width="128">

Kvaesitso is a search focused, free and open source launcher for Android.

[Website and documentation](https://kvaesitso.mm20.de)

## Installation

Kvaesitso can be installed on Android devices running Android 8.0 or higher, but a Google Pixel
device running Android 11 or higher is recommended for the best experience.

### Using an F-Droid client and MM20's repo

The preferred way of installation is using the [F-Droid](https://f-droid.org) application. That way
you will always be notified about updates. Kvaesitso is available in the official F-Droid
repository, but all features depending on non-foss external APIs were removed.
For feature-complete builds you can add [MM20's repository](https://fdroid.mm20.de). Just scan the
code below or open
the link on your phone:

<img src="https://fdroid.mm20.de/repo/index.png" width="150" alt="QR code">

https://fdroid.mm20.de/repo/

The same version is also available
in [IzzyOnDroid's repository](https://apt.izzysoft.de/fdroid/index/apk/de.mm20.launcher2.release).

### Manual installation

You can also download the latest release from
the [releases page](https://github.com/MM2-0/Kvaesitso/releases/latest) and install it manually.

## Report issues

If you notice any bugs or issues create a new issue in
the [issue tracker](https://github.com/MM2-0/Kvaesitso/issues). Before you do, please search the
existing issues for any similar issues. Please include any relevant information such as steps to
reproduce, stack traces, logs, and device information. These information can be founder under
Settings > Debug > Crash reporter and Settings > Debug > Export debug information.

## Feature requests

If you have an idea for a new feature, just create a new issue. However, there is no guarantee that
they will be implemented.

## Contribute

Contributions are always welcome. If you want to fix any existing issues just create a new pull
request. If you plan to implement any (bigger) new features, please
create an issue first so we can discuss if and how this feature should be implemented.

If you want to help translating,
see [how to translate the project.](https://kvaesitso.mm20.de/docs/contributor-guide/i18n)

<a href="https://i18n.mm20.de/engage/kvaesitso/">
<img src="https://i18n.mm20.de/widgets/kvaesitso/-/287x66-grey.png" alt ="Translation Status">
</a>

## Links

- User guide: https://kvaesitso.mm20.de/docs/user-guide
- F-Droid-Repository: https://fdroid.mm20.de

## Thanks to

- [@EliotAku](https://github.com/EliotAku) for the app icon
- All [translators and code contributors](https://github.com/MM2-0/Kvaesitso/graphs/contributors)

## License

This software is free software licensed under the GNU General Public License 3.0.

```

Copyright (C) 2021–2026 MM2-0 and the Kvaesitso contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <https://www.gnu.org/licenses/>.
```

The plugin SDK modules (`plugins/sdk` and `core/shared`) are licensed under the Apache License 2.0.
