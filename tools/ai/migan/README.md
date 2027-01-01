# MI-GAN 512（AI 智能消除 / 图像补全）模型转换说明

用于「局部 → 消除修复 → AI 消除」：涂抹蒙版后由 MI-GAN 生成被遮挡区域的内容。
模型为 Picsart AI Research 的 MI-GAN 512（Places2），纯卷积 + 逐像素风格调制，无归一化层，
512×512 输入，适合 CPU 端侧推理。

## 来源与许可

- 上游项目：<https://github.com/Picsart-AI-Research/MI-GAN>（ICCV 2023）
- 原始权重：`migan.onnx`，来自 <https://huggingface.co/imagingforgood/mi-gan-512-onnx>
  - 字节数：29,546,882
  - SHA-256：`593eba0b7e04730f1b61c0a3cbca68d97d8d6a7ff5c6a44a7b9d7fcd880fc5ae`
  - 该文件是作者 `andraniksargsyan/migan` 提交 `406830d0` 中 `migan.onnx` 的未修改副本
- 许可：MIT（代码与权重，`LICENSE-WEIGHTS`）；**训练数据 Places2 仅限非商业研究与教育**，
  商用前需自行评估数据条款（详见 `THIRD_PARTY_NOTICES.md`）。
- 转换工具：`pnnx` 20261020（<https://github.com/pnnx/pnnx>）

## 为什么需要简化 ONNX

原始 ONNX 输入/输出为 `uint8`，且首尾包含随输入尺寸动态计算的 `Shape / Slice / Concat / Resize / Cast`。
pnnx 转换后会生成 ncnn 尚未实现的 `Tensor.to`（uint8 ↔ float32）层。

由于程序内固定按 512×512 推理，首尾 3 个 `Resize` 均为恒等映射，因此 `prepare_onnx.py`
将输入/输出改为 `float32 [1,3,512,512]` 与 `float32 [1,1,512,512]`，绕开首尾的
`Cast / Round / Resize`，按输出可达性裁剪死节点，再由 pnnx 转换为纯 ncnn 算子；
最后删除仅剩的 `Tensor.to` 输出层，由 C++ 侧对输出做 clamp + 四舍五入。

数值约定（与原始 ONNX 完全一致）：

- `in0`：RGB 图像 float32，取值 `0..255`（需先缩放到 512×512 并量化为整数值）
- `in1`：掩膜 float32，取值 `0..255`，**255 = 保留，0 = 待修复**；C++ 侧先把画笔的软边灰度按 `>=128` 二值化为 `0/255` 再送入模型（训练分布为二值掩膜，直接送软边会导致门窗状结构伪影）
- `out0`：合成后的 RGB float32，取值 `0..255`；网络内部按
  `rgb = q/255*2-1`、`m = mask/255-0.5`、输入 `concat(m, rgb*m)` 推理，
  输出再与 `image*(mask/255) + filled*(1-mask/255)` 合成

## 转换步骤（复现用）

```bash
# 1) 下载并校验原始 ONNX
curl -L -o migan.onnx \
  https://hf-mirror.com/imagingforgood/mi-gan-512-onnx/resolve/main/migan.onnx
sha256sum migan.onnx   # 593eba0b7e04730f1b61c0a3cbca68d97d8d6a7ff5c6a44a7b9d7fcd880fc5ae

# 2) 简化首尾动态尺寸与 uint8 转换
python3 prepare_onnx.py migan.onnx migan_f32.onnx

# 3) pnnx 转换（fp16 权重）
pnnx migan_f32.onnx "inputshape=[1,3,512,512],[1,1,512,512]"
# 删除 migan_f32.ncnn.param 最后的 Tensor.to 层，将 clamp_200 的输出改名为 out0

# 4) 放入 src/models/ 并核对 SHA-256
```

## 数值与性能验证（114 主机，2 核 CPU）

用 512×512 随机 RGB 图 + 140×140 矩形掩膜对比 ONNX Runtime（原始 `migan.onnx`）与 ncnn：

| 指标 | 结果 |
|---|---|
| 最大绝对误差 | 3 / 255（fp16 权重导致） |
| 平均绝对误差 | 0.037 / 255 |
| 误差 > 2 的像素占比 | 0.013% |
| 512×512 推理耗时 | 约 3.4 s |
| 峰值内存 | 约 530 MB |

> 注意：ncnn `Extractor` 必须保持默认 `set_light_mode(true)`，且输入 `ncnn::Mat` 必须由
> ncnn 自行分配后 `memcpy` 写入（不能把外部缓冲区直接挂到 `Mat` 上），
> 否则在 light mode 下回收 blob 时会触发崩溃。

## 产物校验值（已提交到 src/models/）

| 文件 | 字节数 | SHA-256 |
|---|---:|---|
| `migan512.param` | 33,154 | `52731757f4c7fd468a1ba602f84db9f80adae35119e051a5045bfc0ae46c46c7` |
| `migan512.bin` | 16,166,264 | `0ffaf6b31639df0dc2e1fc82574a4c25d01d4473b74d496851b582f8ad4cfcdb` |
