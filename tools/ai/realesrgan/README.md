# Real-ESRGAN general-x4v3（AI 超清放大）模型转换说明

用于「裁剪 → AI 超清放大」：输入 RGB 图片，4× 重建细节与边缘。模型为
SRVGGNetCompact（32 层 64 通道 3×3 卷积 + PReLU），仅 1.2M 参数，CPU 可跑。

## 来源与许可

- 上游项目：<https://github.com/xinntao/Real-ESRGAN>（权重发布 tag `v0.2.5.0`）
- 原始权重：`realesr-general-x4v3.pth`
  - SHA-256：`8dc7edb9ac80ccdc30c3a5dca6616509367f05fbc184ad95b731f05bece96292`
- 使用的 ONNX（社区导出，输入 1×3×128×128，opset 20）：
  <https://huggingface.co/gagni/real-esrgan-general-x4v3-onnx>（镜像 `hf-mirror.com`）
  - 文件：`realesr-general-x4v3.onnx`，4,876,654 字节
  - SHA-256：`83adcbbe5f96dc323c839abef6ca540e719bbdbd4c1bc91ffc7526f83073bedf`
  - 该仓库说明其 101 个权重张量与官方 `.pth` 逐位一致
- 许可：BSD-3-Clause（Real-ESRGAN 代码与权重）

## 图结构（ONNX → ncnn 直接可转）

```
Input image [1,3,H,W]
  Conv×34 / PRelu×33（body.0 起，含残差加；body.66 输出 48 通道）
  DepthToSpace(blocksize=4, CRD)  → PixelShuffle(0=4, 1=0)
  Resize(nearest ×4)              → Interp(0=1, 1=4, 2=4, 3=0, 4=0, 6=0)
  Add                             → upscaled_image
```

无需改写 ONNX，`onnx2ncnn` 直接输出 72 层纯卷积网络（无自定义层）。
注意网络是纯卷积 / 逐像素结构，**输入高宽可任意**，不限于 128×128。

## 转换步骤（复现用）

```bash
# 1) 下载并核对 ONNX
curl -L -o realesr-general-x4v3.onnx \
  https://hf-mirror.com/gagni/real-esrgan-general-x4v3-onnx/resolve/main/realesr-general-x4v3.onnx
sha256sum realesr-general-x4v3.onnx
# 应为 83adcbbe5f96dc323c839abef6ca540e719bbdbd4c1bc91ffc7526f83073bedf

# 2) 用 ncnn 源码中的 tools/onnx/onnx2ncnn 转换（需 protobuf + protoc）
protoc -I third_party/ncnn/tools/onnx --cpp_out=. onnx.proto
g++ -O2 -std=c++11 -I. third_party/ncnn/tools/onnx/onnx2ncnn.cpp onnx.pb.cc \
  -lprotobuf -o onnx2ncnn
./onnx2ncnn realesr-general-x4v3.onnx realesr_general_x4v3.param realesr_general_x4v3.bin

# 3) 放入 src/models/ 并核对 SHA-256
```

> 转换后已用 ncnn 与 ONNX Runtime 在 128×128 输入上对比：输出最大绝对误差 2.9e-6。

## 产物校验值（已提交到 src/models/）

| 文件 | 大小 | SHA-256 |
|---|---:|---|
| `realesr_general_x4v3.param` | 9,850 | `8fa34c4adff27e9a7a8136ba89ba1c93d2a0b806048d2a17667da581c06994f8` |
| `realesr_general_x4v3.bin` | 4,853,320 | `bfdfaebf0b26be9442faa30b8cec617fe04a808ae2aa3616ece85b92d81ae0ce` |

## 程序内实现要点（src/core/superres.cpp）

- 预处理：RGB `/255`，无均值方差；按 128 像素为一个 tile 的原生输入设计放大为**重叠分块**：
  默认 tile=192、pad=16，块内只取中心 `tile×4` 区域，块间重叠提供卷积上下文以消除拼缝；
  图像边界处不额外补边（与整图推理的卷积零填充一致）。
- 后处理：输出裁剪到 `[0,1]` 再转 8 位；2× 模式先 4× 推理再面积降采样，细节更细腻。
- alpha：单独按双线性插值放大后写回 ARGB32。
- 限制：输出单边 ≤ 12000 px、总像素 ≤ 4000 万；超出时界面直接禁用并提示。
- 性能参考：2 核 CPU 上 320×240 约 14 秒（4 块）；大图建议先裁剪。
