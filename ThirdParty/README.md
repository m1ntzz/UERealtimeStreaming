# Third-party dependencies

The dependencies required by the current Win64 build are installed in this
directory with the following layout:

```text
ThirdParty/
├── NVENC/
│   └── Include/
│       └── nvEncodeAPI.h
└── ZLMediaKit/
    └── Bin/
        └── Win64/
            └── mk_api.dll
```

`nvEncodeAPI64.dll` is supplied by the NVIDIA display driver and must not be
copied into the plugin. `mk_api.dll` is loaded dynamically, and the build rules
stage it (plus any other DLL placed beside it) into packaged builds.

## Installed versions

- NVENC API header: FFmpeg `nv-codec-headers` tag `n12.1.14.1`, commit
  `7c8e7fc751f803c672b42c37d9199c8a4f98b327`.
- ZLMediaKit: commit `70bd146aa6320d6b0675aa10b5379deef8c3690b`.
- ZLMediaKit was built for x64 Release with Visual Studio 2022, `/MT`, `/EHsc`,
  and `NOMINMAX`. HLS/MPEG-TS support is compiled in because ZLMediaKit's default
  MediaSource protocol options require the MPEG-TS module. OpenSSL, WebRTC, SRT,
  SCTP, FFmpeg, tests, and the Python API were disabled. MP4 support was enabled
  to provide ZLMediaKit's required embedded codec libraries; the plugin does not
  enable HLS output or recording for its MediaSource.

The resulting `mk_api.dll` only imports `KERNEL32.dll` and `WS2_32.dll`. Its
source license is copied to `ZLMediaKit/LICENSE`.

## Rebuilding

The pinned source checkouts and CMake build tree are kept at the repository root
under `.thirdparty-build/`. They are build cache only and are not required when
using or packaging the plugin.

When a dependency is absent, the plugin still compiles, but `StartRenderTargetStream`
returns a diagnostic error instead of silently falling back to CPU encoding.
