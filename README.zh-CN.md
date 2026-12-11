# Robin 实时 3D 预览器（Robin Live Body Viewer）

[English](README.md) | **简体中文**

一个使用纯 **C11 + Direct3D 11 (HLSL)** 构建的独立实时 3D 角色预览程序。  
无需安装，不依赖任何游戏引擎、Python 环境或外部 DLL。

> **说明：** 本仓库通过 [GitHub Releases](https://github.com/maracchi-konoenmuda/12-11-2026-Robin-in-C/releases/latest) 分发预编译的 Windows 64 位可执行程序与资源包。

## 下载与运行

1. 前往 [最新发布页（Latest Release）](https://github.com/maracchi-konoenmuda/12-11-2026-Robin-in-C/releases/latest) 下载 **`robin_live-win64.zip`**。
2. 解压压缩包，确保 `robin_live.exe` 与 `pack/` 文件夹位于同一目录下：
   ```text
   robin_live/
   ├── robin_live.exe
   ├── README.txt
   └── pack/
       ├── robin.pack
       ├── look.side
       └── textures/
   ```
3. 双击运行 `robin_live.exe`。  
   *（运行后会在 3D 窗口旁同时打开一个控制台窗口，用于显示状态与按键说明。）*

## 系统要求

- **操作系统：** Windows 10 或 11（64 位）
- **处理器：** 支持 FMA3 指令集的 x86-64 CPU（2013 年及以后的绝大多数处理器均支持）
- **显卡：** 支持 Direct3D 11（Feature Level 11.0+）且支持 `RGBA16F` 8x MSAA（1080p 下约占用 450 MB 显存）

## 操作说明

### 鼠标操作

| 功能 | 操作方式 |
| --- | --- |
| 旋转视角 | 按住左键拖动 |
| 缩放视角（全身 ↔ 面部特写） | 鼠标滚轮 |
| 平移视角 | 按住右键或中键拖动 |

### 视角控制

| 按键 | 功能 |
| --- | --- |
| `F1` | 全身视角 |
| `F2` | 半身（腰部以上）视角 |
| `F3` | 面部特写视角 |
| `F4` | 背面视角 |
| `Home` / `R` / `0` | 重置为初始视角 |
| `T` | 开启 / 关闭镜头跟随头部 |

### 动作与情绪

| 按键 | 功能 |
| --- | --- |
| `Left` / `Right` | 切换动作组 |
| `Enter` / `G` | 播放选定动作（保持 2 秒） |
| `Shift + Enter` | 播放并持续保持动作，直到按下 `U` |
| `U` | 解除动作保持 |
| `I` | 恢复待机（Idle）状态 |
| `Backspace` / `X` | 立即打断当前动作（回到待机状态） |
| `1` – `7` | 按情绪播放动作：`1` 平静 · `2` 温和 · `3` 欢快 · `4` 严肃 · `5` 紧急 · `6` 关切 · `7` 惊讶 |

### 面部、眼神与口型

| 按键 | 功能 |
| --- | --- |
| `L` | 开启 / 关闭注视镜头 *（默认开启）* |
| `F` | 循环切换面部表情（共 14 种，结束后关闭） |
| `B` | 立即眨眼 |
| `A` | 开启 / 关闭自动眨眼 *（默认开启）* |
| `M` | 开启 / 关闭元音口型测试（`a e i o u`，无音频） |

### 播放与开关

| 按键 | 功能 |
| --- | --- |
| `Space` / `P` | 暂停 / 继续 *（暂停时视角控制与各项开关仍可用）* |
| `H` | 开启 / 关闭裙摆手部碰撞修正 |
| `J` | 开启 / 关闭裙摆前臂碰撞修正 *（包含手部）* |
| `K` | 开启 / 关闭眨眼时眼部挤压变形 |
| `O` | 开启 / 关闭待机时的眼神微动 |
| `Esc` | 退出程序 |

## 命令行参数

```powershell
robin_live.exe --size 1920x1080   # 指定启动时的窗口分辨率
robin_live.exe --root-motion      # 允许动画片段产生位移（而非原地播放）
robin_live.exe --no-blinks        # 启动时关闭自动眨眼
robin_live.exe --keys             # 打印按键说明并退出
```

## 开源协议

详情请参阅 [LICENSE](LICENSE)。
