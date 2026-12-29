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

## 在 Linux 上使用与打包 (Arch / Debian)

Linux 下使用系统自带的窗口装饰（可正常拖动、缩放、关闭），没有 Windows 版的自绘标题栏按钮；其余功能（手绘数字、企鹅动画、时钟/秒表/倒计时、快捷键 `T`/`C`/`S`、`F11` 全屏等）保持一致。

Linux 托盘通过 StatusNotifierItem (SNI) 实现，并在没有 SNI 宿主时回退到 XEmbed 托盘：KDE、XFCE 4.16+、Cinnamon、MATE、LXQt、Budgie、waybar 等桌面原生可用；GNOME 需要安装 `gnome-shell-extension-appindicator` 扩展（Ubuntu 默认已安装）。托盘可用时关闭窗口/`Alt+F4` 会隐藏到托盘并继续计时，左键切换显示/隐藏，右键菜单可切换模式、暂停或退出；在没有托盘宿主的环境（例如原版 GNOME）会保持普通窗口行为，关闭窗口直接退出。

### 下载安装（推荐）

安装包发布在 [Releases](https://github.com/Sherfiter/sowon-personal-windows-verison/releases) 页面，按你的发行版下载对应文件即可。

**Arch Linux**：下载 `sowon-personal-<版本>-x86_64.pkg.tar.zst`

```bash
sudo pacman -U ./sowon-personal-*.pkg.tar.zst
```

**Debian / Ubuntu**：下载 `sowon-personal_<版本>_amd64.deb`

```bash
sudo apt install ./sowon-personal_*.deb
# 或： sudo dpkg -i sowon-personal_*.deb
```

包名 `sowon-personal`，安装后可在应用菜单里找到 “sowon 时钟”，或在终端直接执行 `sowon`：

```bash
sowon            # 正计时秒表
sowon 25m        # 25 分钟倒计时
sowon clock      # 时钟模式
sowon -p 10m     # 启动即暂停
```

### 从源码编译运行

Arch 依赖：

```bash
sudo pacman -S --needed base-devel pkgconf libx11 libxrandr libglvnd gtk3 libayatana-appindicator mesa
```

Debian / Ubuntu 依赖：

```bash
sudo apt install build-essential pkg-config libx11-dev libxrandr-dev libgl-dev libglx-dev \
  libxcursor-dev libxi-dev libgtk-3-dev libayatana-appindicator3-dev
```

```bash
make
./sowon            # 正计时秒表
./sowon 25m        # 25 分钟倒计时
./sowon clock      # 时钟模式

# 安装到系统（二进制、.desktop、图标、man 手册）
sudo make install PREFIX=/usr
```

### 自己构建安装包

Arch 包（`.pkg.tar.zst`）：

```bash
./packaging/build-arch.sh
sudo pacman -U dist/sowon-personal-0.1.1-1-x86_64.pkg.tar.zst
```

Debian / Ubuntu 包（`.deb`）：

```bash
./packaging/build-deb.sh
sudo apt install ./dist/sowon-personal_0.1.1_amd64.deb
# 或： sudo dpkg -i dist/sowon-personal_0.1.1_amd64.deb
```

也可以把仓库放到 Debian/Ubuntu 上用标准方式构建：`dpkg-buildpackage -us -uc -b`（需要 `debian/control` 里列出的 `Build-Depends`）。

### 发布到 AUR（`sowon-personal-git`）

`packaging/aur/sowon-personal-git/` 里是可直接提交到 AUR 的 VCS 打包文件（跟踪 GitHub `main` 分支）。前提是 Linux 相关提交已经推送到 GitHub 的 `main` 分支，并且你的 AUR 账号已添加 SSH 公钥。

```bash
cd /tmp
git clone ssh://aur@aur.archlinux.org/sowon-personal-git.git
cp "<仓库路径>"/packaging/aur/sowon-personal-git/{PKGBUILD,.SRCINFO} sowon-personal-git/
cd sowon-personal-git
git add PKGBUILD .SRCINFO
git commit -m "Initial import"
git push
```

之后其他 Arch 用户就可以用 `yay -S sowon-personal-git` 或 `paru -S sowon-personal-git` 安装。修改 PKGBUILD 后需要重新生成元数据：`makepkg --printsrcinfo > .SRCINFO`。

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
