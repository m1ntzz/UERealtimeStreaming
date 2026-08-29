# UERealtimeStreaming

UE4.27 Win64 runtime plugin implementing the design document's first production
path:

```text
UTextureRenderTarget2D
  -> native ID3D11Texture2D
  -> D3D11 Video Processor (GPU BGRA/RGBA -> NV12, with scaling)
  -> NVENC H.264 Annex-B (CBR, no B frames, no lookahead)
  -> ZLMediaKit MediaSource
  -> embedded RTSP server
```

There is no `ReadPixels`, CPU RGB/YUV conversion, localhost RTSP push, or encoder
per client. Each registered RenderTarget owns one encoder and one MediaSource.

## Requirements

- Unreal Engine 4.27, Windows 10/11, Win64.
- Launch/package with D3D11 (`DefaultGraphicsRHI=DefaultGraphicsRHI_DX11` or
  `-d3d11`). This version rejects D3D12 explicitly.
- NVIDIA NVENC-capable GPU and driver.
- Bundled NVENC API header and ZLMediaKit runtime described in
  `ThirdParty/README.md`.
- RenderTarget dimensions and configured output dimensions must be even. Use a
  non-MSAA BGRA8 RenderTarget for the verified path.

## Install

The plugin is already located at `Plugins/UERealtimeStreaming`, with both
third-party dependencies installed. Regenerate project files and rebuild the
editor or packaged target.

The settings appear under **Project Settings > Plugins > Realtime RTSP Streaming**:

- ZLMediaKit network thread count
- optional ZLMediaKit log/config file settings

## Blueprint API

1. Create an `FRealtimeStreamConfig` with a complete `StreamURL`, for example
   `rtsp://192.168.1.100:8554/live/camera01`.
2. Call `Start Render Target Stream` with a live `TextureRenderTarget2D`.
3. Pass the same URL to `Get Stream Status`, `Force IDR`, and `Stop Stream`.
4. Call `Force IDR` when a newly connected client should start immediately.
5. Call `Stop Stream` (or `Stop All Streams`) during teardown.

Example URL:

```text
rtsp://192.168.1.100:8554/live/camera01
```

The URL must use `rtsp://host:port/app/stream`. The first stream starts the
embedded server on the URL's port; concurrent streams must use the same port.
The host is the address advertised to clients and must resolve to this machine.

## C++ API

```cpp
#include "UERealtimeStreamingModule.h"
#include "RealtimeStreamManager.h"

FRealtimeStreamConfig Config;
Config.StreamURL = TEXT("rtsp://192.168.1.100:8554/live/camera01");
Config.Width = 1920;
Config.Height = 1080;
Config.FPS = 30;
Config.Bitrate = 8'000'000;
Config.GOP = 30;

FString Error;
const bool bStarted = FUERealtimeStreamingModule::Get()
    .GetStreamManager()
    .CreateStream(RenderTarget, Config, Error);
```

Add `UERealtimeStreaming` to the consuming module's dependency list.

## Runtime behavior

- Frame sampling is independent from UE's render rate.
- At most one frame per stream is in the capture/encode path; late frames are
  dropped rather than increasing latency.
- The media worker keeps one pending encoded frame. A newer frame replaces a
  stale pending frame so overload does not accumulate latency.
- PTS and DTS use the same millisecond monotonic clock because B frames are disabled.
- SPS/PPS are repeated on IDR frames and the initial frame is forced to IDR.
- Losing the RenderTarget stops and releases its stream automatically.
- Stream shutdown releases NVENC and D3D11 resources before its MediaSource, then
  stops the embedded server after the last stream.

## Current boundary

This release is the D3D11/H.264 implementation. D3D12, H.265, on-demand encoding,
new-client callbacks, hot bitrate reconfiguration, and a ring of asynchronous
NVENC input surfaces are intentionally left for the next stage. NVENC output is
currently collected synchronously on the render thread to guarantee texture
ownership and ordering; profile `stat unit` and render-thread time on the target
GPU before selecting high stream counts.
