# Gemini 娘 · 星愿盲盒

Google Antigravity 桌面端的非官方动态主题。五套造型各有白昼和夜晚两种配色，主页也有一对独立的动态壁纸。

本主题中的 Gemini 娘形象参考了 B 站 UP 主 [ZipZipPipe](https://space.bilibili.com/4168597) 的角色设计。

| 星愿原设 · 白昼 | 星愿原设 · 夜晚 |
| :---: | :---: |
| ![星愿原设浅色动态壁纸](gemini-chan-theme/assets/gallery/original-light.webp) | ![星愿原设深色动态壁纸](gemini-chan-theme/assets/gallery/original-dark.webp) |

| 下载 v5.2.3 | 怎么选 |
| --- | --- |
| [**星愿画册 · 纯主题版**](https://github.com/Miraclemarvel/gemini-chan-theme/releases/download/v5.2.3/GeminiChan-5.2.3-Theme.zip) · 36.4 MiB | 自己选造型。只装主题和素材，无安装脚本、可执行程序或会话钩子。 |
| [**星愿盲盒 · Windows x64 完整版**](https://github.com/Miraclemarvel/gemini-chan-theme/releases/download/v5.2.3/GeminiChan-5.2.3-Windows-x64.zip) · 36.7 MiB | 切换会话时随机换装，点击右下角的小基米查看额度。含主题、伴随程序和源码。 |

**两版共用同一个插件目录，任选一份即可。** 从 [Release](https://github.com/Miraclemarvel/gemini-chan-theme/releases/latest) 下载 ZIP，完整解压，双击 `Preview.html` 就能离线看完 12 张动图。包内有中文使用说明和逐文件校验清单。[下载压缩包 SHA-256 校验值](https://github.com/Miraclemarvel/gemini-chan-theme/releases/download/v5.2.3/SHA256SUMS.txt)

<details>
<summary>展开查看其余四套造型及主页壁纸</summary>

| 场景 | 白昼 | 夜晚 |
| :---: | :---: | :---: |
| 傲娇女仆 | ![女仆白昼](gemini-chan-theme/assets/gallery/maid-light.webp) | ![女仆夜晚](gemini-chan-theme/assets/gallery/maid-dark.webp) |
| 校园 JK | ![校园白昼](gemini-chan-theme/assets/gallery/jk-light.webp) | ![校园夜晚](gemini-chan-theme/assets/gallery/jk-dark.webp) |
| 居家睡衣 | ![睡衣白昼](gemini-chan-theme/assets/gallery/pajamas-light.webp) | ![睡衣夜晚](gemini-chan-theme/assets/gallery/pajamas-dark.webp) |
| 夏夜烟花 | ![烟花白昼](gemini-chan-theme/assets/gallery/fireworks-light.webp) | ![烟花夜晚](gemini-chan-theme/assets/gallery/fireworks-dark.webp) |
| 主页 | ![主页白昼](gemini-chan-theme/assets/gemini-home-light-animated.webp) | ![主页夜晚](gemini-chan-theme/assets/gemini-home-dark-animated.webp) |

</details>

## 星愿画册 · 纯主题版

适用于支持全局主题插件的 Antigravity 桌面端。本版以 2.42.0 为适配基准。

1. 完全退出 Antigravity。打开全局插件目录，若不存在就新建。Windows 使用 `%USERPROFILE%\.gemini\config\plugins`，macOS 和 Linux 使用 `~/.gemini/config/plugins`。
2. 复制解压后的 `gemini-chan-theme` 文件夹，检查最终路径为 `plugins/gemini-chan-theme/plugin.json`。遇到同名目录，先将旧版移出另存。
3. 打开客户端，在「插件 → 已安装」启用 Gemini 娘，按提示重新加载。在「设置 → 外观」分别选择浅色和深色预设。

## 星愿盲盒 · Windows x64 完整版

推荐 Windows 10 / 11 x64。伴随程序按默认路径 `%LOCALAPPDATA%\Programs\Antigravity\Antigravity.exe` 识别客户端。

1. 退出客户端，右键解压后的 `Install.ps1`，选择「使用 PowerShell 运行」。安装仅作用于当前用户，遇到同名目录或快捷方式会停止。安装脚本和程序未签名。若系统限制脚本运行，请参考[手动安装](distribution/Windows.txt)，无需调整系统策略。
2. 从桌面新建的 **GeminiChan - AGY** 快捷方式启动。原快捷方式仍只打开 AGY。伴随程序随 AGY 退出，无需 CLI。
3. 启用插件后，在「设置 → 外观」把浅色和深色都设为 **Gemini 娘 · 星愿盲盒**。首次进入保留当前造型，切换到另一条会话时随机换一套，连续两次不重样。建议只开一个客户端窗口。

### 小基米的额度气泡

将鼠标移到聊天区右下角小基米的脸上，出现手形光标即可点击。

| 第一次 | 第二次 | 第三次 |
| :---: | :---: | :---: |
| Gemini | Claude / GPT 共享额度 | 收起气泡 |

上排显示 5 小时剩余额度，下排显示周剩余额度。普通点击读取桌面端已有数据，可能略有延迟。右键点击气泡可以主动刷新。

### 本机数据与权限

- 伴随程序通过 Windows 辅助功能识别会话切换，不保存聊天正文、标题或地址。识别小基米时会短暂取样鼠标附近的画面，样本不写盘、不上传。
- 点击查额才连接当前用户在本机运行的 AGY 服务并核对登录身份，无后台预取。主动刷新时 AGY 可能联网。桌面端内部接口随版本变化，查询失败仍可使用主题。
- 伴随程序不修改客户端安装包。运行日志位于 `%LOCALAPPDATA%\GeminiChan`。反馈问题时请遮挡账号、额度和聊天内容。

## 卸载

切回其他主题，退出客户端，移走 `plugins/gemini-chan-theme`。使用安装脚本的用户还需移走桌面快捷方式和 `%LOCALAPPDATA%\GeminiChan`。只处理本主题创建的文件，保留其他插件和个人配置。

## 从源码构建

[主题目录](gemini-chan-theme) 可直接作为纯主题插件使用。[Source](Source) 包含 Windows 伴随程序和测试。[distribution](distribution) 提供打包脚本、安装模板和两版说明。

在装有 Python 3、Visual Studio 2022 C++ 工具和 Windows SDK 的 Windows x64 环境中，从仓库根目录运行以下命令。

```powershell
python Source/build.py
python distribution/package.py
```

两份 ZIP 和校验清单位于 `releases/`。安装模板仅供打包时填入文件校验值。已安装完整版主题的开发者还可以运行 `python Source/build.py --test`。

[纯主题说明](distribution/Theme.txt) · [Windows 完整版说明](distribution/Windows.txt) · [Antigravity 主题文档](https://antigravity.google/docs/themes/)
