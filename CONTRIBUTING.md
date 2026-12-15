# Contributing

Pull requests and issues are welcome. Please note that this project has no access to Proton VPN's internal APIs; it can only do what the public `protonvpn` CLI exposes.

## AI-Assisted Contributions

Contributions written with the help of AI tools are welcome, provided the contributor has reviewed the output and takes responsibility for it. All code, regardless of how it was produced, must comply with the coding conventions in [AGENTS.md](AGENTS.md). AI-generated code that bypasses those conventions will be asked to be revised before merging.

## Branching and Pull Requests

- All pull requests should target the `dev` branch, not `main`
- The `main` branch is reserved for stable, tested releases
- Pull requests submitted to `main` may be retargeted to `dev`

## Translating the App

The app is translated with Qt Linguist. `src/i18n/proton_vpn_qt_en.ts` lists every string the app shows, in English: it is the template, not a translation.

To add a language (German, `de`, as the example):

1. In `src/CMakeLists.txt`, add the language's code to `APP_LANGUAGES` (`en de`).
2. From `src/`, run `cmake --build cmake-build-debug --target update_translations`. This creates `src/i18n/proton_vpn_qt_de.ts`; run it again whenever the app's strings change, to bring every `.ts` file up to date.
3. Open the file in Qt Linguist, translate, and mark each string as done. A string left unfinished shows in English.
4. Build. The translation is compiled into the app, which uses it when the desktop's language is German. Qt's own text, such as the buttons of its dialogs, then follows in German too: the AppImages bundle Qt's translations and the Flatpak's runtime has them; a source build needs them installed (on Arch, `qt6-translations`).

Some strings carry notes for translators (Linguist shows them as developer comments): a date format to adapt, or a phrase that completes another sentence.

To see a translation without changing the desktop's language, start the app with that language first in `LANGUAGE`, for example `LANGUAGE=de ./cmake-build-debug/proton_vpn_qt`.
