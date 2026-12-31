# DocAligner（lcnet100）模型转换说明

用于「文档透视校正」的自动检测边框：输入图片，输出 4 个通道热力图
（左上、右上、右下、左下），再经阈值 0.3 → 最大 8 连通域质心得到归一化四角。

## 来源与许可

- 上游项目：<https://github.com/DocsaidLab/DocAligner>（v1.1.1）
- 模型：`lcnet100_h_e_bifpn_256_fp32.onnx`（Release 1.1.1 附件）
  - 下载地址：`https://github.com/DocsaidLab/DocAligner/releases/download/1.1.1/lcnet100_h_e_bifpn_256_fp32.onnx`
  - SHA-256：`f4117b786e3a18470f3865c93f3c2bd69d9b998edd60f385574a5c665e79594e`
  - 大小：4,767,987 字节
- 许可：DocAligner 代码与模型为 Apache-2.0（上游 README/仓库 LICENSE；2026-10 维护者在 issue 中确认权重可商用、可闭源分发）

## 预处理 / 后处理（与官方一致）

- 预处理：RGB，双线性缩放到 256×256（half-pixel 对齐，等价 cv2 `INTER_LINEAR`），仅 `/255`，**无** mean/std
- 推理：ncnn；输入名 `img` `[1,3,256,256]`，输出名 `heatmap` `[1,4,128,128]` 已带 Sigmoid
- 后处理：每通道双线性放大回原图比例（程序内工作分辨率上限 1024 长边）；
  阈值 0.3 二值化；取最大 8 连通域质心；归一化到 `[0,1]`
- 角点顺序：左上 → 右上 → 右下 → 左下；需满足非退化凸四边形，否则判定失败

## 转换步骤（复现用）

```bash
# 1) 下载原始 ONNX，并计算 SHA-256 核对
curl -L -o docaligner_lcnet100.onnx \
  https://github.com/DocsaidLab/DocAligner/releases/download/1.1.1/lcnet100_h_e_bifpn_256_fp32.onnx
sha256sum docaligner_lcnet100.onnx
# 应为 f4117b786e3a18470f3865c93f3c2bd69d9b998edd60f385574a5c665e79594e

# 2) 改写 Einsum 加权和为 Mul/Add（原因：onnx2ncnn 不支持 Einsum）
#    需要 python3 + onnx + numpy
python3 tools/ai/docaligner/rewrite_onnx.py docaligner_lcnet100.onnx docaligner_ncnn.onnx

# 3) 用 ncnn 源码中的 tools/onnx/onnx2ncnn 转换（需 protobuf + protoc）
protoc -I third_party/ncnn/tools/onnx --cpp_out=. onnx.proto
g++ -O2 -std=c++11 -I. third_party/ncnn/tools/onnx/onnx2ncnn.cpp onnx.pb.cc \
  -lprotobuf -o onnx2ncnn
./onnx2ncnn docaligner_ncnn.onnx docaligner_lcnet100.param docaligner_lcnet100.bin

# 4) 放入 src/models/ 并核对 SHA-256
```

> 注意：`third_party/ncnn` 中保留的是源码；`onnx2ncnn` 工具已不在 ncnn 新版本 CMake 默认构建里，
> 需要按上面方式从 `tools/onnx/` 手动编译。转换后曾用 ONNX Runtime 对比改写前后输出，最大误差 0.0。

## 产物校验值（已提交到 src/models/）

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `docaligner_lcnet100.param` | 56,995 | `f02c8b487e0ae8499018fb38e4369719b5b92330f993740ce897811b32ba595a` |
| `docaligner_lcnet100.bin` | 4,669,944 | `aa20bd82317b3e1bd8828947e64b5a293fa6673c384bcbeb551015fb01e70130` |

## 已知限制

- 热力图质心天然向文档内部收缩约 10–23 px（800×600 图），且合成图/低对比场景可能偏移更大；
  因此自动检测只作为预填，用户仍可拖动四角微调（UI 中已保留）。
- 输入固定 256×256 且不保留长宽比，极端长图（如超宽票据）精度会下降，必要时后续做四角边缘细化。
