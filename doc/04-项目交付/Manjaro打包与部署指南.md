# Manjaro 打包与部署指南

先确定要安装的源码，再选择打包或直接安装。程序输出 `GridYard 1.2.0` 只能确认版本号。12 月 23 日的 [Manjaro 实测](../05-测试资料/交付验收摘要.md)使用 `acb3d87`，之后还有编译、发送阶段和会话处理的修订。旧的准备提示改动 `cccc695` 已由 `f9ddaf5` 的实现取代，不需要合并旧改动。12 月 26 日验证的源码还包含 `f9ddaf5` 之后的本地修改。

## 一、确认来源与环境

[PKGBUILD](../../src/scripts/PKGBUILD)按 `pkgver` 取课程仓对应的 `vX.Y.Z` 标签。发布流水线在版本标签上执行检查、串行测试和制包，并把 `.pkg.tar.zst` 上传到 GitHub Release。本地未提交的内容不会随 Git 来源进入包内。先在仓库根目录查看当前提交、源码差异、远端分支与标签指向。

```bash
git log -1 --oneline
git status --short -- src third_party LICENSE
git rev-parse "v$(sed -n 's/^pkgver=//p' src/scripts/PKGBUILD)^{commit}"
git ls-remote course refs/heads/main
```

本轮核对时旧标签仍指向 `8f3aee4`。要测试尚未提交的工作区，请用下文的直接构建方式。制包时先确认来源已经包含选定版本，在仓外的打包副本中固定到核对过的提交或标签。

在 Manjaro 安装构建工具与系统库。CMake 至少 4.2.3，Qt 至少 6.11，编译器须支持 C++23。

```bash
sudo pacman -Syu --needed base-devel gcc cmake ninja git python qt6-base qt6-declarative qt6-svg hicolor-icon-theme desktop-file-utils
cmake --version
ninja --version
g++ --version
qmake6 --version
```

计划使用 Clang 时另装 `clang`，检查 `clang++ --version`。打包脚本仍保留 GCC 依赖。若系统 Qt 低于工程要求，先解决版本问题再制包。在单机使用独立 Qt 目录可参照第四节。

## 二、检查源码和端口

```bash
python3 -B src/scripts/check_versions.py
python3 -B src/scripts/check_code_style.py
(cd third_party && sha256sum --check checksums.txt)
(cd third_party/asio && sha256sum --check SHA256SUMS)
ss -antu | grep -E ':351[0-9]{2}\b' || true
```

同一台机器上，测试与正在运行的实例可能争用端口。普通实例使用 TCP `35100`，编号实例按 `35100 + 编号 × 10` 计算。核对 `ss` 的本地地址列，包括出站连接占用的临时端口。先关闭自己的测试实例或等端口释放，再串行运行整套测试。当前轮询测试让系统分配假接收方端口，多实例测试仍会检查 35100、35110、35120。

## 三、使用 makepkg 制包

使用普通用户，在仓库根目录执行。下面的示例把仓外副本固定到已核对的本地提交。只有该提交包含要测试的全部源码，且已能从课程仓下载时才可用这个来源。

```bash
revision=$(git rev-parse HEAD)
pkg_dir=$(mktemp -d "$HOME/gridyard-pkg.XXXXXX")
cp src/scripts/PKGBUILD "$pkg_dir/"
cd "$pkg_dir"
sed -i "s/#branch=main/#commit=$revision/" PKGBUILD
grep '^source=' PKGBUILD
makepkg -si
```

如果选定的提交暂时只有本地仓库，在上述 `makepkg` 前，将打包副本的来源行改为下式，把仓库路径和提交号换成实际值。路径指向包含 `.git` 的目录，`GridYard-Course::` 保证解包目录名与脚本一致。

```bash
source=("GridYard-Course::git+file:///绝对路径/课程仓库#commit=完整提交号")
```

默认 `makepkg -si` 指定 `gcc` 和 `g++`。改用 Clang 时，在另一空打包目录复用核对好的脚本，以 `GRIDYARD_COMPILER=clang makepkg -si` 替换最后一行。两种配置分别在 `build-gcc` 和 `build-clang` 中构建，均开启 `BUILD_TESTING`。`check()` 取消并行测试变量，按顺序执行 CTest。Linux + GNU 应注册 38 项，Clang 注册 37 项，差别是依赖 GNU 链接包装的历史顺序测试。

`package()` 通过 `DESTDIR` 调用 CMake 安装规则。正常包内包括可执行程序、[桌面入口](../../src/client/gridyard.desktop)、7 个尺寸的 PNG、可缩放和单色 SVG 各一份、两份许可，共 13 个文件。

## 四、直接构建并安装

这种方式读当前工作区，便于验证本地变动。与系统包二选一，避免同名程序同时出现在多个安装前缀中。回到仓库根目录，在新的仓外目录构建。

```bash
build=$(mktemp -d "$HOME/gridyard-release.XXXXXX")
cmake -S src -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
    -DCMAKE_INSTALL_PREFIX=/usr/local \
    -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++
cmake --build "$build"
unset CTEST_PARALLEL_LEVEL
ctest --test-dir "$build" --no-tests=error --output-on-failure
```

若选 Clang，将最后两个编译器参数换成 `-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`。若使用独立 Qt，在配置命令中另加 `-DCMAKE_PREFIX_PATH=/opt/QT/6.11.1/gcc_64 -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=ON`，前缀按实际位置修改。前一个参数用于配置时查找 Qt，后一个用于保留安装程序需要的运行库路径。

测试通过后再安装。安装规则见 [client/CMakeLists.txt](../../src/client/CMakeLists.txt)。

```bash
sudo cmake --install "$build"
sudo update-desktop-database /usr/local/share/applications
sudo gtk-update-icon-cache -f -t /usr/local/share/icons/hicolor
```

## 五、从系统桌面验证

```bash
type -a appGridYard
program=$(readlink -f "$(command -v appGridYard)")
printf '%s\n' "$program"
"$program" --version
ldd "$program" | grep -E 'Qt6|not found'
readelf -d "$program" | grep -E 'RUNPATH|RPATH' || true
desktop-file-validate "$(dirname "$(dirname "$program")")/share/applications/gridyard.desktop"
```

系统包应解析到 `/usr/bin/appGridYard`，直接安装示例应为 `/usr/local/bin/appGridYard`。系统 Qt 的库通常指向 `/usr/lib`，独立 Qt 则应指向选择的安装位置。若出现 `not found`，核对安装后的运行库路径。

退出所有实例，在系统应用菜单搜索 GridYard，核对图标和窗口标题，再按[单机双实例手册](../05-测试资料/单机双实例测试手册.md)互发文件。双机测试前只为可信局域网放行实际使用的接收端 TCP 端口，交换方向后也要检查另一台机器。将安装来源、编译器、测试数和菜单启动结果填入[验收记录](../05-测试资料/交付验收摘要.md#待补的外部环境记录)。
