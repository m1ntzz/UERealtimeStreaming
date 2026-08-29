# UERealtimeStreaming

[English](#english) | [中文](#中文说明)

## English

UERealtimeStreaming is a low-latency Unreal Engine 4.27 runtime plugin that streams a `UTextureRenderTarget2D` as H.264 over an embedded RTSP server on Windows.

```text
UTextureRenderTarget2D
  -> native ID3D11Texture2D
  -> D3D11 Video Processor (BGRA/RGBA -> NV12, optional scaling)
  -> NVIDIA NVENC H.264 Annex-B
  -> ZLMediaKit MediaSource
  -> RTSP clients
```

The video path stays on the GPU. It does not use `ReadPixels`, CPU color conversion, a localhost relay, or one encoder per viewer.

### Features

- UE4.27 Win64 runtime plugin with Blueprint and C++ APIs.
- GPU-only RenderTarget-to-NV12 conversion through the D3D11 Video Processor.
- NVENC H.264 with CBR, no B-frames, no lookahead, and a one-frame VBV buffer.
- Embedded ZLMediaKit RTSP server with multiple concurrent viewers.
- Complete stream URLs such as `rtsp://192.168.1.10:8554/live/camera01`.
- Latest-frame-wins media queue: one pending encoded frame per stream, so overload drops stale frames instead of accumulating latency.
- Low-latency ZLMediaKit defaults: no paced sending, no merged socket writes, and RTSP packet caching disabled.
- Multiple RenderTargets may publish independent streams through the same RTSP port.

### Requirements

- Unreal Engine 4.27.
- Windows 10/11, Win64.
- D3D11 RHI. D3D12 is not supported by this release.
- An NVIDIA GPU and driver with NVENC support.
- An even output width and height. A non-MSAA BGRA8 RenderTarget is recommended.

The repository includes the required NVENC API headers and the pinned Win64 ZLMediaKit runtime.

### Installation

1. Clone or copy this repository to `<YourProject>/Plugins/UERealtimeStreaming`.
2. Set **Project Settings > Platforms > Windows > Default RHI** to DirectX 11, or launch with `-d3d11`.
3. Regenerate the Visual Studio project files.
4. Build the Editor or packaged target and enable **UE Realtime Streaming** if necessary.
5. Restart the Editor after changing the ZLMediaKit configuration.

The plugin was compile-verified with UE4.27 using the `BlocksEditor Win64 DebugGame` target.

### Blueprint quick start

No plugin Actor is required. The Blueprint functions are static:

1. Create a `Realtime Stream Config` structure.
2. Set `Stream URL`, `Width`, `Height`, `FPS`, `Bitrate`, and `GOP`.
3. Call **Start Render Target Stream** with a live `TextureRenderTarget2D`.
4. Use the same complete URL with **Get Stream Status**, **Force IDR**, and **Stop Stream**.
5. Call **Stop All Streams** during application teardown when appropriate.

Example:

```text
Stream URL = rtsp://192.168.1.10:8554/live/camera01
Width      = 1920
Height     = 1080
FPS        = 60
Bitrate    = 12000000
GOP        = 60
```

Supported validation ranges:

| Field | Range / constraint |
|---|---|
| Width, Height | 2-8192, even numbers |
| FPS | 1-240 |
| Bitrate | At least 100,000 bit/s |
| GOP | At least 1 frame |

The URL must use `rtsp://host:port/app/stream`. The first stream starts the embedded server on that port; all simultaneous streams must use the same port. Use an address that receiving machines can reach rather than `127.0.0.1` for LAN playback.

### C++ quick start

```cpp
#include "UERealtimeStreamingModule.h"
#include "RealtimeStreamManager.h"

FRealtimeStreamConfig Config;
Config.StreamURL = TEXT("rtsp://192.168.1.10:8554/live/camera01");
Config.Width = 1920;
Config.Height = 1080;
Config.FPS = 60;
Config.Bitrate = 12000000;
Config.GOP = 60;

FString Error;
const bool bStarted = FUERealtimeStreamingModule::Get()
    .GetStreamManager()
    .CreateStream(RenderTarget, Config, Error);
```

Add `UERealtimeStreaming` to the consuming module's dependency list.

### Lifetime

The UE module installs its ticker at module startup, but expensive streaming resources are created lazily. Calling **Start Render Target Stream** starts the embedded RTSP server when needed, creates the ZLMediaKit MediaSource, and initializes D3D11/NVENC on the first captured frame. Stopping the last stream shuts down the embedded server. Destroying a referenced RenderTarget also stops its stream automatically.

### Low-latency configuration

When **ZLM Ini Path** is empty, the plugin automatically loads `Config/ZLMediaKit.ini` from the plugin directory:

```ini
[protocol]
paced_sender_ms=0

[general]
mergeWriteMS=0

[rtp]
lowLatency=0

[rtsp]
lowLatency=1
rtpTransportType=-1
```

For a reliable wired LAN, configure the RTSP player to request RTP over UDP. `rtp.lowLatency` remains disabled because enabling it without enforcing a single H.264 slice can cause corruption. For a sub-100 ms target, use 60 FPS and keep the receiver's RTP, decoder, and presentation queues at one frame or less.

### Current limitations

- UE4.27, Win64, D3D11, NVIDIA NVENC, and H.264 only.
- Encoding is synchronous on the render thread.
- No hot bitrate reconfiguration, H.265 path, D3D12 path, or client-connect callback yet.
- The plugin does not implement the receiving player.

### Third-party software and licensing

- NVIDIA NVENC API headers: `nv-codec-headers` tag `n12.1.14.1`, commit `7c8e7fc751f803c672b42c37d9199c8a4f98b327`.
- ZLMediaKit: commit `70bd146aa6320d6b0675aa10b5379deef8c3690b`.
- ZLMediaKit's license is included at `ThirdParty/ZLMediaKit/LICENSE`.

This project is released under the [MIT License](LICENSE). Third-party components remain subject to their respective license terms.

## 中文说明

UERealtimeStreaming 是一个面向 Unreal Engine 4.27 的低延迟运行时插件，可在 Windows 上将 `UTextureRenderTarget2D` 编码为 H.264，并通过内嵌 RTSP 服务发布。

```text
UTextureRenderTarget2D
  -> 原生 ID3D11Texture2D
  -> D3D11 Video Processor（BGRA/RGBA -> NV12，可缩放）
  -> NVIDIA NVENC H.264 Annex-B
  -> ZLMediaKit MediaSource
  -> RTSP 客户端
```

整条视频处理链保持在 GPU 上，不使用 `ReadPixels`、CPU 色彩转换、本机 RTSP 中转，也不会为每个观看端创建独立编码器。

### 主要特性

- UE4.27 Win64 运行时插件，提供蓝图和 C++ 接口。
- 使用 D3D11 Video Processor 在 GPU 上完成 RenderTarget 到 NV12 的转换。
- NVENC H.264：CBR、无 B 帧、关闭 Lookahead、单帧 VBV。
- 内嵌 ZLMediaKit RTSP 服务，支持多个客户端同时拉流。
- 直接输入完整流地址，例如 `rtsp://192.168.1.10:8554/live/camera01`。
- 编码队列采用“最新帧优先”：每路流只保留一个待发送帧，过载时丢弃旧帧，不累计延迟。
- 默认启用 ZLMediaKit 低延迟配置：关闭帧节奏队列、关闭合并写、关闭 RTSP 一帧缓存。
- 多个 RenderTarget 可以通过同一个 RTSP 端口发布为不同流。

### 环境要求

- Unreal Engine 4.27。
- Windows 10/11，Win64。
- D3D11 RHI；当前版本不支持 D3D12。
- 支持 NVENC 的 NVIDIA 显卡和驱动。
- 输出宽高必须为偶数，推荐使用无 MSAA 的 BGRA8 RenderTarget。

仓库已经包含所需的 NVENC API 头文件和固定版本的 Win64 ZLMediaKit 运行库。

### 安装方法

1. 将本仓库克隆或复制到 `<你的项目>/Plugins/UERealtimeStreaming`。
2. 在**项目设置 > 平台 > Windows > 默认 RHI**中选择 DirectX 11，或使用 `-d3d11` 参数启动。
3. 重新生成 Visual Studio 项目文件。
4. 编译 Editor 或打包目标，必要时启用 **UE Realtime Streaming** 插件。
5. 修改 ZLMediaKit 配置后完全重启编辑器。

本插件已经通过 UE4.27 的 `BlocksEditor Win64 DebugGame` 配置编译验证。

### 蓝图快速使用

不需要创建插件 Actor，蓝图函数均为静态函数：

1. 创建 `Realtime Stream Config` 结构体。
2. 设置 `Stream URL`、`Width`、`Height`、`FPS`、`Bitrate` 和 `GOP`。
3. 将有效的 `TextureRenderTarget2D` 传给 **Start Render Target Stream**。
4. 使用同一个完整 URL 调用 **Get Stream Status**、**Force IDR** 和 **Stop Stream**。
5. 程序退出或场景销毁时可调用 **Stop All Streams**。

推荐的低延迟示例：

```text
Stream URL = rtsp://192.168.1.10:8554/live/camera01
Width      = 1920
Height     = 1080
FPS        = 60
Bitrate    = 12000000
GOP        = 60
```

参数校验范围：

| 参数 | 范围或约束 |
|---|---|
| Width、Height | 2-8192，必须为偶数 |
| FPS | 1-240 |
| Bitrate | 不低于 100,000 bit/s |
| GOP | 不低于 1 帧 |

URL 必须采用 `rtsp://host:port/app/stream` 格式。第一路流会在 URL 指定的端口启动内嵌服务，同时存在的所有流必须使用相同端口。局域网拉流时应填写其他主机能够访问的本机 IP，不能使用 `127.0.0.1`。

### C++ 快速使用

```cpp
#include "UERealtimeStreamingModule.h"
#include "RealtimeStreamManager.h"

FRealtimeStreamConfig Config;
Config.StreamURL = TEXT("rtsp://192.168.1.10:8554/live/camera01");
Config.Width = 1920;
Config.Height = 1080;
Config.FPS = 60;
Config.Bitrate = 12000000;
Config.GOP = 60;

FString Error;
const bool bStarted = FUERealtimeStreamingModule::Get()
    .GetStreamManager()
    .CreateStream(RenderTarget, Config, Error);
```

使用 C++ 接口时，需要在调用方模块的依赖列表中加入 `UERealtimeStreaming`。

### 生命周期

UE 模块启动时只注册 Ticker，耗时资源采用延迟初始化。调用 **Start Render Target Stream** 后，插件会按需启动内嵌 RTSP 服务并创建 ZLMediaKit MediaSource；D3D11 转换器和 NVENC 编码器在捕获第一帧时初始化。停止最后一路流后，内嵌服务会关闭；RenderTarget 被销毁时，对应流也会自动停止。

### 低延迟配置

当项目设置中的 **ZLM Ini Path** 为空时，插件会自动加载插件目录下的 `Config/ZLMediaKit.ini`。默认配置关闭额外的发送节奏和合并写，并通过 `rtsp.lowLatency=1` 跳过 RTSP 一帧缓存。

可靠的有线局域网环境中，建议播放器主动协商 RTP/UDP。当前保持 `rtp.lowLatency=0`，因为没有强制 H.264 单 Slice 时开启该选项可能导致花屏。若目标是低于 100ms，建议使用 60 FPS，并将播放器的 RTP、硬解码和显示队列分别控制在一帧以内。

### 当前限制

- 仅支持 UE4.27、Win64、D3D11、NVIDIA NVENC 和 H.264。
- 当前在渲染线程同步获取编码输出。
- 暂不支持热更新码率、H.265、D3D12 和客户端连接回调。
- 本插件不包含拉流播放器实现。

### 第三方组件与许可证

- NVIDIA NVENC API 头文件：`nv-codec-headers` 标签 `n12.1.14.1`，提交 `7c8e7fc751f803c672b42c37d9199c8a4f98b327`。
- ZLMediaKit：提交 `70bd146aa6320d6b0675aa10b5379deef8c3690b`。
- ZLMediaKit 许可证位于 `ThirdParty/ZLMediaKit/LICENSE`。

本项目采用 [MIT 许可证](LICENSE)；第三方组件继续遵循各自的许可证条款。

## Repository layout / 仓库结构

```text
.
├── Config/                        # Plugin and ZLMediaKit defaults / 插件与 ZLM 默认配置
├── Source/                        # UE4 module source / UE4 模块源码
├── ThirdParty/                    # NVENC headers and ZLMediaKit / 第三方依赖
├── UERealtimeStreaming.uplugin    # Plugin descriptor / 插件描述文件
├── UE4 RenderTarget2D 低延迟 RTSP 多路分发方案设计文档.md
└── README.md
```
