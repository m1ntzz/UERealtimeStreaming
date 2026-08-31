# UERealtimeStreaming

[中文](#中文说明) | [English](#english)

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

### 预编译包安装（支持纯蓝图项目）

从 [UE4.27.2 / Win64 Release](https://github.com/m1ntzz/UERealtimeStreaming/releases/tag/v1.0.0-ue4.27.2-beta.1) 的 **Assets** 下载 [UERealtimeStreaming-UE4.27.2-Win64.zip](https://github.com/m1ntzz/UERealtimeStreaming/releases/download/v1.0.0-ue4.27.2-beta.1/UERealtimeStreaming-UE4.27.2-Win64.zip)。GitHub 自动生成的 **Source code (zip / tar.gz)** 是源码，不是预编译插件包。

1. 关闭 UE 编辑器。若已安装旧版插件，先备份并移出项目，避免新旧文件混用。
2. 解压，将 ZIP 中的整个 `UERealtimeStreaming` 文件夹放到 `<你的项目>/Plugins/`，确保路径是 `<你的项目>/Plugins/UERealtimeStreaming/UERealtimeStreaming.uplugin`，不要多嵌套一层目录。
3. 打开项目，在 **编辑 > 插件** 中搜索并显式启用 **UE Realtime Streaming**，保存并按提示重启。预编译包默认不自动启用；启用后项目 `.uproject` 的 `Plugins` 列表应包含 `{"Name":"UERealtimeStreaming","Enabled":true}`。
4. 在 **项目设置 > 平台 > Windows > 默认 RHI** 中选择 **DirectX 11** 并重启；运行机器需要支持 NVENC 的 NVIDIA 显卡和驱动。
5. 按下方“蓝图快速使用”创建配置并调用 **Start Render Target Stream**。无需创建插件 Actor，也无需为项目添加 C++ 类。

**请保留整个插件包，尤其不要删除 `Intermediate`。** 它包含游戏链接需要的 `.obj` 和 `.precompiled` 文件；`Binaries`、`Source`、`Config`、`ThirdParty` 也必须保留。预编译包已启用 `bUsePrecompiled=true`，不适合在删除产物后直接重编译；需要改源码或切换引擎时，请使用下方的源码安装方式。

**编辑器加载插件无需重编译插件，但打包游戏仍需要兼容的 C++ 工具链。** UE 会自动生成临时宿主目标并链接预编译对象，项目业务逻辑仍可保持纯蓝图。本包使用 UE4.27.2（Changelist 18319896，模块 BuildId 17155196）、VS2022 / MSVC 14.40.33813、Windows SDK 10.0.22621.0 构建；不保证旧版 VS2019 工具链能够链接这些对象，也不保证适用于其他引擎构建。

已验证 Editor Development 插件加载、蓝图反射接口，以及空白纯蓝图项目的 Game Development / Shipping 链接。未验证其他构建配置，未复测业务场景的完整打包、GPU 推流和延迟。更多说明见 ZIP 内的 `PRECOMPILED.md`。

可用 PowerShell 的 `Get-FileHash .\UERealtimeStreaming-UE4.27.2-Win64.zip -Algorithm SHA256`，与 Release 中同名 `.sha256` 附件核对校验值。

### 源码安装与编译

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

当前预编译包的第三方许可证核查尚未完成：`mk_api.dll` 的部分依赖许可材料仍待补齐，此前检查提示构建依赖中的 GNU getopt（GPL-2.0-or-later）可能已链接进 DLL。本次发布未替换该 DLL；编译、链接测试通过不代表第三方许可证合规审查通过，进一步分发前应核查相关义务。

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

### Precompiled installation (Blueprint-only projects supported)

Open the [UE4.27.2 / Win64 release](https://github.com/m1ntzz/UERealtimeStreaming/releases/tag/v1.0.0-ue4.27.2-beta.1) and download [UERealtimeStreaming-UE4.27.2-Win64.zip](https://github.com/m1ntzz/UERealtimeStreaming/releases/download/v1.0.0-ue4.27.2-beta.1/UERealtimeStreaming-UE4.27.2-Win64.zip) from **Assets**. GitHub's automatic **Source code (zip / tar.gz)** downloads do not contain the precompiled plugin.

1. Close the UE editor. Back up and move any old plugin installation out of the project to avoid mixing versions.
2. Extract the complete `UERealtimeStreaming` folder into `<YourProject>/Plugins/`. The descriptor must be at `<YourProject>/Plugins/UERealtimeStreaming/UERealtimeStreaming.uplugin`, without an extra nested directory.
3. Open the project, explicitly enable **UE Realtime Streaming** under **Edit > Plugins**, save, and restart when prompted. The package is not enabled by default; your `.uproject` plugin list should contain `{"Name":"UERealtimeStreaming","Enabled":true}` after enabling it.
4. Set **Project Settings > Platforms > Windows > Default RHI** to **DirectX 11** and restart. An NVENC-capable NVIDIA GPU and driver are required at runtime.
5. Follow the Blueprint quick start below and call **Start Render Target Stream**. No plugin Actor or user-written C++ class is required.

**Keep the complete package, especially `Intermediate`.** It contains the `.obj` and `.precompiled` files required for game linking. Keep `Binaries`, `Source`, `Config`, and `ThirdParty` as well. The package sets `bUsePrecompiled=true`; do not delete its build products and attempt to rebuild it. Use the source installation below when modifying code or changing the engine build.

**Editor loading does not require recompiling the plugin, but packaging a game still needs a compatible C++ toolchain.** UE automatically generates a temporary host target and links the precompiled objects; your gameplay can remain entirely Blueprint-based. This package was built with UE4.27.2 (changelist 18319896, module BuildId 17155196), VS2022 / MSVC 14.40.33813, and Windows SDK 10.0.22621.0. Compatibility with older VS2019 toolchains or other engine builds is not guaranteed.

Verified Editor Development loading, reflected Blueprint APIs, and Game Development/Shipping linking in an empty Blueprint-only project. Other build configurations, complete application packaging, actual GPU streaming, and latency were not retested. See `PRECOMPILED.md` inside the ZIP for details.

Use PowerShell's `Get-FileHash .\UERealtimeStreaming-UE4.27.2-Win64.zip -Algorithm SHA256` and compare it with the accompanying `.sha256` release asset.

### Source installation and compilation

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

The precompiled package's third-party license review is incomplete: some dependency notices for `mk_api.dll` still need to be supplied, and previous checks indicate that GNU getopt (GPL-2.0-or-later) from its build dependencies may be linked into the DLL. This release does not replace that DLL. Successful compile/link tests are not license clearance; review the applicable obligations before further redistribution.

## 仓库结构 / Repository layout

```text
.
├── Config/                        # Plugin and ZLMediaKit defaults / 插件与 ZLM 默认配置
├── Source/                        # UE4 module source / UE4 模块源码
├── ThirdParty/                    # NVENC headers and ZLMediaKit / 第三方依赖
├── UERealtimeStreaming.uplugin    # Plugin descriptor / 插件描述文件
└── README.md
```
