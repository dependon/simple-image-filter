# Third-Party Notices

本项目（simple-image-filter）自身以 GPL-3.0-or-later 发布，并包含以下第三方组件：

## ncnn

- 项目：<https://github.com/Tencent/ncnn>（源码位于 `third_party/ncnn/`，版本 20261020）
- 许可：BSD-3-Clause（见 `third_party/ncnn/LICENSE.txt`）
- 用途：本地 CPU 推理运行时（静态链接，默认关闭 Vulkan；Linux 使用 simpleomp，Windows 使用 OpenMP）

## DocAligner（lcnet100 模型）

- 项目：<https://github.com/DocsaidLab/DocAligner>（v1.1.1）
- 模型文件：`docaligner_lcnet100.param` / `docaligner_lcnet100.bin`（由官方 ONNX 权重转换，见 `tools/ai/docaligner/README.md`）
- 许可：Apache-2.0（代码与模型权重；上游仓库 README 及维护者确认）
- 用途：文档四角自动检测（透视校正弹窗中的「自动检测边框」）

## Real-ESRGAN general-x4v3（AI 超清放大模型）

- 项目：<https://github.com/xinntao/Real-ESRGAN>（权重 v0.2.5.0，SRVGGNetCompact 架构）
- 模型文件：`realesr_general_x4v3.param` / `realesr_general_x4v3.bin`
  （由社区 ONNX 导出转换，来源与校验值见 `tools/ai/realesrgan/README.md`）
- 许可：BSD-3-Clause（代码与权重）
- 用途：裁剪页「AI 超清放大」本地 CPU 超分辨率（2× / 4×）
