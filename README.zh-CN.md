<div align="center">

**简体中文** | [English](README.md)

</div>

# simple-image-filter · 简单图像处理工具

基于 Qt 的轻量桌面图像处理工具，支持调色、滤镜、裁剪、尺寸调整、旋转翻转、原图对比与多格式导出。

> v2.0 界面重构：常驻工具栏 + 三栏工作区 + 右侧属性面板，取代旧版隐藏式右键菜单与自动显隐悬浮条。
> 设计稿与旧版审计/修复方案见 `design/` 目录（本地产物，不纳入仓库）。

## 主要功能

- **基础调整**：亮度、对比度、饱和度、色温、透明度，实时预览、双击滑块复位、直方图参考
- **滤镜预设**：共 43 款（加「原图」为 44 项），分 7 大类，带示例缩略图、分类筛选与强度调节
  - **扫描**：扫描件·增强、扫描件·黑白（去除阴影与偏色、纸面纯白、文字加深，黑白版自适应二值化）
  - **人像**：日系清透、奶油肌、冷白皮、磨皮柔焦
  - **风光**：青橙色调、HDR 通透、去雾增强（暗通道先验）、暗调氛围、日落金辉
  - **风格**：暖阳胶片、冷调海风、老照片、港风复古、胶片·Portra / Classic Chrome、漏光老照片、霓虹赛博、双重曝光、电影感 709、鲜明、柔和、棕褐怀旧、胶片颗粒
  - **光学模拟**：偏振镜 CPL、减光镜 ND、渐变灰 GND、黑柔、白柔、星光镜、微距浅景深
  - **特效**：金属质感、反色、拉普拉斯锐化、Sobel 边缘、轮廓提取、二值化、色相旋转、浮雕
  - **黑白**：经典黑白、柔灰黑白、高反差黑白
- **裁剪与尺寸**：「裁剪画面」（框选构图）与「调整尺寸」（在裁剪标签内直接输入宽高像素，不弹窗）明确分离
- **AI 超清放大**（裁剪标签）：内置 Real-ESRGAN general-x4v3 小模型，本地 CPU 分块推理，支持 2× / 4×；输出超限时禁用并提示，过程可取消，结果可一步撤销
- **局部编辑**（左侧「局部」标签）：
  - **局部调整**：画笔 / 线性渐变 / 径向渐变蒙版，支持羽化、反转蒙版、橡皮擦；局部效果含模糊、马赛克、提亮、压暗、增饱和、降饱和、暖色、冷色、锐化、局部黑白，实时预览并作为一步撤销
  - **消除修复**：画笔涂抹后自动修复，提供「AI 智能消除」（内置 MI-GAN 512 模型，本地 CPU 分块生成周围内容，默认模式，适合较大物体、路人、纯色背景；带进度与取消）、「污点修复」（平滑扩散，适合小瑕疵）与「内容识别消除」（从周围纹理搜索复制填充，适合物体、水印）
  - **文档透视校正**：拖动四角对齐纸张边缘做四点透视拉正；支持「自动检测边框」（内置 DocAligner 小模型，离线本地推理，识别后可继续拖动微调），可同时叠加「扫描件·增强」或「扫描件·黑白」
- **标注与涂鸦**（左侧「标注」标签，10 种工具）：
  - **工具**：选择、画笔、高亮笔（半透明荧光笔，自动切换黄色）、橡皮擦（擦除笔迹并在断开处拆分；碰到形状/箭头/文字整体删除）、直线、箭头、矩形、圆角矩形、椭圆、文字
  - **样式**：10 色预设色板 + 自定义取色；粗细 1–20 px（高亮默认 14 px，橡皮大小 12–80 px）；形状支持「仅描边 / 纯填充 / 描边 + 填充」；文字支持字号 14–72 px、加粗、半透明底片、多行输入
  - **编辑**：选择工具点选对象，拖动移动、拖四角手柄缩放、点右上角红色 × 或 `Delete` 删除、双击文字改字、列表选中/删除/清空全部；对象级 100 步撤销/重做
  - **合并**：点「合并到图像」烧录进画面并作为一步撤销；切换其它标签或导出时自动合并未提交的标注
- **视图操作**：棋盘格透明背景、锚点缩放、适应窗口、100%、按住 `Space` 或点击「对比原图」分割对比
- **编辑安全**：50 步撤销/重做、操作前结果仲裁（只显示最新计算）、未导出关闭确认
- **导入导出**：打开/拖放/粘贴图片；导出 PNG / JPG / WebP，可设置质量与透明通道

## 快捷键

| 功能 | 快捷键 | 功能 | 快捷键 |
|---|---|---|---|
| 打开图片 | `Ctrl+O` | 粘贴图片 | `Ctrl+V` |
| 撤销 / 重做 | `Ctrl+Z` / `Ctrl+Shift+Z`（或 `Ctrl+Y`） | 恢复原图 | `Ctrl+E` |
| 导出图片 | `Ctrl+S` | 放大 / 缩小 | `Ctrl+=` / `Ctrl+-` |
| 适应窗口 / 100% | `Ctrl+0` / `Ctrl+1` | 左右旋转 90° | `Ctrl+←` / `Ctrl+→` |
| 按住对比原图 | `Space` | 快捷键帮助 | `F1` |

标注模式下另有一组工具快捷键（焦点在标注画布时生效）：`V` 选择、`B` 画笔、`H` 高亮笔、`E` 橡皮擦、`L` 直线、`A` 箭头、`R` 矩形、`O` 椭圆、`T` 文字、`Delete` 删除选中、`Esc` 取消选中、`Ctrl+Z` / `Ctrl+Shift+Z` 撤销重做标注对象。

快捷键由 `src/core/shortcuts.h` 单一数据源维护，帮助面板与绑定完全一致。

## 构建

需要 Qt 5.12+ 或 Qt 6 的 `core gui widgets concurrent` 模块（无需 DTK、无需 QtSvg）、支持 C++17 的编译器与 CMake（构建 ncnn 静态库）；OpenMP 为可选项。

```bash
# 先构建本地推理运行时 ncnn 静态库（产物在 build-ncnn/）
bash scripts/build-ncnn.sh

# 再构建应用
mkdir build && cd build
qmake ../simple-image-filter-process.pro VERSION=2.1.0
make -j4
```

Windows（MinGW）下同样在 Git Bash 中执行 `bash scripts/build-ncnn.sh`（需保证 `cmake` 与 MinGW 的 `gcc/g++` 在 PATH 中），ncnn 会自动使用 OpenMP 构建；Linux 默认使用 simpleomp，不引入 `libgomp` 依赖。

可选 qmake 参数：

| 参数 | 说明 |
|---|---|
| `VERSION=2.1.0` | 指定写入程序的版本号（默认 `2.1.0`） |
| `CONFIG+=use_dtk` | 在提供 `dtkwidget` 的环境中启用 DTK（默认关闭） |
| `CONFIG+=no_openmp` | 关闭 OpenMP（旧工具链 / 精简构建） |
| `CONFIG+=static_libstdcpp` | 静态链接 libstdc++/libgcc（兼容旧版发行版） |

## 单元测试

覆盖撤销栈、滤镜管线与异步仲裁、快捷键单一数据源、裁剪几何、图像导入导出、画布、裁剪画布/弹窗、属性面板、对话框、标注模型与渲染、标注画布交互、DocAligner 后处理/模型推理/透视弹窗自动预填、AI 超清放大（模型资源/分块一致性/取消/透明通道/面板控件）、MI-GAN 智能消除（模型资源/蒙版外接框/推理消除/软边蒙版二值化/门窗幻觉回归/取消/上限/弹窗交互）及主窗口全流程，共 **15 个测试套件 / 130 个用例**。

```bash
bash scripts/build-ncnn.sh
mkdir build-tests && cd build-tests
qmake ../tests/tests.pro
make -j4
QT_QPA_PLATFORM=offscreen ./unit_tests
```

## 持续集成与发布（GitHub Actions）

仓库通过 Gitee 镜像同步到 GitHub（`dependon/simple-image-filter`）。

- `.github/workflows/ci-build.yml`：推送到 `master`、提交 PR 或推送版本 tag 时，在 Linux（Qt 5.15，无 DTK）与 Windows（Qt 6.8.3 MinGW）上先构建 ncnn 静态库，再编译并运行全部 130 个单元测试。
- `.github/workflows/release.yml`：推送版本 tag（`2.1.0` 或 `v2.1.0`）时构建四类安装包并创建 GitHub Release；也可在 Actions 页面手动运行 `Release` 工作流并填写版本号。

| 产物 | 构建环境 | 说明 |
|---|---|---|
| `simple-image-filter_<版本>_amd64.deb` | Ubuntu 22.04 + Qt 5.15 | `dpkg-buildpackage` 打包，含桌面文件、图标、man 手册与翻译 |
| `simple-image-filter-<版本>-x86_64.AppImage` | `manylinux2014`（CentOS 7 基线，glibc 2.17+）容器 | 捆绑 Qt 与依赖库，通用 Linux 便携包 |
| `simple-image-filter-<版本>-1.el7.x86_64.rpm` | 同上容器 | CentOS 7 / RHEL 7 安装包，静态链接 libstdc++ |
| `simple-image-filter-<版本>-windows-x64.zip` | Windows + Qt 6.8.3 MinGW | 便携压缩包（`windeployqt`） |
| `simple-image-filter-<版本>-windows-x64-setup.exe` | 同上 | NSIS 安装程序 |

发布步骤：

```bash
# 本地打 tag 并推送；Gitee 会同步到 GitHub 并触发 Release 工作流
git tag v2.1.0
git push origin master --tags
```

若 Gitee 镜像未同步 tag，可在 GitHub Actions 中手动执行 `Release` 工作流并填写 `version=2.1.0`。

### 本地打包脚本

```bash
# 1) Debian / Ubuntu .deb（Debian/Ubuntu 主机，需 qtbase5-dev、qt5-qmake、qttools5-dev-tools、debhelper、fakeroot）
dpkg-buildpackage -us -uc -b

# 2) AppImage：先在 CentOS 7 / manylinux2014 容器生成 AppDir，再在主机压缩
docker run --rm -v "$PWD":/workspace -w /workspace quay.io/pypa/manylinux2014_x86_64:latest \
  bash -c 'yum install -y qt5-qtbase-devel qt5-linguist && bash packaging/appimage/build-appdir.sh'
VERSION=2.1.0 bash packaging/appimage/pack-appimage.sh

# 3) CentOS 7 RPM（在 CentOS 7 / manylinux2014 容器内）
docker run --rm -v "$PWD":/workspace -w /workspace quay.io/pypa/manylinux2014_x86_64:latest \
  bash -c 'yum install -y qt5-qtbase-devel qt5-linguist rpm-build && VERSION=2.1.0 bash packaging/rpm/build-rpm.sh'

# 4) Windows：用 windeployqt 收集 Qt 运行库后打包 zip / NSIS
```

## 目录结构

```
src/
  main.cpp                 应用入口（版本号、翻译路径）
  application.h/.cpp       应用对象
  core/                    撤销栈、异步滤镜管线、裁剪几何、局部编辑（蒙版/修复/透视）、标注（对象模型/渲染/橡皮擦）、AI 模型资源、DocAligner、AI 超清放大（SuperRes）、MI-GAN 智能消除（MiganInpaint）、导入导出、快捷键常量
  models/                  内置 ncnn 模型（DocAligner lcnet100，Apache-2.0；Real-ESRGAN general-x4v3，BSD-3-Clause；MI-GAN 512，MIT / Places2 数据条款见 THIRD_PARTY_NOTICES）
  ui/                      主窗口、工具轨、画布、属性面板、对话框、设计 Token 与图标
  api/imageapi.cpp         原有滤镜算法（保留）
  install/                 桌面入口文件
  icon/                    应用图标（原图 / 256px / ico）
tests/                     QtTest 单元测试（15 个套件 / 130 个用例）
third_party/ncnn/          ncnn 20261020 源码（BSD-3-Clause，静态库由 scripts/build-ncnn.sh 构建）
tools/ai/                  AI 模型转换脚本与说明（DocAligner ONNX 改写、Real-ESRGAN 转换说明等）
scripts/                   ncnn 构建脚本
packaging/
  appimage/                AppDir 构建与 AppImage 打包脚本
  rpm/                     RPM spec 与 CentOS 7 构建脚本
  windows/                 NSIS 安装脚本
debian/                    Debian / Ubuntu 打包配置
.github/workflows/         CI 与 Release 工作流
```

## License

本项目以 MIT 许可发布（见根目录 `LICENSE`）；第三方组件（ncnn BSD-3-Clause、DocAligner 模型 Apache-2.0、Real-ESRGAN 模型 BSD-3-Clause、MI-GAN 512 模型 MIT / Places2 数据条款提示）见 `THIRD_PARTY_NOTICES.md`。

MIT · Copyright (c) 2020-2027 LiuMingHang
