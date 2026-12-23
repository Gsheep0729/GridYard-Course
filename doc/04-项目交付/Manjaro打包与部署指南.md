# Manjaro 打包与系统部署指南

本文说明如何在 Manjaro Linux 上将 GridYard（鸽邮）课程版 `v1.2.0` 打包并正式安装到系统目录中，确保通过桌面应用菜单或终端命令直接启动（不依赖 Qt Creator）。打包脚本见 [PKGBUILD](../../src/scripts/PKGBUILD)，桌面入口见 [gridyard.desktop](../../src/client/gridyard.desktop)，安装清单统一由 [src/client/CMakeLists.txt](../../src/client/CMakeLists.txt) 维护。

## 一、安装构建依赖与核对版本

先同步系统仓库并安装构建与运行依赖：

```bash
sudo pacman -Syu --needed base-devel cmake ninja git qt6-base qt6-declarative hicolor-icon-theme
```

核对工具与库版本是否满足工程声明（当前工程要求 `CMake >= 4.2.3`、`Qt >= 6.11`、支持 C++23 的 GCC）：

```bash
cmake --version
ninja --version
g++ --version
qmake6 --version
```

若目标 Manjaro 分支软件源里的 Qt 6 版本低于 `6.11`（例如停在 `6.10`），配置阶段会在 `qt_standard_project_setup(REQUIRES 6.11)` 处提示版本不足。此时请先确认是否为最新系统源（如切换至 Manjaro testing/unstable，或使用官方 Qt 6.11 安装目录并在配置时加上 `-DCMAKE_PREFIX_PATH=<Qt目录> -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=ON`——后一个参数用于避免安装时移除非系统 Qt 目录的 `RUNPATH`）。

## 二、打包前检查

建议在克隆后的仓库根目录先检查版本声明、源码风格与第三方依赖校验值：

```bash
python3 -B src/scripts/check_versions.py
python3 -B src/scripts/check_code_style.py
(cd third_party && sha256sum --check checksums.txt)
(cd third_party/asio && sha256sum --check SHA256SUMS | tail -n 5)
```

同时确认项目端口段 `35100–35190` 没有被本机进程或出站连接临时端口占用：

```bash
ss -antu | grep -E ':351[0-9]{2}\b' || echo "35100-35190 空闲"
```

Linux 默认临时端口范围（`cat /proc/sys/net/ipv4/ip_local_port_range`）通常为 `32768–60999`，偶尔会有出站 HTTPS 连接占用 `35140` 或 `35170` 等端口，导致 `test_app_instances` 或 `test_instance_poll` 报绑定失败；遇到这种情况时，关闭占用连接或稍后重试即可，不必改动默认端口。

## 三、方式一：使用 `makepkg` 打包并安装（推荐）

`PKGBUILD` 的 `package()` 直接调用 `DESTDIR="$pkgdir" cmake --install build`，会将以下文件打入软件包：

| 安装路径 | 说明 |
| :--- | :--- |
| `/usr/bin/appGridYard` | 可执行程序 |
| `/usr/share/applications/gridyard.desktop` | 桌面环境应用菜单启动器 |
| `/usr/share/icons/hicolor/{16..256}x{16..256}/apps/gridyard.png` | 应用图标（多尺寸位图：16/24/32/48/64/128/256） |
| `/usr/share/icons/hicolor/scalable/apps/gridyard.svg` | 应用图标（矢量） |
| `/usr/share/icons/hicolor/symbolic/apps/gridyard-symbolic.svg` | 应用图标（顶部栏单色符号） |
| `/usr/share/licenses/gridyard/LICENSE` | 项目许可证 |
| `/usr/share/licenses/gridyard/BOOST_LICENSE_1_0.txt` | Boost.Asio 许可证 |

### 1. 从 GitHub 远端源码打包

待最终提交已推送到 `course` 远端（并在最终冻结时把 `PKGBUILD` 中的 `#branch=main` 改为对应标签，例如 `#tag=v1.2.0`）后，在仓库外的空打包目录中执行：

```bash
mkdir -p ~/gridyard-pkg && cp src/scripts/PKGBUILD ~/gridyard-pkg/
cd ~/gridyard-pkg
makepkg -si
```

如果 `source` 使用的仓库为私有仓库或 HTTPS 访问缓慢，可改为 SSH 地址或先用下方的本地仓方式构建。

### 2. 直接基于本地已克隆仓库打包（未推送前也可用）

若在 Manjaro 上已经通过局域网拷贝或提前克隆了包含本次修改的本地仓库（假设路径为 `~/GridYard-Course`），可在空打包目录复制 `PKGBUILD`，把 `source` 一行临时改为本地仓库路径（不提交到 Git）：

```bash
mkdir -p ~/gridyard-pkg && cp ~/GridYard-Course/src/scripts/PKGBUILD ~/gridyard-pkg/
sed -i "s|^source=.*|source=(\"GridYard-Course::git+file://${HOME}/GridYard-Course#branch=main\")|" ~/gridyard-pkg/PKGBUILD
cd ~/gridyard-pkg
makepkg -si
```

`makepkg` 默认会在 `check()` 阶段串行运行全部 `ctest` 测试。若确认仅因本机临时端口冲突（已用 `ss -antu` 核实 `35140`/`35170` 为出站连接）导致个别端口用例失败，可在核实原因后使用 `makepkg -si --nocheck` 完成打包安装，并在演示记录中保留单独复测结果。

## 四、方式二：直接 CMake 构建并安装到 `/usr/local`

如果不制作 `.pkg.tar.zst` 包、只在本机做快速系统级安装验证，可在仓库外构建目录执行：

```bash
cmake -S src -B ../gridyard-build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --build ../gridyard-build
unset CTEST_PARALLEL_LEVEL
ctest --test-dir ../gridyard-build --no-tests=error --output-on-failure
sudo cmake --install ../gridyard-build
sudo update-desktop-database /usr/local/share/applications 2>/dev/null || true
sudo gtk-update-icon-cache -f /usr/local/share/icons/hicolor 2>/dev/null || true
```

## 五、部署验收检查

安装完成后，关闭 Qt Creator，直接验证系统部署状态：

```bash
command -v appGridYard
appGridYard --version
ldd "$(command -v appGridYard)" | grep Qt6
```

预期结果：

1. `command -v appGridYard` 返回 `/usr/bin/appGridYard`（方式一）或 `/usr/local/bin/appGridYard`（方式二）；Manjaro 的 `/usr/sbin` 为 `/usr/bin` 的符号链接，显示 `/usr/sbin/appGridYard` 亦属正常。
2. `appGridYard --version` 输出 `GridYard 1.2.0` 且退出码为 `0`（在无显示服务的 TTY 中同样可用）。
3. `ldd` 显示 `libQt6*.so.6` 均指向系统 `/usr/lib/`，不依赖开发机私有路径。
4. 在桌面应用菜单中搜索 **GridYard**，能够看到应用图标并正常启动窗口（标题含 `GridYard v1.2.0`）。
5. 依次验证以下运行行为（双机联调步骤见 [README 双机演示](../../README.md#双机演示)，单机回环见 [单机双实例测试手册](../05-测试资料/单机双实例测试手册.md)）：
   - 默认开发者模式自动拉起 `#1` 测试实例，或手动执行 `appGridYard --instance=1 &` 与 `appGridYard --instance=2 &`。
   - 发送与接收单文件、进度实时更新、`sha256sum` 比对一致。
   - 同名文件自动按 `文件名 (n).扩展名` 避让且不覆盖原文件。
   - 接收方拒绝、双端中途取消、写入中途关窗确认。
   - 重启程序后在「查询历史」中输入会话标识仍能查回对应终态记录（超时终态写入 `timed_out`）。

若做真实双机局域网演示且 Manjaro 启用了防火墙，先放行 TCP 传输端口：

```bash
# 使用 ufw 时
sudo ufw allow 35100/tcp
sudo ufw allow 35110:35190/tcp

# 使用 firewalld 时
sudo firewall-cmd --add-port=35100/tcp --add-port=35110-35190/tcp
```

演示结束后如不再需要临时放行规则，可按对应工具撤销。

## 六、卸载与清理

- 方式一（`pacman` 安装）：`sudo pacman -R gridyard`
- 方式二（`/usr/local` 安装）：

```bash
sudo rm -f /usr/local/bin/appGridYard \
    /usr/local/share/applications/gridyard.desktop \
    /usr/local/share/icons/hicolor/{16x16,24x24,32x32,48x48,64x64,128x128,256x256}/apps/gridyard.png \
    /usr/local/share/icons/hicolor/scalable/apps/gridyard.svg \
    /usr/local/share/icons/hicolor/symbolic/apps/gridyard-symbolic.svg
sudo rm -rf /usr/local/share/licenses/gridyard
sudo update-desktop-database /usr/local/share/applications 2>/dev/null || true
```

用户运行期间产生的配置、历史数据库、日志和已接收文件位于 `$XDG_CONFIG_HOME/GridYard`、`$XDG_DATA_HOME/GridYard`、`$XDG_STATE_HOME/GridYard` 及 `~/GridYard/document`，卸载软件包不会删除已接收的文件。

## 七、录屏演示准备提醒

在 Manjaro 完成部署后，使用 OBS Studio 录制视频时注意：

1. 直接从系统应用菜单或终端 `appGridYard` 启动已安装版本，不要使用 Qt Creator 运行。
2. 录制前检查 `35100–35190` 端口未被占用，提前备好小文件、较大测试文件和同名测试文件。
3. 小组作品展示视频与每位成员的个人工作视频均需控制在 50 MB 以内；若超限可用 `ffmpeg` 重新压制（例如 `-c:v libx264 -crf 28 -preset medium -c:a aac -b:a 96k`）。
