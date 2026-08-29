# UE4 RenderTarget2D 低延迟 RTSP 多路分发方案设计文档

## 1. 文档概述

### 1.1 项目名称

**UE4 RenderTarget2D 低延迟 RTSP 多路分发系统**

### 1.2 方案名称

**方案 A：UE 内嵌 GPU 硬件编码与 ZLMediaKit RTSP 服务**

### 1.3 适用环境

本方案主要面向以下运行环境：

- 操作系统：Windows 10 / Windows 11
- 引擎：Unreal Engine 4，建议 UE4.27
- 图形接口：DirectX 11 / DirectX 12
- GPU：NVIDIA GPU
- 视频编码：H.264，后续可扩展 H.265
- 硬件编码器：NVIDIA NVENC
- 媒体服务器：ZLMediaKit
- 输出协议：RTSP / RTP
- 使用场景：局域网低延迟视频分发

---

# 2. 项目背景

当前项目需要将 Unreal Engine 中 `UTextureRenderTarget2D` 产生的实时画面传输到局域网中的多个终端设备。

典型应用包括：

- UE 虚拟场景实时画面输出
- 仿真系统画面分发
- 数字孪生可视化
- 指挥控制系统
- 多终端监看
- 大屏、平板、移动端同步显示
- 多视角 RenderTarget 实时输出

现有系统采用第三方 UE4 推流插件读取 `RenderTarget2D`，将画面编码为视频流后，通过 RTSP Push 推送至独立媒体服务器，再由媒体服务器向多个客户端转发。

现有链路如下：

```text
UTextureRenderTarget2D
        │
        ▼
UE4 推流插件
        │
        │ 视频编码
        ▼
RTSP Publisher
        │
        │ RTSP Push
        ▼
独立媒体服务器
MediaMTX / EasyDarwin / Happytime
        │
        ├─────────► RTSP Client A
        ├─────────► RTSP Client B
        ├─────────► RTSP Client C
        └─────────► RTSP Client N
```

该方案虽然能够完成基本的视频分发，但在实际测试中存在明显的端到端延迟，同时媒体链路较长。

对于局域网实时画面分发场景，RTSP Publisher 和 RTSP Server 位于同一台 Windows 主机时，中间仍然经历：

```text
视频编码
   ↓
RTSP 封装
   ↓
RTP 打包
   ↓
Socket
   ↓
Windows 网络协议栈
   ↓
localhost
   ↓
Windows 网络协议栈
   ↓
媒体服务器
   ↓
RTSP/RTP 解析
   ↓
再次转发
```

其中部分处理并非业务必须。

因此，本项目考虑重新设计视频输出架构，使 Unreal Engine 产生的 GPU Texture 能够直接进入硬件编码器，并将已经编码的视频数据直接送入媒体服务器内部的数据源，而不是通过 RTSP Push 再进入媒体服务器。

---

# 3. 现有方案主要问题

## 3.1 媒体链路较长

现有方案存在：

```text
UE
↓
编码
↓
RTSP Publisher
↓
Socket
↓
Media Server
↓
RTSP Server
```

实际上编码之后的数据已经可以直接作为媒体服务器的数据源。

RTSP Push 在同机部署情况下属于额外的数据传输层。

---

## 3.2 RTSP Publisher 与 Server 重复进行协议处理

推流端需要执行：

```text
H264
↓
RTP Packetization
↓
RTSP Session
```

服务器端随后执行：

```text
RTSP Session
↓
RTP Parse
↓
MediaSource
```

在媒体服务器内部又重新生成 RTP 数据提供给客户端。

因此出现：

```text
H264
↓
RTP
↓
解析
↓
H264/RTP
```

这一过程可以通过直接输入编码帧进行简化。

---

## 3.3 可能存在 GPU → CPU 原始图像拷贝

部分 UE 推流插件可能采用：

```text
RenderTarget2D
↓
ReadPixels
↓
CPU RGB/BGRA
↓
颜色转换
↓
编码
```

这种方案会造成：

- GPU pipeline stall
- GPU → CPU 大量内存传输
- CPU 占用增加
- 帧延迟增加
- 多路视频情况下扩展能力较差

以 1920×1080 BGRA8、60 FPS 为例：

单帧约：

```text
1920 × 1080 × 4
≈ 8.3 MB
```

60 FPS 数据量约：

```text
8.3 MB × 60
≈ 498 MB/s
```

如果存在多路 RenderTarget，这种 CPU Readback 的成本会迅速放大。

---

# 4. 项目目标

本项目目标是设计一个 UE 内嵌式低延迟 RTSP 视频输出模块。

核心目标：

1. 直接读取 `UTextureRenderTarget2D` 对应的 GPU Texture。
2. 避免持续进行 GPU → CPU 原始图像 Readback。
3. 在 GPU 上完成颜色空间转换。
4. 使用 NVENC 进行 H.264/H.265 硬件编码。
5. 直接将编码后的视频 Frame 输入 ZLMediaKit。
6. UE 进程内部直接提供 RTSP Server。
7. 一个 RenderTarget 只编码一次。
8. 支持多个客户端同时拉取同一路视频。
9. 支持多个 RenderTarget 对应多个 RTSP Stream。
10. 尽可能降低端到端视频延迟。

目标数据链路：

```text
RenderTarget2D
      │
      ▼
GPU Texture
      │
      ▼
GPU Color Conversion
BGRA / RGBA → NV12
      │
      ▼
NVENC
      │
      ▼
H264 / H265
      │
      ▼
ZLMediaKit MediaSource
      │
      ▼
RTP / RTSP
      │
      ├── Client A
      ├── Client B
      ├── Client C
      └── Client N
```

---

# 5. 非目标和项目边界

第一阶段暂不考虑：

- 视频编辑能力
- 视频录制管理系统
- 云端分发
- CDN
- 公网 NAT 穿透
- DRM
- 视频 AI 分析
- 大规模跨互联网直播
- 浏览器直接播放
- WebRTC SFU

第一阶段主要针对：

> Windows 局域网内部 UE RenderTarget → RTSP Client 的低延迟视频传输。

---

# 6. 总体设计思路

整个系统分为三个主要层级：

```text
┌────────────────────────────────────────────┐
│                Unreal Engine               │
│                                            │
│ UTextureRenderTarget2D                     │
│          │                                 │
│          ▼                                 │
│ RenderTarget Capture Adapter               │
│          │                                 │
│          ▼                                 │
│ GPU Color Converter                        │
│          │                                 │
│          ▼                                 │
│ NVENC Encoder                              │
│          │                                 │
│          ▼                                 │
│ Stream Manager                             │
│          │                                 │
│          ▼                                 │
│ ZLMediaKit Adapter                         │
│          │                                 │
│          ▼                                 │
│ Embedded ZLMediaKit                        │
└──────────┬─────────────────────────────────┘
           │
           │ RTP / RTSP
           ▼
     Local Area Network
           │
     ┌─────┼─────┐
     ▼     ▼     ▼
 Client1 Client2 Client3
```

与现有方案最大的区别是取消：

```text
UE RTSP Publisher
      ↓
localhost RTSP PUSH
      ↓
Media Server RTSP Receiver
```

改为：

```text
NVENC
  ↓
H264 Frame
  ↓
ZLMediaKit MediaSource
```

---

# 7. 核心数据链路设计

## 7.1 RenderTarget2D

UE 业务系统继续使用：

```cpp
UTextureRenderTarget2D
```

作为视频画面的源。

业务代码只需要向视频模块注册：

```cpp
RegisterStream(
    RenderTarget,
    TEXT("camera01"),
    Config
);
```

视频模块内部负责后续处理。

---

# 8. RenderTarget Capture Adapter

Capture Adapter 负责从 UE 获取 RenderTarget 对应的底层 GPU Texture。

逻辑结构：

```text
UTextureRenderTarget2D
        │
        ▼
FTextureRenderTargetResource
        │
        ▼
FRHITexture
        │
        ▼
Native Resource
        │
        ├── ID3D11Texture2D
        │
        └── ID3D12Resource
```

需要特别避免每帧调用：

```cpp
ReadPixels()
```

或类似 API 将完整画面读入 CPU。

目标是保持：

```text
GPU Texture
    │
    └──── GPU 内部处理
```

---

# 9. GPU Color Converter

RenderTarget 的常见像素格式包括：

```text
BGRA8
RGBA8
RGBA16F
```

而视频硬件编码器更适合：

```text
NV12
P010
```

因此需要 GPU Color Converter。

第一阶段建议：

```text
BGRA8
  ↓
GPU Shader / Compute Shader
  ↓
NV12
```

推荐实现方式：

- Compute Shader
- Pixel Shader
- D3D11 Video Processor
- D3D12 Compute Pipeline

禁止采用高频 CPU RGB → YUV 转换作为正式方案。

---

# 10. NVENC Encoder

NVENC 模块负责将 NV12 Texture 编码为 H.264。

建议第一阶段只实现：

```text
H.264
```

后续再扩展：

```text
H.265
```

编码输出格式建议采用：

```text
Annex-B H264
```

例如：

```text
00 00 00 01 SPS
00 00 00 01 PPS
00 00 00 01 IDR
00 00 00 01 P
00 00 00 01 P
...
```

---

# 11. 低延迟编码参数

项目重点是实时画面，因此 NVENC 参数必须偏向 Low Latency，而不是视频压缩率。

推荐：

| 参数 | 建议 |
|---|---|
| Codec | H.264 |
| Preset | Low Latency |
| Tuning | Ultra Low Latency / Low Latency |
| B Frames | 0 |
| Lookahead | Off |
| Rate Control | CBR |
| GOP | 0.5～1 秒 |
| VBV | 尽可能小 |
| AQ | 按实际情况测试 |
| Frame Reordering | Disabled |

例如 60 FPS：

```text
GOP = 30 ~ 60
```

30 FPS：

```text
GOP = 15 ~ 30
```

---

# 12. ZLMediaKit 集成设计

ZLMediaKit 不作为独立 EXE，而是作为 UE Plugin 的第三方 C/C++ Library。

结构：

```text
UE Plugin
│
├─ Source
│  ├─ Capture
│  ├─ Encoder
│  ├─ Stream
│  └─ ZLMAdapter
│
└─ ThirdParty
   └─ ZLMediaKit
```

最终：

```text
UE4.exe
```

自身监听：

```text
RTSP : 554 / 8554
```

客户端直接连接 UE 进程。

---

# 13. ZLMediaKit MediaSource 模型

对于每一个 RenderTarget 创建一个独立 MediaSource。

例如：

```text
RenderTarget A
→ live/camera01

RenderTarget B
→ live/camera02

RenderTarget C
→ live/map

RenderTarget D
→ live/overview
```

对应 RTSP URL：

```text
rtsp://192.168.1.100:8554/live/camera01

rtsp://192.168.1.100:8554/live/camera02

rtsp://192.168.1.100:8554/live/map

rtsp://192.168.1.100:8554/live/overview
```

---

# 14. ZLMediaKit 数据输入

ZLMediaKit Adapter 负责：

```text
NVENC Output
     │
     ▼
EncodedFrame
     │
     ├─ Data
     ├─ Size
     ├─ PTS
     ├─ DTS
     └─ KeyFrame
     │
     ▼
ZLMediaKit
```

逻辑伪代码：

```cpp
void FZLMStream::Create(
    const FString& StreamName,
    int Width,
    int Height,
    int FPS)
{
    Media = CreateMedia(
        "live",
        StreamName
    );

    InitVideo(
        Media,
        H264,
        Width,
        Height,
        FPS
    );

    CompleteMediaInit(Media);
}
```

编码完成后：

```cpp
void FZLMStream::PushFrame(
    uint8* Data,
    int Size,
    uint64 PTS,
    uint64 DTS)
{
    ZLMFrame Frame;

    Frame.Data = Data;
    Frame.Size = Size;
    Frame.PTS  = PTS;
    Frame.DTS  = DTS;

    InputFrame(Media, Frame);
}
```

实际实现时，应以当前集成的 ZLMediaKit C API 版本为准。

---

# 15. Stream Manager

Stream Manager 是整个插件的核心业务管理模块。

负责：

- 创建 Stream
- 删除 Stream
- RenderTarget 注册
- Encoder 管理
- StreamName 管理
- 配置管理
- 状态监控
- 异常恢复

建议 API：

```cpp
CreateStream()

DestroyStream()

StartStream()

StopStream()

SetRenderTarget()

SetBitrate()

SetFPS()

ForceIDR()

GetStreamStatus()
```

---

# 16. 多路流设计

每一个独立 RenderTarget 对应：

```text
1 个 Capture Context
+
1 个 Color Conversion Context
+
1 个 NVENC Encoder
+
1 个 ZLM MediaSource
```

例如：

```text
RenderTarget1
    ↓
Encoder1
    ↓
/live/camera01


RenderTarget2
    ↓
Encoder2
    ↓
/live/camera02


RenderTarget3
    ↓
Encoder3
    ↓
/live/camera03
```

---

# 17. 多客户端设计

一个 Stream 无论有多少客户端，都只执行一次视频编码。

正确结构：

```text
RenderTarget
    ↓
NVENC
    ↓
H264
    ↓
MediaSource
    │
    ├── Client A
    ├── Client B
    ├── Client C
    ├── Client D
    └── Client E
```

而不是：

```text
Client A → Encoder A
Client B → Encoder B
Client C → Encoder C
```

因此：

> 客户端数量主要增加网络发送、RTP Session 和 Socket 开销，而不会线性增加视频编码 GPU 消耗。

---

# 18. 线程模型

建议至少划分：

```text
Game Thread
Render Thread
RHI Thread
Encoder Worker
Media Worker
ZLMediaKit Network Threads
```

Game Thread 不参与具体视频处理。

业务线程只负责：

```text
CreateStream
DestroyStream
Configuration
```

GPU 获取和 Texture 操作应通过 Render / RHI 相关线程执行。

编码输出可以通过无锁队列或线程安全队列进入 Media Worker。

例如：

```text
Render Thread
     │
     ▼
GPU Texture
     │
     ▼
NVENC
     │
     ▼
EncodedFrameQueue
     │
     ▼
Media Worker
     │
     ▼
ZLMediaKit
```

---

# 19. 时间戳设计

实时视频必须保持统一时间基准。

建议内部统一采用：

```text
microseconds
```

或者：

```text
milliseconds
```

建立 Stream StartTime：

```text
T0
```

每帧：

```text
PTS = CurrentTime - T0
```

无 B Frame 时：

```text
PTS ≈ DTS
```

因此第一阶段可以采用：

```text
PTS = DTS
```

后续如果开启 B Frame 再处理 Frame Reordering。

本项目低延迟方案原则上禁止 B Frame，因此时间戳管理可以保持简单。

---

# 20. 帧率控制

RenderTarget 的渲染频率可能：

```text
120 FPS
```

但视频输出只需要：

```text
30 FPS
```

因此 Stream Manager 应提供独立采样策略。

例如：

```text
UE Render = 120 FPS

RTSP Stream = 30 FPS
```

只对约每 4 帧执行一次编码。

这样可以显著降低：

- 编码 GPU 占用
- 网络带宽
- Media Server 压力

---

# 21. 延迟组成

端到端延迟预计由以下部分组成：

```text
RenderTarget frame
     ↓
Capture
     ↓
GPU Color Conversion
     ↓
NVENC
     ↓
ZLMediaKit
     ↓
RTP / Network
     ↓
Client Buffer
     ↓
Decoder
     ↓
Display
```

可以表示为：

```text
Ttotal =
    Tcapture
  + Tconvert
  + Tencode
  + Tserver
  + Tnetwork
  + TclientBuffer
  + Tdecode
  + Tdisplay
```

服务器自身不是唯一的延迟来源。

实际测试中，客户端缓存经常是端到端延迟的主要组成部分之一。

---

# 22. 延迟目标

在有线千兆局域网、客户端采用低缓存配置的前提下，可制定以下工程目标：

| 指标 | 目标 |
|---|---:|
| UE → ZLM 内部 | < 50 ms |
| 编码时间 | < 20 ms |
| 服务转发附加延迟 | < 20 ms |
| 网络传输 | < 10 ms |
| 端到端目标 | < 200 ms |
| 可接受上限 | < 300 ms |

以上数值作为研发验收参考，实际效果与 GPU、帧率、客户端解码器和显示刷新机制有关。

---

# 23. GPU 性能设计

假设：

```text
1920 × 1080
60 FPS
H264
```

单路主要 GPU 开销来自：

```text
Render
+
Color Conversion
+
NVENC
```

由于 NVENC 是独立硬件编码单元，其 GPU Shader 开销通常远低于纯软件编码。

但多路时需要重点关注：

- GPU 是否存在编码 Session 限制
- NVENC 总吞吐量
- 显存带宽
- GPU Shader 转 NV12 的成本
- UE 主渲染本身的 GPU 占用

---

# 24. 多路视频性能估算

例如：

```text
Stream 1  1080p60
Stream 2  1080p60
Stream 3  1080p30
Stream 4  720p30
```

应重点监控：

```text
NVENC Encoder Utilization

GPU Utilization

VRAM

Copy Engine

Render Latency

Encoding Latency
```

多路架构建议设计为动态启动：

当 Stream 未使用时：

```text
Encoder = Stop
```

客户端首次访问时，也可以扩展为：

```text
On Demand Start
```

不过第一阶段可以先保持 Always-On。

---

# 25. 网络带宽设计

例如单路 H264：

```text
1080p60
10 Mbps
```

5 个客户端同时拉取：

```text
10 Mbps × 5
= 50 Mbps
```

如果存在 4 路流，每路分别 5 个客户端：

```text
4 × 10 × 5
= 200 Mbps
```

因此多客户端虽然不会增加编码次数，但会线性增加服务器发送带宽。

千兆有线局域网通常能够满足中等规模场景。

---

# 26. RTSP 传输模式

局域网可支持：

```text
RTP over UDP
```

以及：

```text
RTP over TCP
```

优先建议：

```text
UDP
```

用于稳定、低丢包的有线 LAN。

如果实际环境存在：

- Wi-Fi
- 网络抖动
- 丢包
- 防火墙限制

可切换：

```text
TCP Interleaved
```

因此客户端策略建议：

```text
默认：UDP
Fallback：TCP
```

---

# 27. IDR 管理

新客户端连接时需要等待关键帧才能开始正常解码。

如果 GOP：

```text
5 秒
```

客户端最坏可能需要等待接近 5 秒。

因此低延迟系统建议：

```text
GOP ≤ 1 秒
```

例如：

```text
60 FPS
GOP = 60
```

或：

```text
60 FPS
GOP = 30
```

还可以由 Stream Manager 提供：

```cpp
RequestIDR()
```

在新客户端加入时主动向 Encoder 请求 IDR。

---

# 28. SPS / PPS 管理

H264 Stream 必须确保客户端能够获得：

```text
SPS
PPS
```

建议在：

```text
Encoder 初始化
```

阶段获取 SPS/PPS。

并在：

```text
IDR
```

之前附加：

```text
SPS
PPS
IDR
```

确保客户端可以快速开始解码。

---

# 29. 生命周期管理

Stream 生命周期：

```text
Create
  ↓
Initialize GPU Resources
  ↓
Initialize Encoder
  ↓
Create ZLM MediaSource
  ↓
Start
  ↓
Streaming
  ↓
Stop
  ↓
Destroy Encoder
  ↓
Destroy GPU Resources
  ↓
Destroy MediaSource
```

必须确保销毁顺序正确，避免：

- GPU Resource 仍在使用
- Encoder Context 提前释放
- UE Shutdown 崩溃
- Network Thread 引用已经销毁对象

---

# 30. 异常处理

需要处理以下异常：

### RenderTarget 被销毁

自动：

```text
Stop Stream
```

或者切换黑帧。

### GPU Device Lost

执行：

```text
Encoder Destroy
↓
GPU Context Rebuild
↓
Encoder Recreate
```

### Encoder Error

尝试：

```text
Recreate Encoder
```

### MediaSource Error

执行：

```text
Recreate MediaSource
```

### RTSP Client Disconnect

不影响 Encoder。

ZLMediaKit负责 Session 清理。

---

# 31. 配置系统

建议提供：

```ini
[RTSP]
Port=8554

[Stream.camera01]
Width=1920
Height=1080
FPS=60
Bitrate=8000000
Codec=H264
GOP=60

[Stream.camera02]
Width=1280
Height=720
FPS=30
Bitrate=4000000
Codec=H264
GOP=30
```

也可以通过 UE：

```text
Project Settings
```

提供图形化配置。

---

# 32. Stream URL 设计

建议：

```text
rtsp://IP:8554/live/{StreamName}
```

例如：

```text
rtsp://192.168.10.20:8554/live/main

rtsp://192.168.10.20:8554/live/map

rtsp://192.168.10.20:8554/live/camera01

rtsp://192.168.10.20:8554/live/camera02
```

StreamName 应限制：

- 英文字母
- 数字
- `_`
- `-`

避免特殊字符引发 URL 编码问题。

---

# 33. UE Plugin 建议目录结构

```text
Plugins/
└── UERealtimeStreaming/
    │
    ├── UERealtimeStreaming.uplugin
    │
    ├── Source/
    │   │
    │   └── UERealtimeStreaming/
    │       │
    │       ├── Public/
    │       │   ├── StreamManager.h
    │       │   ├── StreamConfig.h
    │       │   └── StreamHandle.h
    │       │
    │       └── Private/
    │           ├── Capture/
    │           │   └── RenderTargetCapture.cpp
    │           │
    │           ├── GPU/
    │           │   └── NV12Converter.cpp
    │           │
    │           ├── Encoder/
    │           │   └── NVENCEncoder.cpp
    │           │
    │           ├── Media/
    │           │   └── ZLMAdapter.cpp
    │           │
    │           └── StreamManager.cpp
    │
    └── ThirdParty/
        │
        ├── NVENC/
        │
        └── ZLMediaKit/
```

---

# 34. 核心对象设计

建议：

```text
FRealtimeStreamManager
        │
        ├── FRealtimeStream
        │       │
        │       ├── FRenderTargetCapture
        │       ├── FGPUColorConverter
        │       ├── FNVENCEncoder
        │       └── FZLMediaSource
        │
        ├── FRealtimeStream
        │
        └── FRealtimeStream
```

每条 Stream 独立维护自身资源。

---

# 35. 关键伪代码

业务层：

```cpp
FStreamConfig Config;

Config.StreamName = TEXT("camera01");
Config.Width = 1920;
Config.Height = 1080;
Config.FPS = 60;
Config.Bitrate = 8000000;

StreamManager->CreateStream(
    RenderTarget,
    Config
);
```

内部：

```cpp
void FRealtimeStream::Initialize()
{
    Capture.Initialize(RenderTarget);

    Converter.Initialize(
        Width,
        Height
    );

    Encoder.Initialize(
        Width,
        Height,
        FPS,
        Bitrate
    );

    MediaSource.Initialize(
        StreamName,
        Width,
        Height,
        FPS
    );
}
```

每帧：

```cpp
void FRealtimeStream::ProcessFrame()
{
    GPUTexture Texture =
        Capture.GetTexture();

    GPUTexture NV12 =
        Converter.Convert(Texture);

    Encoder.Encode(
        NV12,
        [this](EncodedFrame Frame)
        {
            MediaSource.Push(Frame);
        }
    );
}
```

---

# 36. 与当前方案对比

| 项目 | 当前方案 | 新方案 |
|---|---|---|
| RenderTarget 获取 | UE 插件 | UE Plugin |
| 视频编码 | 第三方插件 | NVENC |
| RTSP Push | 有 | 无 |
| localhost Socket | 有 | 无 |
| Server 再解析 RTSP | 有 | 无 |
| 独立 Server EXE | 有 | 无 |
| GPU Raw Frame Readback | 取决于插件 | 原则上无 |
| Media Server | MediaMTX 等 | Embedded ZLMediaKit |
| 多客户端 | 支持 | 支持 |
| 多 RenderTarget | 受插件限制 | 原生设计支持 |
| 二次开发能力 | 受插件限制 | 完全可控 |
| 延迟优化空间 | 有限 | 较大 |

---

# 37. 新方案主要优势

## 37.1 缩短媒体链路

从：

```text
Encode
↓
RTSP PUSH
↓
Server Parse
↓
RTSP Publish
```

变为：

```text
Encode
↓
MediaSource
↓
RTSP Publish
```

---

## 37.2 避免不必要网络栈

同一主机不需要：

```text
UE
↓
localhost socket
↓
Media Server
```

---

## 37.3 GPU Zero/Low Copy

目标：

```text
RenderTarget
↓
GPU Texture
↓
GPU Convert
↓
NVENC
```

而不是：

```text
GPU
↓
CPU
↓
GPU/CPU Encoder
```

---

## 37.4 多客户端只编码一次

一个 Stream：

```text
1 Encoder
N Clients
```

扩展性显著优于按客户端创建 Encoder。

---

# 38. 潜在风险

## 38.1 ZLMediaKit 嵌入 UE 的稳定性

ZLMediaKit 网络线程与 UE 生命周期必须做好隔离。

需要重点测试：

```text
UE Exit
Play In Editor
Stop PIE
Editor Shutdown
Hot Reload
```

正式生产版本建议以 packaged executable 为主要测试对象。

---

## 38.2 DirectX 资源访问

UE RHI 对底层 D3D Resource 的访问方式可能随：

```text
DX11
DX12
UE Minor Version
```

变化。

因此 Capture Adapter 应抽象 RHI 层。

---

## 38.3 GPU 同步

最危险的问题之一是：

```text
UE 正在写 Texture
```

同时：

```text
Encoder 正在读 Texture
```

必须正确使用：

- GPU Fence
- Resource Barrier
- Render Command
- RHI Synchronization

不能通过 CPU Sleep 方式规避同步问题。

---

## 38.4 NVENC Session 限制

不同 NVIDIA GPU 对同时编码：

```text
Session
Resolution
FPS
```

的能力不同。

实际项目部署前必须针对目标 GPU 进行压力测试。

---

# 39. 可选架构：独立 MediaServer

如果未来发现：

> ZLMediaKit 嵌入 UE 后对主程序稳定性存在影响

可切换为方案 B：

```text
UE
│
│ Texture Share
▼
Shared GPU Texture
│
▼
MediaServer.exe
│
├─ NVENC
├─ ZLMediaKit
└─ RTSP
```

其优势：

- UE 与媒体服务器进程隔离
- Server 崩溃不影响 UE
- 可以独立升级
- 可以独立重启

代价：

- 系统架构更复杂
- Texture Share 需要跨进程 GPU 同步
- 延迟理论上略高于方案 A

因此：

> 方案 A 优先用于极低延迟和系统集成度要求较高的场景；方案 B 可作为稳定性和进程隔离方案。

---

# 40. 项目实施阶段

## 第一阶段：技术验证

目标：

```text
1 RenderTarget
→ NVENC
→ ZLMediaKit
→ RTSP
```

实现：

- 1080p
- 30 FPS
- H264
- 单路
- 单客户端

验证整个链路可行。

---

## 第二阶段：GPU 数据链路优化

将：

```text
RenderTarget
→ CPU
```

彻底替换为：

```text
RenderTarget
→ GPU
→ NVENC
```

实现低拷贝。

---

## 第三阶段：低延迟优化

针对：

- NVENC
- GOP
- Client Buffer
- RTSP UDP/TCP
- ZLMediaKit

进行端到端延迟优化。

---

## 第四阶段：多客户端测试

测试：

```text
1 Stream
1 Client

1 Stream
5 Clients

1 Stream
10 Clients

1 Stream
20 Clients
```

验证 Encoder 仍然保持单实例。

---

## 第五阶段：多路 RenderTarget

测试：

```text
2 Streams
4 Streams
8 Streams
```

根据目标 GPU 确定产品实际支持的最大 Stream 数量。

---

## 第六阶段：稳定性测试

至少覆盖：

- 长时间运行
- 客户端频繁连接/断开
- Stream 动态创建/销毁
- RenderTarget 动态变化
- UE Level 切换
- UE 程序退出
- 网络断开恢复

---

# 41. 测试方案

## 41.1 延迟测试

测试画面显示：

```text
高精度系统时间
```

客户端同时拍摄：

```text
发送端画面
+
接收端画面
```

比较时间差。

或者使用高速摄影设备进行端到端测试。

---

## 41.2 性能测试

记录：

```text
CPU %
GPU %
GPU Encoder %
VRAM
Network Mbps
UE FPS
Encode FPS
Dropped Frames
```

---

## 41.3 多客户端测试

记录：

```text
Client Count
RTSP Session Count
CPU
Network
Encoder Utilization
Latency
```

---

# 42. 建议验收指标

第一阶段建议：

| 指标 | 验收目标 |
|---|---:|
| 单路分辨率 | 1920×1080 |
| 单路帧率 | 60 FPS |
| 编码 | H264 |
| 单流客户端数 | ≥ 10 |
| 视频编码次数 | 每 Stream 1 次 |
| UE CPU 占用增加 | 尽可能低 |
| UE 主渲染 FPS | 无明显下降 |
| RTSP 服务稳定性 | 连续 24h |
| 单流端到端延迟 | ≤ 300 ms |
| 优化目标 | ≤ 200 ms |
| Stream 动态创建 | 支持 |
| Stream 动态删除 | 支持 |

---

# 43. 后续优化方向

后续可以扩展：

### H265

降低同等画质下的网络带宽。

### WebRTC

面向浏览器和超低延迟客户端。

### Multicast

大量局域网设备观看同一 Stream 时：

```text
1份 RTP
→ Network Multicast
→ N Clients
```

可以显著降低服务器出口带宽。

### On-Demand Encoding

无客户端时停止：

```text
Capture
Encoder
```

降低 GPU 消耗。

### 动态码率

根据：

```text
网络情况
客户端类型
目标设备
```

动态调整编码参数。

### 多码率输出

同一个 RenderTarget：

```text
1080p
720p
480p
```

为不同客户端提供不同质量。

---

# 44. 最终架构

项目最终推荐架构：

```text
                   Unreal Engine 4
                         │
                         ▼
                UTextureRenderTarget2D
                         │
                         ▼
                 UE RHI / GPU Texture
                         │
                         ▼
               GPU Color Conversion
                  BGRA → NV12
                         │
                         ▼
                       NVENC
                         │
                         ▼
                  H264 Annex-B
                         │
                         ▼
                ZLMediaKit Adapter
                         │
                         ▼
                  ZLM MediaSource
                         │
                         ▼
                Embedded RTSP Server
                         │
              ┌──────────┼──────────┐
              │          │          │
              ▼          ▼          ▼
         RTSP Client  RTSP Client RTSP Client
              A          B          N
```

整个核心链路保持：

```text
GPU
↓
GPU
↓
NVENC
↓
Encoded H264
↓
Media Server
```

从而避免未经压缩的完整图像频繁进入 CPU。

---

# 45. 结论

对于当前 UE `RenderTarget2D` 实时画面通过 RTSP 向多设备分发的需求，推荐逐步淘汰：

```text
UE 推流插件
→ RTSP Push
→ 独立服务器
```

架构。

改为：

```text
RenderTarget2D
→ GPU Texture
→ GPU Color Conversion
→ NVENC
→ ZLMediaKit MediaSource
→ RTSP
```

该方案的核心价值并不仅是减少一个独立媒体服务器进程，而是重新设计整个实时视频数据路径，使系统从：

```text
RenderTarget
→ 推流客户端
→ 网络协议
→ 媒体服务器
```

转变为：

```text
RenderTarget
→ Encoder
→ MediaSource
```

从架构层面减少不必要的：

- CPU Readback
- 内存复制
- RTSP Push
- RTP 二次处理
- localhost 网络传输

同时保持媒体服务器所需要的：

- 多客户端管理
- RTSP Session 管理
- RTP Packetization
- 网络发送
- Stream 管理

最终目标是在保证多路视频和多客户端能力的前提下，将视频编码和媒体服务直接整合进 Unreal Engine，为后续实现低于 200～300 ms 的局域网端到端视频传输提供基础。