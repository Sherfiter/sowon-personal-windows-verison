# sowon (Windows 定制版 只是为了自己用方便 最好的还是tsoding的原版！！！！)

# Sowon

![demo](./demo.gif)

基于 [Tsoding/sowon](https://github.com/tsoding/sowon) 的手绘抖动风格时钟/倒计时，
增加了无边框窗口、托盘常驻、自绘窗口按钮等 Windows 桌面小组件功能。

## 在 Windows 上编译

需要 [MinGW-w64](https://github.com/niXman/mingw-builds-binaries) (gcc)，加入 PATH 后执行：

```powershell
cd sowon
windres resource.rc -O coff -o resource.o
gcc src\main.c resource.o -o sowon.exe -Isrc -Ithirdparty -Ibuild -DPENGER -lopengl32 -lgdi32 -luser32 -lshell32 -lole32 -ladvapi32 -std=c99 -mwindows
```

> 如果 `build\digits.h` 不存在，先生成：`gcc src\png2c.c -o build\png2c.exe -Ithirdparty && .\build\png2c.exe .\assets\digits.png digits > build\digits.h`
>
> 企鹅动画同理：`.\build\png2c.exe .\assets\penger_walk_sheet.png penger > build\penger_walk_sheet.h`（注意 `-DPENGER` 必须带上，否则企鹅代码不会被编译）
>
> ⚠️ 上面两条带 `>` 重定向的命令请在 **cmd** 里执行（或用 `cmd /c "...\png2c.exe ... > build\xxx.h"` 包一层）。
> Windows PowerShell 的 `>` 会把输出保存成 UTF-16, gcc 读不了这种编码的 `digits.h`, 会刷几十万条「程序中有游离的 '\377'」错误然后失败。

## 使用

### GUI 切换（日常推荐）

- **托盘右键 → 模式**：时钟 / 秒表 / 倒计时（1m、5m、10m、25m、1h 预设）
- **快捷键**：`T` 时钟 · `C` 倒计时(用上次时长) · `S` 秒表

### 命令行启动参数(当然还有这样 虽然没必要)

```powershell
.\sowon.exe clock      # 时钟模式
.\sowon.exe 25m        # 25 分钟倒计时 (支持 s/m/h)
.\sowon.exe            # 正计时秒表
.\sowon.exe -p 10m     # 启动即暂停
```

## 操作

| 操作 | 功能 |
|------|------|
| 鼠标拖动窗口 | 移动 |
| 拖动窗口边缘 | 缩放 |
| 双击 / F11 / □ 按钮 | 全屏(盖住任务栏) / 还原 |
| — 按钮 | 最小化 |
| ✕ 按钮 / Alt+F4 | 隐藏到托盘, 计时继续 |
| 托盘左键 | 显示 / 隐藏切换 |
| 托盘右键 | 菜单 (模式/暂停/退出) |
| 空格 | 暂停 / 继续 |
| T / C / S | 时钟 / 倒计时 / 秒表 |
| = / - / 0 | 缩放 / 100% |
| F5 | 重置 |

## 技术实现

- **渲染**：RGFW 单头文件窗口库 + OpenGL；数字是手绘精灵图（每个数字 3 帧微抖动轮播，产生手绘动画感）
- **无边框拖动/缩放**：子类化窗口过程，拦截 `WM_NCHITTEST` 让整个窗口可拖、边缘可缩放
- **拖拽不卡帧**：拖动时用 15ms 定时器在消息循环里继续渲染
- **托盘常驻**：`Shell_NotifyIconW`，关闭只是隐藏窗口
- **计时**：按真实时间差累加（不依赖帧率），时钟模式直接读系统时间

## 与原版的差异

- 无边框窗口 + 自绘 — □ ✕ 按钮
- 关闭进托盘常驻, 计时不中断
- 托盘菜单 / 快捷键切换模式 (T/C/S)
- 真全屏 (盖住任务栏)
- 拖拽/缩放时持续渲染动画
- 自定义时钟图标
- 修复上游两个 bug: 窗口标题每帧重设、双击消息类型错误
