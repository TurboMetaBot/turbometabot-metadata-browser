# Reference materials

This folder is for **local** developer reference only.

## Daz Studio SDK (not redistributed)

The Daz Studio SDK is proprietary to Daz 3D, Inc. It is **not** part of this open-source project and must **not** be committed or published.

Place the SDK locally at:

`reference/Daz Studio 6.25+ BETA SDK`

(or pass `-DDAZ_SDK_DIR=...` to CMake).

Used by:

- Metadata Browser: root `plugin/` + `scripts/build-plugin-release.bat`
- **TurboMetaBot Injector** review plugin: `injector/plugin/` + `scripts/build-injector.bat`

Do not copy SDK headers or libraries into a public fork.
