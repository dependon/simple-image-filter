# Third-Party Notices

本项目（simple-image-filter）自身以 MIT 许可发布（见根目录 `LICENSE`），并包含以下第三方组件（各自许可不变）：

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

## MI-GAN 512（AI 智能消除模型）

- 项目：<https://github.com/Picsart-AI-Research/MI-GAN>（ICCV 2023，`migan.onnx` 来自 <https://huggingface.co/imagingforgood/mi-gan-512-onnx>）
- 模型文件：`migan512.param` / `migan512.bin`（由原始 ONNX 简化并经 pnnx 转换，来源、校验值与数值对比见 `tools/ai/migan/README.md`）
- 许可：MIT（代码与权重，`LICENSE-WEIGHTS`）
- **数据条款提示**：该模型使用 Places2 数据集训练，Places2 的使用条款限定为非商业研究与教育用途。若将本功能用于商业产品，请自行评估并确认数据集条款的适用性。
- 用途：局部「消除修复」中的「AI 智能消除」模式，本地 CPU 512×512 分块推理
